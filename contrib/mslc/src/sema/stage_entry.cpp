#include "sema/emitter.h"

namespace mslc {

void Emitter::declareStageOutputs() {
	const Type& type = _entryPoint->returnType;
	if ((_entryPoint->stage == Stage::Object || _entryPoint->stage == Stage::Mesh)
		&& (!type.namedType.empty() || type.isPointer || type.scalar != ScalarKind::Void)) {
		throw CompileError((_entryPoint->stage == Stage::Object ? "an object" : "a mesh")
			+ std::string(" function returns void, and \"") + _entryPoint->name + "\" returns " + typeName(type));
	}
	if (_entryPoint->stage == Stage::Mesh) {
		declareMeshOutputs();
		return;
	}
	if (type.namedType.empty() && !type.isPointer && type.scalar == ScalarKind::Void) {
		return;
	}

	const std::string spelled = typeName(type);
	if (_entryPoint->stage == Stage::Kernel) {
		throw CompileError("a kernel returns void, and \"" + _entryPoint->name + "\" returns "
			+ spelled);
	}

	if (type.namedType.empty()) {
		if (_entryPoint->stage == Stage::Vertex) {
			// A bare float4 return is the vertex position (MSL 5.2.3).
			const std::string what = "the value vertex function \"" + _entryPoint->name + "\" returns";
			if (type.isPointer || type.isMatrix() || type.vectorWidth != 4 || type.scalar != ScalarKind::Float) {
				throw CompileError("vertex function \"" + _entryPoint->name + "\" returns " + spelled
					+ ", and a vertex function returns a struct with a [[position]] field or a float4 "
					"position");
			}
			_outputs.push_back(declareStageVariable(type, spirv::StorageClass::Output, what));
			_builder.emit(spirv::OpDecorate, { _outputs.back().variable,
				static_cast<uint32_t>(spirv::Decoration::BuiltIn),
				static_cast<uint32_t>(spirv::BuiltIn::Position) });
			return;
		}

		_outputs.push_back(declareStageVariable(type, spirv::StorageClass::Output,
			"the value fragment function \"" + _entryPoint->name + "\" returns"));
		_builder.emit(spirv::OpDecorate, { _outputs.back().variable,
			static_cast<uint32_t>(spirv::Decoration::Location), 0u });
		return;
	}

	const StructDecl* decl = structValue(type);
	if (_entryPoint->stage == Stage::Fragment) {
		if (!decl) {
			throw CompileError("fragment function \"" + _entryPoint->name + "\" returns " + spelled
				+ ", and mslc lowers a returned struct this source declares and nothing else");
		}
		_outputs = declareFragmentOutputs(*decl);
		return;
	}

	if (!decl) {
		throw CompileError("vertex function \"" + _entryPoint->name + "\" returns " + spelled
			+ ", and mslc lowers a returned struct this source declares and nothing else");
	}

	_outputs = declareStageStruct(*decl, spirv::StorageClass::Output);
}

// Framebuffer fetch, [[color(n)]] on a fragment input field or parameter: Vulkan reads the
// colour attachment a previous subpass wrote only through an input attachment, so the value
// is an OpImageRead of one whose InputAttachmentIndex is n. The descriptor is bound by
// declareAttachments, after every texture and sampler binding of the entry point.
StageVariable Emitter::declareFramebufferFetch(const Type& type, uint32_t index, const std::string& name,
	const std::string& what) {
	constexpr uint32_t maxColorAttachments = 8;
	if (_entryPoint->stage != Stage::Fragment) {
		throw CompileError(what + " is [[color(n)]], which only a fragment function reads");
	}
	const bool sampled = type.scalar == ScalarKind::Float || type.scalar == ScalarKind::Half
		|| type.scalar == ScalarKind::Int || type.scalar == ScalarKind::UInt;
	if (type.isPointer || type.arrayLength || !type.namedType.empty() || type.isMatrix()
		|| type.isPacked || type.vectorWidth != 4 || !sampled) {
		throw CompileError(what + " is [[color(n)]] with type " + typeName(type) + ", and mslc "
			"reads a colour attachment only as a float4, half4, int4 or uint4");
	}
	if (index >= maxColorAttachments) {
		throw CompileError(what + " is [[color(" + std::to_string(index) + ")]], and Apple's "
			"compiler allows indices 0 to 7");
	}
	if (!_attachmentIndices.insert(index).second) {
		throw CompileError(what + " reuses [[color(" + std::to_string(index) + ")]], which "
			"another input of this function already reads");
	}

	// Apple pairs the fetched colour with the output of the same index and refuses a pair of
	// different types, so a half4 read cannot be written back as a float4.
	const Type& returned = _entryPoint->returnType;
	const Type* output = nullptr;
	if (const StructDecl* decl = structValue(returned)) {
		for (const StructField& field: decl->fields) {
			if (fragmentColorIndex(*decl, field) == index && field.attributes.functionConstant.empty()) {
				output = &field.type;
			}
		}
	} else if (index == 0 && returned.scalar != ScalarKind::Void && !returned.isPointer) {
		output = &returned;
	}
	if (output && (output->scalar != type.scalar || output->vectorWidth != type.vectorWidth)) {
		throw CompileError(what + ": 'color' attachment " + std::to_string(index) + " has different "
			"types on input (" + typeName(type) + ") and output (" + typeName(*output) + ")");
	}

	Type carried = type;
	if (carried.scalar == ScalarKind::Half) {
		carried.scalar = ScalarKind::Float;
	}
	StageVariable fetch;
	fetch.attachment = index;
	fetch.sampled = carried.scalar;
	fetch.name = name;
	fetch.valueType = declaredTypeOf(type);
	fetch.interfaceType = declaredTypeOf(carried);
	return fetch;
}

// One input attachment descriptor per fetched colour, after the textures and samplers and
// in colour order, in the fragment function's set. A consumer binds the attachment's
// view there and maps pInputAttachments[input_attachment_index] to the colour attachment.
void Emitter::declareAttachments() {
	std::vector<StageVariable*> fetches;
	for (StageVariable& input: _stageInputs) {
		if (input.attachment) {
			fetches.push_back(&input);
		}
	}
	for (LoadedParameter& loaded: _loadedParameters) {
		if (loaded.variable.attachment) {
			fetches.push_back(&loaded.variable);
		}
	}
	std::sort(fetches.begin(), fetches.end(), [](const StageVariable* a, const StageVariable* b) {
		return *a->attachment < *b->attachment;
	});

	for (StageVariable* fetch: fetches) {
		const uint32_t binding = _nextBinding++;
		const Id imageType = _types.subpassImage(fetch->sampled);
		fetch->variable = declareDescriptorVariable(imageType, binding);
		_builder.emit(spirv::OpDecorate, { fetch->variable,
			static_cast<uint32_t>(spirv::Decoration::InputAttachmentIndex), *fetch->attachment });
		addReflectionEntry("{ \"kind\": \"InputAttachment\", \"metal_index\": "
			+ std::to_string(*fetch->attachment) + ", \"descriptor\": " + descriptorJson(binding)
			+ ", \"input_attachment_index\": " + std::to_string(*fetch->attachment)
			+ ", \"scalar\": \"" + std::string(fetch->sampled == ScalarKind::Float ? "float"
				: fetch->sampled == ScalarKind::Int ? "int" : "uint") + "\""
			+ ", \"name\": \"" + fetch->name + "\" }");
	}
}

Id Emitter::readAttachment(const StageVariable& attachment) {
	const Id imageType = _types.subpassImage(attachment.sampled);
	const Id image = loadFrom(attachment.variable, imageType);
	const Id origin = _types.zero(_types.vector(ScalarKind::Int, 2));
	const Id texel = _builder.emitTyped(spirv::OpImageRead, attachment.interfaceType, { image, origin });
	return convert(texel, attachment.interfaceType, attachment.valueType);
}

Id Emitter::readStageVariable(const StageVariable& input) {
	if (input.attachment) {
		return readAttachment(input);
	}
	Id loaded = loadFrom(input.variable, input.interfaceType);
	if (input.barycentricWidth) {
		const Id floatType = _types.scalar(ScalarKind::Float);
		const Id x = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { loaded, 0u });
		const Id y = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { loaded, 1u });
		if (input.barycentricWidth == 2) {
			return _builder.emitTyped(spirv::OpCompositeConstruct, input.valueType, { x, y });
		}
		const Id sum = _builder.emitTyped(spirv::OpFAdd, floatType, { x, y });
		const Id z = _builder.emitTyped(spirv::OpFSub, floatType, { packFloatConstant(floatType, 1.0f), sum });
		return _builder.emitTyped(spirv::OpCompositeConstruct, input.valueType, { x, y, z });
	}
	if (input.leadingLanes && input.leadingLanes < _types.vectorWidth(input.interfaceType)) {
		std::vector<uint32_t> lanes;
		for (uint32_t lane = 0; lane < input.leadingLanes; ++lane) {
			lanes.push_back(lane);
		}
		return shuffle(input.valueType, loaded, loaded, lanes);
	}
	if (input.arrayOfOne) {
		return _builder.emitTyped(spirv::OpCompositeExtract, input.valueType, { loaded, 0u });
	}
	return convert(loaded, input.interfaceType, input.valueType);
}

