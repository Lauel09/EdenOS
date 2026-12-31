#pragma once

#include "lexer.h"

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

namespace mslc {

// Metal storage classes that can qualify a parameter. Each maps onto a
// different SPIR-V storage class, so the distinction is load-bearing rather
// than decorative.
enum class AddressSpace {
	None,
	Device,
	Constant,
	Threadgroup,
	Thread,
	ObjectData,
};

enum class Stage {
	None,
	Vertex,
	Fragment,
	Kernel,
	Object,
	Mesh,
};

enum class PatchTopology {
	Triangle,
	Quad,
};

enum class MeshTopology { None, Point, Line, Triangle };

// Scalar type kinds. Width is in bits; vectors are a count of one of these.
// The largest index [[function_constant(n)]] takes.
constexpr uint32_t kMaxFunctionConstantIndex = 65535;

enum class ScalarKind {
	Void,
	Bool,
	Char,
	UChar,
	Short,
	UShort,
	Int,
	UInt,
	Long,
	ULong,
	Half,
	Float,
	Double,
	// Held in SPIR-V as a struct of one ushort, so no path takes it for an integer (sema/bfloat.cpp).
	BFloat,
};

// The texture and sampler types an entry point can take. A texture's component
// type, the T of texture2d<T> and the others, is in Type::scalar.
enum class ResourceKind {
	None,
	Texture1D,
	Texture2D,
	TextureCube,
	Texture3D,
	Texture2DArray,
	Texture1DArray,
	TextureCubeArray,
	// texture_buffer<T, access>: a one-dimensional texel buffer, read by integer index, with no
	// mip levels, no sampler and no sampling.
	TextureBuffer,
	Sampler,
};

enum class TextureAccess { Sample, Write, Read, ReadWrite };

// The MSL spelling of an access qualifier, such as "read_write".
const char* textureAccessName(TextureAccess access);

// metal::mem_flags and the bit each of its memories has here (see seedStdlibEnums).
constexpr char kMemFlagsType[] = "metal::mem_flags";
constexpr uint32_t kMemDevice = 1;
constexpr uint32_t kMemThreadgroup = 2;
constexpr uint32_t kMemTexture = 4;
constexpr uint32_t kMemThreadgroupImageblock = 8;

struct Type {
	// Scalar base. For a named type, a pointer, or an array, the base is the
	// element type and the wrappers below describe the rest.
	ScalarKind scalar = ScalarKind::Void;

	// 0 for a scalar, 2/3/4/8/16 for a vector. For a matrix, the row count, which
	// is the width of each column vector.
	uint32_t vectorWidth = 0;
	// "<template N>" when parsing vec<T, N> in a function template signature for deduction, or the
	// spelling of a length that computes with such a constant ("N + 1"), which deduces nothing.
	// matrix<T, C, R> keeps R here and C in matrixColumnsParam, the same way.
	std::string vectorWidthParam;

	// 0 unless this is a matrix, which MSL spells floatCxR: C columns of R rows.
	uint32_t matrixColumns = 0;
	std::string matrixColumnsParam;

	// Set for packed_float3 and the other packed_<scalar><2-4> vectors. Its value
	// is the same vector as the unpacked spelling's; only the storage layout
	// differs: the components sit back to back and the alignment is the
	// component's, where float3 takes 16 bytes aligned to 16.
	bool isPacked = false;

	// Set for a type referred to by name, such as a struct. Resolved during
	// semantic analysis.
	std::string namedType;
	// The typedef or using name used to spell this type. Multi-source linking keeps aliases nominal.
	std::string aliasName;

	// The opaque mesh-stage types carry their template arguments here. They are
	// represented by stage variables, not by an ordinary SPIR-V value.
	bool isMesh = false;
	bool isMeshGridProperties = false;
	std::string meshVertexType;
	std::string meshPrimitiveType;
	uint32_t meshMaxVertices = 0;
	uint32_t meshMaxPrimitives = 0;
	MeshTopology meshTopology = MeshTopology::None;

	// Set for atomic_uint, atomic_int and atomic_float: the scalar is the integer they hold, which is
	// only read and written by the atomic_*_explicit functions.
	bool isAtomic = false;
	// SPIR-V has no atomic on OpTypeBool, so an atomic_bool is stored as a uint (4 bytes, as Metal lays it out).
	ScalarKind storageScalar() const { return isAtomic && scalar == ScalarKind::Bool ? ScalarKind::UInt : scalar; }

	// Set for an unscoped enum, to its tag: the type is stored as its underlying
	// integer, but Apple does not convert an integer or another enum to it.
	std::string enumName;

	// The __attribute__((aligned(N))) of the typedef or the enum the type was spelled with; 0 when none. It is the
	// alignment of the type and not part of its identity: a template argument drops it, as in Apple.
	uint32_t aligned = 0;

	bool isPointer = false;
	bool isConst = false;
	// "T* const p": the pointer itself is const (isConst is the pointee's).
	bool isPointerConst = false;
	// Written volatile. Nothing but the type traits and template arguments reads it (it changes no
	// code), and they refuse it, since is_same<volatile int, int> is false.
	bool isVolatile = false;

	// A device pointer or reference, or a texture, that is coherent across the device.
	bool coherent = false;

	// Written as auto: the scalar, vector and name above are not known until
	// semantic analysis deduces them from the initialiser. Only a local has one.
	bool isAuto = false;

	// As written. Only a local or a file-scope constant can be constexpr, and
	// nothing inside a function can be static; the parser reports both where
	// the context is known.
	bool isConstexpr = false;
	bool isStatic = false;
	AddressSpace addressSpace = AddressSpace::None;

	// Set for an array type; the element type is described by the rest.
	std::optional<uint32_t> arrayLength;
	// Spelled metal::array<T, N> rather than T[N]: the same layout, but a value that a copy, an
	// assignment, a by-value parameter and a return carry. Meaningful only with arrayLength set.
	bool isStdArray = false;
	// patch_control_point<T> is a read-only array whose interface has Vulkan's maximum patch size.
	bool isPatchControlPoint = false;
	// The lengths inside the outermost one, outer to inner: float a[2][3] is
	// arrayLength 2 and innerArrayLengths {3}.
	std::vector<uint32_t> innerArrayLengths;

	// The element of an array type: the type with its outermost dimension taken off.
	void dropOuterDimension() {
		if (innerArrayLengths.empty()) {
			arrayLength.reset();
			isStdArray = false;
			isPatchControlPoint = false;
			return;
		}
		arrayLength = innerArrayLengths.front();
		innerArrayLengths.erase(innerArrayLengths.begin());
	}
	size_t arrayRank() const { return arrayLength ? 1 + innerArrayLengths.size() : 0; }

