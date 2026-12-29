#include "sema/emitter.h"

namespace mslc {

// The MSL spelling of a builtin, for a diagnostic that names it.
const char* builtinName(ParameterAttributes::Builtin builtin) {
	switch (builtin) {
		case ParameterAttributes::Builtin::ThreadPositionInGrid: return "thread_position_in_grid";
		case ParameterAttributes::Builtin::ThreadgroupPositionInGrid:
			return "threadgroup_position_in_grid";
		case ParameterAttributes::Builtin::ThreadPositionInThreadgroup:
			return "thread_position_in_threadgroup";
		case ParameterAttributes::Builtin::ThreadIndexInThreadgroup:
			return "thread_index_in_threadgroup";
		case ParameterAttributes::Builtin::ThreadsPerThreadgroup:
			return "threads_per_threadgroup";
		case ParameterAttributes::Builtin::ThreadgroupsPerGrid: return "threadgroups_per_grid";
		case ParameterAttributes::Builtin::ThreadsPerGrid: return "threads_per_grid";
		case ParameterAttributes::Builtin::DispatchThreadsPerThreadgroup:
			return "dispatch_threads_per_threadgroup";
		case ParameterAttributes::Builtin::VertexID: return "vertex_id";
		case ParameterAttributes::Builtin::InstanceID: return "instance_id";
		case ParameterAttributes::Builtin::BaseVertex: return "base_vertex";
		case ParameterAttributes::Builtin::BaseInstance: return "base_instance";
		case ParameterAttributes::Builtin::PositionInPatch: return "position_in_patch";
		case ParameterAttributes::Builtin::PatchID: return "patch_id";
		case ParameterAttributes::Builtin::Position: return "position";
		case ParameterAttributes::Builtin::FragCoord: return "frag_coord";
		case ParameterAttributes::Builtin::FrontFacing: return "front_facing";
		case ParameterAttributes::Builtin::SampleID: return "sample_id";
		case ParameterAttributes::Builtin::PrimitiveID: return "primitive_id";
		case ParameterAttributes::Builtin::SampleMask: return "sample_mask";
		case ParameterAttributes::Builtin::PointCoord: return "point_coord";
		case ParameterAttributes::Builtin::BarycentricCoord: return "barycentric_coord";
		case ParameterAttributes::Builtin::RenderTargetArrayIndex: return "render_target_array_index";
		case ParameterAttributes::Builtin::ViewportArrayIndex: return "viewport_array_index";
		case ParameterAttributes::Builtin::ThreadIndexInSimdgroup: return "thread_index_in_simdgroup";
		case ParameterAttributes::Builtin::SimdgroupIndexInThreadgroup:
			return "simdgroup_index_in_threadgroup";
		case ParameterAttributes::Builtin::ThreadsPerSimdgroup: return "threads_per_simdgroup";
		case ParameterAttributes::Builtin::SimdgroupsPerThreadgroup: return "simdgroups_per_threadgroup";
		case ParameterAttributes::Builtin::ThreadIndexInQuadgroup: return "thread_index_in_quadgroup";
		case ParameterAttributes::Builtin::QuadgroupIndexInThreadgroup:
			return "quadgroup_index_in_threadgroup";
		case ParameterAttributes::Builtin::QuadgroupsPerThreadgroup: return "quadgroups_per_threadgroup";
		case ParameterAttributes::Builtin::DispatchQuadgroupsPerThreadgroup:
			return "dispatch_quadgroups_per_threadgroup";
		case ParameterAttributes::Builtin::DispatchSimdgroupsPerThreadgroup:
			return "dispatch_simdgroups_per_threadgroup";
		case ParameterAttributes::Builtin::None: break;
	}

	return "unknown";
}

// builtinName of the parameter's builtin, or the alias the source wrote for it.
static const char* writtenBuiltinName(const Parameter& parameter) {
	return parameter.attributes.executionWidthAlias ? "thread_execution_width"
		: builtinName(*parameter.attributes.builtin);
}

// Whether Vulkan allows this builtin in this execution model. The dispatch
// ids are compute only and frag_coord is fragment only, and a module that
// used one in the wrong stage is rejected by validation rather than being a
// shader that quietly computes the wrong thing.
bool builtinAllowedInStage(ParameterAttributes::Builtin builtin, Stage stage) {
	switch (builtin) {
		case ParameterAttributes::Builtin::ThreadPositionInGrid:
		case ParameterAttributes::Builtin::ThreadgroupPositionInGrid:
		case ParameterAttributes::Builtin::ThreadPositionInThreadgroup:
		case ParameterAttributes::Builtin::ThreadIndexInThreadgroup:
		case ParameterAttributes::Builtin::ThreadsPerThreadgroup:
		case ParameterAttributes::Builtin::ThreadgroupsPerGrid:
		case ParameterAttributes::Builtin::ThreadsPerGrid:
		case ParameterAttributes::Builtin::DispatchThreadsPerThreadgroup:
		case ParameterAttributes::Builtin::SimdgroupIndexInThreadgroup:
		case ParameterAttributes::Builtin::SimdgroupsPerThreadgroup:
		case ParameterAttributes::Builtin::QuadgroupIndexInThreadgroup:
		case ParameterAttributes::Builtin::QuadgroupsPerThreadgroup:
		case ParameterAttributes::Builtin::DispatchQuadgroupsPerThreadgroup:
		case ParameterAttributes::Builtin::DispatchSimdgroupsPerThreadgroup:
			return stage == Stage::Kernel || stage == Stage::Object || stage == Stage::Mesh;
		// Apple takes these three in a fragment function as well, and rejects them in a vertex one.
		case ParameterAttributes::Builtin::ThreadIndexInSimdgroup:
		case ParameterAttributes::Builtin::ThreadsPerSimdgroup:
		case ParameterAttributes::Builtin::ThreadIndexInQuadgroup:
			return stage == Stage::Kernel || stage == Stage::Fragment
				|| stage == Stage::Object || stage == Stage::Mesh;
		case ParameterAttributes::Builtin::VertexID:
		case ParameterAttributes::Builtin::InstanceID:
		case ParameterAttributes::Builtin::BaseVertex:
		case ParameterAttributes::Builtin::BaseInstance:
			return stage == Stage::Vertex;
		case ParameterAttributes::Builtin::PositionInPatch:
		case ParameterAttributes::Builtin::PatchID:
			return stage == Stage::Vertex;
		case ParameterAttributes::Builtin::FragCoord:
		case ParameterAttributes::Builtin::FrontFacing:
		case ParameterAttributes::Builtin::SampleID:
		case ParameterAttributes::Builtin::PrimitiveID:
		case ParameterAttributes::Builtin::SampleMask:
		case ParameterAttributes::Builtin::Position:
		case ParameterAttributes::Builtin::PointCoord:
		case ParameterAttributes::Builtin::BarycentricCoord:
		case ParameterAttributes::Builtin::RenderTargetArrayIndex:
		case ParameterAttributes::Builtin::ViewportArrayIndex:
			return stage == Stage::Fragment;
		case ParameterAttributes::Builtin::None: break;
	}

	return false;
}

// A fragment built-in read from a parameter or a [[stage_in]] field (MSL 5.2.3.4, Table 5.5).
StageVariable Emitter::declareFragmentInput(const Type& type, ParameterAttributes::Builtin builtin,
	const std::string& what, Interpolation interpolation) {
	using Builtin = ParameterAttributes::Builtin;
	const std::string attribute = std::string("[[") + builtinName(builtin) + "]]";
	if (!builtinAllowedInStage(builtin, _entryPoint->stage)) {
		throw CompileError(std::string("builtin \"") + builtinName(builtin) + "\" is not available in a "
			+ (_entryPoint->stage == Stage::Kernel ? "kernel" : "vertex") + " function (" + what + ")");
	}

	const bool plain = !type.isPointer && !type.arrayLength && !type.isMatrix() && type.namedType.empty()
		&& !type.isPacked && !type.isAtomic && type.enumName.empty();
	const bool uintScalar = type.scalar == ScalarKind::UInt && type.vectorWidth == 0;
	spirv::BuiltInValue spvBuiltin = spirv::BuiltIn::SampleMask;
	const char* expected = "a uint scalar";
	bool fits = uintScalar;
	std::optional<spirv::CapabilityValue> capability;
	switch (builtin) {
		case Builtin::BarycentricCoord:
			if (interpolation == Interpolation::SamplePerspective
				|| interpolation == Interpolation::SampleNoPerspective
				|| interpolation == Interpolation::CentroidPerspective
				|| interpolation == Interpolation::CentroidNoPerspective
				|| interpolation == Interpolation::Flat) {
				throw CompileError(what + " is [[barycentric_coord]], which Metal accepts with center_perspective "
					"or center_no_perspective only");
			}
			spvBuiltin = interpolation == Interpolation::CenterNoPerspective
				? spirv::BuiltIn::BaryCoordNoPerspKHR : spirv::BuiltIn::BaryCoordKHR;
			expected = "a float2 or float3";
			fits = type.scalar == ScalarKind::Float && (type.vectorWidth == 2 || type.vectorWidth == 3);
			capability = spirv::Capability::FragmentBarycentricKHR;
			break;
		case Builtin::FrontFacing:
			spvBuiltin = spirv::BuiltIn::FrontFacing;
			expected = "a bool";
			fits = type.scalar == ScalarKind::Bool && type.vectorWidth == 0;
			break;
		case Builtin::PointCoord:
			spvBuiltin = spirv::BuiltIn::PointCoord;
			expected = "a float2";
			fits = type.scalar == ScalarKind::Float && type.vectorWidth == 2;
			break;
		case Builtin::SampleID:
			spvBuiltin = spirv::BuiltIn::SampleId;
			// Per-sample invocation: Vulkan needs the sampleRateShading feature.
			capability = spirv::Capability::SampleRateShading;
			_perSample = true;
			break;
		case Builtin::PrimitiveID:
			spvBuiltin = spirv::BuiltIn::PrimitiveId;
			// A fragment shader reads PrimitiveId only under Geometry (or mesh shading) in Vulkan.
			capability = spirv::Capability::Geometry;
			break;
		case Builtin::SampleMask: break;
		case Builtin::RenderTargetArrayIndex:
			spvBuiltin = spirv::BuiltIn::Layer;
			expected = "a uint, ushort or uchar";
			fits = (type.scalar == ScalarKind::UInt || type.scalar == ScalarKind::UShort
				|| type.scalar == ScalarKind::UChar) && type.vectorWidth == 0;
			capability = spirv::Capability::ShaderLayer;
			break;
		case Builtin::ViewportArrayIndex:
			spvBuiltin = spirv::BuiltIn::ViewportIndex;
			capability = spirv::Capability::ShaderViewportIndex;
			break;
		default: throw CompileError(what + " is " + attribute + ", which is not lowered yet");
	}
	if (!plain || !fits) {
		throw CompileError(what + " is " + attribute + ", which has to be " + expected);
	}
	if (!_inputBuiltins.insert(spvBuiltin).second) {
		throw CompileError(what + " repeats " + attribute + ", which a function takes once");
	}

	StageVariable input;
	input.valueType = declaredTypeOf(type);
	input.arrayOfOne = builtin == Builtin::SampleMask;
	const bool floating = builtin == Builtin::FrontFacing || builtin == Builtin::PointCoord
		|| builtin == Builtin::BarycentricCoord;
	input.interfaceType = builtin == Builtin::BarycentricCoord ? _types.vector(ScalarKind::Float, 3) : floating ? input.valueType
		: input.arrayOfOne ? _types.array(_types.scalar(ScalarKind::UInt), 1) : _types.scalar(ScalarKind::UInt);
	input.barycentricWidth = builtin == Builtin::BarycentricCoord ? type.vectorWidth : 0;
	input.variable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Input, input.interfaceType),
		{ static_cast<uint32_t>(spirv::StorageClass::Input) });
	if (capability) {
		_types.requireCapability(*capability);
	}
	if (builtin == Builtin::BarycentricCoord && !_barycentricExtensionDeclared) {
		std::vector<uint32_t> extension;
		spirv::Builder::appendString(extension, "SPV_KHR_fragment_shader_barycentric");
		_builder.emit(spirv::OpExtension, extension);
		_barycentricExtensionDeclared = true;
	}
	_interface.push_back(input.variable);
	_builder.emit(spirv::OpDecorate, { input.variable, static_cast<uint32_t>(spirv::Decoration::BuiltIn),
		static_cast<uint32_t>(spvBuiltin) });
	// VUID-StandaloneSpirv-Flat-04744: an integer fragment input is flat.
	if (!floating) {
		_builder.emit(spirv::OpDecorate, { input.variable, static_cast<uint32_t>(spirv::Decoration::Flat) });
	}
	return input;
}