// Run per sample, FragCoord.xy is where the sample is, while Apple's [[position]] stays at the pixel centre
// (MSL 5.5). floor keeps a sample on the pixel's left or top edge in its pixel. z and w: known-issues.md.
Id Emitter::pixelCentre(Id fragCoord) {
	constexpr uint32_t kFloor = 8;
	const Id xyType = _types.vector(ScalarKind::Float, 2);
	const Id xy = _builder.emitTyped(spirv::OpVectorShuffle, xyType, { fragCoord, fragCoord, 0u, 1u });
	const Id centre = _builder.emitTyped(spirv::OpFAdd, xyType,
		{ glslInstruction(kFloor, xyType, { xy }), packFloatConstant(xyType, 0.5f) });
	return _builder.emitTyped(spirv::OpVectorShuffle, _types.vector(ScalarKind::Float, 4),
		{ centre, fragCoord, 0u, 1u, 4u, 5u });
}

// The [[stage_in]] parameter becomes a local holding the struct, filled from
// the Input variables at the top of the function, so a field of it is read
// the way a field of any local is.
void Emitter::loadStageInputs() {
	for (const LoadedParameter& loaded: _loadedParameters) {
		const Id declared = loaded.variable.valueType;
		const Id local = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, declared),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { local, readStageVariable(loaded.variable) });
		bindLocal(loaded.parameter->name, local, declared, loaded.parameter->type);
	}

	// A [[position]] parameter is otherwise the Input variable itself.
	if (_perSample && _fragCoordParameter) {
		const Binding input = _bindings[_fragCoordParameter->name];
		const Id local = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, input.pointeeType),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { local, pixelCentre(loadFrom(input.id, input.pointeeType)) });
		bindLocal(_fragCoordParameter->name, local, input.pointeeType, _fragCoordParameter->type);
	}

	if (!_stageIn) {
		return;
	}

	const Id structType = declaredTypeOf(_stageIn->type);
	const StructDecl* decl = structValue(_stageIn->type);
	std::vector<uint32_t> fields;
	if (!_stageInputGroups.empty()) {
		for (size_t outerIndex = 0; outerIndex < decl->fields.size(); ++outerIndex) {
			const StructField& outer = decl->fields[outerIndex];
			const StructDecl* nested = _unit.findStruct(outer.type.namedType);
			if (!nested) {
				fields.push_back(readStageVariable(_stageInputs[_stageInputGroups[outerIndex].front()]));
				continue;
			}
			std::vector<uint32_t> innerValues;
			for (size_t innerIndex = 0; innerIndex < nested->fields.size(); ++innerIndex) {
				const int32_t flat = _stageInputGroups[outerIndex][innerIndex];
				if (flat < 0) {
					innerValues.push_back(_types.zero(declaredTypeOf(nested->fields[innerIndex].type)));
				} else {
					Id value = readStageVariable(_stageInputs[flat]);
					if (_perSample && nested->fields[innerIndex].attributes.position) { value = pixelCentre(value); }
					innerValues.push_back(value);
				}
			}
			fields.push_back(composeStruct(declaredTypeOf(outer.type), innerValues));
		}
	} else {
	for (const StageVariable& input: _stageInputs) {
		if (input.interpolantType != InvalidId) {
			// The handle holds the input's place in _stageInputs, which the methods compare.
			fields.push_back(_builder.emitDeclTyped(spirv::OpConstantComposite, input.interpolantType,
				{ constantU32(static_cast<uint32_t>(fields.size())) }));
			continue;
		}
		const Id value = readStageVariable(input);
		// One StageVariable per field, in the struct's order.
		const bool position = decl->fields[fields.size()].attributes.position;
		fields.push_back(_perSample && position ? pixelCentre(value) : value);
	}
	}

	const Id local = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Function, structType),
		{ static_cast<uint32_t>(spirv::StorageClass::Function) });
	// An empty [[stage_in]] struct has no inputs to construct it from.
	_builder.emit(spirv::OpStore, { local, composeStruct(structType, fields) });

	bindLocal(_stageIn->name, local, structType, _stageIn->type);
}

