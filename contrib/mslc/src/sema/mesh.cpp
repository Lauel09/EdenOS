// Copyright (C) 2026 Lubos Dolezel

#include "sema/emitter.h"

namespace mslc {

void Emitter::declareMeshOutputs() {
	const Parameter* parameter = nullptr;
	for (const Parameter& candidate: _entryPoint->parameters) {
		if (!candidate.type.isMesh) { continue; }
		if (parameter) { throw CompileError("a mesh function takes one metal::mesh parameter"); }
		parameter = &candidate;
	}
	if (!parameter || parameter->isReference || parameter->type.isPointer) {
		throw CompileError("a mesh function takes one metal::mesh value parameter");
	}
	_meshType = parameter->type;
	const std::string sharedKey = typeName(_meshType);
	if (const auto found = _meshSharedOutputs.find(sharedKey); found != _meshSharedOutputs.end()) {
		_meshVertexFields = found->second.vertexFields;
		_meshPrimitiveFields = found->second.primitiveFields;
		_meshIndicesVariable = found->second.indices;
		_meshIndicesStagingVariable = found->second.indicesStaging;
		_meshCullVariable = found->second.cull;
		_meshCullStagingVariable = found->second.cullStaging;
		_meshPrimitiveCountVariable = found->second.primitiveCount;
		_meshHasExplicitCull = found->second.explicitCull;
		const auto add = [&](Id id) {
			if (std::find(_interface.begin(), _interface.end(), id) == _interface.end()) { _interface.push_back(id); }
		};
		for (const MeshOutputField& field: _meshVertexFields) { add(field.variable); }
		for (const MeshOutputField& field: _meshPrimitiveFields) { add(field.variable); }
		add(_meshCullVariable);
		add(_meshIndicesVariable);
		add(_meshIndicesStagingVariable);
		add(_meshCullStagingVariable);
		add(_meshPrimitiveCountVariable);
		const StructDecl* vertices = _unit.findStruct(_meshType.meshVertexType);
		const StructDecl* primitives = _meshType.meshPrimitiveType.empty()
			? nullptr : _unit.findStruct(_meshType.meshPrimitiveType);
		uint32_t location = 0;
		const auto reflect = [&](const StructDecl* declaration, bool primitive) {
			if (!declaration) return;
			for (const StructField& field: declaration->fields) {
				if (field.attributes.position || field.attributes.pointSize || field.attributes.clipDistance
					|| field.attributes.renderTargetArrayIndex || field.attributes.viewportArrayIndex
					|| field.attributes.fragmentInput == ParameterAttributes::Builtin::PrimitiveID
					|| field.attributes.primitiveCulled) continue;
				addReflectionEntry(std::string("{ \"kind\": \"StageOutput\", \"location\": ")
					+ std::to_string(location++) + ", \"name\": \""
					+ field.attributes.userName.value_or(field.name) + "\", \"type\": \""
					+ stageFieldTypeName(field.type) + "\", \"per_primitive\": "
					+ (primitive ? "true" : "false") + " }");
			}
		};
		reflect(vertices, false);
		reflect(primitives, true);
		return;
	}
	const StructDecl* vertices = _unit.findStruct(_meshType.meshVertexType);
	const StructDecl* primitives = _meshType.meshPrimitiveType.empty()
		? nullptr : _unit.findStruct(_meshType.meshPrimitiveType);
	if (!vertices || (!_meshType.meshPrimitiveType.empty() && !primitives)) {
		throw CompileError("metal::mesh names an undeclared output struct");
	}

	const auto variable = [&](Id element, uint32_t count) {
		const Id array = _types.array(element, count);
		const Id result = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Output, array),
			{ static_cast<uint32_t>(spirv::StorageClass::Output) });
		_interface.push_back(result);
		return result;
	};
	const auto cullVariable = [&]() {
		const Id block = _builder.emitDecl(spirv::OpTypeStruct, { _boolType });
		_builder.emit(spirv::OpDecorate, { block, static_cast<uint32_t>(spirv::Decoration::Block) });
		_builder.emit(spirv::OpMemberDecorate, { block, 0u,
			static_cast<uint32_t>(spirv::Decoration::BuiltIn),
			static_cast<uint32_t>(spirv::BuiltIn::CullPrimitiveEXT) });
		_builder.emit(spirv::OpMemberDecorate, { block, 0u,
			static_cast<uint32_t>(spirv::Decoration::PerPrimitiveEXT) });
		return variable(block, _meshType.meshMaxPrimitives);
	};
	uint32_t vertexLocation = 0;
	uint32_t primitiveLocation = 0;
	const auto fields = [&](const StructDecl& decl, bool primitive, std::vector<MeshOutputField>& out) {
		for (const StructField& field: decl.fields) {
			if (field.type.arrayLength && !field.attributes.clipDistance) {
				throw CompileError("mesh output field \"" + field.name + "\" is an array, which only [[clip_distance]] may use");
			}
			Id type = field.type.arrayLength ? arrayTypeOf(field.type) : declaredTypeOf(field.type);
			const bool culledField = field.attributes.primitiveCulled;
			if (field.attributes.position && (primitive || field.type.scalar != ScalarKind::Float
				|| field.type.vectorWidth != 4 || field.type.isPointer || field.type.arrayLength)) {
				throw CompileError("mesh [[position]] field \"" + field.name + "\" must be a vertex float4");
			}
			if (culledField && (!primitive || field.type.scalar != ScalarKind::Bool
				|| !field.type.isScalar() || field.type.isPointer || field.type.arrayLength)) {
				throw CompileError("mesh [[primitive_culled]] field \"" + field.name + "\" must be a primitive bool");
			}
			if ((field.attributes.renderTargetArrayIndex || field.attributes.viewportArrayIndex
				|| field.attributes.fragmentInput == ParameterAttributes::Builtin::PrimitiveID)
				&& (!primitive || (field.type.scalar != ScalarKind::UInt && field.type.scalar != ScalarKind::UShort
					&& field.type.scalar != ScalarKind::UChar) || !field.type.isScalar())) {
				throw CompileError("mesh primitive index built-ins must be scalar unsigned integers");
			}
			if (field.attributes.pointSize && (primitive || field.type.scalar != ScalarKind::Float
				|| !field.type.isScalar())) {
				throw CompileError("mesh [[point_size]] must be a vertex float");
			}
			if (field.attributes.clipDistance) {
				if (primitive || field.type.scalar != ScalarKind::Float || field.type.isPointer
					|| !field.type.namedType.empty() || field.type.isPacked || !field.type.innerArrayLengths.empty()) {
					throw CompileError("mesh [[clip_distance]] must be a vertex float or float array");
				}
				constexpr uint32_t maxClipDistances = 8;
				const uint32_t count = field.type.arrayLength.value_or(1);
				if (count > maxClipDistances) {
					throw CompileError("mesh [[clip_distance]] has more than eight entries");
				}
				_types.requireCapability(spirv::Capability::ClipDistance);
				type = _types.array(_types.scalar(ScalarKind::Float), count);
			}
			const Id output = culledField ? cullVariable()
				: variable(type, primitive ? _meshType.meshMaxPrimitives : _meshType.meshMaxVertices);
			out.push_back({ field.type, output });
			std::optional<spirv::BuiltInValue> builtin;
			if (field.attributes.position) { builtin = spirv::BuiltIn::Position; }
			else if (field.attributes.pointSize) { builtin = spirv::BuiltIn::PointSize; }
			else if (field.attributes.clipDistance) { builtin = spirv::BuiltIn::ClipDistance; }
			else if (field.attributes.renderTargetArrayIndex) { builtin = spirv::BuiltIn::Layer; }
			else if (field.attributes.viewportArrayIndex) { builtin = spirv::BuiltIn::ViewportIndex; }
			else if (field.attributes.fragmentInput == ParameterAttributes::Builtin::PrimitiveID) {
				builtin = spirv::BuiltIn::PrimitiveId;
			} else if (culledField) {
				_meshCullVariable = output;
				_meshHasExplicitCull = true;
			}
			if (culledField) {
				// CullPrimitiveEXT is a member of a built-in block.
			} else if (builtin) {
				_builder.emit(spirv::OpDecorate, { output, static_cast<uint32_t>(spirv::Decoration::BuiltIn),
					static_cast<uint32_t>(*builtin) });
			} else {
				uint32_t& location = primitive ? primitiveLocation : vertexLocation;
				_builder.emit(spirv::OpDecorate, { output, static_cast<uint32_t>(spirv::Decoration::Location), location++ });
				decorateInterpolation(output, field.attributes.interpolation);
				addReflectionEntry(std::string("{ \"kind\": \"StageOutput\", \"location\": ")
					+ std::to_string(location - 1) + ", \"name\": \""
					+ field.attributes.userName.value_or(field.name) + "\", \"type\": \""
					+ stageFieldTypeName(field.type) + "\", \"per_primitive\": "
					+ (primitive ? "true" : "false") + " }");
			}
			if (primitive && !culledField) {
				_builder.emit(spirv::OpDecorate, { output, static_cast<uint32_t>(spirv::Decoration::PerPrimitiveEXT) });
			}
		}
	};
	fields(*vertices, false, _meshVertexFields);
	primitiveLocation = vertexLocation;
	if (primitives) { fields(*primitives, true, _meshPrimitiveFields); }
	if (_meshCullVariable == InvalidId) {
		_meshCullVariable = cullVariable();
	}

	const uint32_t lanes = _meshType.meshTopology == MeshTopology::Point ? 1
		: _meshType.meshTopology == MeshTopology::Line ? 2 : 3;
	const Id indexType = lanes == 1 ? _uintType : _types.vector(ScalarKind::UInt, lanes);
	_meshIndicesVariable = variable(indexType, _meshType.meshMaxPrimitives);
	const auto indexBuiltin = lanes == 1 ? spirv::BuiltIn::PrimitivePointIndicesEXT
		: lanes == 2 ? spirv::BuiltIn::PrimitiveLineIndicesEXT : spirv::BuiltIn::PrimitiveTriangleIndicesEXT;
	_builder.emit(spirv::OpDecorate, { _meshIndicesVariable,
		static_cast<uint32_t>(spirv::Decoration::BuiltIn), static_cast<uint32_t>(indexBuiltin) });
	_meshIndicesStagingVariable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Workgroup,
			_types.array(_uintType, _meshType.meshMaxPrimitives * lanes)),
		{ static_cast<uint32_t>(spirv::StorageClass::Workgroup) });

	_meshPrimitiveCountVariable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Workgroup, _uintType),
		{ static_cast<uint32_t>(spirv::StorageClass::Workgroup) });
	_meshCullStagingVariable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Workgroup,
			_types.array(_uintType, _meshType.meshMaxPrimitives)),
		{ static_cast<uint32_t>(spirv::StorageClass::Workgroup) });
	_interface.push_back(_meshPrimitiveCountVariable);
	_interface.push_back(_meshCullStagingVariable);
	_interface.push_back(_meshIndicesStagingVariable);
	_meshSharedOutputs.emplace(sharedKey, MeshSharedOutputs { _meshVertexFields, _meshPrimitiveFields,
		_meshIndicesVariable, _meshIndicesStagingVariable, _meshCullVariable, _meshCullStagingVariable,
		_meshPrimitiveCountVariable, _meshHasExplicitCull });
}

