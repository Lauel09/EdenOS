// Copyright (C) 2026 Lubos Dolezel
#include "sema/emitter.h"
#include "layout.h"

namespace mslc {

void Emitter::declareImageblock(const Parameter& parameter, size_t index) {
	if (_entryPoint->stage != Stage::Kernel) {
		throw CompileError("imageblock parameter \"" + parameter.name + "\" is only valid on a kernel or tile function");
	}
	if (_imageblock) {
		throw CompileError("kernel \"" + _entryPoint->name + "\" has more than one imageblock parameter");
	}
	if (parameter.isReference || parameter.type.isPointer || parameter.type.addressSpace != AddressSpace::None
		|| parameter.attributes.bufferIndex || parameter.attributes.textureIndex || parameter.attributes.samplerIndex
		|| parameter.attributes.threadgroupIndex || parameter.attributes.builtin || parameter.attributes.stageIn
		|| parameter.attributes.colorIndex) {
		throw CompileError("imageblock parameter \"" + parameter.name + "\" is taken by value with no attribute");
	}

	std::string elementName;
	bool implicit = false;
	imageblockType(parameter.type, &elementName, &implicit);
	Imageblock imageblock;
	imageblock.name = parameter.name;
	imageblock.implicit = implicit;
	imageblock.structure = _unit.findStruct(elementName);
	if (!implicit && !imageblock.structure) {
		throw CompileError("explicit imageblock element \"" + elementName + "\" is not a struct");
	}
	if (imageblock.structure) {
		imageblock.element.namedType = elementName;
	} else {
		Type scalar;
		if (elementName == "half4") {
			scalar.scalar = ScalarKind::Half;
			scalar.vectorWidth = 4;
		} else {
			throw CompileError("implicit imageblock element \"" + elementName + "\" is not lowered");
		}
		imageblock.element = scalar;
	}

	if (implicit) {
		Binding binding;
		binding.imageblock = true;
		_bindings[parameter.name] = binding;
		_imageblockReflection = "\t\t\t\"implicit_imageblock\": true,\n";
		_imageblock = std::move(imageblock);
		return;
	}

	imageblock.sampleLength = sizeofType(imageblock.element, _unit);
	const Id elementType = declaredTypeOf(imageblock.element);
	const auto specConstant = [&]() {
		if (_nextSpecId == kFunctionConstantSpecializationID) {
			throw CompileError("imageblock \"" + parameter.name + "\" leaves no specialization ID for its dimensions");
		}
		const uint32_t specId = _nextSpecId++;
		const Id value = _builder.emitDeclTyped(spirv::OpSpecConstant, _uintType, { 1u });
		_builder.emit(spirv::OpDecorate,
			{ value, static_cast<uint32_t>(spirv::Decoration::SpecId), specId });
		return std::pair<Id, uint32_t> { value, specId };
	};
	const auto width = specConstant();
	const auto height = specConstant();
	const auto count = specConstant();
	imageblock.width = width.first;
	imageblock.height = height.first;
	imageblock.countSpecId = count.second;
	imageblock.arrayType = _types.arrayOfLengthId(elementType, count.first);
	imageblock.variable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Workgroup, imageblock.arrayType),
		{ static_cast<uint32_t>(spirv::StorageClass::Workgroup) });
	_interface.push_back(imageblock.variable);

	Type array = imageblock.element;
	array.arrayLength = UINT32_MAX;
	bindLocal(parameter.name, imageblock.variable, imageblock.arrayType, array, spirv::StorageClass::Workgroup);
	_bindings.at(parameter.name).imageblock = true;
	_imageblockReflection = "\t\t\t\"imageblock\": { \"width_spec_id\": " + std::to_string(width.second)
		+ ", \"height_spec_id\": " + std::to_string(height.second)
		+ ", \"word_count_spec_id\": " + std::to_string(count.second)
		+ ", \"sample_length\": " + std::to_string(imageblock.sampleLength)
		+ ", \"storage_element_size\": " + std::to_string(imageblock.sampleLength) + " },\n";
	_imageblock = std::move(imageblock);
	(void)index;
}