	ResourceKind resource = ResourceKind::None;
	TextureAccess textureAccess = TextureAccess::Sample;
	// A depth2d, depth2d_array, depthcube or depthcube_array: the texture kind above with a
	// depth image, whose lookups return one float instead of a four-channel texel.
	bool isDepth = false;
	// A texture2d_ms, texture2d_ms_array, depth2d_ms or depth2d_ms_array: read by texel and sample
	// index with no sampler and no mip levels.
	bool isMultisampled = false;

	bool isScalar() const { return vectorWidth == 0 && vectorWidthParam.empty(); }
	bool isVector() const { return vectorWidth > 1 || !vectorWidthParam.empty(); }
	bool hasSizeParam() const { return !vectorWidthParam.empty() || !matrixColumnsParam.empty(); }
	bool widthNotDeduced() const { return computedSize(vectorWidthParam) || computedSize(matrixColumnsParam); }
	static bool computedSize(const std::string& param) { return !param.empty() && param.rfind("<template ", 0) != 0; }
	bool isMatrix() const { return matrixColumns > 0 || !matrixColumnsParam.empty(); }
	// A vec<T, N> of a length Metal has no vector for, in a template instance's signature (parseLibraryVec).
	bool isUnloweredVector() const { return namedType.rfind("unlowered vec<", 0) == 0; }
	bool isTexture() const {
		return resource == ResourceKind::Texture1D || resource == ResourceKind::Texture2D
			|| resource == ResourceKind::TextureCube || resource == ResourceKind::Texture3D || resource == ResourceKind::Texture2DArray
			|| resource == ResourceKind::Texture1DArray || resource == ResourceKind::TextureCubeArray
			|| resource == ResourceKind::TextureBuffer;
	}
	// A texture lowered to a storage image: one that is written. A texture that is only read
	// (access::read) is a sampled image fetched by integer coordinate, as a storage image view has
	// one mip level and read takes a lod; a texture_buffer that is only read is likewise a uniform
	// texel buffer.
	bool isStorageTexture() const {
		return textureAccess == TextureAccess::Write || textureAccess == TextureAccess::ReadWrite;
	}
	// An access::read cube or cube array, which is fetched from as the 2D array of its faces: a
	// fetch takes no cube image.
	bool isFetchedCube() const {
		return textureAccess == TextureAccess::Read
			&& (resource == ResourceKind::TextureCube || resource == ResourceKind::TextureCubeArray);
	}
};

// One argument of a template: a type, or an integer constant (a bool is 0 or 1).
// The callee of as_type<T>(x) as the parser reads it: a name no source can spell, so no declared
// function is taken for the builtin.
inline constexpr const char* kAsTypeCallee = "<builtin as_type>";
inline constexpr const char* kImageblockOffsetCallee = "<imageblock offset>";

// An unnamed enumeration's tag: the scope it is declared in, which argument-dependent lookup searches, and a
// number that tells it from another one there. Not a name the source can spell.
inline constexpr const char* kUnnamedEnum = "<anonymous@";
inline bool isUnnamedEnum(const std::string& tag) {
	const size_t at = tag.rfind(kUnnamedEnum);
	return at != std::string::npos && tag.find("::", at) == std::string::npos;
}

// The one token a default argument that is not carried over to another declaration is replaced by: this
// prefix, which no source can spell, then the error that using the default gives.
inline bool isRefusedDefault(std::string_view text) {
	return text.substr(0, 2) == "#!";
}

struct TemplateArgument {
	bool isType = true;
	Type type;
	int64_t value = 0;
	// A constant that is not known, as when a template's signature is read to deduce the rest:
	// its name is bound, and using it in the signature is an error except in a deduced class instance.
	bool unbound = false;
	// "<template N>" when unbound names a single non-type template parameter of an enclosing function template.
	std::string valueParam;
};

// The MSL spelling of a resource kind, such as "texture2d".
const char* resourceKindName(ResourceKind kind);
const char* scalarKindName(ScalarKind kind);

// The sampled type of the SPIR-V image behind a texture of this element type: half is
// a float image, short an int one and ushort a uint one, narrowed after the read.
ScalarKind textureSampledKind(ScalarKind element);
uint32_t scalarBitWidth(ScalarKind kind);

// The type as it is written in the source: "float", "float3", or the name a
// struct was declared with. Diagnostics quote a type the way the reader wrote
// it, so this is deliberately the MSL spelling and not a SPIR-V one.
std::string typeName(const Type& type);

// Imageblocks are source-level handles rather than ordinary structs. Their element type and layout are kept in a
// synthetic named type so every existing type copy preserves them without changing scalar and aggregate layout.
bool imageblockType(const Type& type, std::string* element = nullptr, bool* implicit = nullptr);
std::string makeImageblockType(const std::string& element, bool implicit);

// The keyword an address space is written with, for diagnostics.
const char* addressSpaceName(AddressSpace space);

// A [[buffer]], [[texture]] or [[sampler]] index given by a function constant: the constant's value plus
// offset, which only the host that specialises the function knows.
struct FunctionConstantIndex {
	std::string constant;
	int64_t offset = 0;

	bool operator==(const FunctionConstantIndex& other) const {
		return constant == other.constant && offset == other.offset;
	}
	bool operator<(const FunctionConstantIndex& other) const {
		return std::tie(constant, offset) < std::tie(other.constant, other.offset);
	}
};

// A resource's Metal index: written in the source, or a function constant's.
using ResourceIndex = std::variant<uint32_t, FunctionConstantIndex>;

// Parameter attributes. MSL attaches these with [[...]] and they carry all the
// binding information, so they are modelled explicitly rather than discarded.
struct ParameterAttributes {
	// [[imageblock_data]] marks a kernel's pointer to its explicit imageblock storage.
	bool imageblockData = false;
	// [[buffer(n)]]
	std::optional<ResourceIndex> bufferIndex;

	// [[threadgroup(n)]]: a kernel's threadgroup memory argument
	std::optional<uint32_t> threadgroupIndex;

	// [[texture(n)]] and [[sampler(n)]]
	std::optional<ResourceIndex> textureIndex;
	std::optional<ResourceIndex> samplerIndex;

	// [[function_constant(c)]]: the program-scope constant c says whether the argument is there. It is
	// declared either way; a gated argument may share its index with another argument (see parseFunctionDeclaration).
	std::string functionConstant;

