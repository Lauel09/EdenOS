#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "layout.h"
#include "lexer.h"
#include "parser.h"
#include "sema.h"

namespace mslc {

using spirv::Id;
using spirv::InvalidId;

struct ScalarMapping {
	bool supported;
	bool isFloat;
	uint32_t width;
};

ScalarMapping mappingFor(ScalarKind kind);
bool isSignedInteger(ScalarKind kind);
std::optional<ScalarKind> integerKind(uint32_t bits, bool isSigned);
std::optional<spirv::CapabilityValue> capabilityFor(ScalarMapping mapping);
bool isFloatKind(ScalarKind kind);
uint32_t halfBitsOf(double value);
uint32_t bfloatBitsOf(double value);
double bfloatValueOf(uint32_t bits);
bool isRefusedBFloatConversion(ScalarKind from, ScalarKind to);
ScalarKind commonFloatKind(ScalarKind left, ScalarKind right);
double halfValueOf(uint32_t bits);
bool isIntegerKind(ScalarKind kind);
uint64_t normalizeInteger(ScalarKind kind, uint64_t bits);
ScalarKind promotedKind(ScalarKind kind);
ScalarKind commonIntegerKind(ScalarKind left, ScalarKind right);
double roundedToKind(ScalarKind kind, double value);
double integerAsKind(ScalarKind kind, ScalarKind from, uint64_t integer);
bool isComparisonOperator(BinaryOperator op);
bool isStep(UnaryOperator op);
const char* binaryOperatorSpelling(BinaryOperator op);
uint16_t arithmeticOpcode(BinaryOperator op, bool isFloat, bool isSigned);
uint16_t comparisonOpcode(BinaryOperator op, bool isFloat, bool isSigned);
bool sameResourceType(const Type& have, const Type& want);

enum class MathShape {
	Componentwise,
	Saturate,
	Vector,
	VectorToScalar,
	Dot,
	Fwidth,
	Dfdx,
	Dfdy,
	Refract,
	Cross,
	RoundHalfAway,
	SignExact,
	FloatRemainder,
	// A second operand that is an exponent or an out parameter, not a value of the first's type;
	// these are emitted by emitExponentBuiltin.
	Ldexp,
	Frexp,
	Modf,
	Sincos,
	Classify,
	// ilogb returns an int vector; divide is a plain OpFDiv.
	Ilogb,
	Divide,
	// No GLSL.std.450 instruction: lowered by emitNextAfter.
	NextAfter,
	// dot(x, x) and dot(x - y, x - y), on vectors only.
	LengthSquared,
	DistanceSquared,
	// No GLSL.std.450 instruction: lowered from others by emitComposedMath.
	Log10,
	Exp10,
	TanPi,
	SinPi,
	CosPi,
	Copysign,
	Fdim,
	// Where Apple's answer differs from GLSL.std.450's at zeros, infinities, NaNs and negative bases.
	Fract,
	Atan2,
	Pow,
	Powr,
	Sinh,
	Cosh,
	Min3,
	Max3,
	Median3,
	// Integer only: the shapes below have no float form.
	AbsDiff,
	AddSat,
	SubSat,
	Ctz,
	Mul24,
	Mad24,
	Popcount,
	Clz,
	ReverseBits,
	ExtractBits,
	InsertBits,
	Hadd,
	Rhadd,
	Mulhi,
	Madhi,
	Madsat,
	Rotate,
};

inline bool isComposedMathShape(MathShape shape) {
	return shape >= MathShape::Log10 && shape <= MathShape::Cosh;
}

// The shapes from Min3 on are lowered by emitIntegerBuiltin; keep them last in MathShape.
inline bool isIntegerBuiltinShape(MathShape shape) {
	return shape >= MathShape::Min3;
}

inline bool isIntegerOnlyShape(MathShape shape) {
	return shape >= MathShape::AbsDiff;
}

inline bool isOutParameterShape(MathShape shape) {
	return shape == MathShape::Ldexp || shape == MathShape::Frexp || shape == MathShape::Modf
		|| shape == MathShape::Sincos;
}

// A shape that takes vectors only (Metal declares no scalar overload).
inline bool takesVectorsOnly(MathShape shape) {
	return shape == MathShape::VectorToScalar || shape == MathShape::Vector || shape == MathShape::Dot
		|| shape == MathShape::Refract || shape == MathShape::Cross || shape == MathShape::LengthSquared
		|| shape == MathShape::DistanceSquared;
}

// A shape that answers the scalar the vector's components are.
inline bool returnsComponent(MathShape shape) {
	return shape == MathShape::VectorToScalar || shape == MathShape::Dot || shape == MathShape::LengthSquared
		|| shape == MathShape::DistanceSquared;
}

constexpr uint32_t kNoInstruction = 0;
// An unsigned form that is the operand itself (abs of an unsigned integer).
constexpr uint32_t kIdentityInstruction = 0xFFFFFFFFu;

struct MathBuiltin {
	const char* name;
	size_t arity;
	MathShape shape;
	uint32_t floatInstruction;
	uint32_t signedInstruction;
	uint32_t unsignedInstruction;
	bool inFastPrecise = true;
};

enum class PackEncoding { Unorm, Snorm, Srgb };

struct PackBuiltin {
	const char* name;
	bool pack;
	PackEncoding encoding;
	uint32_t count;
	uint32_t bits;
	ScalarKind floatKind;
};

// The packed formats whose fields differ in width: unorm10a2 and snorm10a2 (10, 10, 10, 2 bits in a uint) and
// unorm565 (5, 6, 5 bits in a ushort). The first component is in the lowest bits.
struct FieldPackBuiltin {
	const char* name;
	bool pack;
	PackEncoding encoding;
	uint32_t count;
	uint32_t bits[4];
	ScalarKind floatKind;
};

const PackBuiltin* findPackBuiltin(const std::string& name);
const FieldPackBuiltin* findFieldPackBuiltin(const std::string& name);
// The builtins a helper of the same name may coexist with: Apple reports ambiguity only for a call both
// match, which isStdlibSignature decides at the call, so the name alone is no reason to refuse the helper.
bool isSignatureCheckedBuiltin(const std::string& name);
bool isVoidCast(const Expression& expression);
bool isVoidValued(const Expression& expression);
const MathBuiltin* findMathBuiltin(const std::string& name);
std::optional<MathBuiltin> findScopedMathBuiltin(const std::string& callee);

struct StdlibOperand {
	ScalarKind scalar;
	uint32_t width;
	bool operator==(const StdlibOperand& other) const { return scalar == other.scalar && width == other.width; }
};

std::optional<StdlibOperand> stdlibOperand(const Parameter& parameter);
bool isStdlibSignature(const std::string& name, const std::vector<std::optional<StdlibOperand>>& operands);

// What a refusal of an enum without a cast advises: nothing for mem_flags, whose casts are refused too.
inline std::string withoutCast(const std::string& enumName) {
	return enumName == kMemFlagsType ? "" : " without a cast";
}

class StageError: public CompileError {
public:
	using CompileError::CompileError;
};

constexpr uint32_t kFunctionControlNone = spirv::FunctionControl::None;
constexpr uint32_t kLinkageImport = 1;
constexpr uint32_t kLinkageExport = 0;
constexpr uint32_t kSelectionControlNone = spirv::SelectionControl::None;
constexpr uint32_t kLoopControlNone = spirv::LoopControl::None;
constexpr uint32_t kImageOperandsLod = 0x2;
constexpr uint32_t kImageOperandsOffset = 0x10;
constexpr uint32_t kGridSizeSpecializationID = 0x40000;
// The SpecId of the sample count get_num_samples() reads. Vulkan gives a fragment shader no builtin for the
// sample count of what it renders to, so it is a spec constant the host sets from the pipeline's sample
// count, past the grid size's three.
constexpr uint32_t kNumSamplesSpecializationID = 0x40003;

constexpr uint32_t kFunctionConstantSpecializationID = 0x10000;
constexpr uint32_t kFunctionConstantDefinedSpecializationID = 0x20000;
// A vector function constant is one specialization constant per component: component c of index n takes
// this + 4n + c.
constexpr uint32_t kFunctionConstantVectorSpecializationID = 0x100000;

// Refuses to lay out a struct with a texture or sampler member, which has no memory layout (such a struct is
// lowered only as an argument buffer or struct-of-resources parameter, argument_buffers.cpp), or with a member
// bound by [[buffer]], [[texture]] or [[sampler]].
void requireNoResourceMembers(const StructDecl& decl);
bool isArgumentBufferStruct(const TranslationUnit& unit, const StructDecl& decl);
// Whether "decl" or a struct it holds by value has a member of one of these sorts.
constexpr unsigned kHoldsDescriptors = 1;
constexpr unsigned kHoldsPointers = 2;
constexpr unsigned kHoldsIds = 4;
bool structHolds(const TranslationUnit& unit, const StructDecl& decl, unsigned what);
// Whether "decl" is a member, at any depth by value, of an argument buffer struct.
bool nestedInArgumentBuffer(const TranslationUnit& unit, const StructDecl& decl);
const StructDecl* argumentReferenceStruct(const TranslationUnit& unit, const Parameter& parameter);
std::string placePath(const Expression& expression);
void collectIdentifiers(const Expression& expression, std::set<std::string>& names, bool includeFileScope = true);
void collectIdentifiers(const Statement& statement, std::set<std::string>& names, bool includeFileScope = true);
bool usedOutsideCast(const Statement& statement, const std::string& name);
// Called wherever a function's body is emitted, inlined or not.
void requireLowerableBody(const FunctionDecl& definition);
const Expression& writtenRoot(const Expression& target);
std::string unqualifiedName(const std::string& name);
using ReferenceSlots = std::set<std::pair<std::string, size_t>>;
void collectWritten(const Expression& expression, const ReferenceSlots& references, std::set<std::string>& names);
void collectWritten(const Statement& statement, const ReferenceSlots& references, std::set<std::string>& names);
bool callsFunction(const Expression& expression, const std::function<bool(const std::string&)>& wanted);
bool callsFunction(const Statement& statement, const std::function<bool(const std::string&)>& wanted);
// What <metal_simdgroup_matrix> calls around a load and a store (see emitBarrierCall).
constexpr char kSimdgroupMatrixBarrier[] = "__mslc_simdgroup_matrix_barrier";
bool isBarrier(std::string_view name);
bool callsBarrier(const Expression& expression);
bool callsBarrier(const Statement& statement);
using ScopeStack = std::vector<std::set<std::string>>;
void collectUnshadowed(const Expression* expression, const ScopeStack& scopes, std::set<std::string>& names);
void collectUnshadowed(const Statement* statement, ScopeStack& scopes, std::set<std::string>& names);

struct FoldedConstant {
	bool isComposite = false;
	Id type = InvalidId;
	std::vector<Id> parts;
	uint32_t matrixColumns = 0;
	uint32_t matrixRows = 0;
	std::vector<double> elements;

