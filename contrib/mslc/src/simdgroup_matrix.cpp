#include "simdgroup_matrix.h"

#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace mslc {

namespace {

// Every thread holds the whole 8x8 matrix, row-major, so nothing here depends on how many threads a
// simdgroup has: threads that pass the same arguments load, compute and store the same values.
// Measured on Apple's GPU: load and store index (origin.y + row) * elements_per_row + origin.x + column,
// with row and column swapped by transpose_matrix, and M() is zero.
// A simdgroup's load or store is one step on Apple. Here the threads run apart, so each is fenced by barriers
// (emitBarrierCall): no thread's read or write of that memory before or after it falls in the middle of another's.
const char kTypes[] = R"msl(
namespace metal {
#define __MSLC_SIMDGROUP_INDEX(r, c) \
	((matrix_origin.y + (transpose_matrix ? c : r)) * elements_per_row + matrix_origin.x + (transpose_matrix ? r : c))
#define __MSLC_SIMDGROUP_LOAD_STORE(T, M, space, memory) \
inline void simdgroup_load(thread M& d, const space T* src, ulong elements_per_row = 8, \
	ulong2 matrix_origin = ulong2(0, 0), bool transpose_matrix = false) { \
	__mslc_simdgroup_matrix_barrier(mem_flags::memory); \
	for (ulong r = 0; r < 8; ++r) { \
		for (ulong c = 0; c < 8; ++c) { d.__elements[r * 8 + c] = src[__MSLC_SIMDGROUP_INDEX(r, c)]; } \
	} \
	__mslc_simdgroup_matrix_barrier(mem_flags::memory); \
} \
inline void simdgroup_store(M a, space T* dst, ulong elements_per_row = 8, \
	ulong2 matrix_origin = ulong2(0, 0), bool transpose_matrix = false) { \
	__mslc_simdgroup_matrix_barrier(mem_flags::memory); \
	for (ulong r = 0; r < 8; ++r) { \
		for (ulong c = 0; c < 8; ++c) { dst[__MSLC_SIMDGROUP_INDEX(r, c)] = a.__elements[r * 8 + c]; } \
	} \
	__mslc_simdgroup_matrix_barrier(mem_flags::memory); \
}
#define __MSLC_SIMDGROUP_TYPE(T, M, filled) \
struct M { \
	T __elements[64]; \
	M() = default; \
	explicit M(T value) { \
		for (int i = 0; i < 64; ++i) { __elements[i] = i % 9 == 0 ? value : T(0); } \
	} \
}; \
inline M filled(T value) { \
	M d; \
	for (int i = 0; i < 64; ++i) { d.__elements[i] = value; } \
	return d; \
} \
__MSLC_SIMDGROUP_MEMORY(T, M)
#if __MSLC_SIMDGROUP_LOAD_OR_STORE
#define __MSLC_SIMDGROUP_MEMORY(T, M) \
__MSLC_SIMDGROUP_LOAD_STORE(T, M, device, mem_device) \
__MSLC_SIMDGROUP_LOAD_STORE(T, M, threadgroup, mem_threadgroup)
#else
#define __MSLC_SIMDGROUP_MEMORY(T, M)
#endif
#if __MSLC_SIMDGROUP_FLOAT
__MSLC_SIMDGROUP_TYPE(float, simdgroup_float8x8, __make_filled_simdgroup_float8x8)
#endif
#if __MSLC_SIMDGROUP_HALF
__MSLC_SIMDGROUP_TYPE(half, simdgroup_half8x8, __make_filled_simdgroup_half8x8)
#endif
#if __MSLC_SIMDGROUP_BFLOAT
// QUIRK: a product stores its float sum in a bfloat matrix rounded toward zero, where a conversion
// bfloat(f) rounds to nearest even. Not documented. Evidence: black-box, 64-element products on an
// Apple M2, macOS 27.3. Test: tests/probes/simdgroup_matrix/simdgroup_matrix_bfloat_products.metal
inline bfloat __mslc_simdgroup_bfloat(float sum) {
	return isnan(sum) ? bfloat(sum) : as_type<bfloat>(ushort(as_type<uint>(sum) >> 16));
}
__MSLC_SIMDGROUP_TYPE(bfloat, simdgroup_bfloat8x8, __make_filled_simdgroup_bfloat8x8)
#endif
}
)msl";