void Emitter::declareImplicitImageblockAttachments(const std::set<uint32_t>& usedTextures) {
	if (!_imageblock || !_imageblock->implicit) return;
	declareComputeIdInput(_tileWorkgroupVariable, spirv::BuiltIn::WorkgroupId);
	if (!_imageblock->structure) {
		throw CompileError("implicit imageblock element \"" + typeName(_imageblock->element) + "\" is not a struct");
	}

	const StructDecl& structure = *_imageblock->structure;
	const StorageLayout layout = storageLayoutOf(structure, [&](const StructField& field) {
		const VectorLayout member = memberLayout(field.type, &_unit);
		return FieldExtent { member.size, member.alignment };
	});
	_imageblock->sampleLength = layout.size;
	std::set<uint32_t> claimed = usedTextures;
	std::set<uint32_t> attachments;
	for (size_t fieldIndex = 0; fieldIndex < structure.fields.size(); ++fieldIndex) {
		const StructField& field = structure.fields[fieldIndex];
		if (!field.attributes.colorIndex || *field.attributes.colorIndex >= 8
			|| !attachments.insert(*field.attributes.colorIndex).second) {
			throw CompileError("every implicit imageblock member has one distinct [[color(n)]] from 0 to 7");
		}
		if ((field.type.scalar != ScalarKind::Half && field.type.scalar != ScalarKind::Float
				&& field.type.scalar != ScalarKind::Int && field.type.scalar != ScalarKind::UInt)
			|| field.type.isPointer || field.type.isMatrix() || field.type.arrayLength
			|| !field.type.namedType.empty() || field.type.isPacked || field.type.vectorWidth > 4) {
			throw CompileError("implicit imageblock member \"" + field.name
				+ "\" is not a half, float, int or uint scalar or vector of up to four components");
		}

		uint32_t textureIndex = 128;
		while (textureIndex && claimed.count(textureIndex - 1)) --textureIndex;
		if (!textureIndex) throw CompileError("implicit imageblock attachments leave no texture index available");
		--textureIndex;
		claimed.insert(textureIndex);

		Type texture = field.type;
		texture.vectorWidth = 0;
		texture.resource = ResourceKind::Texture2D;
		texture.textureAccess = TextureAccess::ReadWrite;
		const uint32_t bindingIndex = _nextBinding++;
		const std::string hiddenName = "<tile attachment " + std::to_string(*field.attributes.colorIndex) + ">";
		declareTextureVariable(texture, hiddenName, bindingIndex);
		Binding binding = _bindings.at(hiddenName);
		binding.hasMetalIndex = true;
		binding.metalIndex = textureIndex;
		_bindings[hiddenName] = binding;
		_imageblock->attachments.push_back({ &field, binding });

		const size_t member = layout.memberOf[fieldIndex];
		const VectorLayout memberType = memberLayout(field.type, &_unit);
		addReflectionEntry("{ \"kind\": \"Texture\", \"metal_index\": " + std::to_string(textureIndex)
			+ ", \"descriptor\": " + descriptorJson(bindingIndex)
			+ ", \"texture_access\": \"ReadWrite\", \"tile_attachment\": true"
			+ ", \"attachment\": " + std::to_string(*field.attributes.colorIndex)
			+ ", \"offset\": " + std::to_string(layout.offsets[member] + layout.inSlot[fieldIndex])
			+ ", \"size\": " + std::to_string(memberType.size)
			+ ", \"type\": \"" + typeName(field.type) + "\", \"name\": \"" + field.name + "\" }");
	}
	_imageblockReflection = "\t\t\t\"implicit_imageblock\": true,\n\t\t\t\"imageblock_sample_length\": "
		+ std::to_string(_imageblock->sampleLength) + ",\n";
}