// [[threads_per_threadgroup]] and [[dispatch_threads_per_threadgroup]] are the workgroup size, which the
// module holds as three spec constants for indium to fill in, or as literals in a kernel with
// [[required_threads_per_threadgroup]]. In a partial threadgroup of a dispatchThreads
// Metal's threads_per_threadgroup is smaller; mslc gives the dispatch value there too (known-issues.md).
// [[threads_per_grid]] is the threadgroup count times that size, or in a kernel that skips threads the grid
// size where the host set one: the constants default to the largest value, so the smaller of the two is
// right either way. The parameter lives in the function's own storage, as a by-value parameter does.
void Emitter::loadSizeBuiltins() {
	for (const Parameter* parameter: _sizeBuiltins) {
		const bool grid = *parameter->attributes.builtin == ParameterAttributes::Builtin::ThreadsPerGrid;
		const Type& type = parameter->type;
		const Id declared = declaredTypeOf(type);
		const Id component = _types.scalar(type.scalar);
		const uint32_t width = type.isScalar() ? 1 : type.vectorWidth;
		const Id groups = grid ? _builder.emitTyped(spirv::OpLoad, _types.vector(ScalarKind::UInt, 3),
			{ _numWorkgroupsVariable }) : InvalidId;
		std::vector<uint32_t> parts;
		for (uint32_t i = 0; i < width; ++i) {
			Id part = _localSize[i];
			if (grid) {
				const Id count = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { groups, i });
				part = _builder.emitTyped(spirv::OpIMul, _uintType, { count, _localSize[i] });
				if (_masksGridSize) {
					const Id less = _builder.emitTyped(spirv::OpULessThan, _boolType, { _gridSize[i], part });
					part = _builder.emitTyped(spirv::OpSelect, _uintType, { less, _gridSize[i], part });
				}
			}
			parts.push_back(type.scalar == ScalarKind::UInt ? part
				: _builder.emitTyped(spirv::OpUConvert, component, { part }));
		}

		const Id value = width == 1 ? parts[0]
			: _builder.emitTyped(spirv::OpCompositeConstruct, declared, parts);
		const Id local = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, declared),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { local, value });

		bindLocal(parameter->name, local, declared, type);
	}
}