bool Emitter::emitMeshVoidCall(const Expression& call) {
	if (call.left->kind != ExpressionKind::Member || call.left->isArrow
		|| call.left->left->kind != ExpressionKind::Identifier) {
		return false;
	}
	const Binding* receiver = findBinding(*call.left->left);
	if (!receiver) { return false; }
	const std::string& name = call.left->memberName;
	if (receiver->pointeeMsl.isMeshGridProperties) {
		if (name != "set_threadgroups_per_grid" || call.arguments.size() != 1) {
			throw CompileError("mesh_grid_properties has only set_threadgroups_per_grid(uint3)");
		}
		if (_entryPoint->stage != Stage::Object || _objectGridVariable == InvalidId) {
			throw CompileError("mesh_grid_properties is available only in an object function");
		}
		const Id value = convertImplicit(emitExpression(*call.arguments[0]), _types.vector(ScalarKind::UInt, 3));
		_builder.emit(spirv::OpStore, { _objectGridVariable, value });
		return true;
	}
	if (!receiver->pointeeMsl.isMesh) { return false; }
	if (_entryPoint->stage != Stage::Mesh) {
		throw CompileError("metal::mesh member functions are available only in a mesh function");
	}
	if (name == "set_primitive_count") {
		if (call.arguments.size() != 1) { throw CompileError("set_primitive_count takes one argument"); }
		_builder.emit(spirv::OpStore, { _meshPrimitiveCountVariable,
			convertImplicit(emitExpression(*call.arguments[0]), _uintType) });
		return true;
	}
	const uint32_t lanes = _meshType.meshTopology == MeshTopology::Point ? 1
		: _meshType.meshTopology == MeshTopology::Line ? 2 : 3;
	const auto storeIndex = [&](Id linear, Id value) {
		const Id address = _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::Workgroup, _uintType),
			{ _meshIndicesStagingVariable, linear });
		_builder.emit(spirv::OpStore, { address, convertImplicit(value, _uintType) });
	};
	if (name == "set_index") {
		if (call.arguments.size() != 2) { throw CompileError("set_index takes two arguments"); }
		storeIndex(convertImplicit(emitExpression(*call.arguments[0]), _uintType), emitExpression(*call.arguments[1]));
		return true;
	}
	if (name == "set_indices") {
		if (call.arguments.size() != 2) { throw CompileError("set_indices takes two arguments"); }
		const Id first = convertImplicit(emitExpression(*call.arguments[0]), _uintType);
		const Id values = emitExpression(*call.arguments[1]);
		const Id valuesType = _builder.typeOf(values);
		const uint32_t count = _types.vectorWidth(valuesType);
		if (count < 2 || count > 4) { throw CompileError("set_indices takes a vector of two to four indices"); }
		const Id elementType = _types.componentOf(valuesType);
		const std::optional<ScalarKind> kind = _types.scalarKindOf(elementType);
		if (!kind || *kind == ScalarKind::Void || *kind == ScalarKind::Bool
			|| *kind == ScalarKind::Half || *kind == ScalarKind::Float || *kind == ScalarKind::BFloat) {
			throw CompileError("set_indices takes an integer vector");
		}
		for (uint32_t i = 0; i < count; ++i) {
			const Id linear = i == 0 ? first : _builder.emitTyped(spirv::OpIAdd, _uintType, { first, constantU32(i) });
			storeIndex(linear, _builder.emitTyped(spirv::OpCompositeExtract, elementType, { values, i }));
		}
		return true;
	}
	const bool vertex = name == "set_vertex";
	const bool primitive = name == "set_primitive";
	if (!vertex && !primitive) {
		throw CompileError("metal::mesh has set_vertex, set_primitive, set_index, set_indices and set_primitive_count");
	}
	if (call.arguments.size() != 2 || (primitive && _meshType.meshPrimitiveType.empty())) {
		throw CompileError(name + " takes an index and an output value");
	}
	const std::string& structName = vertex ? _meshType.meshVertexType : _meshType.meshPrimitiveType;
	Type structType;
	structType.namedType = structName;
	const Id value = call.arguments[1]->kind == ExpressionKind::InitList
		? emitInitListValue(structType, *call.arguments[1])
		: convertImplicit(emitExpression(*call.arguments[1]), declaredTypeOf(structType));
	const Id index = convertImplicit(emitExpression(*call.arguments[0]), _uintType);
	const StructDecl* decl = _unit.findStruct(structName);
	const std::vector<MeshOutputField>& outputs = vertex ? _meshVertexFields : _meshPrimitiveFields;
	for (uint32_t i = 0; i < outputs.size(); ++i) {
		const StructField& declaration = decl->fields[i];
		const Id fieldType = declaration.type.arrayLength
			? arrayTypeOf(declaration.type) : declaredTypeOf(declaration.type);
		const Id field = _builder.emitTyped(spirv::OpCompositeExtract, fieldType, { value, i });
		if (declaration.attributes.primitiveCulled) {
			const Id address = _builder.emitTyped(spirv::OpAccessChain,
				_types.pointer(spirv::StorageClass::Workgroup, _uintType),
				{ _meshCullStagingVariable, index });
			const Id staged = _builder.emitTyped(spirv::OpSelect, _uintType,
				{ field, constantU32(1), constantU32(0) });
			_builder.emit(spirv::OpStore, { address, staged });
			continue;
		}
		std::vector<uint32_t> indices { outputs[i].variable, index };
		if (declaration.attributes.clipDistance && !declaration.type.arrayLength) {
			indices.push_back(constantU32(0));
		}
		const Id address = _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::Output, fieldType), indices);
		_builder.emit(spirv::OpStore, { address, field });
	}
	return true;
}

