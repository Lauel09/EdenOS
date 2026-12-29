#include "sema/emitter.h"
#include "translation_budget.h"

namespace mslc {

namespace {

// A host_name is any string, so it is escaped where the reflection holds it.
std::string jsonString(const std::string& text) {
	std::string quoted = "\"";
	for (const char c: text) {
		if (c == '"' || c == '\\') {
			quoted += '\\';
			quoted += c;
		} else if (static_cast<unsigned char>(c) < 0x20) {
			const char* const digits = "0123456789abcdef";
			quoted += std::string("\\u00") + digits[(c >> 4) & 0xF] + digits[c & 0xF];
		} else {
			quoted += c;
		}
	}
	return quoted + "\"";
}

}

// Emits one entry point: its parameters, its OpEntryPoint, its execution
// modes and its function. Everything stage-dependent is decided from
// _entryPoint, which the caller points at the one being emitted. functionType
// is the module's one void function type.
void Emitter::emitEntryPoint(Id functionType) {
	const bool fragmentImageblock = _entryPoint->stage == Stage::Fragment && (
		std::any_of(_entryPoint->parameters.begin(), _entryPoint->parameters.end(),
			[](const Parameter& parameter) { return parameter.attributes.imageblockData; })
		|| (structValue(_entryPoint->returnType) && std::any_of(structValue(_entryPoint->returnType)->fields.begin(),
			structValue(_entryPoint->returnType)->fields.end(),
			[](const StructField& field) { return field.attributes.imageblockData; })));
	if (fragmentImageblock) {
		// Fragment imageblock access needs ordered fragment storage. Keep the entry point available for the API's
		// required pipeline-creation error without emitting code which could be run accidentally.
		_imageblockReflection = "\t\t\t\"fragment_imageblock\": true,\n";
	} else {
		declareParameters();
		declareStageOutputs();
	}

	spirv::ExecutionModelValue model = spirv::ExecutionModel::GLCompute;
	if (_entryPoint->stage == Stage::Vertex) {
		model = _entryPoint->patchTopology
			? spirv::ExecutionModel::TessellationEvaluation : spirv::ExecutionModel::Vertex;
	} else if (_entryPoint->stage == Stage::Fragment) {
		model = spirv::ExecutionModel::Fragment;
	} else if (_entryPoint->stage == Stage::Object) {
		model = spirv::ExecutionModel::TaskEXT;
	} else if (_entryPoint->stage == Stage::Mesh) {
		model = spirv::ExecutionModel::MeshEXT;
	}

	// The entry point's own id has to exist before it is named in
	// OpEntryPoint, so it is allocated here rather than after.
	_entryPointId = _builder.nextId();

	_builder.setSection(spirv::Section::EntryPoints);
	{
		std::vector<uint32_t> operands = {
			static_cast<uint32_t>(model), _entryPointId
		};
		spirv::Builder::appendString(operands, _entryPoint->apiName());
		for (Id id: _interface) {
			operands.push_back(id);
		}
		_builder.emit(spirv::OpEntryPoint, operands);
	}

	// mslc models Metal's safe math (__METAL_FAST_MATH__ is 0), so signed zeros,
	// infinities and NaNs must survive. Without this a NIR driver folds x * 0 and
	// x + (-x). The capability is core from SPIR-V 1.4; Vulkan needs
	// shaderSignedZeroInfNanPreserveFloat32. The 16-bit mode is added in run()
	// once it is known whether the module uses half.
	if (!_floatControlsDeclared) {
		_builder.emitNoResult(spirv::OpCapability,
			{ static_cast<uint32_t>(spirv::Capability::SignedZeroInfNanPreserve) });
		_floatControlsDeclared = true;
	}
	_builder.setSection(spirv::Section::ExecutionModes);
	_builder.emitNoResult(spirv::OpExecutionMode, { _entryPointId,
		static_cast<uint32_t>(spirv::ExecutionMode::SignedZeroInfNanPreserve), 32u });
	_entryPointIds.push_back(_entryPointId);
	if (_entryPoint->patchTopology) {
		_types.requireCapability(spirv::Capability::Tessellation);
		_builder.emitNoResult(spirv::OpExecutionMode, { _entryPointId,
			static_cast<uint32_t>(*_entryPoint->patchTopology == PatchTopology::Triangle
				? spirv::ExecutionMode::Triangles : spirv::ExecutionMode::Quads) });
		_builder.emitNoResult(spirv::OpExecutionMode, { _entryPointId,
			static_cast<uint32_t>(spirv::ExecutionMode::SpacingEqual) });
		_builder.emitNoResult(spirv::OpExecutionMode, { _entryPointId,
			static_cast<uint32_t>(spirv::ExecutionMode::VertexOrderCw) });
	}
	if (_entryPoint->stage == Stage::Kernel || _entryPoint->stage == Stage::Object
		|| _entryPoint->stage == Stage::Mesh) {
		// The workgroup size is a spec constant rather than a literal, so
		// indium can supply Metal's threadsPerThreadgroup through
		// VkSpecializationInfo at pipeline creation. A literal would be baked
		// in and the value the app asked for would be ignored.
		//
		// One set of SpecIds for the module, not one per entry point. indium
		// writes constantID 0, 1, 2 once per pipeline against the module it was
		// given, so a second compute entry point declaring its own 0, 1, 2 would
		// leave two decorated constants per id, which spirv-val accepts and no
		// driver can resolve: both entry points would read whichever the driver
		// picked.
		//
		// Created once and reused, so a module with several kernels still has
		// exactly three SpecId decorations and every LocalSizeId names the same
		// three ids. Emitting a second set is not a validation error, which is
		// why this has to be checked here and not by the suite alone.
		const auto& required = _entryPoint->requiredThreads;
		if (!required && _specLocalSize[0] == InvalidId) {
			const Id x = _builder.emitDeclTyped(spirv::OpSpecConstant, _uintType,
				{ _options.localSizeX });
			const Id y = _builder.emitDeclTyped(spirv::OpSpecConstant, _uintType,
				{ _options.localSizeY });
			const Id z = _builder.emitDeclTyped(spirv::OpSpecConstant, _uintType,
				{ _options.localSizeZ });
			_specLocalSize[0] = x;
			_specLocalSize[1] = y;
			_specLocalSize[2] = z;
			_builder.emit(spirv::OpDecorate, { x,
				static_cast<uint32_t>(spirv::Decoration::SpecId), 0u });
			_builder.emit(spirv::OpDecorate, { y,
				static_cast<uint32_t>(spirv::Decoration::SpecId), 1u });
			_builder.emit(spirv::OpDecorate, { z,
				static_cast<uint32_t>(spirv::Decoration::SpecId), 2u });
		}

		// The grid size of the threads a masked kernel keeps, also one set for the module. Their default is
		// the largest value, which keeps every thread, so a dispatch that does not know about them is not
		// changed. The ids are far from the ones a function constant takes (indium numbers those from 3).
		if (_masksGridSize && _gridSize[0] == InvalidId) {
			for (uint32_t i = 0; i < 3; ++i) {
				_gridSize[i] = _builder.emitDeclTyped(spirv::OpSpecConstant, _uintType, { 0xFFFFFFFFu });
				_builder.emit(spirv::OpDecorate, { _gridSize[i],
					static_cast<uint32_t>(spirv::Decoration::SpecId), kGridSizeSpecializationID + i });
			}
		}

		// A required size (MSL 5.1.3) is literal, so that specialization constants 0 to 2 cannot change it.
		for (size_t i = 0; i < 3; ++i) {
			_localSize[i] = required ? constantU32((*required)[i]) : _specLocalSize[i];
		}

		// OpExecutionModeId, not OpExecutionMode: a mode whose extra operands
		// are ids has its own instruction, and OpExecutionMode rejects id
		// operands outright.
		//
		// The section is set again here because the decorations above moved it
		// to the annotations, and an execution mode emitted from there lands
		// in the wrong section and is ignored.
		_builder.setSection(spirv::Section::ExecutionModes);
		if (required) {
			_builder.emit(spirv::OpExecutionMode, { _entryPointId,
				static_cast<uint32_t>(spirv::ExecutionMode::LocalSize),
				(*required)[0], (*required)[1], (*required)[2] });
		} else {
			_builder.emit(spirv::OpExecutionModeId, { _entryPointId,
				static_cast<uint32_t>(spirv::ExecutionMode::LocalSizeId),
				_localSize[0], _localSize[1], _localSize[2] });
		}
	}
	if (_entryPoint->stage == Stage::Mesh) {
		const auto mesh = std::find_if(_entryPoint->parameters.begin(), _entryPoint->parameters.end(),
			[](const Parameter& parameter) { return parameter.type.isMesh; });
		if (mesh == _entryPoint->parameters.end()) {
			throw CompileError("a mesh function needs one metal::mesh parameter");
		}
		_builder.setSection(spirv::Section::ExecutionModes);
		_builder.emit(spirv::OpExecutionMode, { _entryPointId,
			static_cast<uint32_t>(spirv::ExecutionMode::OutputVertices), mesh->type.meshMaxVertices });
		_builder.emit(spirv::OpExecutionMode, { _entryPointId,
			static_cast<uint32_t>(spirv::ExecutionMode::OutputPrimitivesEXT), mesh->type.meshMaxPrimitives });
		const auto topology = mesh->type.meshTopology == MeshTopology::Point ? spirv::ExecutionMode::OutputPoints
			: mesh->type.meshTopology == MeshTopology::Line ? spirv::ExecutionMode::OutputLinesEXT
			: spirv::ExecutionMode::OutputTrianglesEXT;
		_builder.emit(spirv::OpExecutionMode, { _entryPointId, static_cast<uint32_t>(topology) });
	}

	if (_entryPoint->stage == Stage::Fragment) {
		// Vulkan requires one of the two origin modes on a fragment entry
		// point, and Metal's framebuffer origin is upper left.
		_builder.setSection(spirv::Section::ExecutionModes);
		_builder.emit(spirv::OpExecutionMode, { _entryPointId,
			static_cast<uint32_t>(spirv::ExecutionMode::OriginUpperLeft) });
		if (_entryPoint->earlyFragmentTests) {
			_builder.emit(spirv::OpExecutionMode, { _entryPointId,
				static_cast<uint32_t>(spirv::ExecutionMode::EarlyFragmentTests) });
		}
		if (_rasterOrderGroup) {
			if (!_interlockExtensionDeclared) {
				std::vector<uint32_t> extension;
				spirv::Builder::appendString(extension, "SPV_EXT_fragment_shader_interlock");
				_builder.emit(spirv::OpExtension, extension);
				_interlockExtensionDeclared = true;
			}
			_types.requireCapability(_perSample ? spirv::Capability::FragmentShaderSampleInterlockEXT
				: spirv::Capability::FragmentShaderPixelInterlockEXT);
			_builder.emit(spirv::OpExecutionMode, { _entryPointId, static_cast<uint32_t>(_perSample
				? spirv::ExecutionMode::SampleInterlockOrderedEXT
				: spirv::ExecutionMode::PixelInterlockOrderedEXT) });
		}
		if (const StructDecl* decl = structValue(_entryPoint->returnType)) {
			for (const StructField& field: decl->fields) {
				if (field.attributes.stencil) {
					if (_entryPoint->earlyFragmentTests) {
						throw CompileError("a [[stencil]] output cannot be used in a fragment function with [[early_fragment_tests]]");
					}
					_builder.emit(spirv::OpExecutionMode, { _entryPointId,
						static_cast<uint32_t>(spirv::ExecutionMode::StencilRefReplacingEXT) });
					continue;
				}
				if (!field.attributes.depthMode) {
					continue;
				}
				if (_entryPoint->earlyFragmentTests) {
					throw CompileError("a [[depth]] output cannot be used in a fragment function with [[early_fragment_tests]]");
				}
				_builder.emit(spirv::OpExecutionMode, { _entryPointId,
					static_cast<uint32_t>(spirv::ExecutionMode::DepthReplacing) });
				if (*field.attributes.depthMode != DepthMode::Any) {
					_builder.emit(spirv::OpExecutionMode, { _entryPointId,
						static_cast<uint32_t>(*field.attributes.depthMode == DepthMode::Less
							? spirv::ExecutionMode::DepthLess : spirv::ExecutionMode::DepthGreater) });
				}
			}
		}
	}

	_builder.setSection(spirv::Section::Functions);
	const Id bodyFunction = _rasterOrderGroup ? _builder.nextId() : _entryPointId;
	// The function's own id has to be the one the entry point names, so it
	// is written explicitly rather than taken from the emit's return.
	_builder.emitDeclTypedAt(spirv::OpFunction, _voidType, bodyFunction,
		{ kFunctionControlNone, functionType });
	const Id entryBlock = _builder.nextId();
	const size_t body = _builder.functionsMark();
	beginBlock(entryBlock);
	if (fragmentImageblock) {
		terminate(spirv::OpReturn, { });
		_builder.emit(spirv::OpFunctionEnd, { });
		return;
	}

	if (_entryPoint->stage == Stage::Object || _entryPoint->stage == Stage::Mesh) {
		_meshExitLabel = _builder.nextId();
		_meshActiveVariable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, _boolType),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { _meshActiveVariable,
			_builder.emitDeclTyped(spirv::OpConstantTrue, _boolType, {}) });
		if (_entryPoint->stage == Stage::Object) {
			if (_objectGridVariable == InvalidId) {
				throw CompileError("an object function needs a mesh_grid_properties parameter");
			}
			_builder.emit(spirv::OpStore, { _objectGridVariable,
				_types.zero(_types.vector(ScalarKind::UInt, 3)) });
		} else {
			const Id invocation = _builder.emitTyped(spirv::OpLoad, _uintType,
				{ subgroupBuiltin(spirv::BuiltIn::LocalInvocationIndex) });
			const Id firstInvocation = _builder.emitTyped(spirv::OpIEqual, _boolType,
				{ invocation, constantU32(0) });
			const Id initialize = _builder.nextId();
			const Id initialized = _builder.nextId();
			_builder.emit(spirv::OpSelectionMerge, { initialized, kSelectionControlNone });
			terminate(spirv::OpBranchConditional, { firstInvocation, initialize, initialized });
			beginBlock(initialize);
			_builder.emit(spirv::OpStore, { _meshPrimitiveCountVariable, constantU32(0) });
			const uint32_t lanes = _meshType.meshTopology == MeshTopology::Point ? 1
				: _meshType.meshTopology == MeshTopology::Line ? 2 : 3;
			_builder.emit(spirv::OpStore, { _meshCullStagingVariable,
				_types.zero(_types.array(_uintType, _meshType.meshMaxPrimitives)) });
			_builder.emit(spirv::OpStore, { _meshIndicesStagingVariable,
				_types.zero(_types.array(_uintType, _meshType.meshMaxPrimitives * lanes)) });
			terminate(spirv::OpBranch, { initialized });
			beginBlock(initialized);
			_builder.emit(spirv::OpControlBarrier,
				{ constantU32(2), constantU32(2), constantU32(0x108) });
			_builder.emit(spirv::OpSetMeshOutputsEXT,
				{ constantU32(_meshType.meshMaxVertices), constantU32(_meshType.meshMaxPrimitives) });
		}
	}
	preloadBufferBases();
	loadStageInputs();
	loadSizeBuiltins();
	loadDerivedBuiltins();
	localizeBuiltins();
	emitGridMask();
	makeReassignedPointersVariables(_entryPoint->parameters, *_entryPoint->body);
	_helper = nullptr;
	emitFunctionBody(*_entryPoint->body);
	if ((_entryPoint->stage == Stage::Object || _entryPoint->stage == Stage::Mesh) && !_terminated) {
		terminate(spirv::OpBranch, { _meshExitLabel });
	}
	if (_entryPoint->stage == Stage::Object || _entryPoint->stage == Stage::Mesh) {
		beginBlock(_meshExitLabel);
		_builder.emit(spirv::OpControlBarrier,
			{ constantU32(2), constantU32(2), constantU32(0x108) });
		finishMeshEntryPoint();
	} else if (!_terminated) {
		terminate(spirv::OpReturn, { });
	}
	placePrologue(body, entryBlock);
	_builder.emit(spirv::OpFunctionEnd, { });
	if (_rasterOrderGroup) {
		_builder.emitDeclTypedAt(spirv::OpFunction, _voidType, _entryPointId,
			{ kFunctionControlNone, functionType });
		beginBlock(_builder.nextId());
		// The interlock orders execution. The barriers make the previous fragment's writes visible.
		const Id scope = constantU32(5); // QueueFamily
		constexpr uint32_t memory = 0x40 | 0x800; // UniformMemory | ImageMemory
		_builder.emitNoResult(spirv::OpBeginInvocationInterlockEXT, {});
		_builder.emitNoResult(spirv::OpMemoryBarrier, { scope, constantU32(memory | 0x4002) }); // Acquire | MakeVisible
		_builder.emitTyped(spirv::OpFunctionCall, _voidType, { bodyFunction });
		_builder.emitNoResult(spirv::OpMemoryBarrier, { scope, constantU32(memory | 0x2004) }); // Release | MakeAvailable
		_builder.emitNoResult(spirv::OpEndInvocationInterlockEXT, {});
		terminate(spirv::OpReturn, {});
		_builder.emit(spirv::OpFunctionEnd, {});
	}
	flushDeferredFunctions();

	// The helpers this entry point called, and the ones those called.
	for (size_t i = 0; i < _helperQueue.size(); ++i) {
		emitHelper(*_helperQueue[i]);
	}
	_helperQueue.clear();
	appendSubgroupBuiltins();
}

