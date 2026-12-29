#pragma once

#include "sema/internal.h"

namespace mslc {

// The helper texture parameters whose body, or a helper it hands them to, reads the texture's flags, by
// textureParameterKey; true when is_null_texture is among the reads. Each such parameter comes with the texture's
// Metal index. It is known only once the bodies are emitted, so emitModule emits again until none is new; one
// emission reads what the earlier ones found and records its own apart, so all it types and declares agrees.
// The same map carries the textures whose image needs the format of an atomic, under "atomic " keys.
using TextureFlagNeeds = std::map<std::string, bool>;

class Emitter {
	spirv::Builder& _builder;
	const TranslationUnit& _unit;
	// The module's entry points, in declaration order. Several of them is
	// ordinary: Metal compiles a whole file, so one source carrying a vertex
	// and a fragment function is one module with two entry points.
	const std::vector<const FunctionDecl*>& _entryPoints;
	// The one being emitted. Everything stage-dependent reads it, so a second
	// entry point in another stage gets its own set and its own execution
	// modes without any of them being passed down.
	const FunctionDecl* _entryPoint = nullptr;
	// Stands in for the entry point while a library's helpers are emitted: no
	// stage, so a helper that needs one (fwidth, a barrier) is refused.
	FunctionDecl _libraryScope;
	const ModuleOptions& _options;
	TypeTable& _types;
	const TextureFlagNeeds& _textureFlagNeeds;
	TextureFlagNeeds& _foundTextureFlagNeeds;

	std::map<std::string, Binding> _bindings;
	// The names of the pointer values a pointer-valued expression such as (p - 1) was bound to in the
	// statement being emitted, so a chain that is walked more than once evaluates it once.
	// The address the last assignment stored to, which is where an assignment used as a value reads it back.
	Id _storedAddress = InvalidId;
	std::deque<Expression> _pointerTemps;
	std::map<const Expression*, const Expression*> _pointerTempOf;
	// The pointee a C-style pointer cast names, as a binding, keyed by the cast expression.
	std::map<const Expression*, Binding> _castRoots;
	std::map<const Expression*, const Expression*> _arrowIndexed;
	const Expression* vectorArrowAsIndex(const Expression& expression);
	const Expression& decayed(const Expression& expression);
	std::map<const Expression*, const Expression*> _decayed;
	const Expression* arrowMemberCall(const Expression& call);
	// Thread and threadgroup pointer locals (array_pointers.cpp): how many are declared, and the rewritten
	// expressions that replace each use of one.
	struct ArrayPointerValue {
		std::string base;
		ExpressionPtr offset;
		bool readOnly = false;
	};
	uint32_t _arrayPointerLocals = 0;
	std::deque<ExpressionPtr> _loweredPointerExpressions;
	bool isPointerBaseArray(const Binding& binding) const;
	bool isSingleVariable(const Binding& binding) const;
	[[noreturn]] void rejectSinglePointerStep(const std::string& name);
	void bindPointer(const std::string& name, const std::string& base, const Type& element, Id offset,
		bool readOnly, bool pointerConst);
	// &r of a reference to an atomic is the pointer r is bound as.
	const Expression& withoutReference(const Expression& expression) const;
	// The pointer to the atomic a place names, which a reference to it binds.
	const Expression& atomicPointerTo(const Expression& place);
	const Binding* arrayPointerBinding(const Expression& expression) const;
	bool mentionsArrayPointer(const Expression& expression);
	bool keepsPointerArgument(const Expression& call, const Expression& argument);
	std::optional<ArrayPointerValue> arrayPointerValue(const Expression& expression, bool allowArray);
	void requireSamePointerBase(const ArrayPointerValue& first, const ArrayPointerValue& second,
		const std::string& what);
	void requireStorableThroughPointer(const Expression& target);
	ExpressionPtr rewriteArrayPointers(const Expression& expression, bool discarded);
	// A thread or threadgroup pointer as a condition: true, after its side effects. Null for anything else.
	ExpressionPtr arrayPointerTruth(const Expression& expression);
	ExpressionPtr rewriteCondition(const Expression& expression);
	ExpressionPtr integerStep(const Expression& operand);
	const Expression* lowerArrayPointers(const Expression& expression, bool discarded = false);
	void declareArrayPointerLocal(const VariableDeclaration& declaration, const Type& declared);
	// File-scope constants, keyed by name. Separate from _bindings because a
	// constant belongs to the module rather than to the entry point, and an
	// entry point's own names are looked up first.
	std::map<std::string, ConstantBinding> _constants;
	// The file-scope function constants, keyed by name. Their specialization constants are declared when
	// the source first reads them, so a constant nothing reads asks for no capability its type needs.
	struct FunctionConstant {
		const VariableDeclaration* declaration = nullptr;
		Id value = InvalidId;
		Id defined = InvalidId;
	};
	std::map<std::string, FunctionConstant> _functionConstants;
	// "constant bool b = is_function_constant_defined(c);": b, and the c it stands for.
	std::map<std::string, std::string> _functionConstantDefinedAliases;
	// A file-scope constant whose initialiser reads a function constant, as "constant bool b = n > 0;" with n
	// one: a specialization constant computed from those (OpSpecConstantOp), declared where it is first read,
	// or with computed, a float, half or vector evaluated at run time by each function that reads it, with
	// value unused.
	// reads is every function constant under it, through other such constants too, for the reflection.
	struct DerivedFunctionConstant {
		const VariableDeclaration* declaration = nullptr;
		Id value = InvalidId;
		bool emitting = false;
		bool computed = false;
		std::set<std::string> reads;
	};
	std::map<std::string, DerivedFunctionConstant> _derivedFunctionConstants;
	// The computed constants the function being emitted reads, evaluated once ahead of its body: code is what
	// evaluates them, in the order one needs another, first its block and last the one the code ends in.
	struct Prologue {
		std::vector<spirv::Instruction> code;
		std::map<std::string, Id> values;
		Id first = InvalidId;
		Id last = InvalidId;
	};
	Prologue _prologue;
	// An integer division or remainder is being emitted into a prologue, where no condition of the source guards it.
	bool _computingConstant = false;
	// The calls emitted so far whose function returns a reference, which is lowered as a value.
	std::set<const Expression*> _referenceCalls;
	// The function constants each function reads in the code emitted for it, and the functions each calls:
	// an entry point's reflection lists the constants of every function it reaches. A helper is emitted once
	// for the entry points that share it, so what it reads is kept with it rather than with an entry point.
	std::map<const FunctionDecl*, std::set<std::string>> _functionConstantReads;
	// Function constants tested with is_function_constant_defined; those are not required by the entry point.
	std::map<const FunctionDecl*, std::set<std::string>> _functionConstantDefinedReads;
	std::map<const FunctionDecl*, std::set<const FunctionDecl*>> _functionCallees;
	// The functions whose emitted code calls get_num_samples() in a fragment stage, kept the same way.
	std::set<const FunctionDecl*> _numSamplesReaders;
	// The file-scope samplers, by name, and the ones the entry point being
	// emitted names, which are looked up after its own parameters and locals.
	std::map<std::string, const VariableDeclaration*> _fileScopeSamplers;
	std::map<std::string, Binding> _fileScopeSamplerBindings;
	// The functions that name a file-scope sampler, or call one that does. Each entry point
	// that reaches one gets its own copy, since the sampler is that entry point's variable.
	std::set<const FunctionDecl*> _samplerDependent;
	// What each constant folded to, so a later constant referring to this one
	// needs the value rather than a reference to a constant.
	std::map<std::string, FoldedConstant> _folded;
	std::map<Id, FoldedConstant> _localFolded;
	// The components of the int vector constants, by the constant's id or the const local's variable id.
	std::map<Id, std::vector<int32_t>> _intVectors;
	// Set when a fold meets an operation a constant expression may not contain:
	// a signed overflow, a division by zero, a shift by a bad count, a NaN. The
	// value is still computed, since only a constexpr needs it to be an error.
	bool _foldDomainError = false;
	std::map<spirv::Id, const StructDecl*> _structByValue;
	// The pointee of every buffer parameter, in declaration order, which is
	// what the binding-0 block is built from once the loop is done.
	std::vector<Id> _bufferMembers;
	// The bool or bool vector type of a member that holds one by reference.
	std::map<uint32_t, Id> _bufferBoolTypes;
	// The matrix type of a member that holds one by reference, wrapped in a struct.
	std::map<uint32_t, Id> _bufferMatrixTypes;
	// The members that hold a packed vector by reference.
	std::set<uint32_t> _bufferPackedMembers;
	// The binding-0 block, and the loaded buffer pointer for each member.
	TypeTable::AddressBlock _addressBlock;
	// The push constant block of per-draw texture flags and storage mip counts (texture_flags.cpp).
	struct TextureFlags {
		Id variable = InvalidId;  // set only when the block has flags
		uint32_t offset = 0;
		Id mipVariable = InvalidId;  // the block, set only when it has mip counts
		std::map<uint32_t, Id> mipCounts;  // Metal texture index to the constant naming its member
	};
	TextureFlags _textureFlags;
	std::map<uint32_t, Id> _bufferBases;
	// Addresses of a packed vector in a buffer. The pointee is the same SPIR-V
	// vector as a float3's, so the address is what remembers that it is only as
	// aligned as a component.
	std::set<Id> _packedAddresses;
	// Addresses of a bool or a bool vector in a buffer, each with the bool type
	// the access reads and writes. The address points at bytes, so what the
	// address itself says would be taken for a uchar. Also the addresses of the bytes
	// of a member packed left unaligned (TypeTable::byteSlotFor), each with the member's type.
	std::map<Id, Id> _byteAddresses;
	std::set<Id> _unalignedBools;

	Id _uintType = InvalidId;
	Id _intType = InvalidId;
	Id _boolType = InvalidId;
	Id _voidType = InvalidId;
	Id _functionId = InvalidId;
	Id _entryPointId = InvalidId;
	Id _meshPayloadVariable = InvalidId;
	Type _meshPayloadType;
	uint32_t _meshPayloadSize = 0;
	uint32_t _meshPayloadAlignment = 0;
	struct MeshOutputField {
		Type type;
		Id variable = InvalidId;
	};
	Type _meshType;
	std::vector<MeshOutputField> _meshVertexFields;
	std::vector<MeshOutputField> _meshPrimitiveFields;
	Id _meshIndicesVariable = InvalidId;
	Id _meshIndicesStagingVariable = InvalidId;
	Id _meshCullVariable = InvalidId;
	Id _meshCullStagingVariable = InvalidId;
	Id _meshPrimitiveCountVariable = InvalidId;
	Id _objectGridVariable = InvalidId;
	Id _meshExitLabel = InvalidId;
	Id _meshActiveVariable = InvalidId;
	bool _meshMayHaveReturned = false;
	std::vector<Id> _selectionMerges;
	bool _meshHasExplicitCull = false;
	struct MeshSharedOutputs {
		std::vector<MeshOutputField> vertexFields;
		std::vector<MeshOutputField> primitiveFields;
		Id indices = InvalidId;
		Id indicesStaging = InvalidId;
		Id cull = InvalidId;
		Id cullStaging = InvalidId;
		Id primitiveCount = InvalidId;
		bool explicitCull = false;
	};
	std::map<std::string, MeshSharedOutputs> _meshSharedOutputs;
	std::vector<Id> _entryPointIds;
	bool _floatControlsDeclared = false;
	spirv::Id _glslSet = InvalidId;
	// The {T, T} struct an extended multiply returns, by T.
	std::map<spirv::Id, spirv::Id> _mulExtendedPairs;