// A quadgroup is four consecutive lanes of a simdgroup, and four consecutive threads of a workgroup (the
// quad_* calls already take lane & ~3 as the quad base). The counts round up, as Apple's
// dispatch_quadgroups_per_threadgroup does; mslc cannot see a partial last threadgroup, so
// quadgroups_per_threadgroup is the same number (known-issues.md).
void Emitter::loadDerivedBuiltins() {
	for (const DerivedBuiltin& derived: _derivedBuiltins) {
		using Builtin = ParameterAttributes::Builtin;
		const auto read = [&]() {
			return _builder.emitTyped(spirv::OpLoad, _uintType, { subgroupBuiltin(*derived.source) });
		};
		Id value = InvalidId;
		switch (derived.builtin) {
			case Builtin::ThreadIndexInQuadgroup:
				value = _builder.emitTyped(spirv::OpBitwiseAnd, _uintType,
					{ read(), constantU32(3) });
				break;
			case Builtin::QuadgroupIndexInThreadgroup:
				value = _builder.emitTyped(spirv::OpShiftRightLogical, _uintType,
					{ read(), constantU32(2) });
				break;
			case Builtin::DispatchSimdgroupsPerThreadgroup:
				value = read();
				break;
			default: {
				const Id plane = _builder.emitTyped(spirv::OpIMul, _uintType, { _localSize[0], _localSize[1] });
				const Id threads = _builder.emitTyped(spirv::OpIMul, _uintType, { plane, _localSize[2] });
				value = _builder.emitTyped(spirv::OpShiftRightLogical, _uintType,
					{ _builder.emitTyped(spirv::OpIAdd, _uintType, { threads, constantU32(3) }), constantU32(2) });
				break;
			}
		}

		const Type& type = derived.parameter->type;
		const Id declared = declaredTypeOf(type);
		value = convert(value, _uintType, declared);
		const Id local = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, declared),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { local, value });
		bindLocal(derived.parameter->name, local, declared, type);
	}
}

