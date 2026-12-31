#include "parser/internal.h"

namespace mslc {

void Parser::expectFieldName(std::string& out) {
	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected a field name, found " + std::string(tokenKindName(kind())));
	}

	out = std::string(advance().text);
}

bool Parser::parseAddressSpace(AddressSpace& space) {
	const auto found = addressSpaceFor(current().text);
	if (!found) {
		return false;
	}

	space = *found;
	advance();
	return true;
}

// The highest index Apple's compiler accepts for an attribute that takes one:
// 'buffer' attribute parameter is out of bounds: must be between 0 and 30.
// The <type_traits> transformations read as a type: make_scalar, make_signed, make_unsigned and conditional,
// with or without the _t.
static bool isTransformationTrait(const std::string& library) {
	return library == "make_scalar" || library == "make_scalar_t" || library == "make_signed"
		|| library == "make_signed_t" || library == "make_unsigned" || library == "make_unsigned_t"
		|| library == "conditional" || library == "conditional_t";
}

void checkAttributeIndex(const std::string& name, uint32_t index) {
	const uint32_t limit = name == "texture" ? 127 : name == "sampler" ? 15 : 30;
	if (index > limit) {
		throw CompileError("attribute \"" + name + "\" index " + std::to_string(index)
			+ " is out of bounds: it must be between 0 and " + std::to_string(limit));
	}
}

void Parser::deduceArrayLength(VariableDeclaration& declaration) {
	const Expression* list = declaration.initializer.get();
	if (!list || list->kind != ExpressionKind::InitList || list->elements.empty()) {
		throw CompileError("the array \"" + declaration.name + "\" has no size and needs an initialiser list");
	}
	if (!declaration.type.innerArrayLengths.empty()) {
		for (const InitializerElement& element: list->elements) {
			if (element.value->kind != ExpressionKind::InitList) {
				throw CompileError("the first length of \"" + declaration.name + "\" is deduced from braced rows; "
					"write a row in braces, or give the length");
			}
		}
	}
	declaration.type.arrayLength = static_cast<uint32_t>(list->elements.size());
}

bool Parser::parseArrayDimensions(Type& type, std::vector<ExpressionPtr>* waiting) {
	bool deduced = false;
	bool outermost = true;
	// An array of an array alias: "V v[3]" with "typedef float V[2];" is float[3][2], the alias's lengths innermost.
	std::vector<uint32_t> aliasLengths;
	if (type.arrayLength && !type.isStdArray && at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket) {
		aliasLengths.push_back(*type.arrayLength);
		aliasLengths.insert(aliasLengths.end(), type.innerArrayLengths.begin(), type.innerArrayLengths.end());
		type.arrayLength.reset();
		type.innerArrayLengths.clear();
	}
	std::vector<ExpressionPtr> lengths;
	while (at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket) {
		advance();
		if (at(TokenKind::RBracket)) {
			if (!outermost) {
				throw CompileError("only the outermost array length may be omitted");
			}
			deduced = true;
			lengths.emplace_back();
		} else {
			lengths.emplace_back();
			const int64_t length = parseConstantIndex("an array length", false, waiting ? &lengths.back() : nullptr);
			if (length <= 0) {
				throw CompileError("zero-length arrays are not permitted in C++");
			}
			if (outermost) {
				type.arrayLength = static_cast<uint32_t>(length);
			} else {
				type.innerArrayLengths.push_back(static_cast<uint32_t>(length));
			}
		}
		outermost = false;
		expect(TokenKind::RBracket, "to close an array length");
	}
	type.innerArrayLengths.insert(type.innerArrayLengths.end(), aliasLengths.begin(), aliasLengths.end());
	if (std::any_of(lengths.begin(), lengths.end(), [](const ExpressionPtr& length) { return length != nullptr; })) {
		if (deduced) {
			throw CompileError("an array whose first length is deduced has a length that is the size of an expression, "
				"which is worked out after parsing; write sizeof(<type>)");
		}
		*waiting = std::move(lengths);
	}
	return deduced;
}

// A type of that name, which a source older than Metal 3.2 may declare, wins over the qualifier.
bool Parser::atCoherentQualifier(size_t position) const {
	return !_typeNamedCoherent && coherentQualifierAt(_tokens, position);
}
// One type qualifier or address space at the cursor, applied to the type. MSL
// takes them on either side of the type name, so "In const in", "float const *p"
// and "const In in" are the same declaration. Before a "*" they qualify the
// type; after one they qualify the pointer, which none of the flags here track.
bool Parser::parseQualifier(Type& type, bool afterPointer) {
	if (kind() != TokenKind::Identifier) {
		return false;
	}

	const std::string_view text = current().text;

	// alignas goes before the declaration or after the name, never among its qualifiers, and never on a parameter.
	if (text == "alignas" && lookahead().kind == TokenKind::LParen) {
		throw CompileError("alignas is not valid between the qualifiers and the type, or on a parameter; write it "
			"before the declaration or after the variable's name");
	}

	if (atCoherentQualifier(_position)) {
		if (afterPointer) {
			throw CompileError("a pointer may not be qualified with coherent after \"*\"; write it before the type");
		}
		advance();
		// coherent(threadgroup) is the coherence a device pointer has without the word.
		if (match(TokenKind::LParen)) {
			type.coherent = advance().text == "device" || type.coherent;
			expect(TokenKind::RParen, "to close coherent(");
		} else {
			type.coherent = true;
		}
		return true;
	}

	AddressSpace space;
	if (!afterPointer && addressSpaceFor(text)) {
		parseAddressSpace(space);
		// A different second address space is a mistake rather than an
		// alternative spelling, and which one was meant decides which storage
		// class a binding lands in, so it is reported rather than resolved.
		if (type.addressSpace != AddressSpace::None && type.addressSpace != space) {
			throw CompileError("mslc does not support more than one address space on a type, found \""
				+ std::string(text) + "\" after another (Apple accepts this)");
		}

		type.addressSpace = space;
		return true;
	}

	if (!isTypeQualifier(text)) {
		return false;
	}

	if (text == "const" && !afterPointer) {
		type.isConst = true;
	}
	if (text == "const" && afterPointer) {
		type.isPointerConst = true;
	}
	if (text == "volatile" && !afterPointer) {
		type.isVolatile = true;
	}
	if (text == "constexpr") {
		type.isConstexpr = true;
	}
	if (text == "static") {
		type.isStatic = true;
	}

	advance();
	return true;
}