	// Set once the current block has its terminator, so nothing more may be
	// emitted into it until the next label.
	bool _terminated = false;

	// Whether a statement followed a terminator, and whether to lower such statements
	// (in a scratch module, for Apple's diagnostics) instead of skipping them.
	bool _sawDeadCode = false;
	bool _lowerDeadCode = false;

	// The label of the block being emitted into, which an OpPhi names as the
	// predecessor a value arrives from.
	Id _currentBlock = InvalidId;

	// How many selection and loop constructs enclose the point being emitted,
	// counting the right operand of a scalar && or ||: spirv-val rejects a module
	// nested 1023 deep, whatever the source nesting that produced it.
	uint32_t _controlDepth = 0;

	// Where break and continue go from the point being emitted, innermost
	// last. A target with no continue label is one a switch could push: break
	// reaches it, continue looks past it to the loop around.
	struct JumpTarget {
		Id breakLabel;
		Id continueLabel;
	};
	std::vector<JumpTarget> _jumpTargets;

	std::string _reflection;
	std::string _imageblockReflection;
	struct Imageblock {
		struct Attachment {
			const StructField* field = nullptr;
			Binding binding;
		};
		std::string name;
		Type element;
		const StructDecl* structure = nullptr;
		Id variable = InvalidId;
		Id arrayType = InvalidId;
		Id width = InvalidId;
		Id height = InvalidId;
		uint32_t countSpecId = 0;
		uint64_t sampleLength = 0;
		bool implicit = false;
		std::vector<Attachment> attachments;
	};
	std::optional<Imageblock> _imageblock;
	std::string _argumentTypeReflection;
	// Where in _reflection the entry of each texture parameter that is a single texture ends (just before its
	// closing " }"), by the texture's variable, and the textures a coord::pixel sampler samples: their entries
	// get "pixel_sampled": true once the entry point is emitted (see markPixelSampledTextures()).
	std::map<Id, size_t> _textureEntryEnds;
	std::set<Id> _pixelSampledTextures;
	void markPixelSampledTextures();
	// The next descriptor binding a texture or sampler takes, and the
	// constexpr samplers declared so far in the entry point.
	uint32_t _nextBinding = 0;
	std::vector<EmbeddedSampler> _embeddedSamplers;
	// Set once the module needs ImageQuery, which is declared once.
	bool _imageQueryDeclared = false;
	bool _gatherExtendedDeclared = false;
	bool _minLodDeclared = false;
	std::map<int32_t, Id> _intConstants;
	bool _stencilExportDeclared = false;
	bool _demoteExtensionDeclared = false;
	bool _barycentricExtensionDeclared = false;
	bool _interlockExtensionDeclared = false;
	bool _atomicFloatAddDeclared = false;
	// Ids the entry point lists as its interface, in declaration order.
	std::vector<Id> _interface;
	// The Workgroup variable of each threadgroup local in the kernel body, declared
	// before the entry point because SPIR-V 1.5 lists every module-scope variable in it.
	std::map<const VariableDeclaration*, Id> _threadgroupLocals;
	size_t _staticThreadgroupMemoryLength = 0;
	// The next SpecId for a threadgroup argument's element count; 0, 1 and 2 are the workgroup size.
	uint32_t _nextSpecId = 3;

	// What a return statement writes: one variable for a returned scalar or
	// vector, or one per field of a returned struct. Empty for a void function.
	std::vector<StageVariable> _outputs;
	// The [[stage_in]] parameter and one Input per field.
	const Parameter* _stageIn = nullptr;
	// The kernel's grid and threadgroup size parameters (loadSizeBuiltins).
	std::vector<const Parameter*> _sizeBuiltins;
	// The parameters whose value is derived from a builtin or the workgroup size.
	struct DerivedBuiltin {
		const Parameter* parameter;
		ParameterAttributes::Builtin builtin;
		// The Input variable it is computed from, when it has one.
		std::optional<spirv::BuiltInValue> source;
	};
	std::vector<DerivedBuiltin> _derivedBuiltins;
	// The entry point's workgroup size: the module's spec constants, or literals for a kernel with a required size.
	Id _localSize[3] = { InvalidId, InvalidId, InvalidId };
	Id _specLocalSize[3] = { InvalidId, InvalidId, InvalidId };
	// The grid size of a kernel that skips the threads outside it (ModuleOptions::maskGridSize): three
	// spec constants shared by the module, and the Input variable of the thread position in the grid
	// the guard reads, which is the kernel's own [[thread_position_in_grid]] when it has one.
	Id _gridSize[3] = { InvalidId, InvalidId, InvalidId };
	Id _globalInvocationVariable = InvalidId;
	Id _tileWorkgroupVariable = InvalidId;
	// The NumWorkgroups Input variable, when the kernel reads it.
	Id _numWorkgroupsVariable = InvalidId;
	std::map<std::pair<Stage, uint32_t>, Id> _subgroupBuiltins;
	std::map<std::pair<Stage, const FunctionDecl*>, std::set<uint32_t>> _builtinReads;
	bool _masksGridSize = false;
	// get_num_samples()'s sample count, one for the module.
	Id _numSamples = InvalidId;
	std::vector<StageVariable> _stageInputs;
	std::vector<std::vector<int32_t>> _stageInputGroups;
	// A parameter read into a local at the top of the function: a [[color(n)]] framebuffer fetch, or a
	// built-in declared by declareFragmentInput.
	struct LoadedParameter {
		const Parameter* parameter;
		StageVariable variable;
	};
	std::vector<LoadedParameter> _loadedParameters;
	// The BuiltIns this entry point has an Input variable for; Vulkan forbids two of one.
	std::set<spirv::BuiltInValue> _inputBuiltins;
	std::set<uint32_t> _attachmentIndices;
	// At most one BuiltIn FragCoord Input variable per fragment entry point,
	// whether it comes from a stage-struct [[position]] field or a direct
	// [[position]]/[[frag_coord]] parameter.
	bool _hasFragCoordInput = false;
	// The parameter that is that variable, null when a stage-struct field is.
	const Parameter* _fragCoordParameter = nullptr;
	// Its variable, or InvalidId; a gated depth output reads it (declareFragmentOutputs).
	spirv::Id _fragCoordVariable = spirv::InvalidId;
	// The entry point has a SampleId or a Sample decorated input, so Vulkan runs it per sample.
	bool _perSample = false;
	bool _rasterOrderGroup = false;
	uint32_t _nextPatchBuiltinLocation = 0;