	ScalarKind scalar = ScalarKind::Void;
	double number = 0.0;
	uint64_t integer = 0;
	bool boolean = false;
};

struct Binding {
	Id id = InvalidId;
	// A resource ID loaded from argument-buffer memory, before an operation chooses its resource-heap view.
	Id resourceHandle = InvalidId;
	// The Metal texture index of an entry point texture parameter, for the per-draw texture flags.
	bool hasMetalIndex = false;
	uint32_t metalIndex = 0;
	// An element of a texture array picked at run time: a uint to add to metalIndex, which is the array's first.
	spirv::Id metalIndexOffset = InvalidId;
	// A helper's texture parameter, and what a helper derives from it: its key in TextureFlagNeeds.
	std::string textureParameter;
	// metalIndexOffset is that parameter's Metal index, which may be one no texture has (kNoMetalIndex).
	bool metalIndexPassed = false;
	// The index is a function constant's, so no Metal index is known here and the per-draw flags, which are found
	// by it, are out of reach: hasMetalIndex stays false.
	bool indexFromConstant = false;
	bool isPointer = false;
	spirv::Id pointeeType = InvalidId;
	spirv::Id bufferPointeeType = InvalidId;
	uint32_t memberIndex = 0;
	// The alignas the local was declared with, 0 when none: what alignof of its name reads.
	uint32_t alignment = 0;
	// An auto local that may be a packed vector, which its value does not say: sizeof and alignof of it are refused.
	bool packedUnknown = false;
	spirv::StorageClassValue storageClass = spirv::StorageClass::Function;
	const StructDecl* structType = nullptr;
	Type pointeeMsl;
	uint32_t leadingLanes = 0;
	// A builtin Vulkan makes an array of one element (SampleMask): the value is element 0.
	bool firstArrayElement = false;
	bool isBuffer = false;
	bool readOnly = false;
	bool isAddress = false;
	// A reference to a struct that is an unaligned member of a packed one: its members are bytes.
	bool allBytesStruct = false;
	bool imageblock = false;