void Emitter::linkageAttributes(Id function, const std::string& name, uint32_t type) {
	std::vector<uint32_t> operands { function, static_cast<uint32_t>(spirv::Decoration::LinkageAttributes) };
	spirv::Builder::appendString(operands, name);
	operands.push_back(type);
	_builder.emit(spirv::OpDecorate, operands);
}

// Declarations come before every definition in a module's function section, so the
// helpers this unit calls and does not define are emitted before the first body.
void Emitter::emitImports() {
	_entryPoint = &_libraryScope;
	// What the unit emits as a body: its entry points, what it exports, and what
	// those call. A helper nothing reaches is not emitted, so it imports nothing.
	std::set<const FunctionDecl*> seen;
	std::vector<const FunctionDecl*> pending = _entryPoints;
	for (const FunctionDecl& helper: _unit.helpers) {
		// A member is reached through a receiver this scan cannot resolve, so every
		// member body counts as emitted: an import it needs must come before any body.
		if (isExported(helper) || (helper.body && isMemberName(helper.name))) {
			pending.push_back(&helper);
		}
	}
	std::vector<HelperFunction*> imports;
	while (!pending.empty()) {
		const FunctionDecl* function = pending.back();
		pending.pop_back();
		if (!seen.insert(function).second) {
			continue;
		}
		if (!function->expansionError.empty()) {
			// Its body was left in pieces.
			throw CompileError(function->expansionError);
		}
		std::vector<const Expression*> calls;
		collectCalls(*function->body, calls);
		for (const Expression* call: calls) {
			if (call->left->kind != ExpressionKind::Identifier) {
				continue;
			}
			const std::vector<HelperFunction*> called = helpersCalled(*call);
			for (HelperFunction* found: called) {
				if (found->definition->body) {
					pending.push_back(found->definition);
				} else if (called.size() > 1) {
					throw CompileError("\"" + found->definition->name + "(" + parameterSignature(*found->definition)
						+ ")\" is declared but defined elsewhere, and a call to it is chosen among overloads; "
						"importing one overload of a name is not lowered yet");
				} else {
					imports.push_back(found);
				}
			}
		}
	}
	for (HelperFunction* entry: imports) {
		if (std::any_of(entry->definition->parameters.begin(), entry->definition->parameters.end(),
			[](const Parameter& parameter) { return parameter.type.isPointer; })) {
			throw CompileError("\"" + entry->definition->name + "\" is declared but defined elsewhere, and "
				"takes a pointer parameter; a thread or threadgroup pointer is lowered per caller, so it cannot be a "
				"link-time symbol");
		}
		helperFunctionId(*entry);
	}
	for (size_t i = 0; i < _helperQueue.size(); ++i) {
		emitHelper(*_helperQueue[i]);
	}
	_helperQueue.clear();
}