// Every entry point is a void function, so a returned value is written to
// the Output variables and the function returns nothing.
void Emitter::emitReturn(const Statement& statement) {
	if (_helper) {
		emitHelperReturn(statement);
		return;
	}

	if (!statement.expression) {
		if (!_outputs.empty()) {
			throw CompileError("\"" + _entryPoint->name + "\" returns "
				+ typeName(_entryPoint->returnType) + ", so a return needs a value");
		}

		if ((_entryPoint->stage == Stage::Object || _entryPoint->stage == Stage::Mesh)
			&& _controlDepth != 0) {
			if (_selectionMerges.empty()) {
				throw CompileError("this return from object or mesh loop control cannot be structured to the common exit");
			}
			_builder.emit(spirv::OpStore, { _meshActiveVariable, _types.zero(_boolType) });
			_meshMayHaveReturned = true;
			terminate(spirv::OpBranch, { _selectionMerges.back() });
			return;
		}
		terminate(_entryPoint->stage == Stage::Object || _entryPoint->stage == Stage::Mesh
			? spirv::OpBranch : spirv::OpReturn,
			_entryPoint->stage == Stage::Object || _entryPoint->stage == Stage::Mesh
				? std::vector<uint32_t> { _meshExitLabel } : std::vector<uint32_t> {});
		return;
	}

	if (_outputs.empty()) {
		emitVoidReturnValue(*statement.expression, "\"" + _entryPoint->name + "\"");
		terminate(spirv::OpReturn, { });
		return;
	}

	requireEnumValue(_entryPoint->returnType.enumName, *statement.expression,
		"the return value of \"" + _entryPoint->name + "\"");
	// A braced list names no type of its own: it is the entry point's return type, as in a helper.
	const bool braced = statement.expression->kind == ExpressionKind::InitList && !statement.expression->constructType;
	if (braced && !_entryPoint->returnType.enumName.empty()) {
		throw CompileError("a braced list is returned as " + typeName(_entryPoint->returnType) + ", an enum, which is not lowered");
	}
	const Id value = braced ? emitInitListValue(_entryPoint->returnType, *statement.expression)
		: emitExpression(*statement.expression);
	const Id declared = declaredTypeOf(_entryPoint->returnType);

	if (!_entryPoint->returnType.namedType.empty()) {
		// The fields are extracted one by one, so a buffer's form of the struct
		// serves as it is unless a packed member has to change shape.
		Id copy = value;
		TypeTable::StructForm have;
		TypeTable::StructForm want;
		const bool sameMembers = _types.structForm(_builder.typeOf(value), have)
			&& _types.structForm(declared, want)
			&& have.name == want.name && have.declared == want.declared;
		if (!sameMembers) {
			copy = convertImplicit(value, declared);
		}

		for (size_t i = 0; i < _outputs.size(); ++i) {
			const StageVariable& output = _outputs[i];
			const Id field = _builder.emitTyped(spirv::OpCompositeExtract, output.valueType,
				{ copy, static_cast<uint32_t>(i) });
			const FieldAttributes& attributes = structValue(_entryPoint->returnType)->fields[i].attributes;
			Id written = field;
			// A gated sample mask that is off is not an output: SampleMask is declared all the same, and
			// all ones leaves the coverage as it is, where an unwritten one would be undefined.
			if (attributes.sampleMask && !attributes.functionConstant.empty()) {
				written = _builder.emitTyped(spirv::OpSelect, output.valueType,
					{ gateValue(attributes.functionConstant), field, constantU32(0xFFFFFFFFu) });
			}
			if (attributes.depthMode && !attributes.functionConstant.empty()) {
				const Id position = loadFrom(_fragCoordVariable, _types.vector(ScalarKind::Float, 4));
				written = _builder.emitTyped(spirv::OpSelect, output.valueType, { gateValue(attributes.functionConstant),
					field, _builder.emitTyped(spirv::OpCompositeExtract, output.valueType, { position, 2u }) });
			}
			const bool wrapsScalar = attributes.sampleMask
				|| (attributes.clipDistance && !structValue(_entryPoint->returnType)->fields[i].type.arrayLength);
			const Id stored = wrapsScalar
				? _builder.emitTyped(spirv::OpCompositeConstruct, output.interfaceType, { written })
				: convert(written, output.valueType, output.interfaceType);
			_builder.emit(spirv::OpStore, { output.variable, stored });
		}
	} else {
		const StageVariable& output = _outputs.front();
		const Id returned = convertImplicit(value, declared);
		_builder.emit(spirv::OpStore, { output.variable,
			convert(returned, output.valueType, output.interfaceType) });
	}

	terminate(spirv::OpReturn, { });
}