// Reads a run of integer specifier words, with const and volatile among them,
// into type.scalar. Apple takes the words in any order and the same signedness
// or "short" twice with only a warning, so those are accepted; "long long" is
// not supported by Metal, and short, long, char and int combine only as C++ allows.
// A run of one word is "unsigned" or "signed" alone (an int) or a single-token name.
size_t Parser::parseSpecifierRun(Type& type) {
	size_t unsignedCount = 0, signedCount = 0, shortCount = 0, longCount = 0, intCount = 0, charCount = 0;
	std::string spelling;
	size_t words = 0;

	while (kind() == TokenKind::Identifier) {
		const std::string_view text = current().text;
		if (isIntegerSpecifier(text)) {
			++words;
			spelling += (spelling.empty() ? "" : " ") + std::string(text);
			if (text == "unsigned") {
				++unsignedCount;
			} else if (text == "signed") {
				++signedCount;
			} else if (text == "short") {
				++shortCount;
			} else if (text == "long") {
				++longCount;
			} else if (text == "int") {
				++intCount;
			} else {
				++charCount;
			}
			advance();
		} else if (text == "const" || text == "volatile") {
			parseQualifier(type, false);
		} else {
			break;
		}
	}

	const auto invalid = [&](const std::string& why) {
		return CompileError("\"" + spelling + "\" cannot be combined: " + why);
	};

	// A bare "int" or "char" may be followed by the name a typedef declares, which
	// can be a builtin's, so only a run that takes a modifier is checked for a
	// type name of its own after it.
	ScalarKind following;
	if (words > intCount + charCount && kind() == TokenKind::Identifier && isScalarTypeName(current().text, following)) {
		throw invalid("\"" + std::string(current().text) + "\" is a complete type name of its own");
	}
	if (unsignedCount > 0 && signedCount > 0) {
		throw invalid("a type is either signed or unsigned");
	}
	if (longCount > 1) {
		throw CompileError("\"" + spelling + "\": long long is not supported in Metal");
	}
	if (shortCount > 0 && longCount > 0) {
		throw invalid("short and long exclude each other");
	}
	if (charCount > 0 && (shortCount > 0 || longCount > 0 || intCount > 0 || charCount > 1)) {
		throw invalid("char takes only signed or unsigned");
	}
	if (intCount > 1) {
		throw invalid("int appears twice");
	}

	const bool isUnsigned = unsignedCount > 0;
	if (charCount > 0) {
		type.scalar = isUnsigned ? ScalarKind::UChar : ScalarKind::Char;
	} else if (shortCount > 0) {
		type.scalar = isUnsigned ? ScalarKind::UShort : ScalarKind::Short;
	} else if (longCount > 0) {
		type.scalar = isUnsigned ? ScalarKind::ULong : ScalarKind::Long;
	} else {
		type.scalar = isUnsigned ? ScalarKind::UInt : ScalarKind::Int;
	}

	return words;
}

// The stars of one declarator. A star binds to the name it precedes, so in
// "float *p, q;" the second declarator starts again from the type before the stars.
void Parser::parseDeclaratorStars(Type& type) {
	while (at(TokenKind::Star)) {
		if (type.isPointer) {
			throw CompileError("a pointer to a pointer is not supported");
		}
		// Apple's wording, for every pointer declarator: a parameter, a local, a field, sizeof(float *).
		if (type.addressSpace == AddressSpace::None) {
			throw CompileError("pointer type must have explicit address space qualifier");
		}
		advance();
		type.isPointer = true;

		while (parseQualifier(type, true)) {
		}
	}

	// constexpr makes the variable const, and on a pointer that is the pointer
	// rather than what it points at, which is what isConst means there.
	if (type.isConstexpr && !type.isPointer) {
		type.isConst = true;
	}
}

bool Parser::atStdArray(size_t& nameTokens) const {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return false;
	}
	// Only a name that could be the library's array is resolved: resolving any other one here would
	// report an ambiguity the caller handles itself.
	const Token& first = at(TokenKind::ColonColon) ? lookahead() : current();
	if (first.kind != TokenKind::Identifier || (first.text != "array" && first.text != "metal")) {
		return false;
	}
	const std::string name = peekResolved(nameTokens);
	if (name != "metal::array" && (name != "array" || _declared.count("array"))) {
		return false;
	}
	return lookahead(nameTokens).kind == TokenKind::Less;
}

// metal::array<T, N> is a struct holding T[N] in Apple's library: it lays out as that array and
// indexes like it, and unlike it, a copy, an assignment, a by-value parameter and a return carry
// the elements. It is read as the array with isStdArray set, an array of arrays as a
// multi-dimensional one. The qualifiers read before it apply to the whole array.
void Parser::parseStdArray(Type& type, size_t nameTokens) {
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	expect(TokenKind::Less, "to open the template arguments of array");
	const Type qualifiers = type;
	// A texture or sampler element is an argument buffer member or a parameter (array<texture2d<float>, N>), so
	// only a struct body and a parameter list take one.
	const bool holdsResources = _structBody != nullptr || _resourceArrayParameter;
	Type element = parseType(holdsResources, false);
	if (element.isPointer || element.isConst || element.isConstexpr || element.isStatic
		|| element.addressSpace != AddressSpace::None || element.isAtomic
		|| (element.resource != ResourceKind::None && !holdsResources) || !element.enumName.empty()
		|| (element.resource != ResourceKind::None && element.arrayLength && !_structBody)
		|| (element.arrayLength && !element.isStdArray)) {
		throw CompileError("array<T, N> with an element that is a pointer, a reference, const, an atomic, a "
			"resource, an enum or in an address space is not lowered");
	}
	expect(TokenKind::Comma, "between the element type and the length of array");
	const ExpressionPtr length = parseAdditive();
	if (!at(TokenKind::Greater) && !at(TokenKind::ShiftRight)) {
		throw CompileError("this array length is not lowered: a constant that is more than an arithmetic "
			"expression needs parentheses");
	}
	closeAngle("to close the template arguments of array");
	const int64_t count = length->kind == ExpressionKind::BoolLiteral ? (length->boolValue ? 1 : 0)
		: evaluateConstant(*length, false);
	if (count <= 0 || count > UINT32_MAX) {
		throw CompileError("array<T, " + std::to_string(count) + "> is not lowered: the length has to be "
			"between 1 and 4294967295 (Apple accepts array<T, 0> and gives it the size of one element)");
	}
	if (element.arrayLength) {
		element.innerArrayLengths.insert(element.innerArrayLengths.begin(), *element.arrayLength);
	}
	element.arrayLength = static_cast<uint32_t>(count);
	element.isStdArray = true;
	element.isConst = qualifiers.isConst;
	element.isConstexpr = qualifiers.isConstexpr;
	element.isStatic = qualifiers.isStatic;
	element.addressSpace = qualifiers.addressSpace;
	element.coherent = qualifiers.coherent;
	type = element;
}