Id Emitter::implicitImageblockCoordinate(const Expression& expression) {
	Id coordinate = emitExpression(expression);
	const Id coordinateType = _builder.typeOf(coordinate);
	if (_types.vectorWidth(coordinateType) != 2 || _types.isFloat(coordinateType)
		|| _types.isSignedInt(coordinateType)
		|| (_types.bitWidth(coordinateType) != 16 && _types.bitWidth(coordinateType) != 32)) {
		throw CompileError("implicit imageblock coordinates have to be ushort2 or uint2");
	}
	coordinate = convert(coordinate, coordinateType, _types.vector(ScalarKind::UInt, 2));
	declareComputeIdInput(_tileWorkgroupVariable, spirv::BuiltIn::WorkgroupId);
	const Id group = _builder.emitTyped(spirv::OpLoad, _types.vector(ScalarKind::UInt, 3), { _tileWorkgroupVariable });
	const Id x = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { group, 0u });
	const Id y = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { group, 1u });
	const Id origin = _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::UInt, 2), {
		_builder.emitTyped(spirv::OpIMul, _uintType, { x, _localSize[0] }),
		_builder.emitTyped(spirv::OpIMul, _uintType, { y, _localSize[1] }),
	});
	return _builder.emitTyped(spirv::OpIAdd, _types.vector(ScalarKind::UInt, 2), { origin, coordinate });
}

Id Emitter::implicitImageblockTexel(const Imageblock::Attachment& attachment, Id coordinate) {
	const Type& field = attachment.field->type;
	const ScalarKind sampled = textureSampledKind(field.scalar);
	const Id texelType = _types.vector(sampled, 4);
	const Id image = loadFrom(attachment.binding.id, attachment.binding.pointeeType);
	if (!_imageQueryDeclared) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::ImageQuery) });
		_imageQueryDeclared = true;
	}
	const Id size = _builder.emitTyped(spirv::OpImageQuerySize,
		_types.vector(ScalarKind::UInt, 2), { image });
	Id inside = InvalidId;
	for (uint32_t component = 0; component < 2; ++component) {
		const Id beforeEnd = _builder.emitTyped(spirv::OpULessThan, _boolType, {
			_builder.emitTyped(spirv::OpCompositeExtract, _uintType, { coordinate, component }),
			_builder.emitTyped(spirv::OpCompositeExtract, _uintType, { size, component }) });
		inside = inside == InvalidId ? beforeEnd
			: _builder.emitTyped(spirv::OpLogicalAnd, _boolType, { inside, beforeEnd });
	}
	const Id outsideBlock = _currentBlock;
	const Id readBlock = _builder.nextId();
	const Id mergeBlock = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { mergeBlock, 0u });
	terminate(spirv::OpBranchConditional, { inside, readBlock, mergeBlock });
	beginBlock(readBlock);
	const Id read = _builder.emitTyped(spirv::OpImageRead, texelType, { image, coordinate });
	terminate(spirv::OpBranch, { mergeBlock });
	beginBlock(mergeBlock);
	Id texel = _builder.emitTyped(spirv::OpPhi, texelType,
		{ _types.zero(texelType), outsideBlock, read, readBlock });
	if (sampled == ScalarKind::Float) {
		texel = decodeSrgbRead(texel, attachment.binding);
	}
	const uint32_t width = std::max(field.vectorWidth, 1u);
	Id value = texel;
	if (width == 1) {
		value = _builder.emitTyped(spirv::OpCompositeExtract, _types.scalar(sampled), { texel, 0u });
	} else if (width < 4) {
		std::vector<uint32_t> operands { texel, texel };
		for (uint32_t component = 0; component < width; ++component) operands.push_back(component);
		value = _builder.emitTyped(spirv::OpVectorShuffle, _types.vector(sampled, width), operands);
	}
	return convert(value, _builder.typeOf(value), declaredTypeOf(field));
}