bool Emitter::isExported(const FunctionDecl& helper) const {
	return helper.body && _options.exportOnly && _options.exportOnly->count(helper.name);
}

// A Linkage object exports each helper it defines that lowers without a stage, whether
// or not anything in the unit calls it: another unit's call is what makes it live.
void Emitter::emitLibraryHelpers() {
	_entryPoint = &_libraryScope;
	// The last entry point's push constants are not a library helper's.
	_textureFlags = {};
	// By index: emitting one can commit a template instance, which appends its lambdas' operator().
	for (size_t i = 0; i < _unit.helpers.size(); ++i) {
		const FunctionDecl& helper = _unit.helpers[i];
		if (!isExported(helper)) {
			continue;
		}
		TranslationBudget::currentFunction();
		if (std::any_of(helper.parameters.begin(), helper.parameters.end(),
			[](const Parameter& parameter) { return parameter.type.isPointer; })) {
			throw CompileError("helper \"" + helper.name + "\" takes a pointer parameter, which is lowered "
				"per caller, so it cannot be exported from a library");
		}
		try {
			linkageAttributes(helperFunctionId(_helpers.at(helperKey(helper, _overloadedNames))),
				linkageName(helper), kLinkageExport);
			// An auto export was emitted to deduce its type with no body open to follow.
			flushDeferredFunctions();
			for (size_t k = 0; k < _helperQueue.size(); ++k) {
				emitHelper(*_helperQueue[k]);
			}
			_helperQueue.clear();
		} catch (const StageError& error) {
			throw CompileError("helper \"" + helper.name + "\" cannot be exported from a library, which does "
				"not know the stage of its caller: " + error.what());
		}
	}
}