// Locations follow stageLocations, where Apple pairs a vertex output with a
// fragment input by name (the [[user(name)]] name where a field has one) and
// type. A vertex and a fragment function pair when every field the fragment
// reads is one the vertex function writes, and such a pair agrees only when
// each of those fields is at the same Location in both. A fragment in another
// library cannot be checked.
void Emitter::checkStageInterfacesAgree() const {
	struct InterfaceField {
		std::string name;
		std::string type;
		uint32_t location;
		bool operator==(const InterfaceField& other) const {
			return name == other.name && type == other.type;
		}
	};

	const auto interfaceFields = [this](const std::string& name) {
		std::vector<InterfaceField> fields;
		if (const StructDecl* decl = _unit.findStruct(name)) {
			const auto locations = stageLocations(*decl);
			for (size_t index = 0; index < decl->fields.size(); ++index) {
				const StructField& field = decl->fields[index];
				if (!field.attributes.position && !field.attributes.pointSize && !field.attributes.clipDistance
					&& !field.attributes.renderTargetArrayIndex && !field.attributes.viewportArrayIndex
					&& !field.attributes.colorIndex && !field.attributes.sampleMask
					&& !field.attributes.fragmentInput) {
					fields.push_back({ field.attributes.userName.value_or(field.name),
						stageFieldTypeName(field.type), *locations[index] });
				}
			}
		}
		return fields;
	};

	for (const FunctionDecl* vertex: _entryPoints) {
		if (vertex->stage != Stage::Vertex || vertex->returnType.namedType.empty()) {
			continue;
		}

		for (const FunctionDecl* fragment: _entryPoints) {
			if (fragment->stage != Stage::Fragment) {
				continue;
			}

			const auto outputs = interfaceFields(vertex->returnType.namedType);
			for (const Parameter& parameter: fragment->parameters) {
				if (!parameter.attributes.stageIn) {
					continue;
				}

				// Apple pairs by name and type, so a fragment reading a field this
				// vertex function does not write is not its pipeline partner.
				const auto inputs = interfaceFields(parameter.type.namedType);
				const bool pairs = std::all_of(inputs.begin(), inputs.end(), [&](const auto& input) {
					return std::find(outputs.begin(), outputs.end(), input) != outputs.end();
				});
				const bool agrees = std::all_of(inputs.begin(), inputs.end(), [&](const auto& input) {
					return std::find_if(outputs.begin(), outputs.end(), [&](const auto& output) {
						return output == input && output.location == input.location;
					}) != outputs.end();
				});
				if (pairs && !agrees) {
					throw CompileError("vertex function \"" + vertex->name + "\" returns "
						+ vertex->returnType.namedType + " and fragment function \"" + fragment->name
						+ "\" takes " + typeName(parameter.type) + " as [[stage_in]]; mslc gives "
						"their fields Locations by declaration order, so the fragment's fields, other "
						"than [[position]], have to be the vertex function's first ones, in order "
						"(or be named [[user(locnN)]], which is Location N in both)");
				}
			}
		}
	}

	// No vertex pairs by name+type; if one covers every input name, report the
	// first type mismatch rather than staying silent.
	for (const FunctionDecl* fragment: _entryPoints) {
		if (fragment->stage != Stage::Fragment) {
			continue;
		}

		for (const Parameter& parameter: fragment->parameters) {
			if (!parameter.attributes.stageIn) {
				continue;
			}

			const auto inputs = interfaceFields(parameter.type.namedType);

			bool fullyPaired = false;
			for (const FunctionDecl* vertex: _entryPoints) {
				if (vertex->stage != Stage::Vertex || vertex->returnType.namedType.empty()) {
					continue;
				}
				const auto outputs = interfaceFields(vertex->returnType.namedType);
				const bool pairs = std::all_of(inputs.begin(), inputs.end(), [&](const auto& input) {
					return std::find(outputs.begin(), outputs.end(), input) != outputs.end();
				});
				if (pairs) {
					fullyPaired = true;
					break;
				}
			}
			if (fullyPaired) {
				continue;
			}

			for (const FunctionDecl* vertex: _entryPoints) {
				if (vertex->stage != Stage::Vertex || vertex->returnType.namedType.empty()) {
					continue;
				}
				const auto outputs = interfaceFields(vertex->returnType.namedType);
				const bool namesCovered = std::all_of(inputs.begin(), inputs.end(), [&](const auto& input) {
					return std::find_if(outputs.begin(), outputs.end(), [&](const auto& output) {
						return output.name == input.name;
					}) != outputs.end();
				});
				if (!namesCovered) {
					continue;
				}

				for (const auto& input: inputs) {
					const auto candidate = std::find_if(outputs.begin(), outputs.end(), [&](const auto& output) {
						return output.name == input.name;
					});
					// namesCovered already guarantees candidate != outputs.end().
					if (candidate->type != input.type) {
						throw CompileError("vertex function \"" + vertex->name + "\" writes \""
							+ input.name + "\" as " + candidate->type + " and fragment function \""
							+ fragment->name + "\" reads it as " + input.type + "; mslc requires a "
							"stage-crossing field to have one type on both sides, since Apple rejects "
							"the mismatch when the pipeline is created");
					}
				}
				break;
			}
		}
	}
}