bool Parser::atPatchControlPoint(size_t& nameTokens) const {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return false;
	}
	const Token& first = at(TokenKind::ColonColon) ? lookahead() : current();
	if (first.kind != TokenKind::Identifier
		|| (first.text != "patch_control_point" && first.text != "metal")) {
		return false;
	}
	const std::string name = peekResolved(nameTokens);
	if (name != "metal::patch_control_point"
		&& (name != "patch_control_point" || _declared.count("patch_control_point"))) {
		return false;
	}
	return lookahead(nameTokens).kind == TokenKind::Less;
}

void Parser::parsePatchControlPoint(Type& type, size_t nameTokens) {
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	expect(TokenKind::Less, "to open the template argument of patch_control_point");
	Type element = parseType(false, false);
	closeAngle("to close the template argument of patch_control_point");
	if (element.isPointer || element.arrayLength || element.resource != ResourceKind::None
		|| element.isMatrix() || element.isPacked || element.namedType.empty()
		|| !_unit.findStruct(element.namedType)) {
		throw CompileError("patch_control_point<T> needs a declared struct type T");
	}
	element.arrayLength = 32;
	element.isStdArray = true;
	element.isPatchControlPoint = true;
	type = element;
}

bool Parser::atLibraryAtomic(size_t& nameTokens) const {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return false;
	}
	const Token& first = at(TokenKind::ColonColon) ? lookahead() : current();
	if (first.kind != TokenKind::Identifier || (first.text != "atomic" && first.text != "metal")) {
		return false;
	}
	const std::string name = peekResolved(nameTokens);
	if (name != "metal::atomic" && (name != "atomic" || _declared.count("atomic"))) {
		return false;
	}
	return lookahead(nameTokens).kind == TokenKind::Less;
}

void Parser::parseLibraryAtomic(Type& type, size_t nameTokens) {
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	expect(TokenKind::Less, "to open the template argument of atomic");
	const Type element = parseType(false, false);
	const bool plainScalar = !element.isPointer && !element.isConst && !element.isConstexpr && !element.isStatic
		&& element.addressSpace == AddressSpace::None && !element.isAtomic && !element.isPacked
		&& !element.isVector() && !element.isMatrix() && !element.arrayLength
		&& element.resource == ResourceKind::None && element.namedType.empty() && element.enumName.empty();
	if (element.namedType.size() > 2 && element.namedType.front() == '<' && element.namedType.back() == '>') {
		throw CompileError("atomic<T> with a template parameter as T is not supported yet; write the element type");
	}
	if (!plainScalar || (element.scalar != ScalarKind::Int && element.scalar != ScalarKind::UInt
		&& element.scalar != ScalarKind::Float && element.scalar != ScalarKind::Bool)) {
		throw CompileError("atomic<T> is lowered for int, uint (and int32_t, uint32_t), bool and float; "
			"atomic_ulong and the other element types are not");
	}
	if (!at(TokenKind::Greater)) {
		throw CompileError("expected '>' to close the template argument of atomic");
	}
	advance();
	type.scalar = element.scalar;
	type.vectorWidth = 0;
	type.matrixColumns = 0;
	type.isPacked = false;
	type.namedType.clear();
	type.isAtomic = true;
}

bool Parser::atInterpolant(size_t& nameTokens) const {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return false;
	}
	// Through a namespace alias of metal: "namespace m = metal; m::interpolant<T, P>".
	if (const size_t prefix = libraryPrefixTokens(); prefix && lookahead(prefix).text == "interpolant"
		&& lookahead(prefix + 1).kind == TokenKind::Less) {
		nameTokens = prefix + 1;
		return true;
	}
	const Token& first = at(TokenKind::ColonColon) ? lookahead() : current();
	if (first.kind != TokenKind::Identifier || (first.text != "interpolant" && first.text != "metal")) {
		return false;
	}
	// A local or a member of the enclosing struct named interpolant hides the library's, unless qualified.
	if (kind() == TokenKind::Identifier && current().text == "interpolant" && lookahead().kind != TokenKind::ColonColon
		&& (isLocal("interpolant") || memberHidesName("interpolant"))) {
		return false;
	}
	const std::string name = peekResolved(nameTokens);
	if (name != "metal::interpolant" && (name != "interpolant" || _declared.count("interpolant"))) {
		return false;
	}
	return lookahead(nameTokens).kind == TokenKind::Less;
}

// interpolant<T, P>: the type is the name of its hidden struct (interpolantStruct).
void Parser::parseInterpolant(Type& type, size_t nameTokens) {
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	expect(TokenKind::Less, "to open the template arguments of interpolant");
	const Type value = parseType(false, false);
	const bool plain = !value.isPointer && !value.isConst && !value.isConstexpr && !value.isStatic && !value.isVolatile
		&& value.addressSpace == AddressSpace::None && !value.isAtomic && !value.isPacked && !value.isMatrix()
		&& !value.arrayLength && value.resource == ResourceKind::None && value.namedType.empty() && value.enumName.empty();
	if (!plain || (value.scalar != ScalarKind::Float && value.scalar != ScalarKind::Half) || value.vectorWidth > 4) {
		throw CompileError("the T of interpolant<T, P> has to be written as float, half or a vector of 2 to 4 of them");
	}
	expect(TokenKind::Comma, "before the second template argument of interpolant");
	const auto refuse = [] {
		return CompileError("the P of interpolant<T, P> has to be interpolation::perspective or "
			"interpolation::no_perspective");
	};
	// The library's, not a namespace or a type of the source's that has its name.
	const auto requireLibrary = [&](const std::string& part) {
		QualifiedName qualifier;
		qualifier.parts.push_back(part);
		const std::string nearer = namespaceOf(qualifier, 1, NamespaceLookup::Qualifier);
		const bool otherNamespace = !nearer.empty() && nearer != kStdlibNamespace && nearer != "metal::interpolation";
		if (otherNamespace || (part != kStdlibNamespace && _declared.count(part))) {
			throw refuse();
		}
	};
	// libraryPrefixTokens leaves the plain "metal::" to its callers.
	const bool plainPrefix = kind() == TokenKind::Identifier && current().text == kStdlibNamespace
		&& lookahead().kind == TokenKind::ColonColon;
	if (const size_t prefix = plainPrefix ? 2 : libraryPrefixTokens(); prefix && lookahead(prefix).text == "interpolation") {
		requireLibrary(std::string(current().text));
		for (size_t i = 0; i < prefix; ++i) {
			advance();
		}
	} else {
		requireLibrary("interpolation");
	}
	if (kind() != TokenKind::Identifier || current().text != "interpolation") {
		throw refuse();
	}
	advance();
	expect(TokenKind::ColonColon, "after \"interpolation\"");
	if (kind() != TokenKind::Identifier || (current().text != "perspective" && current().text != "no_perspective")) {
		throw refuse();
	}
	const bool noPerspective = advance().text == "no_perspective";
	closeAngle("to close the template arguments of interpolant");
	type.namedType = interpolantName(Type { value.scalar, value.vectorWidth }, noPerspective);
}