	// [[thread_position_in_grid]] and friends. Only the ones the subset
	// supports are named; anything else is a hard error at parse time so an
	// unsupported builtin cannot be silently ignored.
	enum class Builtin {
		None,
		ThreadPositionInGrid,
		ThreadgroupPositionInGrid,
		ThreadPositionInThreadgroup,
		ThreadIndexInThreadgroup,
		ThreadsPerThreadgroup,
		ThreadgroupsPerGrid,
		VertexID,
		InstanceID,
		BaseVertex,
		BaseInstance,
		PositionInPatch,
		PatchID,
		Position,
		FragCoord,
		FrontFacing,
		SampleID,
		PrimitiveID,
		SampleMask,
		PointCoord,
		BarycentricCoord,
		RenderTargetArrayIndex,
		ViewportArrayIndex,
		ThreadIndexInSimdgroup,
		SimdgroupIndexInThreadgroup,
		ThreadsPerSimdgroup,
		SimdgroupsPerThreadgroup,
		ThreadIndexInQuadgroup,
		QuadgroupIndexInThreadgroup,
		QuadgroupsPerThreadgroup,
		DispatchQuadgroupsPerThreadgroup,
		DispatchSimdgroupsPerThreadgroup,
		ThreadsPerGrid,
		DispatchThreadsPerThreadgroup,
	};
	std::optional<Builtin> builtin;
	bool payload = false;
	// The builtin was written as thread_execution_width, for a diagnostic to name it so.
	bool executionWidthAlias = false;

	// [[stage_in]]
	bool stageIn = false;

	// [[color(n)]]: framebuffer fetch of colour attachment n
	std::optional<uint32_t> colorIndex;
	std::optional<uint32_t> rasterOrderGroup;
};

struct Expression;

struct Parameter {
	Type type;
	std::string name;
	ParameterAttributes attributes;
	// A helper's "device atomic_int& r" or threadgroup one: parsed as a pointer (type.isPointer), so the
	// argument is a place whose address is passed.
	bool atomicReference = false;
	// Declared with "&". On an entry point only a [[stage_in]] parameter reads
	// it; a helper's non-const reference is the caller's variable.
	bool isReference = false;
	// An entry point's "device void* p": the type says uchar, and the body may only cast it.
	bool isVoidPointer = false;
	// "T (&a)[N]": lowered as the pointer "T *a" (type says so), with N kept here for a call to check. A template's
	// signature read to deduce N has the constant's marker instead.
	uint32_t referencedLength = 0;
	std::string referencedLengthParam;
	// "= value" on a helper's parameter, read where it is declared; a call that leaves the parameter out
	// takes a copy of it. A function template's signature read to deduce has the flag and no value.
	bool hasDefault = false;
	std::shared_ptr<const Expression> defaultValue;
	// The declaration order that supplied this default, so calls above that declaration do not see it.
	size_t defaultOrder = 0;
	// Parameter names and types at the declaration that supplied this default, for unevaluated sizeof.
	std::shared_ptr<const std::vector<std::pair<std::string, Type>>> defaultParameters;

	// What reflection calls it: a member of a struct of resources, named by its dotted path, goes by its own name
	// as it does in Apple's reflection.
	std::string reflectedName() const { return name.substr(name.rfind('.') + 1); }

	// A helper parameter that names the caller's variable, as opposed to a copy
	// of it. A reference to const cannot change it, so it is passed as a copy.
	bool isMutableReference() const {
		return isReference && !type.isConst && type.resource == ResourceKind::None && !isDeviceReference()
			&& !isMemoryArrayReference()
			&& type.addressSpace != AddressSpace::Threadgroup && type.addressSpace != AddressSpace::Constant;
	}

	// "device T &": it names the caller's device memory itself, so it is passed as an address.
	bool isDeviceReference() const {
		return isReference && !type.isPointer && !type.arrayLength && type.resource == ResourceKind::None
			&& type.addressSpace == AddressSpace::Device;
	}

	// "device array<T, N>& r" or the threadgroup one: the callee reaches the caller's array where it is, with no
	// copy in or out. A constant one is passed by value, as any constant reference.
	bool isMemoryArrayReference() const {
		return isReference && !type.isPointer && type.isStdArray && type.arrayLength
			&& (type.addressSpace == AddressSpace::Device || type.addressSpace == AddressSpace::Threadgroup);
	}
};

struct Expression;
using ExpressionPtr = std::unique_ptr<Expression>;

// One element of a braced initialiser list. Metal writes a struct's fields by
// name, as in ".direction = { 0.13, 0.72, 0.68 }", so the name is part of the
// element rather than a separate statement.
struct InitializerElement {
	std::string fieldName;
	ExpressionPtr value;
};

enum class ExpressionKind {
	IntLiteral,
	FloatLiteral,
	BoolLiteral,
	Identifier,
	Binary,
	Unary,
	Assign,
	Index,
	Member,
	Call,
	Construct,
	InitList,
	Conditional,
	// left, right: left is evaluated and dropped, the value is right's.
	Comma,
	// left: the operand of a sizeof whose size sema works out, since it needs the operand's type.
	// sizeof(type) never gets here: the parser folds it to a ulong IntLiteral.
	Sizeof,
};

enum class BinaryOperator {
	Add, Subtract, Multiply, Divide, Modulo,
	Less, LessEqual, Greater, GreaterEqual, Equal, NotEqual,
	LogicalAnd, LogicalOr,
	BitAnd, BitOr, BitXor, ShiftLeft, ShiftRight,
};

enum class UnaryOperator {
	Negate, Plus, Not, BitNot, PreIncrement, PreDecrement, PostIncrement, PostDecrement,
	// &x[i]: the address of an element, which only an atomic function takes.
	AddressOf,
};

struct FunctionDecl;

struct Expression {
	ExpressionKind kind;

	// literals
	uint64_t intValue = 0;
	// The type the literal has: int, uint, long or ulong, by C's rules for its
	// spelling and value. A long that did not fit holds the wrapped bits.
	ScalarKind intKind = ScalarKind::Int;
	// A char or short literal (a negative enumerator or template constant; no spelling makes one) holds its
	// value sign-extended in intValue.
	bool isNarrowSigned() const { return intKind == ScalarKind::Char || intKind == ScalarKind::Short; }
	double floatValue = 0.0;
	// An enumerator: the tag of the enum it belongs to, on the literal it became.
	std::string enumName;
	// A Call's enum as the chosen function returns it (Emitter::enumDeducedByCall), and the function being
	// emitted when it was read: a resolution emits the arguments, so nested calls must not repeat it. Not copied.
	mutable const FunctionDecl* enumResultIn = nullptr;
	mutable std::optional<std::string> enumResult;
	// Written with an `h` suffix: the literal is a half, not a float.
	bool floatIsHalf = false;
	bool floatIsBFloat = false;
	bool boolValue = false;
	// IntLiteral: a ulong that sizeof gave, so a constant expression knows its value is
	// unsigned and does not let it wrap as a signed one would.
	bool isSizeof = false;
	// IntLiteral: written as a number, not the value of a named constant or template parameter.
	bool isWritten = false;
	// Sizeof: the node asks for the alignment of its operand's type, not its size.
	bool isAlignof = false;

	// Identifier, Member, Index, Call
	std::string name;
	std::string memberName;
	std::vector<ExpressionPtr> arguments;