// A local variable becomes a Function-storage pointer, which the
// expression path then loads from, so a local and a parameter behave the
// same way when a name is used.
// T& r = place; names the place the initialiser denotes, so a use of r loads
// from it and a store through r writes to it. A local variable is aliased by
// copying its binding; an element or a member, or a reference parameter, is a
// place reached by address, which the binding then holds.
void Emitter::emitReferenceDeclaration(const VariableDeclaration& declaration, const Type* type, bool onlyRead) {
	if (declaration.type.isAtomic) {
		// The reference is a const pointer to the atomic.
		VariableDeclaration pointer;
		pointer.type = declaration.type;
		pointer.type.isPointer = true;
		pointer.type.isPointerConst = true;
		pointer.name = declaration.name;
		pointer.initializer = cloneExpression(atomicPointerTo(*declaration.initializer));
		if (pointer.type.addressSpace == AddressSpace::Device) {
			declarePointerLocal(pointer, pointer.type);
		} else if (pointer.type.addressSpace == AddressSpace::Threadgroup) {
			declareArrayPointerLocal(pointer, pointer.type);
		} else {
			throw CompileError("the reference \"" + declaration.name + "\" to an atomic has to be in the device "
				"or threadgroup address space");
		}
		_bindings[declaration.name].atomicReference = true;
		return;
	}
	// T& r = *p through a pointer local names the array element or variable p points at.
	if (!declaration.type.isConst && !onlyRead) {
		requireStorableThroughPointer(*declaration.initializer);
	}
	const Expression* lowered = lowerArrayPointers(*declaration.initializer);
	const Expression& initializer = lowered ? *lowered : *declaration.initializer;
	// T& r = a[1] through an overloaded operator[] names what the call refers to. A const reference would
	// also take a copy, so it keeps the call when the operator cannot be inlined.
	const Expression* referred = bindIndexOperatorPlace(initializer,
		declaration.type.isConst && declaration.bindings.empty() ? IndexPlace::Lowerable : IndexPlace::Reference);
	const Expression& place = referred ? *referred : initializer;
	if (type) {
		// The place is a part of an object, whose declarations give its type.
	} else if (declaration.type.isAuto) {
		if (const auto given = enumOf(place); given && !given->empty()) {
			throw CompileError("the auto variable \"" + declaration.name + "\" would have the enum type "
				+ *given + ", which is not lowered yet; write the enum type");
		}
	} else if ((declaration.type.enumName == "metal::component") != isComponentValue(place)) {
		throw CompileError("the reference \"" + declaration.name + "\" is not the type of the place "
			"it is bound to");
	}
	if (place.kind != ExpressionKind::Identifier && place.kind != ExpressionKind::Index
		&& place.kind != ExpressionKind::Member) {
		throw CompileError("the reference \"" + declaration.name + "\" has to be bound to a variable, "
			"an element or a member; binding it to a value is not lowered yet");
	}

	const bool vectorComponent = isVectorComponent(place);
	if (vectorComponent || (bindsTemporary(place) && declaration.type.isConst
		&& declaration.type.addressSpace == AddressSpace::Thread)) {
		// A reference to a component of a vector has no storage to name. Apple refuses a non-const
		// one, and binds a const one to a temporary copy of the component.
		if (vectorComponent && !declaration.type.isConst) {
			throw CompileError("the reference \"" + declaration.name + "\" is bound to a component of a "
				"vector, which a non-const reference cannot name (Apple refuses it too); copy the "
				"component or bind a const reference");
		}
		if (vectorComponent && declaration.type.addressSpace != AddressSpace::Thread) {
			throw CompileError("the reference \"" + declaration.name + "\" to a component of a vector has to be "
				"spelled thread: Apple refuses a reference with no address space, and one in another space "
				"cannot bind the thread copy");
		}
		if (!vectorComponent) rejectPlaceThroughConditional(place, "binding a reference to");
		const Id value = emitExpression(place);
		Type referenced = declaration.type.isAuto
			? deduceAutoType(declaration.type, _builder.typeOf(value), declaration.name) : declaration.type;
		const bool packedUnknown = declaration.type.isAuto && readWrittenPacking(referenced, place);
		requireSameReferent(declaration, referenced, _builder.typeOf(value));
		const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, _builder.typeOf(value)),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { variable, value });
		bindLocal(declaration.name, variable, _builder.typeOf(value), referenced);
		_bindings[declaration.name].packedUnknown = packedUnknown;
		return;
	}
	if (bindsTemporary(place) && !declaration.type.isConst
		&& declaration.type.addressSpace != AddressSpace::Constant) {
		throw CompileError("the reference \"" + declaration.name + "\" is bound to a member or element of "
			"a temporary, which a non-const reference cannot bind (Apple refuses it too)");
	}
	rejectPlaceThroughConditional(place, "binding a reference to");

	const Expression& root = storeRoot(place);
	// *(device T*)p and *(p + 1): the place is reached from a pointer value, whose address is taken here once.
	const bool throughPointer = root.kind != ExpressionKind::Identifier && pointerForm(root);
	if ((root.kind != ExpressionKind::Identifier && !throughPointer) || isComputedValue(place)) {
		throw CompileError("the reference \"" + declaration.name + "\" is bound to a place mslc "
			"cannot name");
	}
	const Binding* rootBinding = throughPointer ? pointerRoot(root) : findBinding(root);
	if (throughPointer && declaration.type.addressSpace != AddressSpace::None
		&& declaration.type.addressSpace != rootBinding->pointeeMsl.addressSpace) {
		throw CompileError("the reference \"" + declaration.name + "\" is declared in the "
			+ addressSpaceName(declaration.type.addressSpace) + " address space and bound to "
			+ addressSpaceName(rootBinding->pointeeMsl.addressSpace) + " memory");
	}
	// A packed vector and a plain one are two types with one type of value.
	if (throughPointer && place.kind == ExpressionKind::Index && place.left.get() == &root && !declaration.type.isAuto
		&& declaration.type.isVector() && declaration.type.isPacked != rootBinding->pointeeMsl.isPacked) {
		throw CompileError("the reference \"" + declaration.name + "\" is not the type of the place "
			"it is bound to: one is a packed vector");
	}
	const bool rootReadOnly = (rootBinding && rootBinding->readOnly)
		|| (!rootBinding && _constants.count(root.name));
	const bool constReference = onlyRead || declaration.type.isConst
		|| declaration.type.addressSpace == AddressSpace::Constant;
	// The auto of a structured binding deduces const from such a source.
	if (rootReadOnly && !constReference && declaration.bindings.empty()) {
		throw CompileError("the reference \"" + declaration.name + "\" is not const but is bound to "
			"constant memory or a const variable");
	}

	const bool rootCoherent = rootBinding && rootBinding->pointeeMsl.coherent;
	if (rootCoherent && !declaration.type.coherent && !declaration.type.isAuto
		&& declaration.type.addressSpace == AddressSpace::Device) {
		throw CompileError("the reference \"" + declaration.name + "\" is bound to coherent memory and is not "
			"coherent-qualified; only a cast drops coherent");
	}

	if (place.kind == ExpressionKind::Identifier && rootBinding
		&& rootBinding->bufferPointeeType == InvalidId && rootBinding->isPointer
		&& rootBinding->storageClass == spirv::StorageClass::Function) {
		Binding alias = *rootBinding;
		alias.readOnly = alias.readOnly || constReference;
		if (!type) {
			const Type referenced = declaration.type.isAuto
				? deduceAutoType(declaration.type, alias.pointeeType, declaration.name) : declaration.type;
			requireSameReferent(declaration, referenced, alias.pointeeType);
		}
		_bindings[declaration.name] = alias;
		return;
	}

	const bool cArray = type && type->arrayLength && !type->isStdArray;
	const Id address = cArray ? emitArrayAddress(place) : emitPlaceAddress(place);
	const Id pointee = valueTypeAt(address);
	const auto storageClass = _types.storageClassOf(_builder.typeOf(address));
	if (pointee == InvalidId || !storageClass) {
		throw CompileError("cannot determine what the reference \"" + declaration.name + "\" names");
	}
	// An array<T, N> in a buffer is laid out, a type of its own: it is the same array if the source spells it so.
	if (*storageClass == spirv::StorageClass::PhysicalStorageBuffer) {
		const std::optional<Type> written = placeType(place);
		if (written && written->isStdArray && written->arrayLength && !written->isPointer
			&& (declaration.type.isAuto || sameArrayType(declaration.type, *written))) {
			const AddressSpace space = declaration.type.addressSpace;
			if ((space != AddressSpace::Device && space != AddressSpace::Constant)
				|| (space == AddressSpace::Constant) != inConstantSpace(place)) {
				throw CompileError("the reference \"" + declaration.name + "\" is not in the address space of "
					"the array it is bound to");
			}
			if (written->scalar == ScalarKind::Bool || written->isPacked || written->isMatrix()) {
				throw CompileError("the reference \"" + declaration.name + "\" is to an array<T, N> of bool, "
					"packed vectors or matrices in a buffer, which is not lowered");
			}
			const bool memberConst = written->isConst || hasConstMember(place);
			if (memberConst && !constReference && declaration.bindings.empty()) {
				throw CompileError("the reference \"" + declaration.name + "\" is not const but is bound to "
					"constant memory or a const member");
			}
			Binding binding;
			binding.id = address;
			binding.isPointer = true;
			binding.pointeeType = pointee;
			binding.storageClass = *storageClass;
			binding.pointeeMsl = *written;
			binding.pointeeMsl.addressSpace = space;
			binding.pointeeMsl.coherent = declaration.type.coherent || rootCoherent;
			binding.pointeeMsl.isConst = declaration.type.isConst;
			binding.structType = written->namedType.empty() ? nullptr : _unit.findStruct(written->namedType);
			binding.readOnly = constReference || rootReadOnly || memberConst;
			binding.isAddress = true;
			_bindings[declaration.name] = binding;
			return;
		}
	}
	// A buffer lays an array out apart from a local one, and only indexing to a value of its own reads that.
	if (cArray && *storageClass == spirv::StorageClass::PhysicalStorageBuffer && (type->arrayRank() != 1
			|| !type->namedType.empty() || type->isPacked || type->scalar == ScalarKind::Bool)) {
		throw CompileError("the reference \"" + declaration.name + "\" names an array in a buffer that is not a "
			"one-dimensional array of scalars, vectors or matrices, which is not lowered; copy the struct to a "
			"local first");
	}
	Type referenced = type ? *type : declaration.type.isAuto
		? deduceAutoType(declaration.type, pointee, declaration.name) : declaration.type;
	const bool packedUnknown = !type && declaration.type.isAuto && readWrittenPacking(referenced, place);
	if (!type) {
		requireSameReferent(declaration, referenced, pointee);
	}

	Binding binding;
	binding.id = address;
	binding.isPointer = true;
	binding.pointeeType = pointee;
	binding.storageClass = *storageClass;
	binding.pointeeMsl = referenced;
	binding.pointeeMsl.coherent = referenced.coherent || rootCoherent;
	binding.structType = referenced.namedType.empty()
		? nullptr : _unit.findStruct(referenced.namedType);
	binding.readOnly = constReference || rootReadOnly;
	binding.isAddress = true;
	binding.allBytesStruct = _types.isAllBytesStruct(pointee);
	binding.packedUnknown = packedUnknown;
	_bindings[declaration.name] = binding;
}

// A reference binds without a conversion: a different type would be a
// temporary, which is a value and not the place.
void Emitter::requireSameReferent(const VariableDeclaration& declaration, const Type& type, Id referent) {
	if (!type.namedType.empty()) {
		TypeTable::StructForm have;
		if (!_types.structForm(referent, have) || have.name != type.namedType) {
			throw CompileError("the reference \"" + declaration.name + "\" is not the type of the place "
				"it is bound to");
		}
		return;
	}
	if (referent != declaredTypeOf(type)) {
		throw CompileError("the reference \"" + declaration.name + "\" is not the type of the place "
			"it is bound to; a conversion would make a temporary");
	}
}

} // namespace mslc