	// "this" of an inlined operator[] bound to an element or a member: id points inside a variable.
	bool isElement = false;
	bool ownAddress = false;
	// True for a helper's device or constant pointer parameter bound as a pointer
	// to one element (the argument's element, or element 0 of the buffer it
	// named): indexing steps with a byte-exact element step, and a bare use is a
	// pointer value, which is refused.
	bool elementPointer = false;
	// An elementPointer that is a local: id is a Function variable holding the pointer, which
	// can be assigned, stepped and compared; the pointer is loaded at each use.
	bool pointerVariable = false;
	bool pointerConst = false;
	// A thread or threadgroup pointer local: no variable holds it. It names the array binding it points into
	// and the int variable holding its element offset, and each use is rewritten into an access on them.
	std::string pointerBase;
	std::string pointerOffset;
	// A reference to a device or threadgroup atomic: bound as the pointer to it, so &name is that pointer.
	bool atomicReference = false;
	bool constantValue = false;
	bool unnormalizedSampler = false;
	// The N of a buffer parameter written "T (&a)[N]".
	uint32_t referencedLength = 0;
	// A reference to an array<T, N> in device or constant memory: the address of the array, laid out.
	bool isBufferArrayReference() const {
		return isAddress && isPointer && storageClass == spirv::StorageClass::PhysicalStorageBuffer
			&& pointeeMsl.isStdArray && pointeeMsl.arrayLength && !pointeeMsl.isPointer;
	}
	// A helper's pointer parameter, bound like the caller's array but a pointer all the same.
	bool pointerParameter = false;
	// The elements a "T (&a)[N]" parameter sees in this binding: N of such a parameter or an array's length. 0 for
	// a pointer, for metal::array, which is a class, and for a kernel's [[threadgroup(n)]] argument.
	uint32_t arrayElements() const {
		if (referencedLength) {
			return referencedLength;
		}
		const uint32_t length = pointeeMsl.arrayLength.value_or(0);
		return pointerParameter || !pointerBase.empty() || pointeeMsl.isStdArray || length == UINT32_MAX ? 0 : length;
	}
	// The bias(b) of a constexpr sampler, added to each sample that takes its level from derivatives.
	float samplerBias = 0.0f;
	// A texture or sampler named through a pointer ("thread texture2d<float>* p = &t;"): the name is the
	// descriptor's address, so *p and p-> reach it.
	bool resourcePointer = false;
	// An array of textures or samplers (an argument buffer's array<T, N>): the variable is the whole array, of
	// this many elements, and only an index reaches one.
	uint32_t resourceArrayLength = 0;
	// A constexpr sampler, at file scope or local: a const object, so a pointer or reference that is not to
	// const does not bind it (Apple: no matching function, or "cannot initialize ... with ... const").
	bool embeddedSampler = false;
	// A struct of texture and sampler pointers (a resource struct, such as ANGLE's TextureEnv): not a value but a
	// set of names for descriptors, resolved while compiling as a texture local is. resourceFields maps each
	// assigned field to the descriptor it names, or to the binding of a nested resource struct.
	const StructDecl* resourceStruct = nullptr;
	std::shared_ptr<std::map<std::string, Binding>> resourceFields;
	// The control depth the local was declared at: a field is assigned there only, so that no descriptor is
	// chosen at run time.
	uint32_t resourceDepth = 0;
	// A helper's parameter: its fields are the caller's, and are not assigned in the helper.
	bool resourceParameter = false;
	// A texture or sampler parameter of a helper: an OpFunctionParameter, which no other function can name.
	bool functionResource = false;
	// A storage texture declared R32ui or R32i, as one an atomic reaches has to be.
	bool atomicImage = false;
	// The entry point's or helper's parameter the image comes from, under which its need for that format is
	// recorded (imageFormatKey). Empty where the format cannot be chosen.
	std::string formatKey;
	std::optional<FoldedConstant> folded;
};

struct EmbeddedSampler {
	SamplerState state;
	Id variable = InvalidId;
};

class BindingScope {
public:
	explicit BindingScope(std::map<std::string, Binding>& bindings)
		: _bindings(bindings), _saved(bindings) {}
	~BindingScope() { _bindings = std::move(_saved); }
	BindingScope(const BindingScope&) = delete;
	BindingScope& operator=(const BindingScope&) = delete;

private:
	std::map<std::string, Binding>& _bindings;
	std::map<std::string, Binding> _saved;
};

class FileScopeView {
public:
	using Stack = std::vector<FileScopeView*>;
	explicit FileScopeView(Stack& views) : _views(views) {}
	FileScopeView(std::map<std::string, Binding>& bindings, Stack& views, const std::string& name,
		const Binding* array)
		: _bindings(&bindings), _views(views), _name(name), _hasArray(array != nullptr) {
		_local = bindings.extract(name);
		if (array) {
			bindings.emplace(name, *array);
		}
		_engaged = true;
		views.push_back(this);
	}
	FileScopeView(Stack& views, bool suspend) : _views(views) {
		if (!suspend) { return; }
		for (auto view = views.rbegin(); view != views.rend(); ++view) {
			if ((*view)->_hiding) {
				(*view)->release();
				_released.push_back(*view);
			}
		}
	}
	~FileScopeView() {
		if (_engaged) {
			release();
			_views.pop_back();
		}
		for (auto view = _released.rbegin(); view != _released.rend(); ++view) {
			(*view)->acquire();
		}
	}
	FileScopeView(const FileScopeView&) = delete;
	FileScopeView& operator=(const FileScopeView&) = delete;

private:
	void release() {
		if (!_hiding) { return; }
		if (_hasArray) { _file = _bindings->extract(_name); }
		if (!_local.empty()) { _bindings->insert(std::move(_local)); }
		_hiding = false;
	}
	void acquire() {
		_local = _bindings->extract(_name);
		if (_hasArray) { _bindings->insert(std::move(_file)); }
		_hiding = true;
	}