	// Index: the expression was written "*p", which is "p[0]" and is built as
	// that, so the two lower identically. Kept so a diagnostic can say which
	// spelling it is about.
	bool isDereference = false;

	// Member: written "p->m" rather than "v.m".
	bool isArrow = false;

	// Construct: written static_cast<T>(x), or as the direct initialisation of a
	// local, T v(x), rather than T(x) or (T)x. Those two take only conversions;
	// T(x) and (T)x are C-style casts, which also cast a vector to another vector
	// of the same size ("static_cast from 'float4' to 'float3' is not allowed"
	// in Apple's compiler, where float3(v4) is accepted).
	bool convertsOnly = false;

	// Construct: a C-style cast to a device or constant pointer, (device T*)x. A pointer
	// constructor such as "device T* p(0)" is a Construct of the same type and is not one.
	bool isPointerCast = false;

	// An offset operand rewritten from pointer arithmetic (p + n, p - n, p += n, &a[n]),
	// which must evaluate to a scalar integer (or bool/unscoped enum), not a float or vector.
	bool requireInteger = false;

	// Identifier: standard library names (without "metal::") visible beside a user declaration,
	// so a call is resolved against both.
	std::set<std::string> stdlibBeside;

	// Identifier: the functions an unqualified lookup found in more than one scope (using
	// directives and declarations), which together are the overload set of a call. Empty when
	// the lookup found one name, which is then "name".
	std::vector<std::string> overloadNames;

	// Identifier: written without a qualifier and followed by "(", so argument-dependent lookup
	// adds the functions of its arguments' namespaces.
	bool unqualifiedCall = false;

	// Identifier: written "::name" while a local of that name is in scope, so the name
	// is the file-scope declaration and the local does not hide it.
	bool fileScope = false;

	// Identifier: the explicit template arguments of "f<float, 3>", as written, when it has any.
	bool hasTemplateArguments = false;
	std::vector<TemplateArgument> templateArguments;

	// Identifier: in a function template's instance, names a parameter (not a local of the same name) whose
	// declared type names a template parameter, so what it is stands or falls with the arguments.
	bool templateDependent = false;

	// Member: spelled "x.template f(...)" or "x.template f<...>(...)"; the member must then be a template.
	bool templateKeyword = false;

	// InitList, Call: a braced temporary or constructor call of a struct the source names (not through a
	// template parameter), whose type is that struct whatever its arguments are.
	bool namesConcreteStruct = false;

	// Call: constructs a constructType by one of its constructors.
	bool constructorCall = false;
	// Call: the constructor call was written with braces, which forbid narrowing; after "=" they also
	// forbid an explicit constructor.
	bool listInit = false;
	bool copyListInit = false;
	// Assign: a member initialiser, which initialises the member and runs no operator=.
	bool initialises = false;

	// InitList
	std::vector<InitializerElement> elements;

	// Conditional: left is the condition, arguments[0] the value when it holds and
	// arguments[1] the value when it does not.

	// Binary, Unary, Assign
	BinaryOperator binaryOperator = BinaryOperator::Add;
	// Assign: set for "op=", where it names the operator, so "x <<= 3" is
	// "x = x << 3" with x evaluated once.
	std::optional<BinaryOperator> compoundOperator;
	UnaryOperator unaryOperator = UnaryOperator::Negate;
	ExpressionPtr left;
	ExpressionPtr right;

	// Construct: the type being constructed
	std::optional<Type> constructType;
	// Of a call: the return type of the function it was last lowered to, unset for a built-in. The sizeof walk reads it.
	mutable std::optional<Type> calledType;

	// The value of an expression with a constexpr call, as a literal: what constant folding reads. The
	// expression itself is still what runs.
	std::shared_ptr<const Expression> constantValue;

	// Line the expression started on, for diagnostics.
	size_t line = 0;

	// Nodes on the longest path from here down to a leaf, this one included.
	// The parser sets it on every node that has a child, and refuses a tree
	// taller than it can walk without running out of stack.
	uint32_t height = 1;
};

enum class StatementKind {
	Compound,
	ExpressionStatement,
	DeclarationStatement,
	If,
	For,
	While,
	Switch,
	Return,
	Break,
	Continue,
	Discard,
};

struct Statement;
using StatementPtr = std::unique_ptr<Statement>;

// One label of a switch and the statements under it, up to the next label or
// the end of the body. A default label has no value; the value of a case label
// is the constant expression the selector is compared with.
struct SwitchCase {
	ExpressionPtr value;
	std::vector<StatementPtr> body;
	size_t line = 0;
};

enum class SamplerAddress { ClampToZero, ClampToEdge, Repeat, MirroredRepeat };
enum class SamplerFilter { Nearest, Linear };
enum class SamplerMipFilter { None, Nearest, Linear };
enum class SamplerBorder { TransparentBlack, OpaqueBlack, OpaqueWhite };
enum class SamplerCompare { Never, Less, LessEqual, Greater, GreaterEqual, Equal, NotEqual, Always };

// The state of a sampler declared in the shader, with the defaults of a
// sampler declared with no options.
struct SamplerState {
	SamplerAddress sAddress = SamplerAddress::ClampToEdge;
	SamplerAddress tAddress = SamplerAddress::ClampToEdge;
	SamplerAddress rAddress = SamplerAddress::ClampToEdge;
	SamplerFilter magFilter = SamplerFilter::Nearest;
	SamplerFilter minFilter = SamplerFilter::Nearest;
	SamplerMipFilter mipFilter = SamplerMipFilter::None;
	SamplerCompare compare = SamplerCompare::Never;
	SamplerBorder border = SamplerBorder::TransparentBlack;
	uint32_t anisotropy = 1;
	// The lod_clamp range, with the largest half as the upper bound of a sampler that sets none.
	float lodMin = 0.0f;
	float lodMax = 65504.0f;
	bool normalizedCoordinates = true;
	// bias(b) is added in the shader, so the host's sampler carries none and operator== leaves it out: samplers
	// that differ only in it share one.
	float bias = 0.0f;

	bool operator==(const SamplerState& other) const {
		return sAddress == other.sAddress && tAddress == other.tAddress && rAddress == other.rAddress
			&& magFilter == other.magFilter && minFilter == other.minFilter
			&& mipFilter == other.mipFilter && compare == other.compare && border == other.border
			&& anisotropy == other.anisotropy && lodMin == other.lodMin && lodMax == other.lodMax && normalizedCoordinates == other.normalizedCoordinates;
	}
};

const char* samplerAddressName(SamplerAddress mode);
const char* samplerFilterName(SamplerFilter filter);
const char* samplerMipFilterName(SamplerMipFilter filter);
const char* samplerCompareName(SamplerCompare compare);
const char* samplerBorderName(SamplerBorder border);

struct VariableDeclaration {
	Type type;
	std::string name;
	// The source spelling of a linked function constant. Its internal name may include the source unit's scope.
	std::string reflectionName;
	ExpressionPtr initializer;