// A parameter taken by value (a stage input, a builtin) lives in the thread
// address space, which is also what it gets with none written. Apple rejects
// any other, by name, so "device In in [[stage_in]]" is a mistake to report
// rather than a spelling to accept.
void requireThreadAddressSpace(const Parameter& parameter, const char* what) {
	if (parameter.type.addressSpace != AddressSpace::None
		&& parameter.type.addressSpace != AddressSpace::Thread) {
		throw CompileError("parameter \"" + parameter.name + "\" takes " + what + " by value, so it "
			"cannot be in the " + addressSpaceName(parameter.type.addressSpace) + " address space");
	}
}

// MSL does not require [[buffer(n)]] on an entry point's device or
// constant parameters: an unbinding parameter takes the lowest free buffer
// index (declareParameters). add.metal relies on this, since none of its
// pointers carry an attribute.
std::vector<const Parameter*> assignImplicitBindings(const FunctionDecl& entryPoint) {
	std::vector<const Parameter*> bound;

	for (const Parameter& parameter: entryPoint.parameters) {
		if (parameter.type.isMesh || parameter.type.isMeshGridProperties || parameter.attributes.payload
			|| parameter.type.addressSpace == AddressSpace::ObjectData) {
			continue;
		}
		if (parameter.attributes.bufferIndex || parameter.attributes.textureIndex
			|| parameter.attributes.samplerIndex || parameter.attributes.builtin
			|| parameter.attributes.stageIn || parameter.attributes.colorIndex
			|| parameter.attributes.threadgroupIndex
			|| parameter.type.addressSpace == AddressSpace::Threadgroup
			|| parameter.type.resource != ResourceKind::None || imageblockType(parameter.type)) {
			continue;
		}

		bound.push_back(&parameter);
	}

	return bound;
}

// Whether a value of this type would hold a mem_flags, directly, in a member or behind a member pointer.
static bool holdsMemFlags(const TranslationUnit& unit, const Type& type, std::set<std::string>& seen) {
	if (type.enumName == kMemFlagsType) {
		return true;
	}
	const StructDecl* decl = type.namedType.empty() || !seen.insert(type.namedType).second
		? nullptr : unit.findStruct(type.namedType);
	return decl && std::any_of(decl->fields.begin(), decl->fields.end(),
		[&](const StructField& field) { return holdsMemFlags(unit, field.type, seen); });
}

// The host or another stage would see mslc's own values of a mem_flags, which are not Apple's.
void Emitter::requireNoMemFlags(const Type& type, const std::string& what) {
	std::set<std::string> seen;
	if (holdsMemFlags(_unit, type, seen)) {
		throw CompileError(what + " cannot hold mem_flags, since the specification gives its values no representation "
			"outside the shader");
	}
}