// Measured on Apple's GPU: d[r][c] is c[r][c] with a[r][k] * b[k][c] added by a fused multiply-add for k = 0
// to 7 in that order, in half when all four matrices are half and in float otherwise, then converted to d's type.
const char kProducts[] = R"msl(
namespace metal {
#define __MSLC_SIMDGROUP_ACCUMULATE(MR, MT, MU, MV, R, W) \
inline void simdgroup_multiply_accumulate(thread MR& d, MT a, MU b, MV c) { \
	for (int r = 0; r < 8; ++r) { \
		for (int j = 0; j < 8; ++j) { \
			W sum = W(c.__elements[r * 8 + j]); \
			for (int k = 0; k < 8; ++k) { sum = fma(W(a.__elements[r * 8 + k]), W(b.__elements[k * 8 + j]), sum); } \
			d.__elements[r * 8 + j] = R(sum); \
		} \
	} \
}
#define __MSLC_SIMDGROUP_MULTIPLY(MR, MT, MU) \
inline void simdgroup_multiply(thread MR& d, MT a, MU b) { simdgroup_multiply_accumulate(d, a, b, MR()); }
#define __MSLC_SIMDGROUP_OPERATORS(MT, MU) \
inline MT operator*(MT a, MU b) { \
	MT d; \
	simdgroup_multiply(d, a, b); \
	return d; \
} \
inline thread MT& operator*=(thread MT& a, MU b) { \
	a = a * b; \
	return a; \
}
#define __F simdgroup_float8x8
#define __H simdgroup_half8x8
#if __MSLC_SIMDGROUP_FLOAT
__MSLC_SIMDGROUP_ACCUMULATE(__F, __F, __F, __F, float, float)
__MSLC_SIMDGROUP_MULTIPLY(__F, __F, __F)
__MSLC_SIMDGROUP_OPERATORS(__F, __F)
#endif
#if __MSLC_SIMDGROUP_HALF
__MSLC_SIMDGROUP_ACCUMULATE(__H, __H, __H, __H, half, half)
__MSLC_SIMDGROUP_MULTIPLY(__H, __H, __H)
__MSLC_SIMDGROUP_OPERATORS(__H, __H)
#endif
#if __MSLC_SIMDGROUP_FLOAT && __MSLC_SIMDGROUP_HALF
#define __MSLC_SIMDGROUP_MIXED(MT, MU) \
__MSLC_SIMDGROUP_ACCUMULATE(__F, MT, MU, __H, float, float) \
__MSLC_SIMDGROUP_ACCUMULATE(__H, MT, MU, __F, half, float)
__MSLC_SIMDGROUP_MIXED(__F, __F)
__MSLC_SIMDGROUP_MIXED(__F, __H)
__MSLC_SIMDGROUP_MIXED(__H, __F)
__MSLC_SIMDGROUP_MIXED(__H, __H)
#define __MSLC_SIMDGROUP_UNLIKE(MT, MU) \
__MSLC_SIMDGROUP_ACCUMULATE(__F, MT, MU, __F, float, float) \
__MSLC_SIMDGROUP_ACCUMULATE(__H, MT, MU, __H, half, float) \
__MSLC_SIMDGROUP_MULTIPLY(__F, MT, MU) \
__MSLC_SIMDGROUP_MULTIPLY(__H, MT, MU)
__MSLC_SIMDGROUP_UNLIKE(__F, __H)
__MSLC_SIMDGROUP_UNLIKE(__H, __F)
__MSLC_SIMDGROUP_ACCUMULATE(__H, __F, __F, __H, half, float)
__MSLC_SIMDGROUP_ACCUMULATE(__F, __H, __H, __F, float, float)
__MSLC_SIMDGROUP_MULTIPLY(__H, __F, __F)
__MSLC_SIMDGROUP_MULTIPLY(__F, __H, __H)
__MSLC_SIMDGROUP_OPERATORS(__F, __H)
__MSLC_SIMDGROUP_OPERATORS(__H, __F)
#endif
}
)msl";

constexpr std::string_view kFloat = "simdgroup_float8x8";
constexpr std::string_view kHalf = "simdgroup_half8x8";
constexpr std::string_view kBFloat = "simdgroup_bfloat8x8";
constexpr std::string_view kTemplate = "simdgroup_matrix";
constexpr std::string_view kMakeFilled = "make_filled_simdgroup_matrix";
constexpr std::string_view kFilledFloat = "__make_filled_simdgroup_float8x8";
constexpr std::string_view kFilledHalf = "__make_filled_simdgroup_half8x8";
constexpr std::string_view kFilledBFloat = "__make_filled_simdgroup_bfloat8x8";

// The element types a source's matrices have.
struct Uses {
	bool floats = false;
	bool halves = false;
	bool bfloats = false;
};