	// T& name = lvalue; : a name for the place the initialiser denotes.
	bool isReference = false;

	// "auto [a, b] = e;": the names, in order. "name" is then the list as written, "[a, b]", which no source name
	// spells, and isReference says the list followed "&" or "&&" (isForwarding).
	std::vector<std::string> bindings;
	bool isForwarding = false;
	// A static data member of a struct: a file-scope constant named "Struct::member".
	bool isStaticMember = false;

	// A sampler local: the state its options spell.
	std::optional<SamplerState> sampler;

	// A file-scope constant declared [[function_constant(n)]]: its index n. It has no initialiser; its value
	// is given when a function is made from the library.
	std::optional<uint32_t> functionConstantIndex;

	// alignas on the variable; 0 when none.
	uint32_t alignment = 0;
	// __attribute__((aligned)) on the variable; 0 when none. Unlike alignas it may be below the type's alignment,
	// and alignof of the variable is then that.
	uint32_t gnuAligned = 0;
	uint32_t declaredAlignment() const { return std::max(alignment, gnuAligned); }

	// A local array whose length waits for the size of an expression: one entry per dimension, outermost first,
	// null where the length folded in the parser. The type holds 1 for a waiting length until lowering folds it.
	std::vector<ExpressionPtr> deferredLengths;

	// The object a constructor builds: its members not named here are default-initialised. The named ones are
	// left for the initialiser list, which assigns them next.
	std::optional<std::set<std::string>> listedMembers;
};

struct Statement {
	StatementKind kind;

	// ExpressionStatement with no expression: [[fallthrough]];
	bool isFallthrough = false;
	// ExpressionStatement with no expression: a static_assert whose check is left to lowering, which is then
	// this error (see Parser::parseStaticAssert). Empty for any other statement.
	std::string refusal;
	// ...and, when the check only waits for the size of an expression, the condition lowering folds, and the error
	// a false one is.
	ExpressionPtr assertCondition;
	std::string assertFailure;

	// Compound
	std::vector<StatementPtr> children;

	// ExpressionStatement, Return, If condition, For condition/increment
	ExpressionPtr expression;

	// DeclarationStatement
	std::optional<VariableDeclaration> declaration;

	// If
	StatementPtr thenBranch;
	StatementPtr elseBranch;

	// For
	std::optional<VariableDeclaration> forInitializer;
	ExpressionPtr forCondition;
	ExpressionPtr forIncrement;
	StatementPtr forBody;

	// While, and do-while when isDoWhile is set: the condition runs after the body
	ExpressionPtr whileCondition;
	StatementPtr whileBody;
	bool isDoWhile = false;

	// Switch: the selector is `expression`. Statements before the first label
	// are unreachable, as C++ says, and the preamble is where they are kept.
	std::vector<SwitchCase> switchCases;
	std::vector<StatementPtr> switchPreamble;
	// The last case of a nested switch ends in [[fallthrough]];, which falls out of the switch.
	bool switchFallsOut = false;

	size_t line = 0;
};

// A struct field's attribute list. Metal attaches these to the fields of a
// struct that crosses a stage boundary, and each one says where the field lands
// in the interface, so they are kept rather than discarded.
enum class Interpolation {
	None,
	Flat,
	CenterPerspective,
	CenterNoPerspective,
	CentroidPerspective,
	CentroidNoPerspective,
	SamplePerspective,
	SampleNoPerspective,
};

enum class DepthMode { Any, Less, Greater };

struct FieldAttributes {
	// [[position]]: the field is the stage's own position. On a vertex output
	// that is the BuiltIn Position; on a fragment input it is the FragCoord.
	bool position = false;
	bool invariant = false;

	// [[attribute(n)]]: the field is a vertex buffer input or a user output at
	// location n.
	std::optional<uint32_t> attributeIndex;

	// [[buffer(n)]], [[texture(n)]] and [[sampler(n)]]: where a member of a struct of resources that an entry point
	// takes by value is bound (MSL 2.12.2, 5.2.1).
	std::optional<uint32_t> bufferIndex;
	std::optional<uint32_t> textureIndex;
	std::optional<uint32_t> samplerIndex;

	// [[flat]], [[center_no_perspective]] and the rest: how a stage-crossing
	// field is interpolated. None when the field names no qualifier.
	Interpolation interpolation = Interpolation::None;

	// [[color(n)]]: the field is colour attachment n of a fragment output.
	std::optional<uint32_t> colorIndex;
	// Orders fragment accesses or identifies an explicit imageblock colour plane.
	std::optional<uint32_t> rasterOrderGroup;
	// [[imageblock_data]] is retained so a fragment function can be reflected and refused at pipeline creation.
	bool imageblockData = false;
	// [[index(n)]]: dual-source blending output index (0 or 1) paired with [[color(m)]].
	std::optional<uint32_t> blendIndex;
	// [[function_constant(c)]] on a colour output: the program-scope constant c says whether the output is
	// there. It is declared either way, and a pipeline with no attachment at its location drops what it writes.
	std::string functionConstant;
	std::optional<DepthMode> depthMode;
	bool sampleMask = false;
	// [[front_facing]], [[sample_id]], [[primitive_id]] or [[point_coord]] on a fragment input field.
	std::optional<ParameterAttributes::Builtin> fragmentInput;
	// [[stencil]]: a fragment output's stencil reference value.
	bool stencil = false;

	// [[point_size]]: the field is the vertex output's BuiltIn PointSize.
	bool pointSize = false;

	// [[clip_distance]]: the field, a float or a float[N], is the vertex output's BuiltIn ClipDistance.
	bool clipDistance = false;

	// [[render_target_array_index]] and [[viewport_array_index]]: the field is the BuiltIn Layer or
	// ViewportIndex, a scalar uint or ushort.
	bool renderTargetArrayIndex = false;
	bool viewportArrayIndex = false;
	bool primitiveCulled = false;

	// [[user(name)]]: the name Apple pairs a vertex output with a fragment input
	// by, in place of the field's own name.
	std::optional<std::string> userName;