// A device or constant pointer or reference parameter: a member of the binding-0 address block, and a
// Buffer entry in the reflection. An argument buffer's pointer member goes through here as a parameter of its
// own named "param.member" and says so by passing reflect false (its entry is the argument buffer's).
void Emitter::declareBufferParameter(const Parameter& parameter, size_t index, const ResourceIndex& bindingIndex,
	bool reflect, bool reflectType) {
	// A threadgroup pointer with no [[buffer]] is an argument of its own and was
	// handled above; with [[buffer]] Apple rejects it, and so does the check below.
	const AddressSpace space = parameter.type.addressSpace;
	if (space == AddressSpace::None) {
		throw CompileError("parameter \"" + parameter.name + "\": pointer parameter needs an "
			"explicit address space (device or constant)");
	}
	if (space != AddressSpace::Device && space != AddressSpace::Constant) {
		throw CompileError("parameter \"" + parameter.name + "\" needs a device or constant "
			"address space to be a buffer binding, not " + std::string(addressSpaceName(space)));
	}

	Id pointeeType = InvalidId;
	const StructDecl* structType = nullptr;

	if (!parameter.type.namedType.empty()) {
		// A Metal "device T*" is a buffer of T, so the element is the struct
		// laid out for an array rather than the Block-decorated form: Vulkan
		// requires a struct nested inside a Block to be laid out, and rejects a
		// Block-decorated struct inside an array. A struct reached directly is
		// the buffer itself, so it is the Block form.
		if (parameter.type.isPointer) {
			pointeeType = _types.arrayElementStruct(parameter.type.namedType);
		} else {
			pointeeType = _types.namedStruct(parameter.type.namedType);
		}

		if (pointeeType == InvalidId) {
			throw CompileError("parameter \"" + parameter.name + "\" refers to undeclared "
				"type \"" + parameter.type.namedType + "\"");
		}

		structType = _unit.findStruct(parameter.type.namedType);
	} else {
		// A matrix's layout is a MatrixStride, which SPIR-V only allows on a
		// struct member, and a buffer reached directly is not wrapped in one.
		pointeeType = declaredTypeOf(parameter.type);
	}

	// A buffer parameter's address is a member of the binding-0 block rather
	// than a descriptor of its own, so what a member points at is the
	// buffer's own type. A pointer parameter is a whole buffer, and
	// OpAccessChain rejects a non-composite base, so the element type is
	// wrapped in { T runtime_array[] } and the parameter indexes through
	// that -- for a struct element as much as for a scalar one.
	Id bufferPointee = pointeeType;
	// A bool is a byte in a buffer, so the reference's own memory is that byte (or
	// the bytes of a bool vector), mapped back to a bool where it is used.
	const bool matrixReference = !parameter.type.isPointer && parameter.type.isMatrix();
	if (matrixReference) {
		// { matrix m; }: the matrix is member 0, which carries its layout.
		bufferPointee = _types.matrixReferenceStruct(pointeeType);
	}
	const bool boolReference = !parameter.type.isPointer && _types.hasStorageForm(pointeeType);
	if (boolReference) {
		bufferPointee = _types.boolStorage(pointeeType);
	}
	bool isBuffer = false;
	if (parameter.type.isPointer) {
		bufferPointee = _types.blockStructFor(pointeeType, parameter.type.isPacked);
		isBuffer = true;
	}

	// The member index is this parameter's position among the buffer
	// parameters in declaration order, which is what indium fills in. It is
	// not the Metal index: that says which buffer the app bound there, and
	// goes in the reflection.
	const auto memberIndex = static_cast<uint32_t>(_bufferMembers.size());
	_bufferMembers.push_back(bufferPointee);
	if (boolReference) {
		_bufferBoolTypes[memberIndex] = pointeeType;
	}
	if (matrixReference) {
		_bufferMatrixTypes[memberIndex] = pointeeType;
	}
	if (!parameter.type.isPointer && parameter.type.isPacked) {
		_bufferPackedMembers.insert(memberIndex);
	}

	// The block is emitted after the loop, once every member is known.
	Binding binding;
	binding.isPointer = true;
	binding.pointeeType = pointeeType;
	binding.bufferPointeeType = bufferPointee;
	binding.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
	binding.structType = structType;
	binding.isBuffer = isBuffer;
	binding.pointeeMsl = parameter.type;
	binding.pointeeMsl.isPointer = false;
	binding.pointeeMsl.isConst = false;
	binding.readOnly = parameter.type.isConst
		|| parameter.type.addressSpace == AddressSpace::Constant;
	binding.memberIndex = memberIndex;
	binding.referencedLength = parameter.referencedLength;
	_bindings[parameter.name] = binding;

	// The Metal index says which buffer the app bound at that slot. Every
	// buffer of an entry point shares one block at binding 0, so it is not a
	// per-buffer descriptor binding and the reflection says which one instead.
	// The set is the one the block is actually declared in, which is 1 for a
	// fragment entry point.
	//
	// The separator goes before the entry rather than after it, because a
	// trailing comma makes the array a syntax error: json.load refuses
	// "Illegal trailing comma before end of array", so a reflection a reader
	// cannot parse is not a reflection. That is why the first binding is the
	// one that carries no comma.
	if (!reflect) {
		return;
	}
	addReflectionEntry("{ \"kind\": \"Buffer\", "
		+ metalIndexJson(bindingIndex)
		+ ", \"descriptor\": { \"set\": " + std::to_string(descriptorSet())
		+ ", \"binding\": 0 }"
		+ ", \"member\": " + std::to_string(memberIndex)
		+ ", \"param_index\": " + std::to_string(index)
		+ gateJson(parameter.attributes.functionConstant)
		+ ", \"name\": \"" + parameter.reflectedName() + "\" }");
	if (reflectType) {
		addArgumentTypeReflection("Buffer", index, binding.readOnly ? "Read" : "ReadWrite", reflectionTypeJson(binding.pointeeMsl));
	}
}