void Emitter::emitImplicitImageblockWrite(const Expression& call) {
	if (call.arguments.size() != 2 && call.arguments.size() != 3) {
		throw CompileError("implicit imageblock write() takes a value, a coordinate and optionally a mask");
	}
	Id value = call.arguments[0]->kind == ExpressionKind::InitList
		? emitInitListValue(_imageblock->element, *call.arguments[0]) : emitExpression(*call.arguments[0]);
	const Id expected = declaredTypeOf(_imageblock->element);
	value = convertImplicit(value, expected);
	const Id coordinate = implicitImageblockCoordinate(*call.arguments[1]);
	if (call.arguments.size() == 3) emitExpression(*call.arguments[2]);
	if (_imageblock->attachments.empty()) return;
	const Imageblock::Attachment& first = _imageblock->attachments.front();
	const Id firstImage = loadFrom(first.binding.id, first.binding.pointeeType);
	if (!_imageQueryDeclared) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::ImageQuery) });
		_imageQueryDeclared = true;
	}
	const Id imageSize = _builder.emitTyped(spirv::OpImageQuerySize,
		_types.vector(ScalarKind::UInt, 2), { firstImage });
	Id inside = InvalidId;
	for (uint32_t component = 0; component < 2; ++component) {
		const Id beforeEnd = _builder.emitTyped(spirv::OpULessThan, _boolType, {
			_builder.emitTyped(spirv::OpCompositeExtract, _uintType, { coordinate, component }),
			_builder.emitTyped(spirv::OpCompositeExtract, _uintType, { imageSize, component }) });
		inside = inside == InvalidId ? beforeEnd
			: _builder.emitTyped(spirv::OpLogicalAnd, _boolType, { inside, beforeEnd });
	}
	const Id writeBlock = _builder.nextId();
	const Id mergeBlock = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { mergeBlock, 0u });
	terminate(spirv::OpBranchConditional, { inside, writeBlock, mergeBlock });
	beginBlock(writeBlock);

	for (size_t index = 0; index < _imageblock->attachments.size(); ++index) {
		const Imageblock::Attachment& attachment = _imageblock->attachments[index];
		const Type& field = attachment.field->type;
		Id member = _builder.emitTyped(spirv::OpCompositeExtract, declaredTypeOf(field), { value, static_cast<uint32_t>(index) });
		const ScalarKind sampled = textureSampledKind(field.scalar);
		const Id component = _types.scalar(sampled);
		const uint32_t width = std::max(field.vectorWidth, 1u);
		const Id converted = width == 1 ? component : _types.vector(sampled, width);
		member = convert(member, _builder.typeOf(member), converted);
		std::vector<uint32_t> channels;
		for (uint32_t channel = 0; channel < width; ++channel) {
			channels.push_back(width == 1 ? member
				: _builder.emitTyped(spirv::OpCompositeExtract, component, { member, channel }));
		}
		while (channels.size() < 3) channels.push_back(_types.zero(component));
		if (channels.size() < 4) channels.push_back(_types.one(component));
		Id texel = _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(sampled, 4), channels);
		if (sampled == ScalarKind::Float) {
			texel = encodeSrgbWrite(texel, attachment.binding);
		}
		const Id image = loadFrom(attachment.binding.id, attachment.binding.pointeeType);
		_builder.emit(spirv::OpImageWrite, { image, coordinate, texel });
	}
	terminate(spirv::OpBranch, { mergeBlock });
	beginBlock(mergeBlock);
}

bool Emitter::isImageblockCall(const Expression& call, std::string* method) const {
	if (call.kind != ExpressionKind::Call || !call.left || call.left->kind != ExpressionKind::Member
		|| !call.left->left || call.left->left->kind != ExpressionKind::Identifier || call.left->isArrow) {
		return false;
	}
	const auto found = _bindings.find(call.left->left->name);
	if (found == _bindings.end() || !found->second.imageblock) return false;
	if (method) *method = call.left->memberName;
	return true;
}