	std::map<std::string, Binding>* _bindings = nullptr;
	Stack& _views;
	std::vector<FileScopeView*> _released;
	std::map<std::string, Binding>::node_type _local;
	std::map<std::string, Binding>::node_type _file;
	std::string _name;
	bool _hasArray = false;
	bool _engaged = false;
	bool _hiding = true;

public:
	bool hides(const std::string& name) const { return _engaged && _hiding && _name == name; }
	bool hiding() const { return _engaged && _hiding; }
};

struct ConstantBinding {
	Id id = InvalidId;
	const StructDecl* structType = nullptr;
};

FoldedConstant convertConstant(FoldedConstant constant, ScalarKind to);
// The type two arithmetic operands, or two arms of a conditional of different types, meet in.
ScalarKind arithmeticKind(ScalarKind left, ScalarKind right);
// The scalar arithmetic of constant folding, shared with the parser's constexpr evaluator. Each sets domainError
// for an operation no constant expression holds, and throws for one it cannot fold.
FoldedConstant foldScalarConversion(FoldedConstant folded, ScalarKind to, bool& domainError);
FoldedConstant foldScalarUnary(UnaryOperator op, FoldedConstant operand, bool& domainError);
FoldedConstant foldScalarBinary(BinaryOperator op, FoldedConstant left, FoldedConstant right, bool& domainError);
const char* cxxTypeName(ScalarKind kind);
std::string integerText(const FoldedConstant& constant);
void requireNotNarrowing(const FoldedConstant& constant, ScalarKind to);
bool fitsInKind(const FoldedConstant& constant, ScalarKind to);

struct StageVariable {
	Id variable = InvalidId;
	Id interfaceType = InvalidId;
	Id valueType = InvalidId;
	std::optional<uint32_t> attachment;
	// Vulkan's SampleMask is an array of one uint, and the value is its element.
	bool arrayOfOne = false;
	ScalarKind sampled = ScalarKind::Float;
	std::string name;
	// For an interpolant member of [[stage_in]], the SPIR-V type of its handle: the variable is not loaded.
	Id interpolantType = InvalidId;
	uint32_t barycentricWidth = 0;
	// A Vulkan builtin may carry more vector lanes than the Metal parameter reads.
	uint32_t leadingLanes = 0;
};

void collectCalls(const Expression& expression, std::vector<const Expression*>& out);
void collectCalls(const VariableDeclaration& declaration, std::vector<const Expression*>& out);
void collectCalls(const Statement& statement, std::vector<const Expression*>& out);

constexpr std::string_view stdlibPrefix = "metal::";
std::set<std::string> overloadedNames(const TranslationUnit& unit);
std::string helperKey(const FunctionDecl& helper, const std::set<std::string>& overloaded);

// The pixel ranks are a user-defined conversion (a pixel data type to its ALU type), ordered by what follows it.
enum ConversionRank : int { kExact, kPromotion, kWiderPromotion, kConversion, kSplat, kPixelExact, kPixelConversion,
	kNoConversion };

void validateHelpers(const TranslationUnit& unit, bool allowImports);

enum class SizeComponent : uint32_t { Width = 0, Height = 1, Depth = 2, ArraySize = 2 };

bool mentionsName(const Expression* expression, const std::string& name);
bool mentionsName(const Statement* statement, const std::string& name);

constexpr const char* kDereferenceOperand = "the operand of unary '*' has to be a pointer "
	"parameter; a dereference of an element, a call or other expression is not supported";
std::string notAPointer(const std::string& name);
std::optional<int64_t> literalIndex(const Expression& expression);
size_t fieldIndexOf(const StructDecl& decl, const std::string& member, std::string& outDeclName);

struct AccessStep {
	bool isIndex = false;
	bool isDereference = false;
	bool isArrow = false;
	const Expression* index = nullptr;
	std::string memberName;
};

// resolveTail names the root of a chain that starts at an expression rather than a name, as (p - 1)->m does.
const Expression* accessChain(const Expression& expression, std::string& outName,
	std::vector<AccessStep>& outSteps,
	const std::function<const Expression*(const Expression&)>& resolveTail = nullptr);
std::vector<uint32_t> swizzleLanes(const std::string& name);
void requireLanesWithin(const std::string& name, const std::vector<uint32_t>& lanes, uint32_t width);

class ControlDepthScope {
public:
	explicit ControlDepthScope(uint32_t& depth): _depth(depth) {
		constexpr uint32_t kMaxControlDepth = 1000;
		if (_depth >= kMaxControlDepth) {
			throw CompileError("control flow is nested more than "
				+ std::to_string(kMaxControlDepth) + " deep");
		}
		++_depth;
	}
	~ControlDepthScope() { --_depth; }
	ControlDepthScope(const ControlDepthScope&) = delete;
	ControlDepthScope& operator=(const ControlDepthScope&) = delete;

private:
	uint32_t& _depth;
};

bool containsBranchingOperator(const Expression& expression);
bool isAtomicFunction(const std::string& name);
bool isSimdFunction(const std::string& name);
// "metal::simd_vote" or "metal::quad_vote" for the four functions that return one, else "".
std::string simdVoteTypeOf(const std::string& name);
inline bool isVoteType(const Type& type) {
	return type.enumName == "metal::simd_vote" || type.enumName == "metal::quad_vote";
}
std::string builtinCalleeName(const std::string& name);
bool isAsTypeCall(const Expression& call);
std::string templateMarker(const TemplateParameter& parameter);
bool isTemplateMarker(const Type& type);
std::string templateArgumentName(const TemplateArgument& argument);
bool fitsTemplateConstant(ScalarKind kind, int64_t value);
bool sameValueType(const Type& a, const Type& b);
bool dependsOnParameter(const Expression& expression);
void rejectPlaceThroughConditional(const Expression& target, const char* what);
bool sameArrayType(const Type& expected, const Type& got);
void requireArrayElementMatch(const Type& expected, const Expression& expression);
std::string lodNumber(float value);
bool isArrayKind(ResourceKind kind);
bool isCubeKind(ResourceKind kind);
bool isOneDimensional(ResourceKind kind);
uint32_t textureCoordinateWidth(ResourceKind kind);
void requireStorageLevelZero(const Expression& lod, const std::string& callName, TextureAccess access);
void requireTexture1DLevelZero(const Expression& lod, const std::string& callName);
size_t layerArguments(ResourceKind kind);
uint32_t storageCoordinateWidth(ResourceKind kind);
uint32_t textureSizeWidth(ResourceKind kind);
bool literalInteger(const Expression& expression, int32_t& value);
Type boundArray(const Type& parameter, uint32_t length);
std::vector<std::optional<uint32_t>> stageLocations(const StructDecl& decl);
std::string stageFieldTypeName(Type type);
const char* builtinName(ParameterAttributes::Builtin builtin);
// The attachment a field of a returned fragment struct writes: its [[color(n)]], or 0 for the struct's only
// colour field, where the attribute is optional (MSL 5.2.3.5). Nothing for any other field.
std::optional<uint32_t> fragmentColorIndex(const StructDecl& decl, const StructField& field);

} // namespace mslc