	// A helper's body is emitted once per stage that reaches it, or once per entry point when it
	// names a file-scope sampler (helperScope).
	struct ArgumentReference {
		std::vector<std::pair<std::string, Binding>> descriptors;
		// InvalidId when the struct is textures and samplers only, and no address is passed.
		Id pointerType = InvalidId;
		Id pointeeType = InvalidId;
	};
	struct HelperFunction {
		const FunctionDecl* definition = nullptr;
		std::map<std::pair<Stage, const FunctionDecl*>, Id> ids;
		Id returnType = InvalidId;
		std::vector<Id> parameterTypes;
		Id type = InvalidId;
		// For a helper with a thread pointer parameter, the length of the caller's
		// array bound to each parameter (zero for any other): the helper is
		// emitted once per distinct list, so its pointer is to the whole array.
		std::vector<uint32_t> arrayLengths;
		// For a threadgroup pointer parameter, the caller's threadgroup variable (InvalidId for any other).
		// A Workgroup variable is the module's own, so the helper is emitted once per list of them and names
		// each directly rather than taking a pointer: drivers mishandle a Workgroup pointer parameter (the
		// NVIDIA one loses stores made through one), and glslang never emits one.
		std::vector<Id> threadgroupVariables;
		// The type each of those holds: a kernel argument's array is sized by a specialization constant, so it
		// cannot be rebuilt from the parameter and a length.
		std::vector<Id> threadgroupTypes;
		// For a thread or threadgroup pointer parameter given a pointer into an array other than the array
		// itself: an int parameter carries its element offset, after the definition's own parameters.
		std::vector<bool> offsetParameters;
		// For a resource struct parameter, the caller's struct (null for any other): the helper is emitted once
		// per list of the descriptors their fields name, and the parameter is not passed.
		std::vector<std::shared_ptr<Binding>> resourceStructs;
		// For a parameter that is a reference to an argument buffer struct, what the caller names (null for any
		// other): the helper is emitted once per list of descriptors, and takes the address if it needs it.
		std::vector<std::shared_ptr<ArgumentReference>> argumentReferences;
		// Set for a texture parameter given an R32ui or R32i image, which is part of its type: the helper is
		// emitted once per list of them. Empty when there is none.
		std::vector<bool> atomicImages;
		// The texture parameters that read the texture's flags (TextureFlagNeeds). The helper is then emitted per
		// entry point, whose push constants it reads, and unless it is exported takes a uint Metal index for each,
		// after its own parameters.
		std::vector<size_t> flagParameters;
		// Where the first declaration of this signature sits (FunctionDecl::order):
		// an overload is a candidate only from there down.
		size_t firstOrder = 0;
	};
	// Keyed by helperKey: the name, or for an overloaded name each signature.
	std::map<std::string, HelperFunction> _helpers;
	std::set<std::string> _overloadedNames;
	std::map<std::string, std::vector<HelperFunction*>> _overloads;
	// Which function calls which, so a cycle through overloads, which the by-name check
	// of validateHelpers cannot see, is refused when the call that closes it is emitted.
	std::map<const FunctionDecl*, std::set<const FunctionDecl*>> _callEdges;
	std::map<std::pair<const FunctionDecl*, std::vector<uint32_t>>, HelperFunction> _pointerSpecialisations;
	// Helpers called and not yet emitted. A body cannot be emitted while the
	// function that calls it is half written, so they wait for its end.
	std::vector<HelperFunction*> _helperQueue;
	// A member call's receiver, evaluated early to learn its struct.
	Id _pendingObject = InvalidId;
	Id _pendingAddress = InvalidId;
	// An object or const reference operand names its object, so it is loaded again right before the call, from
	// the place found before the arguments ran (c.get(c.bump(1))). A conditional one holds its arms' places.
	struct ReadPlace {
		Id type = InvalidId;
		Id address = InvalidId;
		Id condition = InvalidId;
		std::vector<ReadPlace> arms;
	};
	std::map<Id, ReadPlace> _readPlaces; // by the value first loaded
	std::optional<ReadPlace> stablePlace(const Expression& operand);
	bool isConstReferenceByPointer(const FunctionDecl& function, size_t index);
	Id wholeVariable(const Expression& argument, Id type);
	std::set<Id> _pointerConstReferences; // their parameter ids
	Id loadPlace(const ReadPlace& place);
	// What a returned reference may refer to, and the calls that copied it (cristim/mslc#551): C++ would read
	// it only later, so a write between such a call and what uses the copy is refused.
	struct Referred {
		std::set<Id> variables;
		std::vector<Id> calls; // their result ids
	};
	// "consumer" is the result id of what uses the copy. Looked into once every function has its body.
	struct ReferenceCheck {
		Id consumer = InvalidId;
		Referred referred;
		std::string what;
	};
	std::map<const Expression*, Referred> _referenceRoots; // by the call returning the reference
	std::map<Id, Referred> _referenceCopies; // by the value copied
	std::vector<ReferenceCheck> _referenceChecks;
	std::map<Id, Id> _copyPlaces; // by the temporary a reference argument is passed through
	bool referredRoots(const Expression& expression, Referred& referred);
	void copyReferred(const Expression& to, const Expression& from);
	void checkReferenceWrites();
	// A conditional operand with no place to read again is evaluated before the arguments, which is only
	// right when they write nothing.
	bool onlyReads(const Expression& expression);
	bool isTemporaryChoice(const Expression& expression);
	void rejectUnreadablePlace(const Expression& operand, Id value, const Expression& call, const std::string& function);
	bool canSaveEffects(const Expression& place);
	void saveEffects(ExpressionPtr& node, std::vector<std::string>& saved);
	// The value of an operand, remembering in _readPlaces where an object it names is.
	Id emitNamed(const Expression& operand);
	std::map<std::vector<Id>, Id> _functionTypes;
	// The helper whose body is being emitted, or null inside an entry point.
	const FunctionDecl* _helper = nullptr;
	// The return type of each function declared "auto f(...)", once its first return has been emitted.
	std::map<const FunctionDecl*, Type> _deducedReturns;
	// The functions being emitted to deduce their return type, innermost last.
	std::set<const FunctionDecl*> _deducing;
	// Functions emitted inside another's body to deduce their return type, put after that body ends; and how
	// many such emissions are under way.
	std::vector<spirv::Instruction> _deferredFunctions;
	unsigned _nestedHelpers = 0;

public:
	Emitter(spirv::Builder& builder, const TranslationUnit& unit,
		const std::vector<const FunctionDecl*>& entryPoints,
		const ModuleOptions& options, TypeTable& types,
		const TextureFlagNeeds& textureFlagNeeds, TextureFlagNeeds& foundTextureFlagNeeds):
		_builder(builder), _unit(unit), _entryPoints(entryPoints),
		_options(options), _types(types), _textureFlagNeeds(textureFlagNeeds),
		_foundTextureFlagNeeds(foundTextureFlagNeeds) {
		for (const FunctionTemplate& declaration: unit.templates) {
			_templateIndex.emplace(&declaration, _templateIndex.size());
			_templatesByName[declaration.name].push_back(&declaration);
			if (!declaration.memberOf.empty()) {
				_memberTemplateNames.insert(declaration.name.substr(declaration.name.rfind("::") + 2));
			}
		}
	}

	std::string run();
	bool sawDeadCode() const { return _sawDeadCode; }
	void lowerDeadCode() { _lowerDeadCode = true; }

private:
	void emitEntryPoint(spirv::Id functionType);
	Id constantU32(uint32_t value);
	// MakeAvailable and MakeVisible, which an acquire-release barrier of a device-coherent module carries.
	uint32_t availabilitySemantics(uint32_t order = 0x8) const {
		// MakeAvailable goes with a release (0x4) or acquire-release (0x8) order, MakeVisible with an acquire (0x2) one.
		return !_unit.deviceCoherence ? 0 : (order & (0x4 | 0x8) ? 0x2000u : 0u) | (order & (0x2 | 0x8) ? 0x4000u : 0u);
	}
	Id constantU64(uint64_t value);
// indium splits descriptor sets by stage: set 0 from the vertex function,
// set 1 from the fragment function. A kernel has one set.
uint32_t descriptorSet() const {
	return _entryPoint->stage == Stage::Fragment ? 1u : 0u;
}
	Id bufferBase(const Binding& binding);
	void preloadBufferBases();
	// The laid-out element type of a device or constant pointer's pointee, and
	// the { T runtime_array[] } struct the pointer is to: what an entry point's
	// own buffer parameter binds and what such a helper parameter takes.
	std::pair<Id, Id> bufferParamTypes(const Type& type);
	// One element step of a pointer into a buffer, in bytes: Metal's element is
	// its own size there, which a float3 padded to a register makes wider than
	// the SPIR-V type, so a pointer's own scaling would walk the wrong elements.
	Id elementStep(Id pointer, const Expression& index, Id pointeeType, uint32_t stride,
		bool negateOffset = false);
	void loadSizeBuiltins();
	void loadDerivedBuiltins();
	void declareGridMaskInput();
	void declareComputeIdInput(Id& variable, spirv::BuiltInValue builtin);
	void emitGridMask();
	// The address of a packed vector's storage, viewed as a pointer to the
	// vector itself, which is what a load or store wants.
	Id packedVectorAddress(Id storageAddress, Id vectorType);
	Id loadFromBuffer(Id pointer, Id pointeeType);
	void storeIntoBuffer(Id pointer, Id value);
	// The address of a bool in a buffer, which holds bytes, recorded as one so
	// that a load and a store through it convert.
	Id boolAddress(Id storageAddress, Id boolType);
	// What an address points at, as the source sees it: the bool type for a
	// bool's bytes, the pointee otherwise.
	Id valueTypeAt(Id address) const;
	Id boolFromStorage(Id bytes, Id boolType);
	Id boolToStorage(Id value);
	// The bytes of an unaligned member as its scalar, and a scalar as those bytes.
	Id scalarFromBytes(Id bytes, Id type);
	Id scalarToBytes(Id value, Id slotType);
	// Whether one of the two types is the byte storage of an unaligned scalar or vector member.
	bool isByteStorage(Id type) const;
	// The Aligned memory operand a buffer access has to carry, at the
	// alignment the buffer's own layout guarantees.
	std::vector<uint32_t> alignedOperands(Id pointer, Id pointeeType) const;
	Id declaredTypeOf(const Type& type);
	void declareGlobals();
	Id declareGlobalConstant(const VariableDeclaration& declaration);
	Id emitConstant(const FoldedConstant& folded);
	std::vector<uint32_t> constantWords(const FoldedConstant& folded);
	FoldedConstant foldScalarConstruct(const Expression& expression);
	FoldedConstant convertScalarForConstruct(FoldedConstant folded, ScalarKind to);
	std::vector<FoldedConstant> foldVectorConstructor(const Expression& expression);
	FoldedConstant foldConditional(const Expression& expression);
	bool constantLeaves(const Expression& expression, const std::string& excluded);
	bool namesConstexprAggregate(const Expression& expression);
	bool provenByFolding(const Expression& expression, const std::string& excluded);
	FoldedConstant foldInitializer(const Type& type, const Expression& initializer, bool braced = false);
	bool constantRunsConstructor(const Type& type) const;
	void requireNoConstantConstructor(const Type& type) const;
	void foldStructInitializer(FoldedConstant& folded, const StructDecl& decl,
		const Expression& initializer);
	FoldedConstant foldMatrix(const Expression& expression, const Type* expected);
	FoldedConstant foldMatrixList(const Type& type, const Expression& initializer);
	FoldedConstant foldMatrixConstruct(const Expression& expression);
	FoldedConstant foldMatrixProduct(const Expression& expression);
	FoldedConstant matrixConstant(ScalarKind kind, uint32_t columns, uint32_t rows,
		std::vector<double> elements);
	bool isMatrixExpression(const Expression& expression);
	std::vector<double> foldColumnConstructor(const Expression& expression, ScalarKind kind, uint32_t rows);
	double foldMatrixScalar(const Expression& expression, ScalarKind kind, bool braced);
	FoldedConstant foldExpression(const Expression& expression);
	FoldedConstant foldBinary(const Expression& expression);
	FoldedConstant foldUnary(const Expression& expression);
	void declareParameters();
	void declareMeshOutputs();
	bool emitMeshVoidCall(const Expression& call);
	void finishMeshEntryPoint();
	// The reflection's "metal_index", or "metal_index_constant" for an index from a function constant.
	std::string metalIndexJson(const ResourceIndex& index);
	void declareThreadgroupArgument(const Parameter& parameter, size_t index, uint32_t metalIndex);
	void declareBufferParameter(const Parameter& parameter, size_t index, const ResourceIndex& bindingIndex,
		bool reflect = true, bool reflectType = true);
	void declareResources(const std::vector<std::pair<size_t, const Parameter*>>& resources);
	void declareTextureFlags(const std::vector<std::pair<size_t, const Parameter*>>& resources);
	std::string textureFlagsJson() const;
	Id declarePushBlock(Id variable);
	Id emitStorageMipCount(const Binding& texture);
	void finishPushBlock();
	std::string storageMipCountsJson() const;
	Id textureFlagBit(const Binding& texture, bool srgbVector);
	static std::string textureParameterKey(const FunctionDecl& function, size_t parameter);
	// Records that the helper parameter a binding came from, if any, reads the texture's flags.
	void noteTextureFlagNeed(const Binding& texture, bool testsNull);
	// A parameter of the current helper that the next emission will give a Metal index.
	bool awaitsTextureIndex(const Binding& texture) const;
	Id textureIndexArgument(const Binding& texture, bool testsNull);
	Id emitIsNullTexture(const Expression& call);
	Id encodeSrgbWrite(Id texel, const Binding& texture);
	Id decodeSrgbRead(Id texel, const Binding& texture);
	Id declareDescriptorVariable(Id pointee, uint32_t binding);
	Id declareTextureVariable(const Type& type, const std::string& name, uint32_t binding, uint32_t length = 0, bool atomic = false);
	Id declareSamplerVariable(const Type& type, const std::string& name, uint32_t binding, uint32_t length = 0);
	// The ids a non-uniform descriptor index reaches: the access chain, what is loaded through it, the
	// sampled image built from those. Each carries NonUniform.
	std::set<Id> _nonUniformIds;
	void markNonUniform(Id id);
	bool hasResourceArrays() const;
	Binding resourceArrayElement(const Expression& index, const Binding& array);