bool Parser::atAsType(size_t& nameTokens) const {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return false;
	}
	// metal::as_type through a namespace alias of metal, "namespace m = metal; m::as_type<T>(x)".
	if (const size_t prefix = libraryPrefixTokens(); prefix && lookahead(prefix).kind == TokenKind::Identifier
		&& lookahead(prefix).text == "as_type" && lookahead(prefix + 1).kind == TokenKind::Less) {
		nameTokens = prefix + 1;
		return true;
	}
	const Token& first = at(TokenKind::ColonColon) ? lookahead() : current();
	if (first.kind != TokenKind::Identifier || (first.text != "as_type" && first.text != "metal")) {
		return false;
	}
	// A local or a member of the enclosing struct named as_type hides the library's, unless qualified.
	if (kind() == TokenKind::Identifier && current().text == "as_type" && lookahead().kind != TokenKind::ColonColon
		&& (isLocal("as_type") || memberHidesName("as_type"))) {
		return false;
	}
	const std::string name = peekResolved(nameTokens);
	if (name != "metal::as_type" && (name != "as_type" || _declared.count("as_type"))) {
		return false;
	}
	return lookahead(nameTokens).kind == TokenKind::Less;
}

// as_type<T>(x) gives x's bits as a T. It is read as a call of the builtin kAsTypeCallee with T as
// the template argument, so that it is lowered as a reinterpretation, never as the conversion a
// constructor or a cast makes.
ExpressionPtr Parser::parseAsType(size_t nameTokens) {
	const size_t atLine = line();
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	expect(TokenKind::Less, "to open the template argument of as_type");
	TemplateArgument target;
	target.type = parseType(false, false);
	expect(TokenKind::Greater, "to close the template argument of as_type");
	expect(TokenKind::LParen, "for the operand of as_type");
	auto call = std::make_unique<Expression>();
	call->kind = ExpressionKind::Call;
	call->line = atLine;
	call->left = makeIdentifier(kAsTypeCallee, atLine);
	call->left->hasTemplateArguments = true;
	call->left->templateArguments.push_back(std::move(target));
	call->arguments = parseArgumentList("to close the operand of as_type");
	measure(*call);
	return call;
}

// vec<, packed_vec< and matrix<: the library's template spellings of the vector and matrix types.
bool Parser::atLibraryVec(size_t& nameTokens) const {
	// Only a name followed by "<" is resolved: resolving every name here would throw for an overloaded function
	// that is ambiguous until its arguments choose.
	size_t last = at(TokenKind::ColonColon) ? 1 : 0;
	while (lookahead(last).kind == TokenKind::Identifier && lookahead(last + 1).kind == TokenKind::ColonColon) {
		last += 2;
	}
	const std::string written(lookahead(last).text);
	if (lookahead(last).kind != TokenKind::Identifier || lookahead(last + 1).kind != TokenKind::Less
		|| (written != "vec" && written != "packed_vec" && written != "matrix" && written != "imageblock"
			&& !findPixelFormat(written))) {
		return false;
	}
	// A local or a member of the enclosing struct of the name hides the library's, unless qualified.
	if (last == 0 && (isLocal(written) || memberHidesName(written))) {
		return false;
	}
	const std::string name = peekResolved(nameTokens);
	const std::string library = name.rfind("metal::", 0) == 0 ? name.substr(7) : name;
	if ((library != written && !findPixelFormat(library))
		|| (library == name && (_declared.count(name) || _classTemplates.count(name)))) {
		return false;
	}
	return lookahead(nameTokens).kind == TokenKind::Less;
}

bool Parser::atTraitType(size_t& nameTokens) const {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return false;
	}
	// A local or member of the name hides the library's, unless qualified.
	if (kind() == TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon
		&& (isLocal(std::string(current().text)) || memberHidesName(std::string(current().text)))) {
		return false;
	}
	// Only a spelling whose last name is a trait's and is followed by "<" is resolved: resolving every name here
	// would throw for an overloaded function that is ambiguous until its arguments choose (tryParseTraitValue).
	size_t last = at(TokenKind::ColonColon) ? 1 : 0;
	while (lookahead(last).kind == TokenKind::Identifier && lookahead(last + 1).kind == TokenKind::ColonColon) {
		last += 2;
	}
	if (lookahead(last).kind != TokenKind::Identifier || lookahead(last + 1).kind != TokenKind::Less
		|| !isTransformationTrait(std::string(lookahead(last).text))) {
		return false;
	}
	const std::string name = peekResolved(nameTokens);
	return isTransformationTrait(libraryName(name)) && lookahead(nameTokens).kind == TokenKind::Less;
}