Id Emitter::emitImageblockOffset(const Expression& coordinateExpression) {
	if (!_imageblock || _imageblock->implicit) {
		throw CompileError("data() is available on an explicit imageblock only");
	}
	Id coordinate = emitExpression(coordinateExpression);
	const Id coordinateType = _builder.typeOf(coordinate);
	if (_types.vectorWidth(coordinateType) != 2 || _types.isFloat(coordinateType)
		|| _types.isSignedInt(coordinateType)
		|| (_types.bitWidth(coordinateType) != 16 && _types.bitWidth(coordinateType) != 32)) {
		throw CompileError("imageblock data() takes a ushort2 or uint2 coordinate");
	}
	const Id uint2 = _types.vector(ScalarKind::UInt, 2);
	coordinate = convert(coordinate, coordinateType, uint2);
	const Id x = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { coordinate, 0u });
	const Id y = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { coordinate, 1u });
	return _builder.emitTyped(spirv::OpIAdd, _uintType,
		{ _builder.emitTyped(spirv::OpIMul, _uintType, { y, _imageblock->width }), x });
}

Id Emitter::emitImageblockCall(const Expression& call) {
	std::string method;
	if (!isImageblockCall(call, &method) || !_imageblock) {
		throw CompileError("the receiver is not an imageblock parameter");
	}
	if (method == "get_width" || method == "get_height" || method == "get_num_samples"
		|| method == "get_num_colors") {
		const bool colorCount = method == "get_num_colors" && _imageblock->implicit;
		if ((!colorCount && !call.arguments.empty()) || (colorCount && call.arguments.size() > 1)) {
			throw CompileError("imageblock " + method + "() has the wrong number of arguments");
		}
		if (colorCount && !call.arguments.empty()) emitExpression(*call.arguments.front());
		const Id value = method == "get_width" && _imageblock->implicit ? _localSize[0]
			: method == "get_height" && _imageblock->implicit ? _localSize[1]
			: method == "get_width" ? _imageblock->width
			: method == "get_height" ? _imageblock->height : constantU32(1);
		return convert(value, _uintType, _types.scalar(ScalarKind::UShort));
	}
	if (method == "get_color_coverage_mask" && _imageblock->implicit) {
		if (call.arguments.size() != 2) throw CompileError("get_color_coverage_mask() takes a coordinate and color index");
		emitExpression(*call.arguments[0]);
		emitExpression(*call.arguments[1]);
		return constantU32(1);
	}
	if (method == "data") {
		if (call.arguments.size() != 1) throw CompileError("imageblock data() takes one coordinate");
		const Id offset = emitImageblockOffset(*call.arguments.front());
		const Id elementType = declaredTypeOf(_imageblock->element);
		Type pointer = _imageblock->element;
		pointer.isPointer = true;
		pointer.addressSpace = AddressSpace::Threadgroup;
		call.calledType = pointer;
		return _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::Workgroup, elementType), { _imageblock->variable, offset });
	}
	if (method == "read" && _imageblock->implicit) {
		if (call.arguments.size() != 1 && call.arguments.size() != 3) {
			throw CompileError("implicit imageblock read() takes a coordinate, optionally followed by an index and data rate");
		}
		const Id coordinate = implicitImageblockCoordinate(*call.arguments.front());
		if (call.arguments.size() == 3) {
			emitExpression(*call.arguments[1]);
			emitExpression(*call.arguments[2]);
		}
		std::vector<uint32_t> members;
		for (const Imageblock::Attachment& attachment: _imageblock->attachments) {
			members.push_back(implicitImageblockTexel(attachment, coordinate));
		}
		return composeStruct(declaredTypeOf(_imageblock->element), members);
	}
	if (method == "slice") {
		throw CompileError("an imageblock slice has a value only as the first argument of texture write");
	}
	throw CompileError("imageblock method \"" + method + "\" is not lowered");
}