	// [[id(n)]]: the member's id in an argument buffer, the key the host binds its resource by.
	std::optional<uint32_t> id;
};

struct StructField {
	Type type;
	std::string name;
	FieldAttributes attributes;
	// A member of an anonymous union: nonzero, the same for every member of one union. The members with the same
	// alternative follow one another like a struct's; each alternative starts at the union's offset.
	uint32_t unionId = 0;
	uint32_t alternative = 0;
	// alignas on the field (or, for a union member, on that member); 0 when none. It raises where the field
	// starts and the struct's alignment, not the stride of an array of it.
	uint32_t alignment = 0;
	// alignas on an anonymous struct inside an anonymous union: it aligns that alternative as a whole.
	uint32_t alternativeAlignment = 0;
	// alignas on the anonymous union this member belongs to.
	uint32_t unionAlignment = 0;
	// __attribute__((packed)) on the field: it starts at the next byte, or at its own alignas when it has one.
	bool isPacked = false;
};

// How the storage of a pixel data type (MSL 2.7, table 2.6) encodes its channels (8.7).
enum class PixelEncoding { Unorm, Snorm, Srgb, Rgb10a2, Rg11b10f, Rgb9e5 };

struct PixelFormat {
	const char* name;
	PixelEncoding encoding;
	uint32_t channels;
	// The width of one channel in storage; 0 where the channels share a uint.
	uint32_t bits;
	// The ALU types table 2.6 allows.
	bool takesHalf, takesFloat;
};

struct StructDecl;
const PixelFormat* findPixelFormat(std::string_view name);
// The struct a pixel type such as "rgba8unorm<half4>" is lowered as: one member holding the stored bits, so
// that layouts, copies, pointers and arrays are a struct's. Null for any other name.
const StructDecl* findPixelStruct(const std::string& name);
// "rgba8unorm<half4>".
std::string pixelTypeName(const PixelFormat& format, ScalarKind alu);

// What a lambda captures, in the order of the elements of the initialiser that creates it.
struct LambdaCapture {
	std::string name;
	bool byReference = false;
	// The captured variable's type where the parser knows it.
	std::optional<Type> declared;
	bool isInit = false; // [name = value]
	// Set by sema at the first construction. A hidden capture (a reference, a pointer, a texture or a sampler) is
	// a parameter of operator(); any other is a field, which "local" names in the body.
	bool hidden = false;
	std::optional<VariableDeclaration> local;
	// A hidden capture's parameter, for a generic lambda, whose instances' operator() each take it.
	std::optional<Parameter> parameter;
};

struct LambdaInfo {
	std::vector<LambdaCapture> captures;
	bool isMutable = false;
	bool resolved = false;
};

struct StructDecl {
	// Set for a pixel data type, with the scalar of its ALU type (half or float).
	const PixelFormat* pixel = nullptr;
	ScalarKind pixelScalar = ScalarKind::Void;
	// Set for the type of a lambda, whose fields and hidden parameters sema adds.
	std::shared_ptr<LambdaInfo> lambda;
	bool hasConstructors = false;
	// Its default constructor is "= default", has an empty body or is only declared: default construction runs nothing.
	bool trivialDefault = false;
	// Two default constructors: one with nothing to do, and one all of whose parameters have defaults.
	bool ambiguousDefault = false;
	std::string name;
	// The fields are flat: an anonymous union's members are the struct's own, laid out over one another (StructField).
	std::vector<StructField> fields;
	uint32_t unionCount = 0;
	// Declared with the union keyword: every field is a member of its one union.
	bool isUnion = false;
	// alignas on the struct itself; 0 when none.
	uint32_t alignment = 0;
	// __attribute__((packed)) on the struct: every field is placed as a packed field is.
	bool isPacked = false;
	// The class template this is an instance of and the arguments it was made with; empty for a plain
	// struct. A function template's parameter "Box<T>" deduces T from these.
	std::string classTemplate;
	std::vector<TemplateArgument> classArguments;
	// Set for interpolant<T, P> (MSL 2.18), which is a struct of one hidden uint naming a stage_in input: T, and
	// whether P is interpolation::no_perspective.
	std::optional<Type> interpolant;
	bool noPerspective = false;
};

// The struct behind the interpolant type of this name (as interpolantName spells it), or null for any other name.
const StructDecl* interpolantStruct(const std::string& name);
std::string interpolantName(const Type& value, bool noPerspective);
struct FunctionTemplate;

// A template parameter: a type, or an integer constant of the given type.
struct TemplateParameter {
	std::string name;
	bool isType = true;
	ScalarKind kind = ScalarKind::Int; // the type of a non-type parameter
	// "typename... Ts" or "int... Is", which only the last parameter of a function template is.
	bool isPack = false;
	// The tokens after "=" (ending in an end-of-file token), or none when it has no default.
	bool hasDefault = false;
	std::vector<Token> defaultTokens;
	// A function template's default given on another declaration than the kept one: that declaration, where
	// it is read, with the names it had there. defaultTokens is then empty.
	std::shared_ptr<FunctionTemplate> defaultFrom;
};

struct ClassTemplate;

// An instance of a class template that a function template's body names and no earlier code did. A
// function template's instance is read by a parser that cannot declare a struct, so it asks for the
// instance (NeedClassInstance); the file is then parsed again with the instance made where its class
// template and argument types are first all declared.
struct ClassInstanceSeed {
	std::string className;
	std::vector<TemplateArgument> arguments;
	// The instance's struct name, as a use spells it.
	std::string instance;
	// The instance is made once the file is read this far (the end of the function template that names it), so
	// that a specialization of the class template declared in between is found. Zero: as soon as it can be.
	size_t notBefore = 0;
};

struct StructMember;
using StructMembers = std::map<std::string, StructMember>;

// A function template, kept as tokens and the parser's name state where it was declared, so
// that each instantiation re-parses it with its arguments bound (see instantiateTemplate).
struct FunctionTemplate {
	Stage stage = Stage::None;
	// Qualified, as a call names it.
	std::string name;
	std::vector<TemplateParameter> parameters;
	// The declaration after the "template<...>" header, to the end of its body or ";", and an
	// end-of-file token.
	std::vector<Token> tokens;
	bool hasBody = false;
	// [[user_annotation("...")]] on an entry-point template, which its instantiations take.
	std::optional<std::string> userAnnotation;
	// The argument of an entry-point template's [[max_total_threads_per_threadgroup]], which may name a template
	// parameter, so an instantiation evaluates it. Ends in an end-of-file token; empty without the attribute.
	std::vector<Token> maxThreads;
	// The header and declarator as one string, without what a redeclaration may change: the names, the default
	// arguments, inline and a top-level const. Two declarations with the same one are one template; C++ takes
	// some more pairs for one.
	std::string signature;
	// Where each function parameter of tokens is, for a default argument of another declaration to be put
	// there: the index of the "=" of its own, or zero, and of the "," or ")" after it.
	struct ParameterSpan {
		std::string name;
		size_t assign = 0;
		size_t end = 0;
	};
	std::vector<ParameterSpan> parameterSpans;
	size_t line = 0;
	// Where the template is first declared, which is where a call can first use it, and where its
	// body is: they differ when a prototype comes first. The instances take the second, and
	// globalsBefore, as FunctionDecl does.
	size_t order = 0;
	size_t bodyOrder = 0;
	size_t globalsBefore = 0;
	// The parser's name state where the declaration ends is rebuilt, the first time an instance needs it,
	// by reading the file again up to endAt (copying it for every template is quadratic in the file).
	std::shared_ptr<const std::vector<Token>> file;
	size_t endAt = 0;
	mutable std::shared_ptr<const void> names;
	// The instances the file was parsed with, which the name state rebuilt at endAt has to make too.
	std::shared_ptr<const std::vector<ClassInstanceSeed>> seeds;
	// The copies of the file's functions for constant evaluation, shared by the parsers that read it again.
	std::shared_ptr<std::vector<std::shared_ptr<const struct FunctionDecl>>> functionCopies;