// Binds every entry point parameter: a builtin or resource attribute gets
// its own interface variable, and a buffer parameter is folded into a
// member of the binding-0 address block once every one of them is seen.
void Emitter::declareParameters() {
	// Everything an entry point takes or returns: buffers, threadgroup memory, stage inputs and outputs.
	for (const Parameter& parameter: _entryPoint->parameters) {
		requireNoMemFlags(parameter.type, "parameter \"" + parameter.name + "\"");
	}
	requireNoMemFlags(_entryPoint->returnType, "the value \"" + _entryPoint->name + "\" returns");
	if (_entryPoint->patchTopology) {
		for (const Parameter& parameter: _entryPoint->parameters) {
			if (!parameter.attributes.stageIn) continue;
			const StructDecl* patch = structValue(parameter.type);
			if (!patch) continue;
			for (const StructField& field: patch->fields) {
				if (field.type.isPatchControlPoint) {
					const StructDecl* point = _unit.findStruct(field.type.namedType);
					if (!point) continue;
					for (const StructField& member: point->fields) {
						if (member.attributes.attributeIndex) {
							_nextPatchBuiltinLocation = std::max(_nextPatchBuiltinLocation,
								*member.attributes.attributeIndex + 1);
						}
					}
				} else if (field.attributes.attributeIndex) {
					_nextPatchBuiltinLocation = std::max(_nextPatchBuiltinLocation,
						*field.attributes.attributeIndex + 1);
				}
			}
		}
	}
	const std::vector<const Parameter*> implicitlyBound = assignImplicitBindings(*_entryPoint);
	std::vector<std::pair<size_t, const Parameter*>> resources;

	// An unattributed buffer takes the lowest index that no [[buffer(n)]] anywhere in the list
	// claims and no earlier unattributed buffer took, not its position among them.
	std::map<const Parameter*, uint32_t> implicitBufferIndices;
	{
		std::set<uint32_t> taken;
		bool fromConstant = false;
		for (const Parameter& parameter: _entryPoint->parameters) {
			const auto& declared = parameter.attributes.bufferIndex;
			if (!declared) { continue; }
			if (const auto* fixed = std::get_if<uint32_t>(&*declared)) {
				taken.insert(*fixed);
			} else {
				fromConstant = true;
			}
		}
		// The lowest free index depends on the constant's value, so there is none to give here.
		if (fromConstant && !implicitlyBound.empty()) {
			throw CompileError("parameter \"" + implicitlyBound.front()->name + "\" has no [[buffer(n)]], and "
				"another parameter's buffer index is a function constant, so mslc cannot assign one; write it");
		}
		uint32_t next = 0;
		for (const Parameter* parameter: implicitlyBound) {
			while (taken.count(next)) { ++next; }
			if (next > 30) {
				throw CompileError("no 'buffer' resource location is available for parameter \""
					+ parameter->name + "\": every index up to 30 is taken");
			}
			implicitBufferIndices[parameter] = next;
			taken.insert(next);
		}
	}

	// Apple numbers the threadgroup arguments apart from the buffers: an explicit
	// [[threadgroup(n)]] keeps n, and one without takes the lowest free index, in order.
	std::map<const Parameter*, uint32_t> threadgroupIndices;
	{
		std::set<uint32_t> taken;
		for (const Parameter& parameter: _entryPoint->parameters) {
			if (parameter.attributes.imageblockData) continue;
			if (!parameter.attributes.threadgroupIndex) { continue; }
			if (parameter.type.addressSpace != AddressSpace::Threadgroup
				|| !(parameter.type.isPointer || parameter.isReference) || parameter.attributes.bufferIndex) {
				throw CompileError("parameter \"" + parameter.name + "\" has [[threadgroup(n)]], which a "
					"pointer or reference in the threadgroup address space takes, with no other index");
			}
			if (!taken.insert(*parameter.attributes.threadgroupIndex).second) {
				throw CompileError("parameter \"" + parameter.name + "\" reserves threadgroup index "
					+ std::to_string(*parameter.attributes.threadgroupIndex) + ", which another argument "
					"already has");
			}
			threadgroupIndices[&parameter] = *parameter.attributes.threadgroupIndex;
		}
		uint32_t next = 0;
		for (const Parameter& parameter: _entryPoint->parameters) {
			if (parameter.attributes.imageblockData) continue;
			if (parameter.type.addressSpace != AddressSpace::Threadgroup || parameter.attributes.bufferIndex
				|| threadgroupIndices.count(&parameter)) {
				continue;
			}
			if (!(parameter.type.isPointer || parameter.isReference)) {
				const ParameterAttributes& a = parameter.attributes;
				if (a.stageIn || a.builtin || a.colorIndex || a.textureIndex || a.samplerIndex) { continue; }
				throw CompileError("parameter \"" + parameter.name + "\" is a threadgroup value; a parameter in "
					"the threadgroup address space is a pointer or a reference");
			}
			while (taken.count(next)) { ++next; }
			if (next > 30) {
				throw CompileError("parameter \"" + parameter.name + "\" is past the last threadgroup index, 30");
			}
			taken.insert(next);
			threadgroupIndices[&parameter] = next;
		}
	}

	// Apple takes each built-in attribute once per function, and the position-like attributes in one
	// shape: all scalars, or all vectors of the same width. Its thread_index_in_threadgroup has to be a
	// uint when thread_position_in_threadgroup is one. Vulkan forbids two Input variables of one BuiltIn.
	std::optional<uint32_t> positionWidth;
	std::optional<ScalarKind> localPositionScalar;
	std::optional<ScalarKind> localIndexScalar;
	std::optional<ScalarKind> threadgroupSizeScalar;
	std::optional<ScalarKind> gridScalar;
	const auto checkPositionAttributes = [&](const Parameter& parameter) {
		using Builtin = ParameterAttributes::Builtin;
		const Builtin builtin = *parameter.attributes.builtin;
		const std::string name = std::string("parameter \"") + parameter.name + "\" is [[" + builtinName(builtin) + "]]";
		if (builtin == Builtin::ThreadIndexInThreadgroup) {
			localIndexScalar = parameter.type.scalar;
		} else if (builtin == Builtin::ThreadPositionInThreadgroup) {
			localPositionScalar = parameter.type.scalar;
		}
		// MSL 5.2.3.6: the thread position and the two threadgroup sizes are one type, and so are the thread
		// position in the grid and the grid size.
		if (builtin == Builtin::ThreadPositionInThreadgroup || builtin == Builtin::ThreadsPerThreadgroup
			|| builtin == Builtin::DispatchThreadsPerThreadgroup) {
			if (threadgroupSizeScalar && *threadgroupSizeScalar != parameter.type.scalar) {
				throw CompileError(name + ", which has to have the same element type as the function's "
					"thread_position_in_threadgroup, threads_per_threadgroup and dispatch_threads_per_threadgroup");
			}
			threadgroupSizeScalar = parameter.type.scalar;
		}
		if (builtin == Builtin::ThreadPositionInGrid || builtin == Builtin::ThreadsPerGrid) {
			if (gridScalar && *gridScalar != parameter.type.scalar) {
				throw CompileError(name + ", which has to have the same element type as the function's "
					"thread_position_in_grid and threads_per_grid");
			}
			gridScalar = parameter.type.scalar;
		}
		if (localIndexScalar == ScalarKind::UShort && localPositionScalar == ScalarKind::UInt) {
			throw CompileError(name + ", which has to be a uint when thread_position_in_threadgroup is a "
				"uint or a vector of uints");
		}
		if (builtin == Builtin::ThreadPositionInGrid || builtin == Builtin::ThreadgroupPositionInGrid
			|| builtin == Builtin::ThreadPositionInThreadgroup || builtin == Builtin::ThreadsPerThreadgroup
			|| builtin == Builtin::ThreadgroupsPerGrid || builtin == Builtin::ThreadsPerGrid
			|| builtin == Builtin::DispatchThreadsPerThreadgroup) {
			if (positionWidth && *positionWidth != parameter.type.vectorWidth) {
				throw CompileError(name + ", which has to be a scalar when the function's other position "
					"attributes are scalars, or a vector of the same width when they are vectors");
			}
			positionWidth = parameter.type.vectorWidth;
		}
	};
	std::optional<ScalarKind> subgroupScalar;
	std::optional<ScalarKind> quadgroupScalar;
	std::set<ParameterAttributes::Builtin> derivedBuiltinsSeen;
	for (size_t index = 0; index < _entryPoint->parameters.size(); ++index) {
		const Parameter& parameter = _entryPoint->parameters[index];
		const ParameterAttributes& attributes = parameter.attributes;
		if (attributes.rasterOrderGroup) {
			if (_entryPoint->stage != Stage::Fragment) {
				throw CompileError("[[raster_order_group(n)]] is valid only in a fragment function");
			}
			const bool orderedTexture = parameter.type.isTexture()
				&& parameter.type.textureAccess == TextureAccess::ReadWrite;
			const bool orderedBuffer = parameter.type.addressSpace == AddressSpace::Device
				&& (parameter.type.isPointer || parameter.isReference);
			if (!orderedTexture && !orderedBuffer && !attributes.colorIndex) {
				throw CompileError("parameter \"" + parameter.name + "\" has [[raster_order_group(n)]], which "
					"requires a read_write texture, device buffer or colour attachment input");
			}
			if (!attributes.colorIndex) {
				_rasterOrderGroup = true;
			}
		}
		if (attributes.imageblockData) {
			if (!parameter.type.isPointer || parameter.type.addressSpace != AddressSpace::Threadgroup
				|| parameter.type.namedType.empty() || !_unit.findStruct(parameter.type.namedType)) {
				throw CompileError("[[imageblock_data]] parameter \"" + parameter.name
					+ "\" has to be a threadgroup_imageblock pointer to a struct");
			}
			Parameter block = parameter;
			block.type = {};
			block.type.namedType = makeImageblockType(parameter.type.namedType, false);
			block.attributes = {};
			declareImageblock(block, index);
			continue;
		}
		if (imageblockType(parameter.type)) {
			declareImageblock(parameter, index);
			continue;
		}
		if (parameter.type.isMesh || parameter.type.isMeshGridProperties) {
			if (parameter.type.isMesh && _entryPoint->stage != Stage::Mesh) {
				throw CompileError("metal::mesh is a value parameter of a mesh function");
			}
			if (parameter.type.isMeshGridProperties) {
				if (_entryPoint->stage != Stage::Object || parameter.isReference || parameter.type.isPointer) {
					throw CompileError("mesh_grid_properties is a value parameter of an object function");
				}
				if (_objectGridVariable != InvalidId) {
					throw CompileError("an object function takes one mesh_grid_properties parameter");
				}
				const Id gridType = _types.vector(ScalarKind::UInt, 3);
				_objectGridVariable = _builder.emitDeclTyped(spirv::OpVariable,
					_types.pointer(spirv::StorageClass::Workgroup, gridType),
					{ static_cast<uint32_t>(spirv::StorageClass::Workgroup) });
				_interface.push_back(_objectGridVariable);
			}
			Binding binding;
			binding.id = constantU32(0);
			binding.pointeeType = _uintType;
			binding.pointeeMsl = parameter.type;
			_bindings[parameter.name] = binding;
			continue;
		}
		if (attributes.payload || parameter.type.addressSpace == AddressSpace::ObjectData) {
			if (!attributes.payload || parameter.type.addressSpace != AddressSpace::ObjectData
				|| !parameter.isReference || parameter.type.namedType.empty() || parameter.type.isPointer
				|| (_entryPoint->stage != Stage::Object && _entryPoint->stage != Stage::Mesh)) {
				throw CompileError("parameter \"" + parameter.name
					+ "\" must be an object_data struct reference with [[payload]] in an object or mesh function");
			}
			if (_entryPoint->stage == Stage::Mesh && !parameter.type.isConst) {
				throw CompileError("mesh payload parameter \"" + parameter.name + "\" must be const");
			}
			if (_meshPayloadVariable != InvalidId) {
				throw CompileError("an object or mesh function takes one [[payload]] parameter");
			}
			Type payload = parameter.type;
			payload.addressSpace = AddressSpace::None;
			payload.isConst = false;
			const Id valueType = declaredTypeOf(payload);
			const Id pointerType = _types.pointer(spirv::StorageClass::TaskPayloadWorkgroupEXT, valueType);
			_meshPayloadVariable = _builder.emitDeclTyped(spirv::OpVariable, pointerType,
				{ static_cast<uint32_t>(spirv::StorageClass::TaskPayloadWorkgroupEXT) });
			_meshPayloadType = payload;
			const VectorLayout layout = memberLayout(payload, &_unit);
			_meshPayloadSize = layout.size;
			_meshPayloadAlignment = layout.alignment;
			_interface.push_back(_meshPayloadVariable);
			Binding binding;
			binding.id = _meshPayloadVariable;
			binding.isPointer = true;
			binding.pointeeType = valueType;
			binding.storageClass = spirv::StorageClass::TaskPayloadWorkgroupEXT;
			binding.structType = _unit.findStruct(payload.namedType);
			binding.pointeeMsl = payload;
			binding.readOnly = parameter.type.isConst;
			_bindings[parameter.name] = binding;
			continue;
		}

		// A texture or sampler parameter, or an attribute that says it is one.
		// Apple takes [[texture]] on a texture and [[sampler]] on a sampler and
		// nothing else: "type 'device float *' is not valid for attribute
		// 'texture'".
		const bool isTexture = parameter.type.isTexture();
		const bool isSampler = parameter.type.resource == ResourceKind::Sampler;
		if (isTexture || isSampler || attributes.textureIndex || attributes.samplerIndex) {
			const char* expected = isTexture ? "texture" : "sampler";
			if ((attributes.textureIndex && !isTexture) || (attributes.samplerIndex && !isSampler)
				|| attributes.bufferIndex || attributes.builtin || attributes.stageIn) {
				throw CompileError("parameter \"" + parameter.name + "\" is a " + typeName(parameter.type)
					+ ", and its attribute is not valid for it"
					+ (isTexture || isSampler ? std::string("; it takes [[") + expected + "(n)]] only" : ""));
			}

			resources.emplace_back(index, &parameter);
			continue;
		}

		if (parameter.attributes.stageIn) {
			if (_entryPoint->stage == Stage::Kernel) {
				throw CompileError("[[stage_in]] on a kernel function is not lowered (parameter \""
					+ parameter.name + "\"); mslc lowers it on a vertex or a fragment function");
			}

			if (_stageIn) {
				throw CompileError("a function takes one [[stage_in]] parameter, and \""
					+ _entryPoint->name + "\" has a second (\"" + parameter.name + "\")");
			}

			if (parameter.isReference) {
				throw CompileError("[[stage_in]] parameter \"" + parameter.name + "\" is a "
					"reference, which Apple's compiler does not allow; take the struct by value");
			}

			requireThreadAddressSpace(parameter, "[[stage_in]]");

			const StructDecl* decl = structValue(parameter.type);
			if (!decl) {
				throw CompileError("[[stage_in]] parameter \"" + parameter.name + "\" is a "
					+ typeName(parameter.type) + "; mslc lowers a [[stage_in]] struct and no "
						"other type");
			}

			_stageIn = &parameter;
			const auto meshOutputKind = [&](const std::string& name) {
				int kind = 0;
				for (const FunctionDecl& function: _unit.functions) {
					for (const Parameter& candidate: function.parameters) {
						if (!candidate.type.isMesh) { continue; }
						if (candidate.type.meshVertexType == name) { kind = std::max(kind, 1); }
						if (candidate.type.meshPrimitiveType == name) { kind = 2; }
					}
				}
				return kind;
			};
			if (_entryPoint->stage == Stage::Fragment && std::any_of(decl->fields.begin(), decl->fields.end(),
				[&](const StructField& field) { return !field.type.isPointer && !field.type.arrayLength
					&& meshOutputKind(field.type.namedType) != 0; })) {
				StructDecl flattened;
				flattened.name = decl->name;
				for (const StructField& outer: decl->fields) {
					std::vector<int32_t> group;
					const StructDecl* nested = !outer.type.isPointer && !outer.type.arrayLength
						&& meshOutputKind(outer.type.namedType) != 0
						? _unit.findStruct(outer.type.namedType) : nullptr;
					if (!nested) {
						group.push_back(static_cast<int32_t>(flattened.fields.size()));
						flattened.fields.push_back(outer);
					} else {
						for (const StructField& inner: nested->fields) {
							if (inner.attributes.primitiveCulled) {
								group.push_back(-1);
							} else {
								group.push_back(static_cast<int32_t>(flattened.fields.size()));
								flattened.fields.push_back(inner);
							}
						}
					}
					_stageInputGroups.push_back(std::move(group));
				}
				_stageInputs = declareStageStruct(flattened, spirv::StorageClass::Input);
				for (size_t outerIndex = 0; outerIndex < decl->fields.size(); ++outerIndex) {
					const std::string& nestedName = decl->fields[outerIndex].type.namedType;
					if (meshOutputKind(nestedName) != 2) { continue; }
					for (const int32_t flat: _stageInputGroups[outerIndex]) {
						if (flat >= 0) {
							_builder.emit(spirv::OpDecorate, { _stageInputs[flat].variable,
								static_cast<uint32_t>(spirv::Decoration::PerPrimitiveEXT) });
						}
					}
				}
			} else {
				_stageInputs = _entryPoint->stage == Stage::Vertex
					? (_entryPoint->patchTopology ? declarePatchInputs(*decl) : declareVertexAttributes(*decl))
					: declareStageStruct(*decl, spirv::StorageClass::Input);
			}
			continue;
		}

		if (parameter.attributes.colorIndex) {
			if (_entryPoint->stage != Stage::Fragment) {
				throw CompileError("parameter \"" + parameter.name + "\" is [[color(n)]], which only a "
					"fragment function reads");
			}
			if (parameter.isReference || parameter.type.isPointer) {
				throw CompileError("parameter \"" + parameter.name + "\" is [[color(n)]], which Apple's "
					"compiler takes by value");
			}
			requireThreadAddressSpace(parameter, "[[color(n)]]");
			_loadedParameters.push_back({ &parameter, declareFramebufferFetch(parameter.type,
				*parameter.attributes.colorIndex, parameter.name, "parameter \"" + parameter.name + "\"") });
			continue;
		}

		if (parameter.attributes.builtin) {
			requireThreadAddressSpace(parameter, "a builtin");

			// The grid and threadgroup sizes may be vectors, and are computed at the start of the function
			// (loadSizeBuiltins).
			const ParameterAttributes::Builtin builtinKind = *parameter.attributes.builtin;
			if (builtinKind == ParameterAttributes::Builtin::PositionInPatch) {
				if (!_entryPoint->patchTopology) {
					throw CompileError("[[position_in_patch]] is available only in a post-tessellation vertex function");
				}
				const uint32_t expected = *_entryPoint->patchTopology == PatchTopology::Triangle ? 3u : 2u;
				if (parameter.type.scalar != ScalarKind::Float || parameter.type.vectorWidth != expected
					|| parameter.type.isPointer || parameter.type.arrayLength || parameter.isReference) {
					throw CompileError("parameter \"" + parameter.name + "\" is [[position_in_patch]], which has to be "
						+ std::string(expected == 3 ? "float3" : "float2"));
				}
				StageVariable input = declarePatchBuiltin(parameter, spirv::BuiltIn::TessCoord,
					_types.vector(ScalarKind::Float, 3), "position_in_patch", false);
				input.leadingLanes = expected;
				_loadedParameters.push_back({ &parameter, input });
				continue;
			}
			if (builtinKind == ParameterAttributes::Builtin::PatchID) {
				if (!_entryPoint->patchTopology || parameter.type.scalar != ScalarKind::UInt
					|| parameter.type.vectorWidth || parameter.type.isPointer || parameter.isReference) {
					throw CompileError("[[patch_id]] is a uint scalar in a post-tessellation vertex function");
				}
				_loadedParameters.push_back({ &parameter, declarePatchBuiltin(parameter,
					spirv::BuiltIn::PrimitiveId, _uintType, "patch_id", true) });
				continue;
			}
			if (_entryPoint->patchTopology && (builtinKind == ParameterAttributes::Builtin::InstanceID
				|| builtinKind == ParameterAttributes::Builtin::BaseInstance)) {
				if (parameter.type.scalar != ScalarKind::UInt || parameter.type.vectorWidth
					|| parameter.type.isPointer || parameter.isReference) {
					throw CompileError("a post-tessellation [[" + std::string(builtinName(builtinKind))
						+ "]] parameter has to be a uint scalar");
				}
				_loadedParameters.push_back({ &parameter, declarePatchBuiltin(parameter,
					spirv::BuiltIn::PrimitiveId, _uintType, builtinName(builtinKind), true) });
				continue;
			}
			if (builtinKind == ParameterAttributes::Builtin::ThreadsPerThreadgroup
				|| builtinKind == ParameterAttributes::Builtin::DispatchThreadsPerThreadgroup
				|| builtinKind == ParameterAttributes::Builtin::ThreadsPerGrid) {
				const std::string attribute = builtinName(builtinKind);
				if (_entryPoint->stage != Stage::Kernel && _entryPoint->stage != Stage::Object
					&& _entryPoint->stage != Stage::Mesh) {
					throw CompileError("builtin \"" + attribute + "\" is not available in a "
						+ std::string(_entryPoint->stage == Stage::Vertex ? "vertex" : "fragment")
						+ " function (parameter \"" + parameter.name + "\")");
				}

				const Type& type = parameter.type;
				const bool width = type.vectorWidth <= 3;
				const bool unsignedInt = type.scalar == ScalarKind::UInt || type.scalar == ScalarKind::UShort;
				if (!width || !unsignedInt || type.isPointer || type.isMatrix() || type.arrayLength
					|| !type.namedType.empty() || type.isPacked || parameter.isReference) {
					throw CompileError("parameter \"" + parameter.name + "\" is a " + typeName(type)
						+ ", which is not valid for [[" + attribute + "]]; it takes uint or ushort, "
							"or a vector of two or three of them");
				}

				if (!derivedBuiltinsSeen.insert(builtinKind).second) {
					throw CompileError("parameter \"" + parameter.name + "\" repeats [[" + attribute
						+ "]], which a function takes once");
				}

				checkPositionAttributes(parameter);
				_sizeBuiltins.push_back(&parameter);
				continue;
			}

			// The quadgroup attributes and dispatch_simdgroups_per_threadgroup are values derived from a
			// builtin or the workgroup size, so they are locals set up at the start of the function, not
			// Input variables of their own (loadDerivedBuiltins).
			using Builtin = ParameterAttributes::Builtin;
			const bool readAtStart = builtinKind == Builtin::PointCoord || builtinKind == Builtin::BarycentricCoord
				|| builtinKind == Builtin::RenderTargetArrayIndex || builtinKind == Builtin::ViewportArrayIndex;
			if (readAtStart || builtinKind == Builtin::FrontFacing || builtinKind == Builtin::SampleID
				|| builtinKind == Builtin::PrimitiveID || builtinKind == Builtin::SampleMask) {
				const std::string what = "parameter \"" + parameter.name + "\"";
				// A [[front_facing]] reference has always been taken, and stays so.
				if (parameter.isReference && builtinKind != Builtin::FrontFacing) {
					throw CompileError(what + " is [[" + builtinName(builtinKind) + "]], which is taken by value, "
						"not by reference");
				}
				const StageVariable input = declareFragmentInput(parameter.type, builtinKind, what);
				if (readAtStart) {
					_loadedParameters.push_back({ &parameter, input });
					continue;
				}
				// The others are used where they stand, as the Input variable itself.
				Binding binding;
				binding.id = input.variable;
				binding.isPointer = true;
				binding.pointeeType = input.interfaceType;
				binding.storageClass = spirv::StorageClass::Input;
				binding.firstArrayElement = input.arrayOfOne;
				binding.readOnly = parameter.type.isConst;
				_bindings[parameter.name] = binding;
				continue;
			}
			if (builtinKind == ParameterAttributes::Builtin::ThreadIndexInQuadgroup
				|| builtinKind == ParameterAttributes::Builtin::QuadgroupIndexInThreadgroup
				|| builtinKind == ParameterAttributes::Builtin::QuadgroupsPerThreadgroup
				|| builtinKind == ParameterAttributes::Builtin::DispatchQuadgroupsPerThreadgroup
				|| builtinKind == ParameterAttributes::Builtin::DispatchSimdgroupsPerThreadgroup) {
				if (!builtinAllowedInStage(builtinKind, _entryPoint->stage)) {
					throw CompileError(std::string("builtin \"") + builtinName(builtinKind)
						+ "\" is not available in a "
						+ (_entryPoint->stage == Stage::Kernel ? "kernel"
							: _entryPoint->stage == Stage::Vertex ? "vertex" : "fragment")
						+ " function (parameter \"" + parameter.name + "\")");
				}
				if (!derivedBuiltinsSeen.insert(builtinKind).second) {
					throw CompileError("parameter \"" + parameter.name + "\" repeats [[" +
						builtinName(builtinKind) + "]], which a function takes once");
				}
				if (parameter.type.vectorWidth > 0 || parameter.type.isMatrix() || parameter.type.arrayLength
					|| !parameter.type.namedType.empty() || parameter.isReference || parameter.type.isPointer
					|| parameter.type.isAtomic
					|| (parameter.type.scalar != ScalarKind::UInt && parameter.type.scalar != ScalarKind::UShort)) {
					throw CompileError("parameter \"" + parameter.name + "\" is [[" +
						builtinName(builtinKind) + "]], which has to be a uint or ushort scalar");
				}
				// Apple takes the attributes of one group, the simdgroup ones (dispatch_simdgroups_per_threadgroup
				// among them) or the quadgroup ones, in a single type; the two groups may differ from each other.
				const bool simdGroup = builtinKind == ParameterAttributes::Builtin::DispatchSimdgroupsPerThreadgroup;
				std::optional<ScalarKind>& groupScalar = simdGroup ? subgroupScalar : quadgroupScalar;
				if (groupScalar && *groupScalar != parameter.type.scalar) {
					throw CompileError("parameter \"" + parameter.name + "\" is [[" +
						builtinName(builtinKind) + "]], which has to be the same type as the "
						"function's other " + (simdGroup ? "simdgroup" : "quadgroup") + " attributes");
				}
				groupScalar = parameter.type.scalar;
				if (builtinKind == ParameterAttributes::Builtin::ThreadIndexInQuadgroup
					|| builtinKind == ParameterAttributes::Builtin::DispatchSimdgroupsPerThreadgroup) {
					_types.requireCapability(spirv::Capability::GroupNonUniform);
				}
				std::optional<spirv::BuiltInValue> source;
				if (builtinKind == ParameterAttributes::Builtin::ThreadIndexInQuadgroup) {
					source = spirv::BuiltIn::SubgroupLocalInvocationId;
				} else if (builtinKind == ParameterAttributes::Builtin::QuadgroupIndexInThreadgroup) {
					source = spirv::BuiltIn::LocalInvocationIndex;
				} else if (builtinKind == ParameterAttributes::Builtin::DispatchSimdgroupsPerThreadgroup) {
					source = spirv::BuiltIn::NumSubgroups;
				}
				_derivedBuiltins.push_back({ &parameter, builtinKind, source });
				continue;
			}
			const spirv::BuiltInValue spvBuiltin = [&]() {
				switch (*parameter.attributes.builtin) {
					case ParameterAttributes::Builtin::ThreadPositionInGrid:
						return spirv::BuiltIn::GlobalInvocationId;
					case ParameterAttributes::Builtin::ThreadPositionInThreadgroup:
						return spirv::BuiltIn::LocalInvocationId;
					// The linear index within the workgroup, which is what
					// Metal names, rather than a position within it.
					case ParameterAttributes::Builtin::ThreadIndexInThreadgroup:
						return spirv::BuiltIn::LocalInvocationIndex;
					case ParameterAttributes::Builtin::ThreadgroupPositionInGrid:
						return spirv::BuiltIn::WorkgroupId;
					// The dispatch's threadgroup count, which is dispatchThreadgroups'
					// grid; see known-issues.md for dispatchThreads.
					case ParameterAttributes::Builtin::ThreadgroupsPerGrid:
						return spirv::BuiltIn::NumWorkgroups;
					// Vulkan forbids VertexId and InstanceId. The Index forms
					// include the base vertex and instance, as Metal's do.
					case ParameterAttributes::Builtin::VertexID:
						return spirv::BuiltIn::VertexIndex;
					case ParameterAttributes::Builtin::InstanceID:
						return spirv::BuiltIn::InstanceIndex;
					// An indexed draw's vertexOffset and a draw's firstInstance,
					// which are Metal's base vertex and base instance when the
					// runtime passes them through.
					case ParameterAttributes::Builtin::BaseVertex:
						return spirv::BuiltIn::BaseVertex;
					case ParameterAttributes::Builtin::BaseInstance:
						return spirv::BuiltIn::BaseInstance;
					case ParameterAttributes::Builtin::FragCoord:
					case ParameterAttributes::Builtin::Position:
						return spirv::BuiltIn::FragCoord;
					// Vulkan's subgroup is Metal's simdgroup. The size is the device's, not Apple's 32.
					case ParameterAttributes::Builtin::ThreadIndexInSimdgroup:
						return spirv::BuiltIn::SubgroupLocalInvocationId;
					case ParameterAttributes::Builtin::SimdgroupIndexInThreadgroup:
						return spirv::BuiltIn::SubgroupId;
					case ParameterAttributes::Builtin::ThreadsPerSimdgroup:
						return spirv::BuiltIn::SubgroupSize;
					case ParameterAttributes::Builtin::SimdgroupsPerThreadgroup:
						return spirv::BuiltIn::NumSubgroups;
					default:
						throw CompileError("this builtin is recognised but not lowered yet");
				}
			}();

			// Vulkan fixes each builtin's type. The compute ids are always
			// uvec3 even where MSL declares a narrower width, so a scalar
			// declaration extracts a component.
			Id typeId = InvalidId;
			switch (spvBuiltin) {
				case spirv::BuiltIn::VertexIndex:
				case spirv::BuiltIn::InstanceIndex:
				case spirv::BuiltIn::BaseVertex:
				case spirv::BuiltIn::BaseInstance:
				case spirv::BuiltIn::SubgroupLocalInvocationId:
				case spirv::BuiltIn::SubgroupId:
				case spirv::BuiltIn::SubgroupSize:
				case spirv::BuiltIn::NumSubgroups:
					typeId = _types.scalar(ScalarKind::UInt);
					break;
				// A scalar, unlike the compute ids above: LocalInvocationIndex
				// is a linear index within the workgroup, so there is no
				// component to extract and declaring it uvec3 would be wrong.
				case spirv::BuiltIn::LocalInvocationIndex:
					typeId = _types.scalar(ScalarKind::UInt);
					break;
				case spirv::BuiltIn::FragCoord:
					typeId = _types.vector(ScalarKind::Float, 4);
					break;
				default:
					typeId = _types.vector(ScalarKind::UInt, 3);
					break;
			}
			_builder.setSection(spirv::Section::TypesGlobals);
			const Id pointerType = _types.pointer(spirv::StorageClass::Input, typeId);
			// The variable of a subgroup builtin is the stage's one (subgroupBuiltin).
			const bool sharedBuiltin = spvBuiltin == spirv::BuiltIn::SubgroupLocalInvocationId
				|| spvBuiltin == spirv::BuiltIn::SubgroupId || spvBuiltin == spirv::BuiltIn::SubgroupSize
				|| spvBuiltin == spirv::BuiltIn::NumSubgroups || spvBuiltin == spirv::BuiltIn::LocalInvocationIndex;
			const std::pair<Stage, uint32_t> sharedKey { _entryPoint->stage, static_cast<uint32_t>(spvBuiltin) };
			const bool declared = sharedBuiltin && _subgroupBuiltins.count(sharedKey);
			const Id id = declared ? _subgroupBuiltins.at(sharedKey) : _builder.emitDeclTyped(spirv::OpVariable,
				pointerType, { static_cast<uint32_t>(spirv::StorageClass::Input) });

			// Vulkan fixes which execution models each builtin is legal in, and
			// an integer Input on a fragment entry point additionally has to be
			// Flat. A builtin used in the wrong stage is rejected rather than
			// decorated: the alternative is a module that validates on one
			// stage's terms and is wrong on another's. Checked before the
			// decoration, so a rejected builtin is never emitted.
			if (!builtinAllowedInStage(*parameter.attributes.builtin, _entryPoint->stage)) {
				throw CompileError(std::string("builtin \"") + writtenBuiltinName(parameter)
					+ "\" is not available in a "
					+ (_entryPoint->stage == Stage::Kernel ? "kernel"
						: _entryPoint->stage == Stage::Vertex ? "vertex" : "fragment")
					+ " function (parameter \"" + parameter.name + "\")");
			}

			// A direct FragCoord-mapped parameter (either MSL spelling) has to
			// declare a float4: nothing else reinterprets the builtin's fixed
			// Vulkan type, so a narrower or wider declaration would silently
			// alias or misread it. At most one FragCoord source (this
			// parameter, another parameter, or a stage-struct [[position]]
			// field) may exist per fragment entry point, since Vulkan forbids
			// two Input variables decorated with the same BuiltIn.
			if (spvBuiltin == spirv::BuiltIn::FragCoord) {
				if (declaredTypeOf(parameter.type) != _types.vector(ScalarKind::Float, 4)) {
					throw CompileError("parameter \"" + parameter.name + "\" is [[" +
						builtinName(*parameter.attributes.builtin) + "]], which has to be a float4");
				}
				if (_hasFragCoordInput) {
					throw CompileError("parameter \"" + parameter.name + "\" is [[" +
						builtinName(*parameter.attributes.builtin) + "]], which collides with this "
						"function's other fragment position input");
				}
				_hasFragCoordInput = true;
				_fragCoordParameter = &parameter;
			}

			if (spvBuiltin != spirv::BuiltIn::FragCoord && !_inputBuiltins.insert(spvBuiltin).second) {
				throw CompileError("parameter \"" + parameter.name + "\" repeats [[" +
					writtenBuiltinName(parameter) + "]], which a function takes once");
			}
			checkPositionAttributes(parameter);

			// Apple takes a compute id as uint or ushort, scalar or up to three
			// wide, and rejects int, float and a fourth lane.
			const bool computeId = spvBuiltin == spirv::BuiltIn::GlobalInvocationId
				|| spvBuiltin == spirv::BuiltIn::LocalInvocationId
				|| spvBuiltin == spirv::BuiltIn::WorkgroupId
				|| spvBuiltin == spirv::BuiltIn::NumWorkgroups;
			if (computeId && (parameter.type.vectorWidth > 3 || parameter.type.vectorWidth == 1
				|| (parameter.type.scalar != ScalarKind::UInt && parameter.type.scalar != ScalarKind::UShort))) {
				throw CompileError("parameter \"" + parameter.name + "\" is [[" +
					builtinName(*parameter.attributes.builtin) + "]], which has to be a uint or ushort "
					"scalar or a vector of two or three of them");
			}

			// LocalInvocationIndex is the odd one out: it is a linear index
			// rather than a position, so Apple takes it as a uint or ushort
			// SCALAR and rejects every vector, including uint2 and uint3. Left
			// to the compute-id rule above it would over-accept float, int, bool
			// and half, and a uint3 would fall through to the swizzle check and
			// be reported as ".x swizzles a value that is not a vector", which
			// names neither the attribute nor the real problem.
			//
			// A scalar is vectorWidth 0, not 1: the compute-id rule above reads
			// "== 1" as the scalar to reject.
			if (spvBuiltin == spirv::BuiltIn::LocalInvocationIndex
				&& (parameter.type.vectorWidth > 0
					|| (parameter.type.scalar != ScalarKind::UInt
						&& parameter.type.scalar != ScalarKind::UShort))) {
				throw CompileError("parameter \"" + parameter.name + "\" is [[" +
					builtinName(*parameter.attributes.builtin) + "]], which has to be a uint or ushort "
					"scalar");
			}

			// Apple takes the base vertex and base instance as a uint or ushort scalar by
			// value, and reports a reference, a pointer or an atomic.
			const bool subgroupParameter = spvBuiltin == spirv::BuiltIn::SubgroupLocalInvocationId
				|| spvBuiltin == spirv::BuiltIn::SubgroupId || spvBuiltin == spirv::BuiltIn::SubgroupSize
				|| spvBuiltin == spirv::BuiltIn::NumSubgroups;
			// Apple takes the simdgroup attributes of one function in a single type, uint or ushort.
			if (subgroupParameter && subgroupScalar && *subgroupScalar != parameter.type.scalar) {
				throw CompileError("parameter \"" + parameter.name + "\" is [[" +
					writtenBuiltinName(parameter) + "]], which has to be the same type as the "
					"function's other simdgroup attributes");
			}
			if (subgroupParameter) {
				subgroupScalar = parameter.type.scalar;
			}
			// The vertex and instance indices and bases are a uint or ushort scalar by value (MSL 5.2.3.1; Apple
			// refuses int, short and float for all four, uchar, ulong and uint2 for vertex_id, and a reference).
			const bool vertexIndexOrBase = spvBuiltin == spirv::BuiltIn::VertexIndex
				|| spvBuiltin == spirv::BuiltIn::InstanceIndex || spvBuiltin == spirv::BuiltIn::BaseVertex
				|| spvBuiltin == spirv::BuiltIn::BaseInstance;
			if (vertexIndexOrBase && (parameter.type.vectorWidth > 0 || parameter.type.isMatrix()
					|| parameter.type.arrayLength || !parameter.type.namedType.empty() || parameter.type.isPointer
					|| parameter.type.isAtomic || parameter.isReference
					|| (parameter.type.scalar != ScalarKind::UInt && parameter.type.scalar != ScalarKind::UShort))) {
				const std::string attribute = builtinName(*parameter.attributes.builtin);
				throw CompileError("parameter \"" + parameter.name + "\" is [[" + attribute + "]], which has to be a "
					"uint or ushort scalar: type '" + typeName(parameter.type) + (parameter.isReference ? " &" : "")
					+ "' is not valid for attribute '"
					+ attribute + "'");
			}
			const bool drawParameter = spvBuiltin == spirv::BuiltIn::BaseVertex
				|| spvBuiltin == spirv::BuiltIn::BaseInstance
				|| subgroupParameter;
			if (drawParameter) {
				if (parameter.type.vectorWidth > 0 || parameter.type.isMatrix() || parameter.type.arrayLength
					|| !parameter.type.namedType.empty() || parameter.isReference || parameter.type.isPointer
					|| parameter.type.isAtomic
					|| (parameter.type.scalar != ScalarKind::UInt && parameter.type.scalar != ScalarKind::UShort)) {
					throw CompileError("parameter \"" + parameter.name + "\" is [[" +
						writtenBuiltinName(parameter) + "]], which has to be a uint or ushort "
						"scalar");
				}
				if (subgroupParameter) {
					_types.requireCapability(spirv::Capability::GroupNonUniform);
				} else {
					// Core since SPIR-V 1.3. Vulkan also needs the shaderDrawParameters feature.
					_types.requireCapability(spirv::Capability::DrawParameters);
				}
			}

			if (!declared) {
				_builder.setSection(spirv::Section::Annotations);
				_builder.emit(spirv::OpDecorate, { id,
					static_cast<uint32_t>(spirv::Decoration::BuiltIn),
					static_cast<uint32_t>(spvBuiltin) });

				// An integer Input on a fragment entry point has to be Flat:
				// there is no sensible way to interpolate an integer, and
				// VUID-StandaloneSpirv-Flat-04744 rejects the module without it.
				// A compute or vertex entry point has no interpolation at all, so
				// the decoration would be meaningless there.
				if (_entryPoint->stage == Stage::Fragment && spvBuiltin != spirv::BuiltIn::FragCoord
					&& spvBuiltin != spirv::BuiltIn::FrontFacing) {
					_builder.emit(spirv::OpDecorate, { id,
						static_cast<uint32_t>(spirv::Decoration::Flat) });
				}
			}

			Binding binding;
			binding.id = id;
			binding.isPointer = true;
			binding.pointeeType = typeId;
			binding.storageClass = spirv::StorageClass::Input;
			const uint32_t declaredLanes = std::max(parameter.type.vectorWidth, 1u);
			if (computeId) {
				binding.leadingLanes = declaredLanes;
				binding.pointeeMsl = parameter.type;
			}
			binding.readOnly = parameter.type.isConst;
			_bindings[parameter.name] = binding;
			_interface.push_back(id);
			if (sharedBuiltin) {
				_subgroupBuiltins[sharedKey] = id;
			}
			if (spvBuiltin == spirv::BuiltIn::GlobalInvocationId) {
				_globalInvocationVariable = id;
			}
			if (spvBuiltin == spirv::BuiltIn::FragCoord) {
				_fragCoordVariable = id;
			}
			if (spvBuiltin == spirv::BuiltIn::WorkgroupId) {
				_tileWorkgroupVariable = id;
			}
			if (spvBuiltin == spirv::BuiltIn::NumWorkgroups) {
				_numWorkgroupsVariable = id;
			}
			continue;
		}

		if (threadgroupIndices.count(&parameter)) {
			if (_entryPoint->stage != Stage::Kernel && _entryPoint->stage != Stage::Object
				&& _entryPoint->stage != Stage::Mesh) {
				throw CompileError("parameter \"" + parameter.name + "\" is a threadgroup parameter; "
					"threadgroup parameters are only supported on kernel functions, object functions or mesh functions");
			}
			declareThreadgroupArgument(parameter, index, threadgroupIndices[&parameter]);
			continue;
		}

		// An unbinding parameter takes the lowest buffer index no attribute claims.
		ResourceIndex bindingIndex;
		if (parameter.attributes.bufferIndex) {
			bindingIndex = *parameter.attributes.bufferIndex;
		} else {
			const auto it = implicitBufferIndices.find(&parameter);
			if (it == implicitBufferIndices.end()) {
				throw CompileError("parameter \"" + parameter.name + "\" has no [[buffer]], "
					"[[texture]], [[sampler]] or builtin attribute, and no address space mslc "
					"can bind, so there is nothing to bind it to");
			}
			bindingIndex = it->second;
		}

		if (argumentBufferStructOf(parameter.type)) {
			declareArgumentBuffer(parameter, index, bindingIndex);
			continue;
		}
		declareBufferParameter(parameter, index, bindingIndex);
	}

	// The grid size is computed from the threadgroup count.
	for (const Parameter* parameter: _sizeBuiltins) {
		if (*parameter->attributes.builtin == ParameterAttributes::Builtin::ThreadsPerGrid) {
			declareComputeIdInput(_numWorkgroupsVariable, spirv::BuiltIn::NumWorkgroups);
		}
	}

	// The Input variables the derived builtins read, in the interface like any other. The one a
	// parameter declared itself is reused.
	for (const DerivedBuiltin& derived: _derivedBuiltins) {
		if (derived.source) {
			subgroupBuiltin(*derived.source);
		}
	}

	// One block for every buffer parameter, at binding 0. It is emitted here
	// rather than per parameter because its member list is only known once the
	// loop is done, and indium binds it as a single uniform buffer whose
	// entries are the buffer addresses in this order.
	if (!_bufferMembers.empty()) {
		_addressBlock = _types.addressBlock(_bufferMembers, descriptorSet());
		_interface.push_back(_addressBlock.variable);
	}

	declareResources(resources);
	rewriteArgumentBufferUses();
	std::set<std::string> used;
	collectIdentifiers(*_entryPoint->body, used, false);
	for (const Parameter& parameter: _entryPoint->parameters) {
		if (parameter.isVoidPointer && usedOutsideCast(*_entryPoint->body, parameter.name)) {
			throw CompileError("the void pointer \"" + parameter.name + "\" is only lowered as the operand "
				"of a pointer cast");
		}
	}
	reserveLocalSamplers(*_entryPoint->body, used);
	_threadgroupLocals.clear();
	reserveThreadgroupLocals(*_entryPoint->body);
	reserveFileScopeSamplers();
	declareGridMaskInput();
	// Last, so the constexpr samplers keep the bindings right after the textures and samplers,
	// the order indium binds by; an attachment is not part of Iridium's argument list.
	declareAttachments();
}