void Emitter::finishMeshEntryPoint() {
	if (_entryPoint->stage == Stage::Object) {
		const Id grid = _builder.emitTyped(spirv::OpLoad, _types.vector(ScalarKind::UInt, 3), { _objectGridVariable });
		std::vector<uint32_t> operands;
		for (uint32_t i = 0; i < 3; ++i) {
			operands.push_back(_builder.emitTyped(spirv::OpCompositeExtract, _uintType, { grid, i }));
		}
		if (_meshPayloadVariable != InvalidId) { operands.push_back(_meshPayloadVariable); }
		terminate(spirv::OpEmitMeshTasksEXT, operands);
		return;
	}
	const Id invocation = _builder.emitTyped(spirv::OpLoad, _uintType,
		{ subgroupBuiltin(spirv::BuiltIn::LocalInvocationIndex) });
	const Id firstInvocation = _builder.emitTyped(spirv::OpIEqual, _boolType,
		{ invocation, constantU32(0) });
	const Id writePrimitives = _builder.nextId();
	const Id done = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { done, kSelectionControlNone });
	terminate(spirv::OpBranchConditional, { firstInvocation, writePrimitives, done });
	beginBlock(writePrimitives);
	const Id count = _builder.emitTyped(spirv::OpLoad, _uintType,
		{ _meshPrimitiveCountVariable });
	const uint32_t lanes = _meshType.meshTopology == MeshTopology::Point ? 1
		: _meshType.meshTopology == MeshTopology::Line ? 2 : 3;
	const Id outputIndexType = lanes == 1 ? _uintType : _types.vector(ScalarKind::UInt, lanes);
	const auto writePrimitive = [&](Id index, auto linearIndex) {
		std::vector<uint32_t> components;
		for (uint32_t component = 0; component < lanes; ++component) {
			const Id address = _builder.emitTyped(spirv::OpAccessChain,
				_types.pointer(spirv::StorageClass::Workgroup, _uintType),
				{ _meshIndicesStagingVariable, linearIndex(component) });
			components.push_back(_builder.emitTyped(spirv::OpLoad, _uintType, { address }));
		}
		const Id value = lanes == 1 ? components.front()
			: _builder.emitTyped(spirv::OpCompositeConstruct, outputIndexType, components);
		const Id address = _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::Output, outputIndexType),
			{ _meshIndicesVariable, index });
		// GLSL_EXT_mesh_shader: the indices of a primitive are written as a whole, never by component. Metal sets them one at a time.
		_builder.emit(spirv::OpStore, { address, value });
		Id culled = _builder.emitTyped(spirv::OpUGreaterThanEqual, _boolType, { index, count });
		const Id cullAddress = _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::Output, _boolType),
			{ _meshCullVariable, index, constantU32(0) });
		if (_meshHasExplicitCull) {
			const Id stagingAddress = _builder.emitTyped(spirv::OpAccessChain,
				_types.pointer(spirv::StorageClass::Workgroup, _uintType),
				{ _meshCullStagingVariable, index });
			const Id staged = _builder.emitTyped(spirv::OpLoad, _uintType, { stagingAddress });
			const Id explicitCull = _builder.emitTyped(spirv::OpINotEqual, _boolType,
				{ staged, constantU32(0) });
			culled = _builder.emitTyped(spirv::OpLogicalOr, _boolType, { culled, explicitCull });
		}
		_builder.emit(spirv::OpStore, { cullAddress, culled });
	};
	if (_meshType.meshMaxPrimitives <= 16 / lanes) {
		for (uint32_t primitive = 0; primitive < _meshType.meshMaxPrimitives; ++primitive) {
			writePrimitive(constantU32(primitive), [&](uint32_t component) {
				return constantU32(primitive * lanes + component);
			});
		}
	} else {
		const Id header = _builder.nextId();
		const Id body = _builder.nextId();
		const Id advance = _builder.nextId();
		const Id merge = _builder.nextId();
		const Id next = _builder.nextId();
		terminate(spirv::OpBranch, { header });
		beginBlock(header);
		const Id index = _builder.emitTyped(spirv::OpPhi, _uintType,
			{ constantU32(0), writePrimitives, next, advance });
		const Id more = _builder.emitTyped(spirv::OpULessThan, _boolType,
			{ index, constantU32(_meshType.meshMaxPrimitives) });
		_builder.emit(spirv::OpLoopMerge, { merge, advance, kLoopControlNone });
		terminate(spirv::OpBranchConditional, { more, body, merge });
		beginBlock(body);
		const Id base = lanes == 1 ? index : _builder.emitTyped(spirv::OpIMul, _uintType, { index, constantU32(lanes) });
		writePrimitive(index, [&](uint32_t component) {
			return component == 0 ? base : _builder.emitTyped(spirv::OpIAdd, _uintType, { base, constantU32(component) });
		});
		terminate(spirv::OpBranch, { advance });
		beginBlock(advance);
		_builder.emitDeclTypedAt(spirv::OpIAdd, _uintType, next, { index, constantU32(1) });
		terminate(spirv::OpBranch, { header });
		beginBlock(merge);
	}
	terminate(spirv::OpBranch, { done });
	beginBlock(done);
	terminate(spirv::OpReturn, {});
}

} // namespace mslc