// vec<T, N>, packed_vec<T, N> and matrix<T, C, R> are the library's names for the vector or matrix of T:
// vec<float, 4> is float4 and matrix<half, 3, 2> is half3x2, so they are read as those types. The
// qualifiers read before apply to the type.
void Parser::parseLibraryVec(Type& type, size_t nameTokens) {
	const std::string spelling = peekResolved(nameTokens);
	const std::string library = spelling.rfind("metal::", 0) == 0 ? spelling.substr(7) : spelling;
	if (library == "imageblock") {
		parseImageblockType(type, nameTokens);
		return;
	}
	if (const PixelFormat* format = findPixelFormat(library)) {
		parsePixelType(type, *format, nameTokens);
		return;
	}
	const std::string written(lookahead(nameTokens - 1).text);
	const bool matrix = written == "matrix";
	const bool packed = written == "packed_vec";
	const std::string form = written + (matrix ? "<T, C, R>" : "<T, N>");
	const std::string arity = form + " takes " + (matrix ? "two or three" : "two") + " template arguments";
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	expect(TokenKind::Less, "to open the template arguments of vec, packed_vec or matrix");
	const Type element = parseType(false, false);
	// A function template's signature is read to deduce its arguments with each type parameter left to
	// deduce as a marker, "<T>": vec<T, N> is then the marker with the vector's width, which deduction
	// takes apart.
	const bool marker = element.namedType.size() > 2 && element.namedType.front() == '<'
		&& element.namedType.back() == '>';
	const bool plain = !element.isPointer && !element.isConst && !element.isConstexpr && !element.isStatic
		&& element.addressSpace == AddressSpace::None && !element.isAtomic && !element.isPacked
		&& !element.isVector() && !element.isMatrix() && !element.arrayLength
		&& element.resource == ResourceKind::None && (element.namedType.empty() || marker) && element.enumName.empty();
	if (matrix && (!plain || (!marker && element.scalar != ScalarKind::Float && element.scalar != ScalarKind::Half))) {
		throw CompileError("matrix<T, C, R> takes a floating-point type, half or float, as T");
	}
	if (packed && plain && !marker && element.scalar == ScalarKind::Bool) {
		throw CompileError("packed_vec<bool, N> is not supported: a packed bool vector has no storage layout in mslc");
	}
	if (!plain || (!marker && (element.scalar == ScalarKind::Void || element.scalar == ScalarKind::Double))) {
		throw CompileError(form + " takes a scalar type, " + (packed ? "" : "bool or ")
			+ "one of the integer, half and float types, as T");
	}
	if (!at(TokenKind::Comma)) {
		throw CompileError(arity);
	}
	advance();

	const auto usesTemplateConstant = [&](const auto& self, const Expression& expr) -> bool {
		if (expr.kind == ExpressionKind::Identifier && expr.name.rfind("<template ", 0) == 0
			&& !_enumConstants.count(expr.name)) {
			return true;
		}
		if (expr.left && self(self, *expr.left)) { return true; }
		if (expr.right && self(self, *expr.right)) { return true; }
		for (const ExpressionPtr& arg: expr.arguments) {
			if (arg && self(self, *arg)) { return true; }
		}
		return false;
	};
	// One size: its value, or 0 with param set when it names a constant still to deduce.
	std::string refused;
	const auto readSize = [&](bool last, std::string& param) -> uint32_t {
		const size_t lengthAt = _position;
		const ExpressionPtr length = parseAdditive();
		const size_t lengthEnd = _position;
		const bool closes = at(TokenKind::Greater) || at(TokenKind::ShiftRight);
		if (last && at(TokenKind::Comma)) {
			throw CompileError(arity);
		}
		// A matrix's columns may end the list: "int Rows = Cols".
		if (last ? !closes : !closes && !at(TokenKind::Comma)) {
			throw CompileError("this " + written + (matrix ? " size" : " length") + " is not lowered: a constant that is more than an arithmetic "
				"expression needs parentheses");
		}
		if (last) {
			closeAngle("to close the template arguments of vec, packed_vec or matrix");
		} else if (!closes) {
			advance();
		}
		if (usesTemplateConstant(usesTemplateConstant, *length)) {
			if (!_deducingSignature) {
				throw CompileError(std::string(matrix ? "deducing a size of " : "deducing the length N of ") + form + " from an argument is not lowered; give the template "
					"argument explicitly");
			}
			// The constant's name alone is deduced from a vector's or matrix's size. A size that computes with it,
			// "(N)" included, deduces nothing ([temp.deduct.type]): it is kept as its spelling until it is known.
			if (lengthEnd == lengthAt + 1) {
				param = length->name;
			} else {
				for (size_t i = lengthAt; i < lengthEnd; ++i) {
					param += (i == lengthAt ? "" : " ") + std::string(_tokens[i].text);
				}
			}
			return 0;
		}
		const int64_t count = evaluateConstant(*length, false);
		if (count >= 2 && count <= 4) {
			return static_cast<uint32_t>(count);
		}
		refused = std::to_string(count);
		return 0;
	};
	uint32_t columns = 0;
	std::string columnsParam;
	bool square = false;
	if (matrix) {
		columns = readSize(false, columnsParam);
		if (!refused.empty()) {
			throw CompileError("matrix<T, C, R> takes 2, 3 or 4 columns, not " + refused);
		}
		square = at(TokenKind::Greater) || at(TokenKind::ShiftRight);
		if (square) {
			closeAngle("to close the template arguments of matrix");
		}
	}
	std::string widthParam = square ? columnsParam : std::string();
	const uint32_t width = square ? columns : readSize(true, widthParam);
	if (!refused.empty()) {
		if (matrix) {
			throw CompileError("matrix<T, C, R> takes 2, 3 or 4 rows, not " + refused);
		}
		const std::string spelled = written + "<T, " + refused + ">";
		// Apple has this vector as a type, so a template whose signature names it is a candidate there. It
		// competes here under a type no argument has, and is refused when its body is read, if it is chosen.
		if (_signatureOnly && !packed) {
			type.namedType = "unlowered " + spelled;
			type.vectorWidth = 0;
			return;
		}
		throw CompileError(spelled + " is not lowered: Metal's " + (packed ? "packed " : "")
			+ "vectors have 2, 3 or 4 components");
	}
	type.scalar = element.scalar;
	type.namedType = element.namedType;
	type.vectorWidth = width;
	type.vectorWidthParam = widthParam;
	type.matrixColumns = columns;
	type.matrixColumnsParam = columnsParam;
	type.isPacked = packed;
}

void Parser::parseImageblockType(Type& type, size_t nameTokens) {
	for (size_t i = 0; i < nameTokens; ++i) advance();
	expect(TokenKind::Less, "to open the template arguments of imageblock");
	const Type element = parseType(false, false);
	if (element.isPointer || element.arrayLength || element.isMatrix() || element.resource != ResourceKind::None
		|| element.isAtomic || element.addressSpace != AddressSpace::None || element.isConst || element.isVolatile) {
		throw CompileError("imageblock<T> takes a scalar, vector, pixel data type or struct as T");
	}
	bool implicit = false;
	if (match(TokenKind::Comma)) {
		size_t layoutTokens = 0;
		const std::string layout = peekResolved(layoutTokens);
		const size_t separator = layout.rfind(':');
		const std::string shortName = layout.substr(separator == std::string::npos ? 0 : separator + 1);
		if (shortName != "imageblock_layout_explicit" && shortName != "imageblock_layout_implicit") {
			throw CompileError("the second template argument of imageblock is imageblock_layout_explicit or imageblock_layout_implicit");
		}
		implicit = shortName == "imageblock_layout_implicit";
		for (size_t i = 0; i < layoutTokens; ++i) advance();
	}
	closeAngle("to close the template arguments of imageblock");
	type.namedType = makeImageblockType(typeName(element), implicit);
}