// A kernel that skips the threads outside the grid reads the thread position in the grid, which has to
// be an Input variable in the entry point's interface, so it is declared with the parameters. A kernel
// that has a barrier anywhere cannot skip threads (a thread that returns before a barrier leaves
// the rest of its workgroup waiting), and neither can one in a module with no mask requested.
void Emitter::declareGridMaskInput() {
	_masksGridSize = false;
	if (!_options.maskGridSize || _entryPoint->stage != Stage::Kernel) {
		return;
	}
	if (callsBarrier(*_entryPoint->body)) {
		return;
	}
	for (const FunctionDecl& helper: _unit.helpers) {
		if ((helper.body && callsBarrier(*helper.body)) || std::any_of(helper.parameters.begin(), helper.parameters.end(),
				[](const Parameter& parameter) { return parameter.defaultValue && callsBarrier(*parameter.defaultValue); })) {
			return;
		}
	}
	// A function another library defines may have one.
	if (_options.linkageObject) {
		std::set<std::string> defined;
		for (const FunctionDecl& helper: _unit.helpers) {
			if (helper.body) {
				defined.insert(helperKey(helper, _overloadedNames));
			}
		}
		if (std::any_of(_unit.helpers.begin(), _unit.helpers.end(), [&](const FunctionDecl& helper) {
				return !helper.body && !defined.count(helperKey(helper, _overloadedNames)); })) {
			return;
		}
	}
	// An instance is made at its first call, after this, so a template counts by its tokens, called or not.
	const auto namesBarrier = [](const FunctionTemplate& declaration) {
		return std::any_of(declaration.tokens.begin(), declaration.tokens.end(),
			[](const Token& token) { return isBarrier(token.text); });
	};
	if (std::any_of(_unit.templates.begin(), _unit.templates.end(), namesBarrier)
		|| std::any_of(_unit.specializations.begin(), _unit.specializations.end(),
			[&](const ExplicitSpecialization& specialization) { return namesBarrier(specialization.declaration); })) {
		return;
	}
	_masksGridSize = true;

	declareComputeIdInput(_globalInvocationVariable, spirv::BuiltIn::GlobalInvocationId);
}