	// Argument buffers (docs/argument-buffers.md): a descriptor per texture and sampler member, and the other
	// members read from the buffer's memory.
	struct ArgumentMember {
		// The member's name, or for one inside nested structs its path ("materials[1].tex").
		std::string path;
		Type type;
		uint32_t id = 0;
		uint32_t length = 1;
		bool isArray = false;
		uint64_t offset = 0;
		uint64_t size = 0;
		uint32_t binding = 0;
	};
	struct ArgumentBuffer {
		const Parameter* parameter = nullptr;
		size_t index = 0;
		ResourceIndex metalIndex;
		uint64_t encodedLength = 0;
		uint32_t alignment = 1;
		// The shader reads the buffer's memory, so it has a Buffer entry too.
		bool readsMemory = false;
		std::vector<ArgumentMember> members;
	};
	std::vector<ArgumentBuffer> _argumentBuffers;
	std::map<std::pair<Id, uint32_t>, Id> _resourceHeapVariables;
	const StructDecl* argumentBufferStructOf(const Type& type) const;
	void declareArgumentBuffer(const Parameter& parameter, size_t index, const ResourceIndex& metalIndex);
	static constexpr size_t kMaxArgumentMembers = 4096;
	void addArgumentMembers(ArgumentBuffer& buffer, const StructDecl& decl, const std::string& prefix,
		uint64_t idBase, uint64_t offset, int64_t& lastId, const std::string& what, unsigned depth);
	void declareArgumentBufferResources();
	std::string nestedArgumentBufferJson(const StructDecl& decl, unsigned depth);
	void rewriteArgumentBufferUses();
	void rewriteArgumentReferences(const FunctionDecl& helper);
	ArgumentReference argumentReference(const Expression& argument, const StructDecl& decl, const std::string& what,
		Id& address);
	void bindArgumentReference(const Parameter& parameter, const ArgumentReference& reference, Id address);
	void localizeBuiltins();
	// Whether it found any; reserve false only looks.
	bool reserveLocalSamplers(const Statement& statement, const std::set<std::string>& used, bool reserve = true);
	void reserveThreadgroupLocals(const Statement& statement);
	void reserveThreadgroupLocal(const VariableDeclaration& declaration);
	void reserveSampler(const VariableDeclaration& declaration);
	// Look up an identifier's value/storage binding, skipping locals when marked file-scope ("::name").
	const Binding* findBinding(const Expression& id) const {
		if (id.kind != ExpressionKind::Identifier) return nullptr;
		const auto& table = id.fileScope ? _fileScopeBound : _bindings;
		const auto it = table.find(id.name);
		return it == table.end() ? nullptr : &it->second;
	}
	// The entry point's own name first (or file-scope arrays for "::name"), then a file-scope sampler it names.
	// A helper the pre-emission scan did not mark would share one body between entry points, so
	// a file-scope sampler it names is refused: that is argument-dependent lookup, a template
	// instance or any other path the scan does not follow.
	const Binding* findResourceBinding(const std::string& name, bool fileScope = false) const {
		const auto& table = fileScope ? _fileScopeBound : _bindings;
		const auto own = table.find(name);
		if (own != table.end()) return &own->second;
		const auto fileScopeSampler = _fileScopeSamplerBindings.find(name);
		if (fileScopeSampler == _fileScopeSamplerBindings.end()) return nullptr;
		if (_helper && _helper->body && !_samplerDependent.count(_helper)) {
			throw CompileError("\"" + _helper->name + "\" names the file-scope sampler \"" + name
				+ "\" but is reached by a path mslc does not follow (argument-dependent lookup or a "
				"template instance); pass the sampler as a parameter or call it by a qualified name");
		}
		return &fileScopeSampler->second;
	}
	Binding embeddedSamplerBinding(const VariableDeclaration& declaration) const;
	void reserveFileScopeSamplers();
	void declareFunctionConstant(const VariableDeclaration& declaration);
	void declareFunctionConstantAlias(const VariableDeclaration& declaration);
	bool isFunctionConstantDefinedAlias(const VariableDeclaration& declaration) const;
	const std::string* functionConstantNamed(const std::string& name) const;
	Id functionConstantValue(const std::string& name, bool defined);
	void declareDerivedFunctionConstant(const VariableDeclaration& declaration);
	Id derivedFunctionConstantValue(const std::string& name);
	Id computeDerivedConstant(const VariableDeclaration& declaration);
	void placePrologue(size_t start, Id entry);
	void requireScalarGates() const;
	// A gated argument's "function_constant" reflection field, empty for an ungated one. It lists the function
	// constants behind the gate, which no code may read.
	std::string gateJson(const std::string& gate);
	Id gateValue(const std::string& name);
	Id emitSpecConstantExpression(const Expression& expression, const std::string& constant);
	Id specConstantConvert(Id value, Id type);
	Id emitIsFunctionConstantDefined(const Expression& call);
	Id emitNumSamples(const Expression& call);
	Id emitAsType(const Expression& call);
	std::string functionConstantsJson(const std::set<const FunctionDecl*>& reached);
	std::string optionalFunctionConstantIndicesJson(const std::set<const FunctionDecl*>& reached);
	std::set<const FunctionDecl*> reachedFunctions();
	std::vector<const FunctionDecl*> functionsCalledBy(const Expression& call);
	void declareLocalSampler(const VariableDeclaration& declaration);
	void bindResourceAlias(const VariableDeclaration& declaration, const Type* declared);
	void addReflectionEntry(const std::string& entry);
	void declareImageblock(const Parameter& parameter, size_t index);
	void declareImplicitImageblockAttachments(const std::set<uint32_t>& usedTextures);
	Id implicitImageblockCoordinate(const Expression& coordinate);
	Id implicitImageblockTexel(const Imageblock::Attachment& attachment, Id coordinate);
	void emitImplicitImageblockWrite(const Expression& call);
	bool isImageblockCall(const Expression& call, std::string* method = nullptr) const;
	Id emitImageblockCall(const Expression& call);
	Id emitImageblockOffset(const Expression& coordinate);
	void emitImageblockSliceWrite(const Expression& call, const Binding& texture);
	void addArgumentTypeReflection(const char* kind, size_t index, const char* access, const std::string& type);
	std::string reflectionTypeJson(const Type& type);
	std::string reflectionArgumentBufferTypeJson(const Type& type);
	std::string descriptorJson(uint32_t binding) const;
	Binding textureReceiver(const Expression& call);
	// The descriptor an expression names, worked out while compiling, and whether the expression is its
	// address rather than the texture or sampler itself.
	struct ResolvedResource {
		Binding binding;
		bool pointer = false;
	};
	std::optional<ResolvedResource> resourceOf(const Expression& expression, unsigned depth = 0);
	Binding resourceHeapElement(Binding resource, uint32_t binding, uint32_t count);
	// resourceOf with nothing emitted: an array element stands for its array, whose index is not evaluated.
	std::optional<ResolvedResource> peekResource(const Expression& expression);
	bool _peekingResources = false;
	std::string imageFormatKey(const FunctionDecl& function, size_t parameter);
	bool needsAtomicImage(const std::string& key) const;
	void noteAtomicImageNeed(const std::string& key);
	std::optional<ResolvedResource> resourceCall(const Expression& call, unsigned depth);
	const StructDecl* resourceStructOf(const Type& type, unsigned depth = 0);
	Binding* resourceAggregate(const Expression& expression);
	bool assignResourceField(const Expression& left, const Expression& right, bool compound);
	void declareResourceStruct(const VariableDeclaration& declaration, const StructDecl& decl);
	void resourceStructLeaves(const Binding& aggregate, const std::string& path, std::vector<Id>& ids,
		const std::string& what);
	Binding resourceNamed(const Expression& expression, bool pointer, const std::string& what);
	void emitTextureWrite(const Expression& call, const Binding& texture);
	void emitTextureFence(const Expression& call, const Binding& texture);
	Id emitTextureCall(const Expression& call);
	// The interpolant struct of the receiver of an interpolate_at_* call, or null for any other call.
	const StructDecl* interpolantReceiver(const Expression& call);
	Id emitInterpolation(const Expression& call, const StructDecl& interpolant);
	Id emitTextureSample(const Expression& call, const Binding& texture, bool compare = false);
	Id compareValue(const Expression& argument, const std::string& callName);
	Id emitTextureRead(const Expression& call, const Binding& texture);
	Id emitMultisampledCall(const Expression& call, const Binding& texture);
	Id emitTextureGather(const Expression& call, const Binding& texture, bool compare = false);
	Id emitTextureLod(const Expression& call, const Binding& texture, bool clamped);
	Binding samplerArgument(const Expression& argument, ResourceKind kind, const std::string& callName);
	Id samplingCoordinate(const Expression& coordinate, ResourceKind kind, const Expression* layer, const std::string& callName);
	Id emitTextureSize(const Expression& call, const Binding& texture, SizeComponent component);
	Id constantOffset(const Expression& expression, uint32_t width);
	Id texelOffset(const Expression& expression, uint32_t width, const std::string& callName);
	Id emitClampedRead(const Expression& call, const Binding& texture, const Binding& sampler);
	Id emitTexelFetch(const Binding& texture, Id coordinate, Id lod);
	Id offsetMipLevel(const Binding& sampler, Id image, Id combined, Id coordinate, Id lod, Id bias, Id minLod,
		Id gradientX, Id gradientY, bool implicit, bool levelZero, uint32_t dimensions, bool arrayed);
	Id levelSize(Id image, Id level, uint32_t dimensions, bool arrayed);
	std::optional<std::vector<int32_t>> constantIntVector(const Expression& expression, uint32_t width);
	std::optional<int32_t> constantInt(const Expression& expression);
	void recordIntVector(Id id, const Type& type, const Expression& initializer);
	Id layerIndex(const Expression& layer, const std::string& callName, const char* what = "array index");
	Id appendLayers(Id coordinate, ResourceKind kind, const std::vector<ExpressionPtr>& arguments, size_t first,
		const std::string& callName);
	Id appendArrayLayer(Id coordinate, ScalarKind component, const Expression& layer,
		const std::string& callName);
	Id texturePixels(const Binding& texture, Id sampled);
	Id textureTexel(const Binding& texture, Id sampled);
	Id emitLod(const Expression& expression, const std::string& callName);
	const StructDecl* structValue(const Type& type) const;
	StageVariable declareStageVariable(const Type& type, spirv::StorageClassValue storageClass,
		const std::string& what);
	void decorateInterpolation(Id variable, Interpolation interpolation);
	std::vector<StageVariable> declareFragmentOutputs(const StructDecl& decl);
	std::vector<StageVariable> declareStageStruct(const StructDecl& decl,
		spirv::StorageClassValue storageClass);
	std::vector<StageVariable> declareVertexAttributes(const StructDecl& decl);
	std::vector<StageVariable> declarePatchInputs(const StructDecl& decl);
	StageVariable declarePatchBuiltin(const Parameter& parameter, spirv::BuiltInValue builtin,
		Id interfaceType, const char* reflectedName, bool patchValue);
	void declareStageOutputs();
	void loadStageInputs();
	Id readStageVariable(const StageVariable& input);
	StageVariable declareFragmentInput(const Type& type, ParameterAttributes::Builtin builtin,
		const std::string& what, Interpolation interpolation = Interpolation::None);
	Id pixelCentre(Id fragCoord);
	StageVariable declareFramebufferFetch(const Type& type, uint32_t index, const std::string& name,
		const std::string& what);
	void declareAttachments();
	Id readAttachment(const StageVariable& attachment);
	void emitReturn(const Statement& statement);
	void checkStageInterfacesAgree() const;
	void emitFunctionBody(const Statement& statement);
	void emitStatement(const Statement& statement);
	void emitSwitch(const Statement& statement);
	void emitExpressionStatement(const Expression& expression);
	// ++ and -- as a statement (wantValue false, InvalidId) or for their value.
	Id emitStep(const Expression& expression, bool wantValue);
	void emitAssignment(const Expression& left, const Expression& right,
		std::optional<BinaryOperator> compound);
	Id emitPlaceAddress(const Expression& left);
	const Expression& storeRoot(const Expression& target);
	bool readOnlyRoot(const Expression& root);
	void requireStorable(const Expression& target);
	void storeToAddress(Id address, Id pointeeType, Id value);
	void storeOutParameter(const Expression& target, Id value, const std::string& function);
	Id emitExponentBuiltin(const MathBuiltin& builtin, const std::vector<ExpressionPtr>& arguments,
		const std::string* floatVariant);
	void emitSwizzleStore(const Expression& target, const Expression& valueExpression,
		std::optional<BinaryOperator> compound);
	void emitVariableDeclaration(const VariableDeclaration& declaration, bool storageOnly = false);
	void emitValueDeclaration(const VariableDeclaration& declaration, const Type& type, Id deduced,
		bool storageOnly);
	void emitAutoDeclaration(const VariableDeclaration& declaration);
	Type deduceAutoType(const Type& written, Id valueType, const std::string& name);
	// storage is where the variable itself lives: Function for an ordinary
	// local, Workgroup for a threadgroup one. It is what the index path walks
	// the binding with, so it has to be the real one.
	void bindLocal(const std::string& name, Id variable, Id type, const Type& msl,
		spirv::StorageClassValue storage = spirv::StorageClass::Function);