// Apple takes a bfloat matrix in any operand or result of a product, beside float and half ones. Such a product
// is accumulated in float and converted to d's type (bfloat: see __mslc_simdgroup_bfloat), and a * b has a's type, as for the others.
std::string bfloatProducts(const Uses& uses) {
	std::vector<std::pair<std::string_view, std::string>> types = { { kBFloat, "__mslc_simdgroup_bfloat" } };
	if (uses.floats) {
		types.emplace_back(kFloat, "float");
	}
	if (uses.halves) {
		types.emplace_back(kHalf, "half");
	}
	std::string text = "namespace metal {\n";
	const auto call = [&](const std::string& macro, std::initializer_list<std::string_view> arguments) {
		std::string separator = macro + "(";
		for (const std::string_view argument: arguments) {
			text += separator + std::string(argument);
			separator = ", ";
		}
		text += ")\n";
	};
	for (const auto& [d, element]: types) {
		for (const auto& a: types) {
			for (const auto& b: types) {
				const bool bfloatOperands = d == kBFloat || a.first == kBFloat || b.first == kBFloat;
				for (const auto& c: types) {
					if (bfloatOperands || c.first == kBFloat) {
						call("__MSLC_SIMDGROUP_ACCUMULATE", { d, a.first, b.first, c.first, element, "float" });
					}
				}
				if (bfloatOperands) {
					call("__MSLC_SIMDGROUP_MULTIPLY", { d, a.first, b.first });
				}
			}
		}
	}
	for (const auto& a: types) {
		for (const auto& b: types) {
			if (a.first == kBFloat || b.first == kBFloat) {
				call("__MSLC_SIMDGROUP_OPERATORS", { a.first, b.first });
			}
		}
	}
	return text + "}\n";
}

// simdgroup_matrix<T, 8, 8>, simdgroup_matrix<T, 8> and make_filled_simdgroup_matrix with the same
// arguments, starting at tokens[at] with "<" after it: replaced by the one name they stand for. Apple takes 8x8 of half,
// float and bfloat only; an element type or size that is not written out is not resolved here.
void rewriteTemplateId(PreprocessedSource& source, size_t at, Uses& uses) {
	std::vector<Token>& tokens = source.tokens;
	const bool makeFilled = tokens[at].text == kMakeFilled;
	const auto fail = [&](const std::string& message) {
		throw CompileError(describeOrigin(source, at) + ": " + message);
	};
	const char unresolved[] = "simdgroup_matrix<T, Cols, Rows> is lowered only with T written float, half or bfloat "
		"and the sizes written as the literal 8";
	const Token& element = tokens[at + 2];
	// Each step reads a token only after one that is not the end of the file.
	size_t end = at + 3;
	std::vector<const Token*> sizes;
	while (element.kind == TokenKind::Identifier && tokens[end].kind == TokenKind::Comma
		&& tokens[end + 1].kind == TokenKind::IntegerLiteral && sizes.size() < 2) {
		sizes.push_back(&tokens[end + 1]);
		end += 2;
	}
	// A ">>" closes this list and an outer one ([temp.names]/3); a call's "(" cannot follow that.
	const bool doubled = tokens[end].kind == TokenKind::ShiftRight && !makeFilled;
	if (sizes.empty() || (tokens[end].kind != TokenKind::Greater && !doubled)) {
		fail(unresolved);
	}
	if (element.text != "float" && element.text != "half" && element.text != "bfloat") {
		static constexpr std::string_view scalars[] = { "bool", "char", "uchar", "short", "ushort", "int", "uint",
			"long", "ulong", "double" };
		if (std::find(std::begin(scalars), std::end(scalars), element.text) != std::end(scalars)) {
			fail("invalid element type '" + std::string(element.text) + "' for 'simdgroup_matrix'");
		}
		fail(unresolved);
	}
	if (!std::all_of(sizes.begin(), sizes.end(), [](const Token* size) { return size->integerValue == 8; })) {
		fail("invalid size for 'simdgroup_matrix'");
	}
	const bool isHalf = element.text == "half";
	const bool isBFloat = element.text == "bfloat";
	(isHalf ? uses.halves : isBFloat ? uses.bfloats : uses.floats) = true;
	tokens[at].text = makeFilled ? (isHalf ? kFilledHalf : isBFloat ? kFilledBFloat : kFilledFloat)
		: (isHalf ? kHalf : isBFloat ? kBFloat : kFloat);
	if (doubled) {
		// The outer list's ">" stays.
		tokens[end].kind = TokenKind::Greater;
		tokens[end].text = tokens[end].text.substr(1);
	}
	const size_t last = doubled ? end : end + 1;
	tokens.erase(tokens.begin() + at + 1, tokens.begin() + last);
	source.origins.erase(source.origins.begin() + at + 1, source.origins.begin() + last);
}

}