// The uint3 Input variable of a compute id, unless a parameter declared it already.
void Emitter::declareComputeIdInput(Id& variable, spirv::BuiltInValue builtin) {
	if (variable != InvalidId) {
		return;
	}
	const spirv::Section section = _builder.section();
	_builder.setSection(spirv::Section::TypesGlobals);
	const Id vectorType = _types.vector(ScalarKind::UInt, 3);
	variable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Input, vectorType),
		{ static_cast<uint32_t>(spirv::StorageClass::Input) });
	_builder.setSection(spirv::Section::Annotations);
	_builder.emit(spirv::OpDecorate, { variable, static_cast<uint32_t>(spirv::Decoration::BuiltIn),
		static_cast<uint32_t>(builtin) });
	_builder.setSection(section);
	_interface.push_back(variable);
}

// if (any(position_in_grid >= grid_size)) return; at the start of the kernel.
void Emitter::emitGridMask() {
	if (!_masksGridSize) {
		return;
	}
	const Id vectorType = _types.vector(ScalarKind::UInt, 3);
	const Id position = _builder.emitTyped(spirv::OpLoad, vectorType, { _globalInvocationVariable });
	Id outside = InvalidId;
	for (uint32_t i = 0; i < 3; ++i) {
		const Id component = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { position, i });
		const Id past = _builder.emitTyped(spirv::OpUGreaterThanEqual, _boolType, { component, _gridSize[i] });
		outside = outside == InvalidId ? past
			: _builder.emitTyped(spirv::OpLogicalOr, _boolType, { outside, past });
	}
	const Id exitLabel = _builder.nextId();
	const Id bodyLabel = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { bodyLabel, kSelectionControlNone });
	terminate(spirv::OpBranchConditional, { outside, exitLabel, bodyLabel });
	beginBlock(exitLabel);
	terminate(spirv::OpReturn, { });
	beginBlock(bodyLabel);
}