	// A member function template of a struct: its name (the struct's), the fields and member functions
	// the struct has (a bare name in the body means this.field or this.f(...)), and, for a member of a
	// class template's instance, that template and the arguments its parameters stand for. The name
	// state it is read in is the struct's end, kept in names.
	std::string memberOf;
	// A static member template has no object: it is called as S::f<...>(...) and its body reads no this.
	bool staticMember = false;
	bool constructorMember = false;
	std::vector<std::string> memberFieldOrder;
	std::map<std::string, Type> memberFields;
	std::map<std::string, bool> memberFunctions;
	std::shared_ptr<const ClassTemplate> ownerTemplate;
	std::vector<TemplateArgument> ownerArguments;
	// Holds the spelling the tokens of an instance's name point into.
	std::shared_ptr<const void> spellings;
	// With a parameter pack: the function parameter that is its pack, by position, when there is one. A call
	// is resolved against an expansion of the template for one pack size, which names the template it is of.
	std::optional<size_t> packAt;
	const FunctionTemplate* packOrigin = nullptr;
	// The member constants and types of every struct the file makes, which "T::name" in an instance reads.
	std::shared_ptr<StructMembers> members;
	// Set for a generic lambda's operator(), a member template of its closure: its captures, and the block
	// scopes it is written in, which an instance is read in.
	std::shared_ptr<LambdaInfo> lambda;
	std::shared_ptr<const void> lambdaBlocks;
	// In a class template, the names its definition saw, which an instance of the generic lambda keeps to.
	std::shared_ptr<const std::set<std::string>> lambdaDefinedNames;
	// Ordered as a member of the class template instance it was read in.
	bool instanceStamped = false;
};

// An explicit specialization of a function template, "template <> R f(...) { ... }" or "template <> R
// f<int>(...) { ... }": a template of no parameters, its tokens without the explicit arguments, which
// are kept apart. It is the body of the primary template's instance whose arguments it names, which
// sema works out from its signature (see resolveSpecializations).
struct ExplicitSpecialization {
	FunctionTemplate declaration;
	std::vector<TemplateArgument> given;
};

// What a class template and an alias template keep of their declaration: the tokens that are read again where the
// template is used, with the parameters bound to the arguments.
struct TemplateText {
	// Qualified, and the name as written.
	std::string name;
	std::string spelled;
	std::vector<std::string> namespacePath;
	std::vector<TemplateParameter> parameters;
	std::vector<Token> tokens;
	size_t line = 0;
	// The file-scope names declared above the template: a name its instances resolve to that is not here
	// was declared after it, which clang does not find from the definition.
	std::set<std::string> declaredBefore;
};

// An alias template: "template <...> using Name = type;", kept as the tokens of the type and an end-of-file token. A
// use that names it with arguments declares a typedef under the instance's name ("Name<float,4>"), the type read with
// the arguments bound.
struct AliasTemplate: TemplateText {};

// A class template: "template <...> struct Name { ... };" kept as tokens, from the "struct" keyword to the
// ";", and an end-of-file token. A use that names it with arguments has the tokens re-parsed in place with the
// arguments bound, which declares an ordinary struct under the instance's name ("Name<float,4>").
struct ClassTemplate: TemplateText {
	// False for a primary template that is only declared; an instance of it needs a specialization.
	bool defined = true;
	// Where the name is among the tokens: after "struct", and after an "alignas(...)" that follows it.
	size_t nameOffset = 1;
	// The __attribute__((aligned)) alignment its forward declarations gave, which an instance of the definition has.
	uint32_t inheritedAligned = 0;
	// A specialization (a ClassTemplate of its own, named as the primary is) says which arguments it is for: one
	// per parameter of the primary, each a concrete argument or a parameter of the specialization (patternParameter).
	// The primary lists its specializations as declared.
	std::vector<TemplateArgument> pattern;
	// Per argument: the index of the parameter of the specialization that is the argument, or -1 for a concrete one.
	std::vector<int> patternParameter;
	std::vector<std::shared_ptr<const ClassTemplate>> specializations;
	// What the member functions of every instance count as declared above: where the template is, since
	// a function written after it is not one a name in its body can find at the definition.
	size_t order = 0;
	size_t globalsBefore = 0;
	// How many using directives and declarations the template's namespaces hold where it is declared.
	size_t usingsBefore = 0;
	std::vector<std::string> aliasTargets;
	// Every identifier its tokens and defaults spell: a using declaration of any other name cannot change a read.
	std::set<std::string> mentioned;
	// How many using declarations of each such name exist, in every scope, where the template is declared.
	std::map<std::string, size_t> usingDeclarationsBefore;
};

// An instance of a class template over the type parameters of a function template ("Box<T>"), as the
// function's signature names it while those parameters are still to be deduced: the type is spelled
// "<Box<<T>>>" (a marker, as a bare "<T>" is), and this says what it stands for. A type argument is
// a marker itself, a concrete type, or another such instance.
struct DependentInstance {
	std::string classTemplate;
	std::vector<TemplateArgument> arguments;
};

struct FunctionDecl {
	Stage stage = Stage::None;
	Type returnType;
	std::string name;
	std::vector<Parameter> parameters;
	// Null for a prototype, which declares a helper function and defines nothing. Shared so that the parser of a
	// template's instance can evaluate a constexpr function.
	std::shared_ptr<Statement> body;
	size_t line = 0;

	// How many of the unit's globals the source declares above this function: the
	// ones its body can name.
	size_t globalsBefore = 0;

	// Where the declaration sits among the file's function declarations, entry
	// points and helpers alike, since a function can only be called from below its
	// first declaration.
	size_t order = 0;

	// The class template instances over a template parameter that the signature names, by the marker
	// spelling of their type; only a signature read to deduce has any.
	std::map<std::string, DependentInstance> dependentInstances;

	// Declared static, inline or constexpr (implicitly inline), or a member defined in its struct: internal to the
	// translation unit, so a Linkage object keeps it local instead of exporting it.
	bool isLocal = false;