	// Whether a binding names a variable this compiler declares on its own,
	// rather than one reached through a descriptor. An array lives in
	// whichever of these its address space selects, and every path that walks
	// one has to agree on the list: an array path that omits Workgroup
	// reports a misleading diagnostic or emits an access chain typed at the
	// wrong storage class, and neither is caught until something downstream
	// rejects it. So this is the single place the list lives.
	bool isLocalStorage(spirv::StorageClassValue storage) const;

	// A threadgroup variable is shared by every invocation of the workgroup,
	// so it exists in a kernel and nowhere else, and it takes no initialiser.
	// A scalar and an array share this, so the two cannot drift apart.
	void checkThreadgroupLocal(const VariableDeclaration& declaration);
	void beginBlock(Id label);
	void terminate(uint16_t opcode, std::vector<uint32_t> operands);
	void branchUnlessTerminated(Id label);

	// Every expression returns a value id whose type the builder knows.
	// For an lvalue such as "buffer[index]" the result is a pointer, and
	// the caller loads from it.
	Id emitExpression(const Expression& expression);
	Id emitBinary(const Expression& expression);
	Id emitBinaryOperation(BinaryOperator op, Id left, Id right);
	Id emitShortCircuit(BinaryOperator op, Id left, const Expression& rightExpression);
	Id emitConditional(const Expression& expression);
	bool isSafeToEvaluateUnchosen(const Expression& expression) const;
	Id conditionalType(Id trueType, Id falseType);
	Id toConditionalType(Id value, Id type);
	Id emitArithmetic(BinaryOperator op, Id left, Id right);
	Id emitVectorComparison(BinaryOperator op, Id left, Id right);
	Id emitCompoundOperation(BinaryOperator op, Id current, Id value);
	struct ArithmeticConversion {
		Id type;
		bool isSigned;
	};
	ArithmeticConversion usualArithmeticConversion(Id leftType, Id rightType);
	Id emitMatrixProduct(BinaryOperator op, Id left, Id right);
	Id emitMatrixElementwise(BinaryOperator op, Id left, Id right);
	Id emitUnary(const Expression& expression);
	Id emitUnaryOperation(UnaryOperator op, Id operand, Id type);
	// type is what the place holds, where the caller knows it (an array, which no auto deduces). onlyRead binds
	// const memory without a const in the declaration: the source of a by-value copy.
	void emitReferenceDeclaration(const VariableDeclaration& declaration, const Type* type = nullptr,
		bool onlyRead = false);
	// "auto [a, b] = e;": one hidden local, a copy or a reference, and each name a reference to a part of it.
	void emitBindingDeclaration(const VariableDeclaration& declaration, bool storageOnly);
	void emitLocalArray(const VariableDeclaration& declaration, const Type& type, bool storageOnly);
	void declareThreadgroupLocal(const VariableDeclaration& declaration, const Type& type, Id typeId);
	Id arrayTypeOf(const Type& type);
	Id laidOutArrayType(const Type& type);
	Id deviceArrayArgument(const Expression& argument, const Parameter& parameter, const std::string& function,
		size_t position);
	struct ArrayLeaves {
		// The value of one element given its list entry, or its zero fill for none.
		std::function<Id(const Type& element, const Expression* entry)> element;
		std::function<Id(Id type, const std::vector<uint32_t>& parts)> compose;
	};
	Id emitArrayInit(const Type& type, const std::vector<InitializerElement>& entries, size_t& position,
		bool braced, const ArrayLeaves& leaves);
	Id emitArrayListValue(const Type& type, const Expression& list);
	Id emitArrayElements(const Type& type, const std::vector<InitializerElement>& elements, size_t position,
		bool braced, const std::vector<std::optional<Id>>* values);
	Id emitLocalArrayIndex(const Expression& expression, bool asAddress);
	const Binding* arrayRootBinding(const Expression& expression, size_t& depth) const;
	void declareFileScopeArray(const VariableDeclaration& declaration, size_t visibleFrom);
	void bindFileScopeArrays(size_t declaredBefore);
	std::unique_ptr<FileScopeView> viewFileScope(const Expression& expression);
	FileScopeView::Stack _fileScopeViews;
	struct FileScopeArray {
		std::string name;
		// Seen by a function with at least this many file-scope declarations above it.
		size_t visibleFrom = 0;
		Id variable = InvalidId;
		Id type = InvalidId;
		Type msl;
	};
	std::vector<FileScopeArray> _fileScopeArrays;
	// The file-scope arrays the function being emitted sees, as bound before any local.
	std::map<std::string, Binding> _fileScopeBound;
	void validateConstexprInitializer(const VariableDeclaration& declaration);
	void validateConstexprInitializer(const VariableDeclaration& declaration, const Type& type);
	std::optional<std::string> enumOf(const Expression& expression);
	bool isComponentValue(const Expression& expression);
	std::optional<std::string> enumDeducedByCall(const Expression& call);
	// The tag of the scoped enum an expression has the type of (component included), or empty.
	std::string scopedEnumOf(const Expression& expression);
	void checkBinaryComponentOperands(BinaryOperator op, const Expression& left, const Expression& right);
	void checkConditionalOperands(const Expression& condition, const Expression& whenTrue,
		const Expression& whenFalse);
	Id emitNonComponent(const Expression& expression, const std::string& what);
	void requireEnumValue(const std::string& target, const Expression& value, const std::string& what);
	bool readsRuntimeValue(const Expression& expression) const;
	void requireSameReferent(const VariableDeclaration& declaration, const Type& type, Id referent);
	std::optional<Type> arrayExpressionType(const Expression& expression);
	const StructDecl* indexOperatorOwner(const Expression& expression);
	struct OperatorCall {
		ExpressionPtr call;
		ExpressionPtr postfixInt;
		// Arguments the call owns itself; the others belong to the expression it stands for.
		std::set<const Expression*> own;
		~OperatorCall();
	};
	std::map<const Expression*, std::unique_ptr<OperatorCall>> _operatorCalls;
	std::optional<bool> _declaresOperators;
	std::set<const Expression*> _operatorCallNodes;
	const Type* operatorReturnType(const Expression& call);
	bool receiverIsStructCall(const Expression& expression);
	const Type* returnedByChoice(const Expression& call, const std::vector<const Type*>& candidates);
	void checkOperatorCallee(const Expression& call, const HelperFunction& helper);
	bool isAssignmentOperatorCall(const Expression& call) const;
	bool secondMayProduceStruct(const Expression& expression);
	const Expression* operatorCall(const Expression& expression);
	const StructDecl* structValueOf(const Expression& operand);
	std::optional<Type> commonIndexOperatorReturnType(const StructDecl& owner);
	void prepareIndexReceiver(const Expression& receiver);
	Id emitIndexOperatorAddress(const Expression& expression, const StructDecl& owner, Type& referenced,
		bool reading = false);
	bool throughIndexOperator(const Expression& place);
	const FunctionDecl* indexOperatorPlace(const Expression& index);
	// Which operator[] call bindIndexOperatorPlace inlines: any (a store needs the place and says why there is
	// none), one that returns a mutable reference, or only one whose body can be inlined (a value would do).
	enum class IndexPlace { Required, Reference, Lowerable };
	const Expression* bindIndexOperatorPlace(const Expression& place, IndexPlace which);
	const Expression& withObject(const Expression& expression, const Expression& object);
	std::vector<const FunctionDecl*> _inlining;
	struct InlineFrame;
	HelperFunction* referenceFunction(const Expression& call);
	bool throughReferenceCall(const Expression& place);
	Id emitReferenceCallAddress(const Expression& call, HelperFunction& helper, Type& referenced);
	Id emitThreadgroupMemberCall(const Expression& call, const FunctionDecl& definition, const Expression& receiver,
		const std::vector<Id>& prepared);
	Id emitConditionalIndex(const Expression& expression, bool allowVoid);
	HelperFunction* resolveIndexOverload(const Expression& expression, const StructDecl& owner,
		std::vector<Id>& prepared, bool discard = false);
	bool hasUserCopyAssignment(const std::string& structName);
	bool memberHasUserCopyAssignment(const StructDecl& decl, std::string& memberStruct, int depth = 0);
	void rejectImplicitMemberCopyAssignment(const Expression& left);
	HelperFunction* indexOperatorHelper(const StructDecl& owner);
	bool validMemberReceiver(const FunctionDecl& definition, const Expression& receiver);
	bool isComputedValue(const Expression& expression);
	bool isTemporaryPart(const Expression& target);
	bool isStructValue(const Expression& expression);
	bool structHoldsAtomic(const std::string& name, int depth = 0) const;
	void rejectAtomicStructCopy(const Type& type, const std::string& what) const;
	void rejectAtomicMemberUse(const Expression& place);
	Id emitIndexValue(const Expression& expression, bool asAddress, bool allowVoid);
	Id emitIndex(const Expression& expression, bool asAddress, bool allowVoid = false);
	bool isElementAccess(const Expression& expression) const;
	Id emitElementAccess(const Expression& expression, bool asAddress);
	struct ElementIndex {
		std::optional<uint32_t> constant;
		Id id = InvalidId;
	};
	ElementIndex elementIndex(const Expression& expression, uint32_t width);
	Id emitMatrixValueColumn(Id matrixValue, const TypeTable::MatrixInfo& matrix, const Expression& index);
	Id wordIndex(Id index, const char* what);
	Id stepIndex(const Expression& expression, const char* what, uint32_t length = 0);
	Id emitMember(const Expression& expression);
	const Type* pointerMemberType(const Expression& expression);
	std::optional<Binding> pointerMemberBinding(const Expression& expression);
	size_t arrayMemberRank(const Expression& expression, size_t& outIndices);
	std::optional<Id> emitArrayMemberElement(const Expression& expression, bool asAddress);
	// wholeArray takes the address of a C array member itself, which only a reference to it does.
	Id emitMemberAddress(const Expression& expression, Id& outFieldType, bool wholeArray = false);
	// The address of a C array: a variable, a member, or an element of one with further dimensions.
	Id emitArrayAddress(const Expression& place);