// A kernel's `threadgroup T *p [[threadgroup(n)]]`. Metal sets the byte length at encode time
// (setThreadgroupMemoryLength:atIndex:), Vulkan fixes Workgroup size at pipeline creation, so the
// variable is a Workgroup array whose length is a specialization constant, set to the element
// count the host computes from the byte length and the reflected element_size. The SpecId is
// per argument, from 3 up, because SpecIds are per module and two kernels can take index n with
// different element types; each entry point's reflection names its own.
void Emitter::declareThreadgroupArgument(const Parameter& parameter, size_t index, uint32_t metalIndex) {
	const std::string what = "threadgroup argument \"" + parameter.name + "\"";
	if (parameter.isReference) {
		throw CompileError(what + " is a reference, which is not lowered yet; take a pointer");
	}
	Type element = parameter.type;
	element.isPointer = false;
	if (element.resource != ResourceKind::None || element.arrayLength
		|| (element.scalar == ScalarKind::Void && element.namedType.empty())) {
		throw CompileError(what + " has a pointee mslc cannot lay out in threadgroup memory; it takes a "
			"scalar, vector, matrix or struct");
	}
	const uint64_t elementSize = sizeofType(element, _unit);

	const Id elementType = declaredTypeOf(element);
	const Id count = _builder.emitDeclTyped(spirv::OpSpecConstant, _uintType, { 1u });
	if (_nextSpecId == kFunctionConstantSpecializationID) {
		throw CompileError(what + " is one more than mslc has specialization constants for");
	}
	const uint32_t specId = _nextSpecId++;
	_builder.emit(spirv::OpDecorate, { count, static_cast<uint32_t>(spirv::Decoration::SpecId), specId });
	const Id arrayType = _types.arrayOfLengthId(elementType, count);
	const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Workgroup, arrayType),
		{ static_cast<uint32_t>(spirv::StorageClass::Workgroup) });
	_interface.push_back(variable);

	// An array with no length of its own to check literal indexes against.
	Type msl = element;
	msl.arrayLength = UINT32_MAX;
	bindLocal(parameter.name, variable, arrayType, msl, spirv::StorageClass::Workgroup);

	addReflectionEntry("{ \"kind\": \"ThreadgroupMemory\", \"metal_index\": " + std::to_string(metalIndex)
		+ ", \"spec_id\": " + std::to_string(specId)
		+ ", \"element_size\": " + std::to_string(elementSize)
		+ ", \"param_index\": " + std::to_string(index)
		+ ", \"name\": \"" + parameter.name + "\" }");
	addArgumentTypeReflection("ThreadgroupMemory", index, nullptr, reflectionTypeJson(element));
}

} // namespace mslc