void Emitter::emitImageblockSliceWrite(const Expression& call, const Binding& texture) {
	if (!_imageblock || _imageblock->implicit || !_imageblock->structure) {
		throw CompileError("texture write takes a slice of an explicit imageblock");
	}
	const ResourceKind textureKind = texture.pointeeMsl.resource;
	if (texture.pointeeMsl.isMultisampled) {
		throw CompileError("multisampled imageblock slice destinations are not supported");
	}
	if (textureKind != ResourceKind::Texture1D && textureKind != ResourceKind::Texture1DArray
		&& textureKind != ResourceKind::Texture2D && textureKind != ResourceKind::Texture2DArray
		&& textureKind != ResourceKind::Texture3D && textureKind != ResourceKind::TextureCube) {
		throw CompileError("an imageblock slice can be written to a 1D, 1D-array, 2D, 2D-array, 3D or cube texture only");
	}
	if (texture.pointeeMsl.textureAccess != TextureAccess::Write
		&& texture.pointeeMsl.textureAccess != TextureAccess::ReadWrite) {
		throw CompileError("an imageblock slice needs an access::write or access::read_write texture");
	}
	if (texture.pointeeMsl.scalar != ScalarKind::Half && texture.pointeeMsl.scalar != ScalarKind::Float
		&& texture.pointeeMsl.scalar != ScalarKind::Int && texture.pointeeMsl.scalar != ScalarKind::UInt
		&& texture.pointeeMsl.scalar != ScalarKind::Short && texture.pointeeMsl.scalar != ScalarKind::UShort) {
		throw CompileError("an imageblock slice texture element is half, float, int, uint, short or ushort");
	}
	const Expression& slice = *call.arguments.front();
	std::string method;
	if (!isImageblockCall(slice, &method) || method != "slice"
		|| (slice.arguments.size() != 1 && slice.arguments.size() != 2)) {
		throw CompileError("imageblock slice() takes slice(member) or slice(member, size)");
	}
	const Expression& plane = *slice.arguments.front();
	if (plane.kind != ExpressionKind::Member || !plane.left) {
		throw CompileError("imageblock slice() takes a member of its imageblock data()");
	}
	const Expression& cell = *plane.left;
	const Expression* offset = nullptr;
	const Binding* base = nullptr;
	std::optional<ArrayPointerValue> pointer;
	if (plane.isArrow) {
		pointer = arrayPointerValue(cell, false);
		if (pointer) {
			base = &_bindings.at(pointer->base);
			offset = pointer->offset.get();
		}
	} else if (cell.kind == ExpressionKind::Index && cell.arguments.size() == 1) {
		// Pointer rewriting expresses a cell as an index into the backing array.
		base = findBinding(*cell.left);
		offset = cell.arguments.front().get();
	}
	if (!base || base->id != _imageblock->variable || !offset) {
		throw CompileError("imageblock slice() takes a member of its imageblock data()");
	}
	emitExpression(*offset);
	const auto field = std::find_if(_imageblock->structure->fields.begin(), _imageblock->structure->fields.end(),
		[&](const StructField& candidate) { return candidate.name == plane.memberName; });
	if (field == _imageblock->structure->fields.end()) {
		throw CompileError("imageblock element has no member \"" + plane.memberName + "\"");
	}
	const Type& fieldMsl = field->type;
	const StructDecl* pixel = fieldMsl.namedType.empty() ? nullptr : findPixelStruct(fieldMsl.namedType);
	const bool scalar = fieldMsl.scalar == ScalarKind::Half || fieldMsl.scalar == ScalarKind::Float
		|| fieldMsl.scalar == ScalarKind::Int || fieldMsl.scalar == ScalarKind::UInt
		|| fieldMsl.scalar == ScalarKind::Short || fieldMsl.scalar == ScalarKind::UShort;
	if ((!pixel && (!scalar || fieldMsl.vectorWidth == 3 || fieldMsl.vectorWidth > 4))
		|| fieldMsl.isMatrix() || fieldMsl.arrayLength || (!fieldMsl.namedType.empty() && !pixel)
		|| fieldMsl.isPacked) {
		throw CompileError("an imageblock slice member is a pixel data type or a half, float, int, uint, short or ushort scalar, 2-vector or 4-vector");
	}
	const size_t layers = layerArguments(textureKind);
	if (call.arguments.size() == 3 + layers) {
		requireStorageLevelZero(*call.arguments[2 + layers], "imageblock slice write",
			texture.pointeeMsl.textureAccess);
	} else if (call.arguments.size() != 2 + layers) {
		throw CompileError("imageblock slice texture write takes a destination coordinate"
			+ std::string(textureKind == ResourceKind::TextureCube ? " and cube face" : layers ? " and array layer" : ""));
	}

	const Id uint2 = _types.vector(ScalarKind::UInt, 2);
	const auto coordinate = [&](const Expression& expression, uint32_t width, const std::string& what) {
		Id value = emitExpression(expression);
		const Id type = _builder.typeOf(value);
		if (_types.vectorWidth(type) != width || _types.isFloat(type) || _types.isSignedInt(type)
			|| (_types.bitWidth(type) != 16 && _types.bitWidth(type) != 32)) {
			const std::string suffix = width == 1 ? std::string() : std::to_string(width);
			throw CompileError(what + " has to be a ushort" + suffix + " or uint" + suffix);
		}
		return convert(value, type, _types.vector(ScalarKind::UInt, width));
	};
	Id extent = _builder.emitTyped(spirv::OpCompositeConstruct, uint2,
		{ _imageblock->width, _imageblock->height });
	if (slice.arguments.size() == 2) {
		extent = coordinate(*slice.arguments[1], 2, "the imageblock slice size");
	}
	const uint32_t coordinateWidth = storageCoordinateWidth(textureKind);
	Id destinationOrigin = coordinate(*call.arguments[1], coordinateWidth, "the imageblock slice destination");
	if (layers) {
		destinationOrigin = appendLayers(destinationOrigin, textureKind,
			call.arguments, 2, "imageblock slice write");
	}

	const Id extentWidth = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { extent, 0u });
	const Id extentHeight = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { extent, 1u });
	const Id count = _builder.emitTyped(spirv::OpIMul, _uintType, { extentWidth, extentHeight });
	const Id zero = constantU32(0);
	const Id one = constantU32(1);
	const Id preheader = _currentBlock;
	const Id header = _builder.nextId();
	const Id body = _builder.nextId();
	const Id nextBlock = _builder.nextId();
	const Id merge = _builder.nextId();
	const Id nextIndex = _builder.nextId();
	terminate(spirv::OpBranch, { header });
	beginBlock(header);
	const Id index = _builder.emitTyped(spirv::OpPhi, _uintType,
		{ zero, preheader, nextIndex, nextBlock });
	const Id inside = _builder.emitTyped(spirv::OpULessThan, _boolType, { index, count });
	_builder.emit(spirv::OpLoopMerge, { merge, nextBlock, kLoopControlNone });
	terminate(spirv::OpBranchConditional, { inside, body, merge });

	beginBlock(body);
	const Id x = _builder.emitTyped(spirv::OpUMod, _uintType, { index, extentWidth });
	const Id y = _builder.emitTyped(spirv::OpUDiv, _uintType, { index, extentWidth });
	Id destination = index;
	if (isOneDimensional(textureKind) && layers) {
		destination = _builder.emitTyped(spirv::OpCompositeConstruct,
			_types.vector(ScalarKind::UInt, 2), { index, zero });
	} else if (!isOneDimensional(textureKind)) {
		std::vector<uint32_t> parts { x, y };
		if (textureKind == ResourceKind::Texture3D || layers) parts.push_back(zero);
		destination = _builder.emitTyped(spirv::OpCompositeConstruct,
			_types.vector(ScalarKind::UInt, static_cast<uint32_t>(parts.size())), parts);
	}
	destination = _builder.emitTyped(spirv::OpIAdd, _builder.typeOf(destination),
		{ destination, destinationOrigin });
	const Id image = loadFrom(texture.id, texture.pointeeType);
	if (!_imageQueryDeclared) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::ImageQuery) });
		_imageQueryDeclared = true;
	}
	const uint32_t destinationWidth = textureSizeWidth(textureKind);
	const Id destinationType = _types.vector(ScalarKind::UInt, destinationWidth);
	const Id textureSize = _builder.emitTyped(spirv::OpImageQuerySize, destinationType, { image });
	Id inBounds = InvalidId;
	for (uint32_t component = 0; component < destinationWidth; ++component) {
		const Id coordinatePart = destinationWidth == 1 ? destination
			: _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { destination, component });
		const Id sizePart = destinationWidth == 1 ? textureSize
			: _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { textureSize, component });
		const Id beforeEnd = _builder.emitTyped(spirv::OpULessThan, _boolType,
			{ coordinatePart, sizePart });
		inBounds = inBounds == InvalidId ? beforeEnd
			: _builder.emitTyped(spirv::OpLogicalAnd, _boolType, { inBounds, beforeEnd });
	}
	if (textureKind == ResourceKind::TextureCube) {
		const Id face = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { destination, 2u });
		inBounds = _builder.emitTyped(spirv::OpLogicalAnd, _boolType, { inBounds,
			_builder.emitTyped(spirv::OpULessThan, _boolType, { face, constantU32(6) }) });
	}
	const Id sourceXInBounds = _builder.emitTyped(spirv::OpULessThan, _boolType, { x, _imageblock->width });
	const Id sourceYInBounds = _builder.emitTyped(spirv::OpULessThan, _boolType, { y, _imageblock->height });
	const Id sourceInBounds = _builder.emitTyped(spirv::OpLogicalAnd, _boolType, { sourceXInBounds, sourceYInBounds });
	inBounds = _builder.emitTyped(spirv::OpLogicalAnd, _boolType, { inBounds, sourceInBounds });
	const Id writeBlock = _builder.nextId();
	const Id writeMerge = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { writeMerge, kSelectionControlNone });
	terminate(spirv::OpBranchConditional, { inBounds, writeBlock, writeMerge });
	beginBlock(writeBlock);
	const Id sourceIndex = _builder.emitTyped(spirv::OpIAdd, _uintType,
		{ _builder.emitTyped(spirv::OpIMul, _uintType, { y, _imageblock->width }), x });
	const uint32_t fieldIndex = static_cast<uint32_t>(field - _imageblock->structure->fields.begin());
	const Id fieldType = declaredTypeOf(fieldMsl);
	const Id address = _builder.emitTyped(spirv::OpAccessChain,
		_types.pointer(spirv::StorageClass::Workgroup, fieldType),
		{ _imageblock->variable, sourceIndex, constantU32(fieldIndex) });
	Id value = loadFrom(address, fieldType);
	const uint32_t width = pixel ? pixel->pixel->channels : std::max(fieldMsl.vectorWidth, 1u);
	const ScalarKind sampled = textureSampledKind(texture.pointeeMsl.scalar);
	const Id sampledComponent = _types.scalar(sampled);
	const Id convertedType = width == 1 ? sampledComponent : _types.vector(sampled, width);
	value = convert(value, fieldType, convertedType);
	std::vector<uint32_t> channels;
	for (uint32_t i = 0; i < width; ++i) {
		channels.push_back(width == 1 ? value
			: _builder.emitTyped(spirv::OpCompositeExtract, sampledComponent, { value, i }));
	}
	while (channels.size() < 3) channels.push_back(_types.zero(sampledComponent));
	if (channels.size() < 4) channels.push_back(_types.one(sampledComponent));
	const Id texelType = _types.vector(sampled, 4);
	Id texel = _builder.emitTyped(spirv::OpCompositeConstruct, texelType, channels);
	if (!texture.pointeeMsl.isDepth && sampled == ScalarKind::Float) {
		texel = encodeSrgbWrite(texel, texture);
	}
	_builder.emit(spirv::OpImageWrite, { image, destination, texel });
	terminate(spirv::OpBranch, { writeMerge });
	beginBlock(writeMerge);
	terminate(spirv::OpBranch, { nextBlock });

	beginBlock(nextBlock);
	_builder.emitDeclTypedAt(spirv::OpIAdd, _uintType, nextIndex, { index, one });
	terminate(spirv::OpBranch, { header });
	beginBlock(merge);
}

} // namespace mslc