	// The file-scope constant an expression names, or null when it names
	// something else. A constant is a value and not a place, which is what
	// tells a member read on one apart from a member read on a local.
	const ConstantBinding* constantFor(const Expression* expression);
	Id emitCall(const Expression& expression);
	HelperFunction* findHelper(const Expression& call, const Expression*& receiver, std::vector<Id>& prepared);
	Id emitHelperCall(const Expression& call, HelperFunction& helper, const Expression* receiver,
		const std::vector<Id>& prepared);
	std::vector<HelperFunction*> helpersNamed(const std::string& name);
	std::vector<std::string> namesOfCall(const Expression& call, std::set<std::string>* adlOnly = nullptr);
	const StructDecl* adlStructOf(const Expression& argument);
	bool inConstantSpace(const Expression& place);
	bool inDeviceSpace(const Expression& place);
	bool inThreadgroupSpace(const Expression& place);
	Id deviceReferentType(const Type& type);
	Id deviceReferenceArgument(const Expression& argument, const Parameter& parameter, const std::string& callee,
		size_t position, Id preAddress = InvalidId);
	std::optional<Type> placeType(const Expression& place);
	void checkReferenceReturned(const Expression& returned, std::vector<const Expression*>& calls);
	std::optional<Type> sizeofPlaceType(const Expression& place);
	std::optional<Type> sizeofExpressionType(const Expression& expression);
	bool namesPointerParameter(const std::string& name) const;
	uint64_t sizeofOperand(const Expression& operand);
	uint64_t alignofOperand(const Expression& operand);
	// "T::b" naming a member of the struct T, as in sizeof(T::b) and alignof(T::b); null for any other expression.
	const StructField* qualifiedMember(const Expression& expression, const StructDecl** ownerOut = nullptr);
	bool isAddressable(const Expression& operand);
	bool namesUnsizedObject(const Expression& place);
	std::optional<Type> loweredExpressionType(const Expression& expression);
	bool mayBePacked(const Expression& expression);
	// Whether a lowered vector expression is written packed, for overload resolution; nothing where that cannot be told.
	std::optional<bool> writtenPacking(const Expression& expression);
	bool readWrittenPacking(Type& deduced, const Expression& initializer);
	const StructField* typedMember(const Expression& member, const StructDecl** ownerOut = nullptr);
	// The value of a Sizeof node: the size or, for alignof, the alignment of its operand.
	uint64_t measuredOperand(const Expression& node);
	bool isVectorPlace(const Expression& place);
	bool isVectorComponent(const Expression& place);
	bool bindsTemporary(const Expression& place);
	std::optional<Type> computedPartType(const Expression& part);
	Id constantReferenceArgument(const Expression& argument, const Parameter& parameter,
		const std::string& function, size_t position, Id prepared);