// Emits the whole module: the capabilities, the memory model and the
// file-scope globals once, then every entry point. Returns the reflection
// document.
std::string Emitter::run() {
	_builder.setSection(spirv::Section::Capabilities);
	_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::Shader) });
	if (std::any_of(_unit.functions.begin(), _unit.functions.end(), [](const FunctionDecl& function) {
		return function.stage == Stage::Object || function.stage == Stage::Mesh;
	})) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::MeshShadingEXT) });
		std::vector<uint32_t> extension;
		spirv::Builder::appendString(extension, "SPV_EXT_mesh_shader");
		_builder.emit(spirv::OpExtension, extension);
	}
	if (_options.linkageObject) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::Linkage) });
	}

	// The capability goes with the addressing model rather than with the block:
	// the model is declared whether or not the shader has a buffer, so a kernel
	// with no buffer parameter would otherwise name a capability it never
	// declared.
	_builder.setSection(spirv::Section::Capabilities);
	_builder.emit(spirv::OpCapability,
		{ static_cast<uint32_t>(spirv::Capability::PhysicalStorageBufferAddresses) });

	if (_unit.deviceCoherence) {
		_builder.setSection(spirv::Section::Capabilities);
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::VulkanMemoryModel) });
		_builder.emit(spirv::OpCapability,
			{ static_cast<uint32_t>(spirv::Capability::VulkanMemoryModelDeviceScope) });
	}

	_builder.setSection(spirv::Section::MemoryModel);
	// PhysicalStorageBuffer64 lets the shader reach buffers through the addresses in binding 0.
	_builder.emit(spirv::OpMemoryModel,
		{ static_cast<uint32_t>(spirv::AddressingModel::PhysicalStorageBuffer64),
		  static_cast<uint32_t>(_unit.deviceCoherence
			  ? spirv::MemoryModel::Vulkan : spirv::MemoryModel::GLSL450) });

	_uintType = _types.scalar(ScalarKind::UInt);
	_intType = _types.scalar(ScalarKind::Int);
	_boolType = _types.scalar(ScalarKind::Bool);
	_voidType = _types.voidType();

	// Before the parameters, since a constant's initialiser may name a struct
	// and a struct's members have to be declared before the constant that holds
	// one of them.
	declareGlobals();

	// The function type, declared once for the module. Every entry point is a
	// void function, and a duplicate OpTypeFunction is a hard validation
	// failure, so this cannot be emitted per entry point.
	_builder.setSection(spirv::Section::TypesGlobals);
	// No parameter count: like OpTypeStruct, the trailing variadic count is
	// derived from the instruction's word count and is not in the binary.
	// Writing one is read as a parameter type, which shows up as "Id is 0".
	const Id functionType = _builder.emitDecl(spirv::OpTypeFunction, { _voidType });
	_functionTypes[{ _voidType }] = functionType;

	_overloadedNames = overloadedNames(_unit);
	resolveSpecializations();
	// Where each name is first declared, so a call that finds it among several names can tell
	// whether it is visible yet.
	std::map<std::string, size_t> firstDeclared;
	for (const FunctionDecl& helper: _unit.helpers) {
		firstDeclared.emplace(helper.name, helper.order);
	}
	for (const FunctionDecl& helper: _unit.helpers) {
		if (!_overloadedNames.count(helper.name)) {
			if (helper.body) {
				HelperFunction& function = _helpers[helper.name];
				function.definition = &helper;
				// A struct's member is visible wherever the parser could name it: T::f in an instance reaches
				// a struct declared below the template.
				function.firstOrder = isMemberName(helper.name) ? 0 : firstDeclared.at(helper.name);
			}
			continue;
		}
		// An overloaded name has every signature registered, declared or defined, so a
		// call can be refused for the right one.
		const auto entry = _helpers.try_emplace(helperKey(helper, _overloadedNames));
		HelperFunction& function = entry.first->second;
		if (entry.second) {
			function.definition = &helper;
			function.firstOrder = isMemberName(helper.name) ? 0 : helper.order;
			_overloads[helper.name].push_back(&function);
		} else if (helper.body && !function.definition->body) {
			function.definition = &helper;
		}
	}
	// A name the unit only declares stands for the declaration. Not a standard library
	// redeclaration (a call to it is the builtin), and not a member, whose call
	// resolves through its struct.
	// (In an executable too: a call resolved among several names must see it, and then refuse it.)
	{
		for (const FunctionDecl& helper: _unit.helpers) {
			if (helper.body || helper.name.compare(0, stdlibPrefix.size(), stdlibPrefix) == 0
				|| isMemberName(helper.name) || _overloadedNames.count(helper.name)) {
				continue;
			}
			const auto entry = _helpers.try_emplace(helper.name);
			if (!entry.first->second.definition) {
				entry.first->second.definition = &helper;
				entry.first->second.firstOrder = firstDeclared.at(helper.name);
			}
		}
	}

	if (_options.linkageObject) {
		emitImports();
	}

	// One reflection entry per entry point, in the order they were selected.
	std::string document = "{\n";
	document += "\t\"reflection_version\": 2,\n";
	document += "\t\"entry_points\": [\n";

	for (size_t k = 0; k < _entryPoints.size(); ++k) {
		TranslationBudget::currentFunction();
		_entryPoint = _entryPoints[k];
		if (!_entryPoint->expansionError.empty()) {
			throw CompileError(std::to_string(_entryPoint->line) + ": " + _entryPoint->expansionError);
		}

		// Per entry point rather than per module: a name bound in one
		// function is not visible in another, the buffers are that entry
		// point's own, and the interface is the list this OpEntryPoint names.
		_bindings.clear();
		bindFileScopeArrays(_entryPoint->globalsBefore);
		_bufferMembers.clear();
		_bufferBoolTypes.clear();
		_bufferMatrixTypes.clear();
		_bufferPackedMembers.clear();
		_bufferBases.clear();
		_interface.clear();
		for (const FileScopeArray& array: _fileScopeArrays) {
			_interface.push_back(array.variable);
		}
		_reflection.clear();
		_imageblockReflection.clear();
		_imageblock.reset();
		_staticThreadgroupMemoryLength = 0;
		_argumentTypeReflection.clear();
		_textureEntryEnds.clear();
		_pixelSampledTextures.clear();
		_argumentBuffers.clear();
		_embeddedSamplers.clear();
		_fileScopeSamplerBindings.clear();
		_nextBinding = 0;
		// The address block is per entry point too, and clearing it with the
		// rest is what keeps a later change to when it is read from inheriting
		// the previous function's. Nothing reads it while _bufferMembers is
		// empty today, so this is not a fix for an observable case.
		_addressBlock = {};
		_textureFlags = {};
		_outputs.clear();
		_stageIn = nullptr;
		_sizeBuiltins.clear();
		_derivedBuiltins.clear();
		_globalInvocationVariable = InvalidId;
		_tileWorkgroupVariable = InvalidId;
		_numWorkgroupsVariable = InvalidId;
		_masksGridSize = false;
		_stageInputs.clear();
		_stageInputGroups.clear();
		_loadedParameters.clear();
		_inputBuiltins.clear();
		_attachmentIndices.clear();
		_hasFragCoordInput = false;
		_fragCoordParameter = nullptr;
		_fragCoordVariable = InvalidId;
		_perSample = false;
		_rasterOrderGroup = false;
		_nextPatchBuiltinLocation = 0;
		_terminated = false;
		_meshPayloadVariable = InvalidId;
		_meshPayloadType = {};
		_meshPayloadSize = 0;
		_meshPayloadAlignment = 0;
		_meshType = {};
		_meshVertexFields.clear();
		_meshPrimitiveFields.clear();
		_meshIndicesVariable = InvalidId;
		_meshIndicesStagingVariable = InvalidId;
		_meshCullVariable = InvalidId;
		_meshCullStagingVariable = InvalidId;
		_meshPrimitiveCountVariable = InvalidId;
		_objectGridVariable = InvalidId;
		_meshExitLabel = InvalidId;
		_meshActiveVariable = InvalidId;
		_meshMayHaveReturned = false;
		_selectionMerges.clear();
		_meshHasExplicitCull = false;

		try {
			emitEntryPoint(functionType);
			finishPushBlock();
			markPixelSampledTextures();
		} catch (const CompileError& error) {
			throw CompileError(std::to_string(_entryPoint->line) + ": " + error.what());
		}

		document += "\t\t{\n";
		document += "\t\t\t\"name\": " + jsonString(_entryPoint->apiName()) + ",\n";
		document += std::string("\t\t\t\"stage\": \"")
			+ (_entryPoint->stage == Stage::Kernel ? "compute"
				: _entryPoint->stage == Stage::Vertex ? "vertex"
				: _entryPoint->stage == Stage::Fragment ? "fragment"
				: _entryPoint->stage == Stage::Object ? "object" : "mesh")
			+ "\",\n";
		if (_entryPoint->userAnnotation) {
			document += "\t\t\t\"user_annotation\": " + jsonString(*_entryPoint->userAnnotation) + ",\n";
		}
		if (_entryPoint->patchTopology) {
			document += "\t\t\t\"patch_type\": \"" + std::string(*_entryPoint->patchTopology == PatchTopology::Triangle
				? "triangle" : "quad") + "\",\n";
			if (_entryPoint->patchControlPoints) {
				document += "\t\t\t\"patch_control_point_count\": "
					+ std::to_string(*_entryPoint->patchControlPoints) + ",\n";
			}
		}
		const std::array<uint32_t, 3> size = _entryPoint->requiredThreads.value_or(std::array<uint32_t, 3> {
			_options.localSizeX, _options.localSizeY, _options.localSizeZ });
		const std::string sizeJson = "[" + std::to_string(size[0]) + ", " + std::to_string(size[1]) + ", "
			+ std::to_string(size[2]) + "],\n";
		document += "\t\t\t\"local_size\": " + sizeJson;
		if (_entryPoint->requiredThreads) {
			document += "\t\t\t\"required_threads_per_threadgroup\": " + sizeJson;
		}
		if (_entryPoint->maxTotalThreadsPerThreadgroup) {
			document += "\t\t\t\"max_total_threads_per_threadgroup\": "
				+ std::to_string(_entryPoint->maxTotalThreadsPerThreadgroup) + ",\n";
		}
		if (_entryPoint->maxTotalThreadgroupsPerMeshGrid) {
			document += "\t\t\t\"max_total_threadgroups_per_mesh_grid\": "
				+ std::to_string(_entryPoint->maxTotalThreadgroupsPerMeshGrid) + ",\n";
		}
		if (_meshPayloadVariable != InvalidId) {
			document += "\t\t\t\"payload_memory_length\": " + std::to_string(_meshPayloadSize) + ",\n";
			document += "\t\t\t\"payload_memory_alignment\": " + std::to_string(_meshPayloadAlignment) + ",\n";
		}
		if (_entryPoint->stage == Stage::Mesh) {
			document += "\t\t\t\"mesh_shared_memory_length\": "
				+ std::to_string(_meshType.meshMaxPrimitives *
					((_meshType.meshTopology == MeshTopology::Point ? 1
						: _meshType.meshTopology == MeshTopology::Line ? 2 : 3) + 1) * sizeof(uint32_t)) + ",\n";
		}
		if (_masksGridSize) {
			document += "\t\t\t\"grid_size_spec_ids\": [" + std::to_string(kGridSizeSpecializationID) + ", "
				+ std::to_string(kGridSizeSpecializationID + 1) + ", "
				+ std::to_string(kGridSizeSpecializationID + 2) + "],\n";
		}
		document += _imageblockReflection;
		if (_staticThreadgroupMemoryLength) {
			document += "\t\t\t\"static_threadgroup_memory_length\": "
				+ std::to_string(_staticThreadgroupMemoryLength) + ",\n";
		}
		const std::set<const FunctionDecl*> reached = reachedFunctions();
		if (std::any_of(reached.begin(), reached.end(),
			[&](const FunctionDecl* function) { return _numSamplesReaders.count(function) > 0; })) {
			document += "\t\t\t\"num_samples_spec_id\": " + std::to_string(kNumSamplesSpecializationID) + ",\n";
		}
		const std::string functionConstants = functionConstantsJson(reached);
		if (!functionConstants.empty()) {
			document += "\t\t\t\"function_constants\": [" + functionConstants + "\n\t\t\t],\n";
		}
		const std::string optionalFunctionConstants = optionalFunctionConstantIndicesJson(reached);
		if (!optionalFunctionConstants.empty()) {
			document += "\t\t\t\"optional_function_constant_indices\": [" + optionalFunctionConstants + "],\n";
		}
		document += textureFlagsJson();
		document += storageMipCountsJson();
		if (!_argumentTypeReflection.empty()) {
			document += "\t\t\t\"argument_types\": [" + _argumentTypeReflection + "\n\t\t\t],\n";
		}
		document += "\t\t\t\"bindings\": [\n";
		document += _reflection;
		document += "\t\t\t],\n";
		document += "\t\t\t\"embedded_samplers\": [";
		for (size_t e = 0; e < _embeddedSamplers.size(); ++e) {
			const SamplerState& state = _embeddedSamplers[e].state;
			document += std::string(e ? "," : "") + "\n\t\t\t\t{ \"s_address\": \""
				+ samplerAddressName(state.sAddress)
				+ "\", \"t_address\": \"" + samplerAddressName(state.tAddress)
				+ "\", \"r_address\": \"" + samplerAddressName(state.rAddress)
				+ "\", \"mag_filter\": \"" + samplerFilterName(state.magFilter)
				+ "\", \"min_filter\": \"" + samplerFilterName(state.minFilter)
				+ "\", \"mip_filter\": \"" + samplerMipFilterName(state.mipFilter)
				+ "\", \"normalized_coordinates\": " + (state.normalizedCoordinates ? "true" : "false")
				+ ", \"compare_function\": \"" + samplerCompareName(state.compare) + "\", \"anisotropy\": "
				+ std::to_string(state.anisotropy) + ", \"border_color\": \"" + samplerBorderName(state.border)
				+ "\", \"lod_min\": " + lodNumber(state.lodMin) + ", \"lod_max\": " + lodNumber(state.lodMax)
				+ " }";
		}
		document += _embeddedSamplers.empty() ? "]\n" : "\n\t\t\t]\n";
		document += k + 1 < _entryPoints.size() ? "\t\t},\n" : "\t\t}\n";
	}

	document += "\t]\n}\n";

	if (_options.linkageObject) {
		emitLibraryHelpers();
	}
	checkReferenceWrites();

	// After the library helpers, which can be the only code that declares half.
	if (_types.declaresHalf()) {
		_builder.setSection(spirv::Section::ExecutionModes);
		for (const Id entry: _entryPointIds) {
			_builder.emitNoResult(spirv::OpExecutionMode, { entry,
				static_cast<uint32_t>(spirv::ExecutionMode::SignedZeroInfNanPreserve), 16u });
		}
	}

	// After every entry point, so a diagnostic about one function's own
	// interface comes before one about how two of them pair up.
	checkStageInterfacesAgree();

	// Lower the memory accesses in the entry points and all the helpers they emitted.
	if (_unit.deviceCoherence || _interlockExtensionDeclared) {
		if (!_unit.deviceCoherence) _types.requireCapability(spirv::Capability::VulkanMemoryModel);
		const Id scope = constantU32(_unit.deviceCoherence ? 1 : 5);
		if (!_builder.makeDeviceCoherent(scope)) {
			throw CompileError("this use of memory with the Vulkan memory model is not lowered");
		}
	}

	return document;
}