// A pixel data type (MSL 2.7), read where metal::vec is: its name is that of the struct it is lowered as
// (findPixelStruct), which every parser and the emitter find without declaring it.
void Parser::parsePixelType(Type& type, const PixelFormat& format, size_t nameTokens) {
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	const std::string name = format.name;
	expect(TokenKind::Less, "to open the template argument of a pixel data type");
	const Type element = parseType(false, false);
	closeAngle("to close the template argument of a pixel data type");
	const uint32_t width = format.channels > 1 ? format.channels : 0;
	const bool taken = (element.scalar == ScalarKind::Half && format.takesHalf)
		|| (element.scalar == ScalarKind::Float && format.takesFloat);
	if (!taken || element.vectorWidth != width || !element.vectorWidthParam.empty() || element.isPacked
		|| element.isMatrix() || element.isPointer || element.arrayLength || element.isAtomic
		|| !element.namedType.empty() || !element.enumName.empty() || element.addressSpace != AddressSpace::None
		|| element.isConst || element.isVolatile) {
		const std::string count = width ? std::to_string(width) : "";
		std::string allowed = format.takesHalf ? "half" + count : "";
		if (format.takesFloat) {
			allowed += (allowed.empty() ? "float" : " or float") + count;
		}
		throw CompileError(name + "<T> takes " + allowed + " as T (MSL table 2.6)");
	}
	type.namedType = pixelTypeName(format, element.scalar);
}

Type Parser::parseType(bool allowResource, bool allowAuto, Type* base) {
	Type type;
	const size_t typenameAt = _position;
	bool traitType = false;

	// MSL writes the address space and the const qualifier in either order, and
	// both orders are ordinary: "device const float*" and "const device Vertex *"
	// are the same declaration spelled two ways. Reading them as two fixed
	// sequences took "const" as the whole prefix and then read "device" as a type
	// name, so the parameter became "Vertex" and the list ended at the "*".
	// Whether coherent is written here, rather than carried by an alias or a deduced template argument.
	bool spelledCoherent = false;
	const auto parseQualifiers = [&] {
		for (;;) {
			const bool coherentWord = atCoherentQualifier(_position);
			if (!parseQualifier(type, false)) {
				return;
			}
			spelledCoherent = spelledCoherent || coherentWord;
		}
	};
	parseQualifiers();
	const bool prefixQualified = type.isConst || type.addressSpace != AddressSpace::None;

	// metal::sampler and metal::texture2d, which Apple takes as the unqualified names.
	if (kind() == TokenKind::Identifier && current().text == "metal" && lookahead().kind == TokenKind::ColonColon
		&& lookahead(2).kind == TokenKind::Identifier && isResourceTypeName(lookahead(2).text)) {
		advance();
		advance();
	} else if (const size_t prefix = libraryResourcePrefixTokens()) {
		for (size_t i = 0; i < prefix; ++i) {
			advance();
		}
	}

	// C's elaborated specifier: "struct Point origin;" names the struct Point declared earlier.
	if (atTagKeyword() && (lookahead().kind == TokenKind::Identifier || lookahead().kind == TokenKind::ColonColon)) {
		const bool asUnion = advance().text == "union";
		size_t tagTokens = 0;
		const std::string tag = peekResolved(tagTokens);
		const StructDecl* named = _unit.findStruct(tag);
		if (!named) {
			throw CompileError("an elaborated struct type must name a struct declared earlier in the unit (\"" + tag + "\")");
		}
		if (named->isUnion != asUnion) {
			throw CompileError("use of \"" + tag + "\" with tag type that does not match previous declaration");
		}
		if (_declared[tag] == kAnonymousStructTypedef) {
			throw CompileError("the typedef \"" + tag + "\" cannot be referenced with a struct specifier");
		}
	}

	// "typename" before a name only ever introduces a trait's type ("typename enable_if<C>::type").
	const bool typenameKeyword = atKeyword("typename");
	if (typenameKeyword) {
		advance();
	}
	size_t nameTokens = 0;
	std::string name;
	if (kind() == TokenKind::Identifier || at(TokenKind::ColonColon)) {
		name = peekResolved(nameTokens);
	}
	const auto consumeName = [&] {
		for (size_t i = 0; i < nameTokens; ++i) {
			advance();
		}
	};
	std::string library = name.empty() ? std::string() : libraryName(name);
	traitType = (library == "enable_if" || library == "enable_if_t" || isTransformationTrait(library))
		&& lookahead(nameTokens).kind == TokenKind::Less;
	// "typename Name<arguments>::Member" names a member type of a class template instance, or of a struct.
	if (typenameKeyword && !traitType) {
		bool qualified = false;
		for (size_t i = 0; i < nameTokens; ++i) {
			qualified = qualified || (i > 0 && lookahead(i).kind == TokenKind::ColonColon);
		}
		if (!qualified) {
			_position = typenameAt;
			throw CompileError("\"typename\" has to be followed by a qualified name, as in typename Traits<T>::Component");
		}
		for (size_t i = 1; i < nameTokens; ++i) {
			if (lookahead(i).text == "template" && lookahead(i - 1).kind == TokenKind::ColonColon) {
				throw CompileError("a member template named through \"template\" is not lowered as a type");
			}
		}
		Type member;
		if (!resolveTypeName(name, member)) {
			throw CompileError("\"" + name.substr(name.rfind("::") + 2) + "\" is not a type in the one "
				"named by \"typename " + name.substr(0, name.rfind("::")) + "::\"");
		}
	}

	if ((name == "mesh_grid_properties" || name == "metal::mesh_grid_properties")
		&& lookahead(nameTokens).kind != TokenKind::Less) {
		consumeName();
		type.isMeshGridProperties = true;
	} else if ((name == "mesh" || name == "metal::mesh")
		&& lookahead(nameTokens).kind == TokenKind::Less) {
		consumeName();
		advance();
		const Type vertex = parseType(false, false);
		expect(TokenKind::Comma, "after the mesh vertex type");
		const Type primitive = parseType(false, false);
		expect(TokenKind::Comma, "after the mesh primitive type");
		const int64_t maxVertices = parseConstantIndex("the maximum mesh vertex count", false);
		expect(TokenKind::Comma, "after the maximum mesh vertex count");
		const int64_t maxPrimitives = parseConstantIndex("the maximum mesh primitive count", false);
		expect(TokenKind::Comma, "after the maximum mesh primitive count");
		size_t topologyTokens = 0;
		const std::string topology = peekResolved(topologyTokens);
		for (size_t i = 0; i < topologyTokens; ++i) { advance(); }
		closeAngle("to close metal::mesh");
		if (vertex.isPointer || vertex.arrayLength || vertex.namedType.empty() || !_unit.findStruct(vertex.namedType)) {
			throw CompileError("metal::mesh takes a declared struct as its vertex type");
		}
		if (primitive.scalar != ScalarKind::Void || !primitive.namedType.empty()) {
			if (primitive.isPointer || primitive.arrayLength || primitive.namedType.empty()
				|| !_unit.findStruct(primitive.namedType)) {
				throw CompileError("metal::mesh takes void or a declared struct as its primitive type");
			}
		}
		if (maxVertices <= 0 || maxVertices > UINT32_MAX || maxPrimitives <= 0 || maxPrimitives > UINT32_MAX) {
			throw CompileError("metal::mesh vertex and primitive limits must be positive 32-bit values");
		}
		type.isMesh = true;
		type.meshVertexType = vertex.namedType;
		type.meshPrimitiveType = primitive.namedType;
		type.meshMaxVertices = static_cast<uint32_t>(maxVertices);
		type.meshMaxPrimitives = static_cast<uint32_t>(maxPrimitives);
		if (topology == "topology::point" || topology == "metal::topology::point") {
			type.meshTopology = MeshTopology::Point;
		} else if (topology == "topology::line" || topology == "metal::topology::line") {
			type.meshTopology = MeshTopology::Line;
		} else if (topology == "topology::triangle" || topology == "metal::topology::triangle") {
			type.meshTopology = MeshTopology::Triangle;
		} else {
			throw CompileError("metal::mesh topology must be topology::point, topology::line or topology::triangle");
		}
	} else if (traitType) {
		consumeName();
		parseTraitType(library, type);
	} else if (kind() == TokenKind::Identifier && current().text == "auto") {
		if (!allowAuto) {
			if (_blocks.empty() && lookahead().kind == TokenKind::Identifier && lookahead(2).kind == TokenKind::Assign
				&& lookahead(3).kind == TokenKind::LBracket) {
				throw CompileError("a lambda at program scope is not lowered");
			}
			throw CompileError("\"auto\" is only lowered for a local variable, where the initialiser gives the type");
		}
		advance();
		type.isAuto = true;
	} else if (kind() == TokenKind::Identifier && isIntegerSpecifier(current().text)) {
		parseSpecifierRun(type);
	} else if (kind() == TokenKind::Identifier && nameTokens == 1 && isResourceTypeName(current().text)) {
		if (!allowResource) {
			throw CompileError("\"" + std::string(current().text) + "\" is a texture or sampler type, "
				"which mslc takes as an entry point parameter only, and a sampler also as a local");
		}
		parseResourceType(type);
	} else if (size_t patchTokens = 0; atPatchControlPoint(patchTokens)) {
		parsePatchControlPoint(type, patchTokens);
	} else if (size_t arrayTokens = 0; atStdArray(arrayTokens)) {
		parseStdArray(type, arrayTokens);
	} else if (size_t vecTokens = 0; atLibraryVec(vecTokens)) {
		parseLibraryVec(type, vecTokens);
	} else if (size_t atomicTokens = 0; atLibraryAtomic(atomicTokens)) {
		parseLibraryAtomic(type, atomicTokens);
	} else if (size_t interpolantTokens = 0; atInterpolant(interpolantTokens)) {
		parseInterpolant(type, interpolantTokens);
	} else if (!name.empty() && resolveTypeName(name, type)) {
		if (type.isPointer && (prefixQualified || spelledCoherent)) {
			throw CompileError("a const or an address space written before a pointer alias is not supported; "
				"put it in the alias");
		}
		if (type.resource != ResourceKind::None && !allowResource) {
			throw CompileError("\"" + std::string(current().text) + "\" is the type " + typeName(type) + ", a texture or sampler type, which "
				"mslc takes as a parameter only, and a sampler also as a local");
		}
		consumeName();
	} else if (atKeyword("enum")) {
		advance();
		if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
			throw CompileError("an elaborated enum type must name an enum declared earlier in the unit");
		}
		const std::string tag = peekResolved(nameTokens);
		if (!_enumTypes.count(tag)) {
			throw CompileError("an elaborated enum type must name an enum declared earlier in the unit");
		}
		resolveTypeName(tag, type);
		consumeName();
	} else if (!name.empty()) {
		type.namedType = name;
		consumeName();
	} else {
		throw CompileError("expected a type, found " + std::string(tokenKindName(kind()))
			+ " \"" + std::string(current().text) + "\"");
	}

	const bool aliasPointer = type.isPointer;
	const bool aliasArray = type.arrayLength && !type.isStdArray;
	const bool constBefore = type.isConst;
	parseQualifiers();
	if (aliasPointer && type.isConst != constBefore) {
		throw CompileError("a const written after a pointer alias is not supported; put it in the alias");
	}

	if (base) {
		*base = type;
	}
	parseDeclaratorStars(type);
	if (aliasArray && type.isPointer) {
		throw CompileError("a pointer to an array alias is not supported");
	}

	if (type.isStdArray && at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket) {
		throw CompileError("an array of array<T, N> is not lowered");
	}
	// The "[" after auto opens the names of a structured binding.
	// "float[2][3]" where a type is written without a declarator: an alias target, sizeof, a compound literal.
	if (!type.isAuto && parseArrayDimensions(type)) {
		throw CompileError("an array type needs its length here; only a declared array takes it from its initialiser");
	}

	if (spelledCoherent && type.resource != ResourceKind::None) {
		throw CompileError("coherent does not apply to a texture or a sampler; a texture takes "
			"memory_coherence_device as its third template argument");
	}
	// A trait's operand keeps it: coherent uint is a type of its own there.
	if (type.coherent && !_traitOperand && type.addressSpace != AddressSpace::Device
		&& type.resource == ResourceKind::None) {
		if (spelledCoherent) {
			throw CompileError("pointer to address space other than device may not be coherent-qualified");
		}
		type.coherent = false;
	}

	return type;
}