	// A constructor lowered to a helper that returns the object, and how it was declared.
	bool isConstructor = false;
	bool isExplicit = false;
	bool isDeleted = false;
	// Declared constexpr: a call with constant arguments is a constant expression.
	bool isConstexpr = false;
	// Why the body cannot be lowered, reported when it is emitted: a helper that nothing calls may hold it.
	std::string refusedBody;

	// Declared to return a thread reference ("thread T& f(...)"). The call is lowered as a value of T: reading the
	// result reads the referred object as it is at the return, which nothing changes before the caller reads it.
	// A use as a place is refused.
	bool returnsReference = false;
	// The address space the returned reference names (returnType holds the value type without it).
	AddressSpace referenceSpace = AddressSpace::Thread;

	// [[early_fragment_tests]] on a fragment function: the depth and stencil tests run before the shader.
	bool earlyFragmentTests = false;

	// [[host_name("...")]] on a kernel, vertex or fragment function written out. name stays the source name,
	// which C++ lookup uses; an explicit instantiation is named by its host_name outright.
	std::optional<std::string> hostName;

	// [[user_annotation("...")]] on an entry point, for the reflection.
	std::optional<std::string> userAnnotation;

	// [[required_threads_per_threadgroup(x, y, z)]] on a kernel: its workgroup size, whatever the options say.
	std::optional<std::array<uint32_t, 3>> requiredThreads;
	uint32_t maxTotalThreadsPerThreadgroup = 0;
	uint32_t maxTotalThreadgroupsPerMeshGrid = 0;

	// [[patch(triangle|quad[, N])]] makes a vertex function a post-tessellation function.
	std::optional<PatchTopology> patchTopology;
	std::optional<uint32_t> patchControlPoints;

	// The name a host sees: the OpEntryPoint's and the reflection's.
	const std::string& apiName() const { return hostName ? *hostName : name; }
	// Why this entry point's struct-of-resources parameters could not be flattened; thrown only if it is emitted.
	std::string expansionError;

	// The operand of a "-> decltype(...)" trailing return type: the return type stays auto, and sema takes it
	// from this expression, read where the parameters are in scope.
	std::shared_ptr<const Expression> decltypeReturn;

	// The closures of the lambdas a function template's instance writes; see LambdaDecls.
	std::shared_ptr<struct LambdaDecls> lambdas;

	// A function that is not an entry point.
	bool isHelper() const { return stage == Stage::None; }
};

// A constructor that a copy of its own struct calls: S(const thread S&) and the like.
bool isCopyConstructor(const FunctionDecl& function);
// Refuses two parameters of one kind at one slot.
void checkUniqueResourceSlots(const FunctionDecl& decl);

// A template instance is read by a parser of its own, so the closure types of its lambdas and their operator()
// reach the unit through the instance: the emitter adds them when it commits the instance.
struct LambdaDecls {
	std::deque<StructDecl> structs;
	std::deque<FunctionDecl> helpers;
	std::deque<FunctionTemplate> templates;
};

// Two declarations of one function name take the same parameters: a redeclaration,
// not an overload.
bool sameParameterTypes(const FunctionDecl& a, const FunctionDecl& b);

// Whether a call with this many arguments (the object of a member call included) fits the parameters: the
// ones past the arguments all have a default visible at atOrder.
bool acceptsArgumentCount(const std::vector<Parameter>& parameters, size_t count, size_t atOrder = SIZE_MAX);

// A deep copy of an expression, for a default argument that every call site takes its own copy of.
ExpressionPtr cloneExpression(const Expression& expression);

// The parameter list spelled canonically, as "float3,thread const float&": declarations
// that sameParameterTypes calls the same spell it the same, whatever their spelling.
std::string parameterSignature(const Parameter& parameter);
std::string parameterSignature(const FunctionDecl& function);

struct TranslationUnit {
	// File-scope identifiers declared by this translation unit. Multi-unit compilation uses these to keep
	// private declarations from different source libraries separate.
	std::set<std::string> declaredNames;

	// A deque: a class template instance is added while a struct above it is still being read.
	std::deque<StructDecl> structs;
	std::vector<FunctionDecl> functions;

	// The file's helper functions, prototypes and definitions, in source order.
	// A deque: the operator() of a lambda in a template instance is added while the emitter holds others.
	std::deque<FunctionDecl> helpers;

	// The source spells device coherence, so the module uses the Vulkan memory model.
	bool deviceCoherence = false;

	// Tags of the scoped enums (enum class), and metal::component: their enumerators are named
	// only as Tag::name, and a value of one converts to nothing without a cast.
	std::set<std::string> scopedEnums;
	// Tags of the unscoped enums with a fixed underlying type ("enum E : uint"), which promote to it.
	std::set<std::string> fixedEnums;
	// Enumerators by enum tag, in declaration order, for structural signature matching between source units.
	std::map<std::string, std::vector<std::pair<std::string, int64_t>>> enumMembers;

	// Whether the file names a packed vector type anywhere. Without one no value is packed.
	bool namesPackedType = false;

	// Qualified names of the function templates the file declares.
	std::set<std::string> functionTemplates;
	// The qualified names of the inline namespaces, which argument-dependent lookup follows outward and inward.
	std::set<std::string> inlineNamespaces;

	// The function templates themselves, in declaration order. A template is lowered only where
	// a call instantiates it: instantiateTemplate re-parses its tokens with the arguments bound.
	std::deque<FunctionTemplate> templates;
	// Entry-point templates (kernel, vertex, fragment), instantiated by explicit instantiation
	// with [[host_name("...")]] rather than by call lookup.
	std::deque<FunctionTemplate> entryTemplates;

	// The explicit specializations of function templates, in declaration order.
	std::vector<ExplicitSpecialization> specializations;

	// File-scope declarations, in the order the source declares them. A
	// "constant" refers to the ones before it, so the order is the meaning.
	std::vector<VariableDeclaration> globals;

	// The number that names the lambdas of each template instance, by the instance's key: the same in every
	// emitter run over this unit, so a closure the first one added is found again.
	std::map<std::string, size_t> lambdaScopes;

	// MSL entry points, keyed by function name.
	const FunctionDecl* findFunction(const std::string& name) const;
	const StructDecl* findStruct(const std::string& name) const;
	// Whether a value of the named struct is or contains an interpolant.
	bool holdsInterpolant(const std::string& name, int depth = 0) const;
	// Whether default construction of a struct with constructors runs nothing, in it and in its members: its
	// storage needs no constructor call, and S() and S{} are its zero value.
	bool defaultConstructsTrivially(const StructDecl& decl) const;
	// Whether default-initialising an object of this type runs a constructor somewhere inside it.
	bool runsConstructor(const Type& type) const;
	// Whether both functions are members of instances of one class template, which call each other in any order.
	bool sameClassTemplate(const std::string& caller, const std::string& callee) const;
};

}