namespace {

// Emits into a copy of the builder until no helper parameter is newly found to need a Metal index (most modules
// need none, and are emitted once), nor a texture to need the image format of an atomic, and keeps the last copy. Returns
// the reflection document.
std::string emitSettled(spirv::Builder& builder, const TranslationUnit& unit,
	const std::vector<const FunctionDecl*>& entryPoints, const ModuleOptions& options, TextureFlagNeeds& needs,
	bool lowerDeadCode = false, bool* sawDeadCode = nullptr) {
	for (;;) {
		spirv::Builder attempt = builder;
		TypeTable types(attempt, unit, options.argumentBuffersTier2);
		TextureFlagNeeds found;
		Emitter emitter(attempt, unit, entryPoints, options, types, needs, found);
		if (lowerDeadCode) {
			emitter.lowerDeadCode();
		}
		std::string document = emitter.run();
		bool grew = false;
		for (const auto& [parameter, testsNull]: found) {
			const auto [known, added] = needs.emplace(parameter, testsNull);
			grew = grew || added || (testsNull && !known->second);
			known->second = known->second || testsNull;
		}
		if (!grew) {
			if (sawDeadCode) {
				*sawDeadCode = emitter.sawDeadCode();
			}
			builder = std::move(attempt);
			return document;
		}
	}
}

} // namespace