void Parser::parseResourceType(Type& type) {
	const std::string name(advance().text);

	if (name == "sampler") {
		type.resource = ResourceKind::Sampler;
		return;
	}

	static const std::map<std::string_view, ResourceKind> depthTextures = {
		{ "depth2d", ResourceKind::Texture2D },
		{ "depth2d_array", ResourceKind::Texture2DArray },
		{ "depthcube", ResourceKind::TextureCube },
		{ "depthcube_array", ResourceKind::TextureCubeArray },
	};
	static const std::map<std::string_view, ResourceKind> textures = {
		{ "texture1d", ResourceKind::Texture1D },
		{ "texture2d", ResourceKind::Texture2D },
		{ "texturecube", ResourceKind::TextureCube },
		{ "texture3d", ResourceKind::Texture3D },
		{ "texture2d_array", ResourceKind::Texture2DArray },
		{ "texture1d_array", ResourceKind::Texture1DArray },
		{ "texturecube_array", ResourceKind::TextureCubeArray },
		{ "texture_buffer", ResourceKind::TextureBuffer },
	};
	struct Multisampled { ResourceKind kind; bool depth; };
	static const std::map<std::string_view, Multisampled> multisampled = {
		{ "texture2d_ms", { ResourceKind::Texture2D, false } },
		{ "texture2d_ms_array", { ResourceKind::Texture2DArray, false } },
		{ "depth2d_ms", { ResourceKind::Texture2D, true } },
		{ "depth2d_ms_array", { ResourceKind::Texture2DArray, true } },
	};
	const auto depth = depthTextures.find(name);
	const auto color = textures.find(name);
	const auto ms = multisampled.find(name);
	const bool isMultisampled = ms != multisampled.end();
	const bool isDepth = depth != depthTextures.end() || (isMultisampled && ms->second.depth);
	if (!isMultisampled && depth == depthTextures.end() && color == textures.end()) {
		throw CompileError("\"" + name + "\" is not lowered yet; mslc lowers texture1d, texture2d, texturecube, "
			"texture3d, texture2d_array, texture1d_array, texturecube_array and texture_buffer, depth2d, depth2d_array, depthcube and "
			"depthcube_array, texture2d_ms, texture2d_ms_array, depth2d_ms and depth2d_ms_array, and sampler");
	}

	expect(TokenKind::Less, ("to open the sampled type of " + name).c_str());
	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected the sampled type of " + name + ", found "
			+ std::string(tokenKindName(kind())));
	}

	std::string component(current().text);
	// A function template's type parameter while its signature is read to deduce it: the texture keeps the
	// parameter's marker, from which deduction takes the argument texture's sampled type.
	std::string deducedFrom;
	if (isIntegerSpecifier(component)) {
		Type channel;
		parseSpecifierRun(channel);
		component = typeName(channel);
	} else {
		advance();
		// A template's type parameter is reached through the name its block binds.
		const std::string spelled = component;
		if (const std::string* bound = blockName(component); bound && !bound->empty() && _typedefs.count(*bound)) {
			component = *bound;
		}
		Type alias;
		if (!_enumTypes.count(component) && resolveTypeName(component, alias) && !alias.isVector() && !alias.isMatrix() && alias.namedType.empty()) {
			alias.isConst = false;
			alias.coherent = false;
			component = typeName(alias);
		} else if (!_enumTypes.count(component) && resolveTypeName(component, alias) && isDeductionMarker(alias)
			&& !alias.isVector() && !alias.isMatrix() && !alias.isPointer && !alias.arrayLength) {
			deducedFrom = alias.namedType;
			component = "float";
		} else {
			component = spelled;
		}
	}
	static const std::map<std::string_view, ScalarKind> elements = {
		{ "float", ScalarKind::Float }, { "half", ScalarKind::Half }, { "int", ScalarKind::Int },
		{ "uint", ScalarKind::UInt }, { "short", ScalarKind::Short }, { "ushort", ScalarKind::UShort },
	};
	const auto element = elements.find(component);
	if (element == elements.end()) {
		throw CompileError(name + "<" + component + "> is not lowered yet; mslc lowers the "
			"sampled types float, half, int, uint, short and ushort");
	}

	// Apple's texture_buffer and multisampled textures are access::read unless spelled otherwise.
	const bool isBuffer = color != textures.end() && color->second == ResourceKind::TextureBuffer;
	std::string access = (isBuffer || isMultisampled) ? "read" : "sample";
	bool accessSpelled = false;
	if (match(TokenKind::Comma)) {
		if (kind() == TokenKind::Identifier && current().text == "metal" && lookahead().kind == TokenKind::ColonColon) {
			// A nearer namespace named metal supplies its own "access", not the library's (a file
			// that reopens namespace metal itself has not shadowed anything).
			QualifiedName qualifier;
			qualifier.parts.push_back(std::string(current().text));
			if (const std::string nearer = namespaceOf(qualifier, 1, NamespaceLookup::Qualifier);
			!nearer.empty() && nearer != kStdlibNamespace) {
				throw CompileError("\"metal::access\" names \"" + nearer + "::access\" here, not the library's "
					"metal::access, which a texture's access qualifier has to be");
			}
			advance();
			advance();
		} else if (const size_t prefix = libraryPrefixTokens();
			prefix && lookahead(prefix).kind == TokenKind::Identifier && lookahead(prefix).text == "access") {
			for (size_t i = 0; i < prefix; ++i) {
				advance();
			}
		}
		if (kind() != TokenKind::Identifier || current().text != "access") {
			throw CompileError("expected an access qualifier after the sampled type of " + name);
		}
		advance();
		expect(TokenKind::ColonColon, "after \"access\"");
		if (kind() != TokenKind::Identifier) {
			throw CompileError("expected an access qualifier name after \"access::\"");
		}
		access = std::string(advance().text);
		accessSpelled = true;
		if (access != "sample" && access != "read" && access != "write" && access != "read_write") {
			throw CompileError(name + " access::" + access + " is not lowered yet; mslc lowers "
				"access::sample, which is the default, access::read, access::write and access::read_write");
		}
	}
	// memory_coherence_threadgroup, the default, or memory_coherence_device.
	if (match(TokenKind::Comma)) {
		while (kind() == TokenKind::Identifier && lookahead().kind == TokenKind::ColonColon
			&& (current().text == "metal" || current().text == "memory_coherence")) {
			advance();
			advance();
		}
		const std::string coherence = kind() == TokenKind::Identifier ? std::string(advance().text) : std::string();
		if (coherence != "memory_coherence_threadgroup" && coherence != "memory_coherence_device") {
			throw CompileError(name + " takes memory_coherence_threadgroup or memory_coherence_device, written "
				"out, as its third template argument");
		}
		type.coherent = coherence == "memory_coherence_device";
	}

	closeAngle(("to close the sampled type of " + name).c_str());
	if (isBuffer && access == "sample") {
		throw CompileError("texture_buffer<" + component + ", access::sample> is invalid: a texture_buffer has no "
			"sampler, and takes access::read, access::write or access::read_write");
	}
	type.resource = isMultisampled ? ms->second.kind : depth != depthTextures.end() ? depth->second : color->second;
	type.isDepth = isDepth;
	type.isMultisampled = isMultisampled;
	if (type.isDepth && element->second != ScalarKind::Float) {
		throw CompileError(name + "<" + component + (accessSpelled ? ", access::" + access : "")
			+ "> is not lowered yet; mslc lowers depth textures of float (Apple has no depth half)");
	}
	if (isMultisampled && access != "read" && !(isDepth && access == "sample")) {
		throw CompileError(name + " access::" + access + " is not lowered yet; a multisampled texture is read-only");
	}
	if (type.isDepth && access != "sample" && access != "read") {
		throw CompileError(name + "<" + component + ", access::" + access
			+ "> is not lowered yet; mslc lowers depth textures of float with access::sample or access::read");
	}
	type.textureAccess = access == "write" ? TextureAccess::Write
		: access == "read" ? TextureAccess::Read
		: access == "read_write" ? TextureAccess::ReadWrite : TextureAccess::Sample;
	type.scalar = element->second;
	type.namedType = deducedFrom;
}

} // namespace mslc