// Whether the file uses the name as its own: somewhere it stands without "<" after it, as a variable, a parameter
// or a function of that name does where it is declared, and the library's template never does but in "using".
bool isOwnName(const std::vector<Token>& tokens, std::string_view name) {
	for (size_t i = 0; i + 1 < tokens.size(); ++i) {
		const TokenKind before = i > 0 ? tokens[i - 1].kind : TokenKind::EndOfFile;
		if (tokens[i].kind == TokenKind::Identifier && tokens[i].text == name && tokens[i + 1].kind != TokenKind::Less
			&& before != TokenKind::ColonColon && before != TokenKind::Dot && before != TokenKind::Arrow) {
			return true;
		}
	}
	return false;
}

void addSimdgroupMatrixLibrary(PreprocessedSource& source) {
	const bool ownTemplate = isOwnName(source.tokens, kTemplate);
	const bool ownMakeFilled = isOwnName(source.tokens, kMakeFilled);
	Uses uses;
	// A file that names neither gets neither, so its kernels need no barrier and no subgroup size.
	bool usesMemory = false;
	std::optional<size_t> threadElements;
	// The end-of-file token ends the scan, so a template-id cut short by it is still read in bounds.
	for (size_t i = 0; i < source.tokens.size(); ++i) {
		const Token& token = source.tokens[i];
		if (token.kind != TokenKind::Identifier) {
			continue;
		}
		const TokenKind before = i > 0 ? source.tokens[i - 1].kind : TokenKind::EndOfFile;
		if (before == TokenKind::Dot || before == TokenKind::Arrow) {
			// A member of the user's own that is spelled like a library name is not the library's.
			if (token.text == "thread_elements" && before == TokenKind::Dot && !threadElements) {
				threadElements = i;
			}
			continue;
		}
		usesMemory = usesMemory || token.text == "simdgroup_load" || token.text == "simdgroup_store";
		uses.floats = uses.floats || token.text == kFloat;
		uses.halves = uses.halves || token.text == kHalf;
		uses.bfloats = uses.bfloats || token.text == kBFloat;
		if (((token.text == kTemplate && !ownTemplate) || (token.text == kMakeFilled && !ownMakeFilled))
			&& source.tokens[i + 1].kind == TokenKind::Less) {
			rewriteTemplateId(source, i, uses);
		}
	}
	if (!uses.floats && !uses.halves && !uses.bfloats) {
		return;
	}
	if (threadElements) {
		throw CompileError(describeOrigin(source, *threadElements) + ": thread_elements() is not lowered: it is "
			"Apple's view of the elements one thread of a 32-thread simdgroup holds, and here every thread holds "
			"the whole matrix");
	}

	PreprocessOptions options;
	options.sourcePath = "<metal_simdgroup_matrix>";
	options.macros.emplace_back("__MSLC_SIMDGROUP_FLOAT", uses.floats ? "1" : "0");
	options.macros.emplace_back("__MSLC_SIMDGROUP_HALF", uses.halves ? "1" : "0");
	options.macros.emplace_back("__MSLC_SIMDGROUP_BFLOAT", uses.bfloats ? "1" : "0");
	options.macros.emplace_back("__MSLC_SIMDGROUP_LOAD_OR_STORE", usesMemory ? "1" : "0");
	PreprocessedSource library = preprocess(std::string(kTypes) + kProducts
		+ (uses.bfloats ? bfloatProducts(uses) : std::string()), options);
	library.tokens.pop_back();
	library.origins.resize(library.tokens.size());

	const uint32_t firstFile = static_cast<uint32_t>(source.fileNames.size());
	for (TokenOrigin& origin: library.origins) {
		origin.file += firstFile;
	}
	source.fileNames.insert(source.fileNames.end(), library.fileNames.begin(), library.fileNames.end());
	source.tokens.insert(source.tokens.begin(), library.tokens.begin(), library.tokens.end());
	source.origins.insert(source.origins.begin(), library.origins.begin(), library.origins.end());
	// Both texts stay alive: the tokens are views into them.
	source.storage = std::make_shared<std::pair<std::shared_ptr<void>, std::shared_ptr<void>>>(
		source.storage, library.storage);
}

}