std::string emitModule(spirv::Builder& builder, const TranslationUnit& unit,
	const std::vector<const FunctionDecl*>& entryPoints, const ModuleOptions& options) {
	validateHelpers(unit, options.linkageObject);
	ModuleOptions chosen = options;
	if (options.linkageObject) {
		// Each helper is tried alone in a scratch module. One that needs a stage cannot be
		// exported; with an entry point it stays local to that stage's copies, and without
		// one nothing could ever call it, so it is an error.
		std::set<std::string> exportable;
		const std::vector<const FunctionDecl*> none;
		// By index: an attempt can commit a template instance, which appends its lambdas' operator().
		for (size_t i = 0; i < unit.helpers.size(); ++i) {
			const FunctionDecl& helper = unit.helpers[i];
			if (!helper.body || helper.isLocal) {
				continue;
			}
			ModuleOptions probe = options;
			probe.exportOnly = std::set<std::string> { helper.name };
			TranslationBudget::currentFunction();
			spirv::Builder scratch;
			TextureFlagNeeds needs;
			try {
				emitSettled(scratch, unit, none, probe, needs);
				exportable.insert(helper.name);
			} catch (const CompileError&) {
				if (entryPoints.empty()) {
					throw;
				}
			}
		}
		chosen.exportOnly = std::move(exportable);
	}
	TextureFlagNeeds needs;
	bool sawDeadCode = false;
	std::string result = emitSettled(builder, unit, entryPoints, chosen, needs, false, &sawDeadCode);
	if (sawDeadCode) {
		// Apple type-checks code after a return, but lowering it would put its types and
		// capabilities in the module, so it is lowered once more in a module that is dropped.
		spirv::Builder scratch;
		emitSettled(scratch, unit, entryPoints, chosen, needs, true);
	}
	return result;
}

} // namespace mslc