	// A template's signature, read with the arguments deduced from a call's, is an instance: a helper
	// that competes by the usual ranks, and has its body read only if it is chosen.
	static constexpr size_t kMaxInstantiationDepth = 64;
	struct TemplateInstance {
		const FunctionTemplate* declaration = nullptr;
		std::vector<TemplateArgument> arguments;
		FunctionDecl decl;
		HelperFunction helper;
		size_t depth = 0;
		bool committed = false;
		// instantiationOrder() for the calls in the instance: set when it is first committed.
		size_t rootOrder = 0;
	};
	std::map<std::string, std::vector<const FunctionTemplate*>> _templatesByName;
	std::map<const FunctionTemplate*, size_t> _templateIndex;
	std::map<std::string, std::unique_ptr<TemplateInstance>> _instances;
	std::map<const FunctionDecl*, TemplateInstance*> _instanceOf;
	std::map<std::string, std::unique_ptr<FunctionDecl>> _patterns;
	// The explicit specialization that is the body of an instance, by the instance's key.
	std::map<std::string, const ExplicitSpecialization*> _specializationOf;
	std::string instanceKey(const FunctionTemplate& declaration, const std::vector<TemplateArgument>& arguments) const;
	void resolveSpecializations();
	const ExplicitSpecialization* specializationFor(const TemplateInstance& instance) const;
	std::vector<const FunctionTemplate*> templatesNamed(const std::string& name) const;
	std::vector<const FunctionTemplate*> visibleTemplates(const std::vector<std::string>& names,
		const std::set<std::string>& adl, const Expression& call) const;
	// The templates a call is resolved against: one with a parameter pack is expanded for the pack size the
	// call gives it, once per size.
	std::vector<const FunctionTemplate*> withPacksExpanded(std::vector<const FunctionTemplate*> templates,
		const Expression& call) const;
	mutable std::map<std::pair<const FunctionTemplate*, size_t>, std::unique_ptr<FunctionTemplate>> _packExpansions;
	std::vector<const FunctionTemplate*> templatesCalled(const Expression& call) const;
	const FunctionDecl* templatePattern(const FunctionTemplate& declaration, const std::vector<TemplateArgument>& given,
		std::vector<TemplateArgument>& arguments);
	const FunctionDecl* readPattern(const FunctionTemplate& declaration, const std::vector<TemplateArgument>& given,
		std::vector<TemplateArgument>& arguments, bool deferDefaults);
	struct OverloadArgument;
	bool deduceTemplateArguments(const FunctionTemplate& declaration, const FunctionDecl& pattern,
		size_t given, const std::vector<OverloadArgument>& arguments, std::vector<TemplateArgument>& deduced);
	TemplateInstance& templateInstance(const FunctionTemplate& declaration, std::vector<TemplateArgument> arguments);
	void commitInstance(TemplateInstance& instance);
	// Adds the closures of an instance's lambdas to the unit and registers their operator().
	void adoptLambdas(TemplateInstance& instance);
	bool isInstance(const FunctionDecl* function) const { return function && _instanceOf.count(function) != 0; }
	bool callsDependentTemplate(const Expression& call);
	bool deducedResultIsFundamental(const Expression& call);
	bool bringsNoNamespace(const Expression& argument);
	bool dependsOnTemplate(const Expression& call);
	std::string describeTemplate(const FunctionTemplate& declaration, const FunctionDecl& pattern) const;
	HelperFunction* definedHelper(HelperFunction* entry);
	// The argument of a constructor call that is the implicit copy constructor, or null.
	const Expression* impliedCopy(const Expression& call);
	std::optional<bool> isPrvalue(const Expression& expression);
	bool declaresCopy(const std::string& type);
	// What a return has to evaluate so that a copy constructor runs where C++ runs it.
	const Expression& returnedExpression(const Statement& statement, const Type& type);
	// The constructor call "type(source)".
	const Expression& copiedExpression(const std::string& type, const Expression& source);
	// What "T x = source;" evaluates, so that a copy constructor runs where C++ runs it.
	const Expression& copyInitialiser(const Type& type, const Expression& source);
	void refuseUnrunCopy(const Expression& source, const Type& target, Id value, const std::string& place);
	const StructDecl* classOf(const Expression& expression);
	void refuseMixedCopy(const Expression& conditional, Id value);
	// Whether the struct an expression gives, if adlStructOf finds none, is known only by emitting it.
	bool typedOnlyByEmission(const Expression& expression);
	// The value of an object with no initialiser: what its default constructor gives, or else each member and
	// element by the same rule; zero where no constructor is involved.
	Id emitDefaultValue(const Type& type);
	Id emitDefaultMembers(const StructDecl& decl, const Type& type, const std::set<std::string>& listed);
	// The constructor calls emitDefaultValue made, which outlive the emission as the parser's calls do.
	std::vector<ExpressionPtr> _defaultCalls;
	// What a call can denote before its arguments are known: every function of every name the
	// parser found for it (not the ones argument-dependent lookup adds).
	std::vector<HelperFunction*> helpersCalled(const Expression& call);
	// A member call's receiver is the argument of the first parameter, "this", and is already evaluated.
	// A call that leaves out trailing arguments takes the defaults of the function it chose: a copy of each is
	// appended to a copy of the call (returned; null when none is missing), and its value to prepared when that holds the others.
	void foldDefaultSizeof(Expression& expression, const Parameter& target, const FunctionDecl& definition, size_t parameterIndex);
	ExpressionPtr takeDefaultArguments(const Expression& call, const FunctionDecl& definition, size_t objects, std::vector<Id>& prepared);
	HelperFunction* resolveOverload(const Expression& call, const std::vector<HelperFunction*>& set,
		const std::vector<const FunctionTemplate*>& templates, const std::set<std::string>& adl,
		std::vector<Id>& prepared, const Expression* receiver = nullptr);
	// The member function templates of a struct that a call through "." names, or none.
	void requireInferableMix(const std::string& name, const std::vector<HelperFunction*>& plain,
		const std::vector<const FunctionTemplate*>& templates, const std::vector<TemplateArgument>& given);
	std::vector<const FunctionTemplate*> memberTemplatesOf(const std::string& owner, const std::string& member) const;
	std::set<std::string> _memberTemplateNames;
	const Type* returningType(const Expression& call, std::string (*aspect)(const Type&));
	// Non-empty while emitting a default argument expression, pinning lookup to the declaration that wrote it.
	std::optional<size_t> _callerOrderOverride;
	size_t callerOrder() const { return _callerOrderOverride.value_or((_helper ? _helper : _entryPoint)->order); }
	// Where a call is instantiated, as clang places it: for a call in a template's instance, after the function
	// outside any template whose call led to the instance; for any other call, the caller.
	size_t instantiationOrder() const {
		const auto instance = _helper ? _instanceOf.find(_helper) : _instanceOf.end();
		return instance == _instanceOf.end() ? callerOrder() : instance->second->rootOrder;
	}
	// Whether a template is declared too late for the caller. A struct's member template is not: it is visible
	// wherever it can be named.
	bool declaredBelow(const FunctionTemplate& declaration) const {
		return declaration.memberOf.empty() && declaration.order > callerOrder();
	}
	void noteCall(const FunctionDecl& callee);
	bool isPlainVariable(const Expression& expression) const;
	bool isWholeVariable(const Expression& expression);
	struct PointerFit {
		Type element;
		Type wanted;
		std::vector<uint32_t> shape;
		std::vector<uint32_t> wantedShape;
		bool matches = false;
	};
	PointerFit pointerFit(const Binding& array, const Type& parameter);
	// What a call's argument is, as far as choosing an overload cares: a value, a variable
	// (a place a reference can bind), a local array (what a pointer parameter takes), or a
	// texture or sampler. Only the first two are evaluated.
	struct OverloadArgument {
		enum class Kind { Value, Variable, Array, Resource } kind = Kind::Value;
		const Expression* expression = nullptr;
		const Binding* binding = nullptr;
		Id value = InvalidId;
		std::optional<std::string> tag;
		// A non-const local of this function, which a mutable reference can name.
		bool changeable = false;
		// A variable of this function's own storage: a reference to thread memory binds only to it.
		bool inThread = false;
		// A place in the constant address space (a constant buffer, a file-scope constant, or a
		// constant reference parameter of this function): the only thing a constant reference binds.
		bool inConstant = false;
		// A place in device memory: the only thing a device reference binds.
		bool inDevice = false;
		// A place in threadgroup memory, and whether a device or threadgroup place may be written.
		bool inThreadgroup = false;
		bool writable = false;
		// Names a pointer or a buffer that is not a local array: not lowered as an argument.
		bool pointerLike = false;
		// The argument is nullptr.
		bool nullPointer = false;
		// &a[i], a + n or a - n on a buffer's pointer: binding is that buffer's, whose type it has.
		bool offsetPointer = false;
		// t[i] on an array of textures or samplers: binding is the array's, and the argument is one element.
		bool arrayElement = false;
		// An atomic lvalue that an overload takes by reference: not read, and it reaches no value parameter.
		bool atomicPlace = false;
		// The length "T (&a)[N]" would bind: none for a + n or &a[i], whose binding is the array stepped into.
		uint32_t arrayElements() const { return binding && !offsetPointer ? binding->arrayElements() : 0; }
		// Names a struct of texture and sampler pointers, which is not a value and is not evaluated.
		const StructDecl* resourceStruct = nullptr;
		// For a value that is a vector of this many components: whether it is written packed, which the value does
		// not carry. Unset where that cannot be told.
		uint32_t width = 0;
		std::optional<bool> packed;
		// Names a buffer's pointer: an entry point's own buffer, or the device or constant pointer
		// parameter of the calling helper.
		bool buffer() const {
			return (kind == Kind::Variable || offsetPointer) && !expression->fileScope && binding && binding->isPointer
				&& ((binding->isBuffer && binding->bufferPointeeType != InvalidId) || binding->elementPointer);
		}
	};
	OverloadArgument classifyArgument(const Expression& argument);
	bool isAtomicPlace(const OverloadArgument& argument);
	bool hasConstMember(const Expression& expression);
	bool hasPackedMember(const Expression& expression);
	std::optional<bool> prvalueConstness(const Expression& expression, bool allowEmit = true);
	OverloadArgument classifyReceiver(const Expression& receiver, std::optional<bool>& constValue,
		bool allowEmit = true);
	// Qualification orders two references or two pointers of one conversion rank (the one to a
	// non-const object is better); -1 where it does not apply.
	struct ConversionCost { int rank = kNoConversion; int qualification = -1; };
	// enumTag is the argument's enum, empty for none; a scoped one does not get here.
	ConversionCost scalarConversionCost(ScalarKind fromKind, ScalarKind toKind, const std::string& enumTag) const;
	ConversionCost conversionCost(const OverloadArgument& argument, const Parameter& parameter);
	ConversionCost receiverCost(const OverloadArgument& object, bool constValue, const Parameter& parameter);
	std::string describeOverloads(const std::vector<HelperFunction*>& entries) const;
	HelperFunction* selectBestOverload(const std::string& name,
		const std::vector<std::pair<HelperFunction*, std::vector<ConversionCost>>>& viable,
		const std::function<bool(const HelperFunction*, const HelperFunction*)>& moreSpecialized = {}) const;
	std::string linkageName(const FunctionDecl& helper) const {
		return _overloadedNames.count(helper.name) ? helperKey(helper, _overloadedNames) : helper.name;
	}
	Id helperFunctionId(HelperFunction& helper);
	Id helperFunctionType(const HelperFunction& helper);
	std::pair<Stage, const FunctionDecl*> helperScope(const HelperFunction& helper) const;
	void emitLibraryHelpers();
	void emitImports();
	bool isExported(const FunctionDecl& helper) const;
	bool isMemberName(const std::string& name) const {
		const size_t tail = name.rfind("::");
		return tail != std::string::npos && _unit.findStruct(name.substr(0, tail));
	}
	void linkageAttributes(Id function, const std::string& name, uint32_t type);
	Id helperParameterType(const Type& type);
	void rejectAliasedReferenceArguments(const Expression& call, const FunctionDecl& definition,
		size_t first, const Expression* receiver);
	HelperFunction& pointerSpecialisation(const Expression& call, HelperFunction& generic,
		size_t first, std::vector<Id>& arrays, std::vector<Id>& offsets, std::vector<std::pair<Id, Id>>& copyOuts);
	// "&s.m" given to a thread pointer parameter, which is passed like a reference to s.m: copied in and out.
	static bool isThreadMemberAddress(const Parameter& parameter, const Expression& argument);
	// The pointer value a device or constant pointer argument passes: the whole
	// buffer its name binds, checked against the parameter's address space.
	bool pointerForm(const Expression& expression);
	bool isBufferElement(const Expression& element);
	// A null pointer constant ([conv.ptr]): nullptr or an integer literal 0.
	static bool isNullPointerConstant(const Expression& expression);
	static bool isNullptr(const Expression& expression) {
		return expression.kind == ExpressionKind::Identifier && expression.name == "nullptr";
	}
	// bool(e) and static_cast<bool>(e).
	static bool isBoolConversion(const Expression& expression);
	// The bool a pointer, an array or nullptr converts to ([conv.bool]), or none for anything else.
	std::optional<Id> emitPointerTruth(const Expression& expression);
	Id pointerAddress(const Expression& pointer, const Binding& root, const std::string& what);
	Id nullPointer(const Type& pointee);
	const Binding* pointerRoot(const Expression& expression);
	// What "&place" points at when the place is a member, element or reference in device or constant memory;
	// null for any other operand.
	const Binding* placeAddressRoot(const Expression& addressOf);
	const Binding* castRoot(const Expression& cast);
	// A device or constant pointer member used as a pointer, as s.p or n->next is.
	bool isBufferPointerMember(const Expression& expression);
	// One element of what a pointer of this type points at: what a cast or a pointer member is typed by.
	Binding pointeeBinding(const Type& target);
	Id pointerCastValue(const Expression& cast);
	Id pointerValueOf(const Binding& binding);
	Binding pointerTempBinding(const Expression& expression);
	bool hasSideEffects(const Expression& expression);
	const Expression* pointerTailRoot(const Expression& tail);
	std::function<const Expression*(const Expression&)> pointerTailResolver() {
		return [this](const Expression& tail) { return pointerTailRoot(tail); };
	}
	Id pointerStep(const Binding& root, Id base, const Expression* offset, bool negate);
	void declarePointerLocal(const VariableDeclaration& declaration, const Type& type);
	bool assignPointerLocal(const Expression& left, const Expression& right, std::optional<BinaryOperator> compound);
	void assignPointerMember(const Expression& left, const Expression& right, std::optional<BinaryOperator> compound);
	std::optional<Id> emitPointerComparison(const Expression& expression);
	std::optional<Id> emitPointerDifference(const Expression& expression);
	const Expression* arrayPointerDifference(const Expression& expression);
	bool pointsIntoConstantArray(const Expression* expression);
	void makeReassignedPointersVariables(const std::vector<Parameter>& parameters, const Statement& body);
	Id bufferPointerArgument(const Expression& argument, const Parameter& parameter,
		const std::string& what);
	Id referenceArgument(const Expression& argument, const Parameter& parameter,
		const std::string& function, size_t position, std::vector<std::pair<Id, Id>>& copyOuts, Id preAddress = InvalidId);
	Id resourceArgument(const Expression& argument, const Parameter& parameter,
		const std::string& function, Binding& named);
	Id resourcePointee(const Type& type, bool atomic = false);
	Id emitTextureAtomic(const Expression& call, const Binding& texture);
	void emitHelper(const HelperFunction& helper);
	// What tells a variable from another of its name: an entry point's buffer has no id, only its member of the
	// block, and a thread pointer only the names it is rewritten into.
	using VariableKey = std::tuple<Id, uint32_t, bool, std::string, const void*>;
	static VariableKey variableKey(const Binding& binding) {
		return { binding.id, binding.memberIndex, binding.isBuffer, binding.pointerBase, binding.resourceFields.get() };
	}
	// The function a lambda was last created in and the variables its hidden captures named there.
	struct LambdaHome {
		const FunctionDecl* function = nullptr;
		std::map<std::string, VariableKey> captured;
	};
	std::map<std::string, LambdaHome> _lambdaHomes;
	// Types a lambda's captures, at the initialiser that creates it; nothing for any other expression.
	void resolveLambdas(const Expression* expression);
	void resolveLambda(const Expression& list);
	Id emitLambda(const Expression& list);
	// The arguments a call of a lambda passes for its hidden captures.
	std::vector<ExpressionPtr> hiddenArguments(const StructDecl& closure, size_t line);
	void bindCaptures(const FunctionDecl& definition);
	bool hasHiddenCaptures(const std::string& structName) const;
	void emitHelperReturn(const Statement& statement);
	void emitVoidReturnValue(const Expression& expression, const std::string& quoted);
	bool emitVoidCall(const Expression& call, const std::string* returnedBy);
	void emitVoidConditional(const Expression& expression, const std::string* returnedBy);
	bool returnsVoid(const FunctionDecl& function) const;
	const Type& returnTypeOf(const FunctionDecl& function) const;
	void deduceReturnType(HelperFunction& helper);
	Type deducedTypeOf(const Expression& returned, Id value, const std::string& quoted);
	Type deducedShapeOf(const Expression& returned, Id value, const std::string& quoted);
	void flushDeferredFunctions();
	Id emitRoundHalfAway(Id value, Id type, uint32_t bits);
	Id emitSignExact(Id value, Id type, uint32_t bits);
	Id emitNextAfter(Id x, Id y, Id type);
	struct FloatBits {
		Id bits, field, fraction, isZero, isDenormal, highestBit;
	};
	FloatBits emitFloatBits(Id value);
	Id emitIlogb(Id value, Id type);
	Id emitClassify(const std::string& name, const std::vector<Id>& values, Id type);
	Id emitIntegerBuiltin(const MathBuiltin& builtin, std::vector<Id>& values, Id type);
	Id emitComposedMath(MathShape shape, const std::vector<Id>& values, Id type, bool preciseVariant = false);
	std::string atomicBoolMember(const std::string& name, int depth = 0) const;
	void rejectAtomicBoolValue(const Type& type) const;
	Id atomicMemberAddress(const Expression& element, const std::string& function, ScalarKind& held);
	Id atomicCastAddress(const Expression& cast, const std::string& function, ScalarKind& held);
	// held is the scalar the atomic holds: Int, UInt, Float or Bool.
	Id atomicAddress(const Expression& argument, const std::string& function, ScalarKind& held);
	Id atomicToBits(Id value);
	Id atomicFromBits(Id bits, Id type);
	Id atomicFloatAddLoop(Id address, Id scope, Id semantics, Id added);
	Id atomicFloatOperation(const std::string& name, Id address, Id scope, Id semantics, Id value);
	Id emitAtomicCall(const Expression& expression);
	Id emitSimdCall(const Expression& expression, const std::string& name);
	Id emitVoteMember(const Expression& call);
	Id subgroupBuiltin(spirv::BuiltInValue builtin);
	std::optional<uint32_t> checkModulo(const Expression& argument, const std::string& function, bool quad);
	void appendSubgroupBuiltins();
	void requireDemoteToHelper();
	Id helperInvocationInput();
	Id atomicSemantics(uint32_t order, uint32_t memory);
	uint32_t atomicMemory(const Expression* flags, const std::string& function);
	void memoryFlags(const Expression& flags, const std::string& function, uint32_t& semantics, bool& crossesWorkgroup);
	void requireMemFlagsCast(const Expression& cast);
	void requireNoMemFlags(const Type& type, const std::string& what);
	Id emitAtomicCompareExchange(const Expression& expression);
	Id emitSelectCall(const Expression& expression);
	Id emitAllAnyCall(const Expression& expression, const std::string& name);
	Id emitMatrixCall(const Expression& expression, const std::string& name);
	void emitBarrierCall(const Expression& expression);
	void emitFenceCall(const Expression& expression);
	// Converts the arguments of a math builtin that takes a bfloat to float, or refuses the call.
	void promoteBFloatArguments(const MathBuiltin& builtin, std::vector<Id>& values);
	// floatVariant: the qualified name of a metal::fast or metal::precise call, whose arguments are
	// converted to float (see floatVariantResult).
	Id emitMathBuiltin(const MathBuiltin& builtin, const std::vector<ExpressionPtr>& arguments,
		const std::string* floatVariant = nullptr);
	Id floatVariantResult(Id value, const std::string& function);
	Id emitPackBuiltin(const PackBuiltin& builtin, const std::vector<ExpressionPtr>& arguments);
	Id emitFieldPackBuiltin(const FieldPackBuiltin& builtin, const std::vector<ExpressionPtr>& arguments);
	Id emitInterleaveBuiltin(const std::string& name, const std::vector<ExpressionPtr>& arguments);
	Id emitSignedFieldToFloat(Id word, uint32_t width, uint32_t shift);
	// The conversions of one field per component, which the pixel data types share with <metal_pack>.
	Id unpackNormalized(Id words, PackEncoding encoding, uint32_t bits, uint32_t n);
	Id roundProduct(Id f, const std::vector<uint32_t>& maxima);
	Id packNormalized(Id floats, PackEncoding encoding, uint32_t bits, uint32_t n);
	Id unpackFields(const FieldPackBuiltin& builtin, Id word);
	Id packFields(const FieldPackBuiltin& builtin, Id floats);
	Id packSignedFields(const FieldPackBuiltin& builtin, Id floats);
	Id packFloatConstant(Id type, float value);
	// A float rounded to half ahead of the narrowing, where that is exact.
	Id roundedForHalf(Id value, Id type);
	Id packConstantVector(ScalarKind kind, const std::vector<uint32_t>& words);
	Id glslInstruction(uint32_t instruction, Id type, const std::vector<Id>& operands);
	Id normalizedQuotient(Id magnitudes, uint32_t period, uint32_t count);
	Id emitConstruct(const Expression& expression);
	Id emitConstructList(const Expression& expression, Id toType);
	Id emitMatrixFromValue(const Expression& argument, const Type& target, Id toType,
		const std::string& spelled);
	Id emitInitListValue(const Type& target, const Expression& list);
	struct InitPlan;
	struct InitSlot {
		size_t index = 0;
		const InitializerElement* element = nullptr;
		std::shared_ptr<InitPlan> group;
		// An array member without braces of its own: the list its elements are in, from index on.
		const std::vector<InitializerElement>* elided = nullptr;
	};
	struct InitPlan {
		const StructDecl* decl = nullptr;
		std::vector<InitSlot> slots;
	};
	struct DroppedInit {
		InitSlot slot;
		const Type* field;
	};
	void planStructElements(const StructDecl& decl, const std::vector<InitializerElement>& elements,
		size_t& cursor, std::vector<std::optional<Id>>& values, bool elided, InitPlan& plan,
		std::vector<DroppedInit>& dropped);
	bool startsAtPointer(const StructDecl& decl, const Expression& element);
	Id emitPointerMemberValue(const Type& field, const Expression& expression);
	Id emitInitSlot(const Type& field, const InitSlot& slot, std::vector<std::optional<Id>>& values);
	Id emitInitPlan(const Type& target, const InitPlan& plan, std::vector<std::optional<Id>>& values);
	Id emitStructElements(const Type& target, const StructDecl& decl, const std::vector<InitializerElement>& elements,
		std::vector<std::optional<Id>>& values);
	void discardLifted(const std::function<void()>& emit);
	Id emitListScalarValue(const Type& target, const Expression& expression, bool dropExcess = false);
	void checkAndDiscard(const Expression& expression);
	Id convertListScalar(Id value, const Type& target, const Expression& expression);
	bool canFoldExpression(const Expression& expression, const std::string& excluded = {});
	const StructDecl* structOf(const Expression& expression);
	Id emitSwizzle(const Expression& expression);
	Id emitIdentifier(const Expression& expression);
	Id loadFrom(Id pointer, Id pointeeType);
	Id promotedTo(uint32_t components) const;
	Id convert(Id value, Id fromType, Id toType);
	void refusePixel(Id type);
	// Pixel data types (sema/pixel_types.cpp): the declaration of the one a type is, or null; the ALU value of
	// stored bits and back. pixelValue is the ALU value of a pixel data type and any other value as it is.
	const StructDecl* pixelOf(Id type);
	Id pixelAluType(const StructDecl& decl);
	Id pixelBits(Id pixel, const StructDecl& decl);
	Id pixelLoad(Id pixel, const StructDecl& decl);
	Id pixelStore(Id value, const StructDecl& decl, Id pixelType);
	Id pixelValue(Id value);
	Id srgbToLinear(Id bytes);
	// The packed float formats of 8.7.4 and 8.7.5, between a uint and a float3.
	Id unpackRg11b10(Id word);
	Id packRg11b10(Id value);
	Id unpackRgb9e5(Id word);
	Id packRgb9e5(Id value);
	Id convertArray(Id value, Id fromType, Id toType);
	Id convertElement(Id value, Id fromType, Id toType);
	Id convertStruct(Id value, const TypeTable::StructForm& from, const TypeTable::StructForm& to, Id toType);
	Id composeStruct(Id type, const std::vector<uint32_t>& parts);
	Id constantStruct(Id type, const std::vector<uint32_t>& parts);
	Id convertImplicit(Id value, Id toType);
	Id asCondition(Id value);
	Id emitCondition(const Expression& expression);
	Id broadcast(Id value, Id vectorType);

	// bfloat.cpp
	Id perLane(Id value, Id toType, const std::function<Id(Id)>& lane);
	Id widenBFloat(Id value);
	Id narrowBFloat(Id value);
	Id shuffle(Id type, Id first, Id second, const std::vector<uint32_t>& lanes);
	Id bfloatBits(Id value);
	Id bfloatFromBits(Id bits);
	Id bfloatToFloat(Id value);
	Id floatToBFloat(Id value);
	Id integerForBFloat(Id value, Id type);
	Id convertBFloat(Id value, Id fromType, Id toType);
	Id castBFloat(Id value, Id fromType, Id toType);
	void rejectHalfBesideBFloat(Id left, Id right) const;
	Id emitBFloatUnary(UnaryOperator op, Id operand);
	Id emitBFloatOperation(BinaryOperator op, Id left, Id right);
};

} // namespace mslc
