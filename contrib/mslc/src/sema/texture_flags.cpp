// Copyright (C) 2026 Lubos Dolezel
#include "sema/emitter.h"

namespace mslc {

// Two facts about a texture binding are not known when a library is compiled and can change from one draw to
// the next: whether a texture is bound at all (setFragmentTexture: with nil), and whether the texture bound
// for writing has an sRGB pixel format, which Metal encodes on write while Vulkan has no sRGB storage image.
// Both travel as data, in a push constant block that the host writes before each draw or dispatch: one bit
// per Metal texture index (0 to 127) in each of two 128-bit vectors, "null" first and "srgb write" second.
// An entry point has the flags only when it asks for them, so a library that does neither is unchanged.
// The reflection's "texture_flags" says where they live in the push constant range for the stage.
//
// A helper is emitted once for all its calls, so a texture parameter whose flags it reads comes with a further
// uint parameter, the texture's Metal index, which each call passes (TextureFlagNeeds).
//
// With ModuleOptions::storageMipCounts the same block also carries the mip level count of each write or
// read_write texture whose get_num_mip_levels() the entry point calls, which the shader cannot query (the
// storage view is one level): one uint per Metal texture index, in ascending index order, from byte 64 (vertex
// and compute) or 96 (fragment). Vulkan guarantees 128 bytes, so a vertex or fragment function has room for 8
// and a kernel for 16. The reflection's "storage_mip_counts" names each one's index and offset. A block with
// counts only has no flag members and no "texture_flags".

namespace {

constexpr uint32_t kFlagWords = 8;          // 4 words of null bits, 4 words of sRGB write bits
constexpr uint32_t kFlagBytes = kFlagWords * 4;
constexpr uint32_t kSrgbWordBase = 4;
constexpr uint32_t kTextureIndices = 128;
// Passed for a texture that has no Metal index: no flag is its, also after an array element's index is added.
constexpr uint32_t kNoMetalIndex = 0x80000000u;
constexpr uint32_t kPushConstantBytes = 128;    // the range Vulkan guarantees
constexpr uint32_t kMipCountBase = 2 * kFlagBytes;  // after both stages' flags

// The first byte of the counts: the vertex range ends where the fragment one starts, and a kernel has both.
uint32_t mipCountOffset(Stage stage) {
	return stage == Stage::Fragment ? kMipCountBase + kFlagBytes : kMipCountBase;
}

uint32_t mipCountCapacity(Stage stage) {
	return ((stage == Stage::Vertex ? kMipCountBase + kFlagBytes : kPushConstantBytes) - mipCountOffset(stage)) / 4;
}

bool isNullTextureName(const std::string& name) {
	return name == "is_null_texture";
}

// A float or half colour texture that the function can write to: the textures whose writes may have to
// encode.
bool writesColour(const Type& type) {
	const bool writable = type.textureAccess == TextureAccess::Write || type.textureAccess == TextureAccess::ReadWrite;
	return writable && type.isTexture() && !type.isDepth && type.resource != ResourceKind::TextureBuffer
		&& textureSampledKind(type.scalar) == ScalarKind::Float;
}

} // namespace

// Template instances with one signature share a key, so what one of them needs applies to them all.
std::string Emitter::textureParameterKey(const FunctionDecl& function, size_t parameter) {
	return function.name + "(" + parameterSignature(function) + ")" + std::to_string(function.order) + "#"
		+ std::to_string(parameter);
}

void Emitter::noteTextureFlagNeed(const Binding& texture, bool testsNull) {
	if (!texture.textureParameter.empty()) {
		_foundTextureFlagNeeds[texture.textureParameter] |= testsNull;
	}
}

bool Emitter::awaitsTextureIndex(const Binding& texture) const {
	return !texture.hasMetalIndex && !texture.textureParameter.empty() && _helper && !isExported(*_helper);
}

// The Metal index a call passes a helper for a texture argument: an entry point's own, an array element's or the
// calling helper's parameter. An argument buffer member and an exported helper's parameter have none, and get one
// that reads no flag, unless the callee tests for null, which would then answer for a texture it knows nothing of.
Id Emitter::textureIndexArgument(const Binding& texture, bool testsNull) {
	if (texture.indexFromConstant) {
		throw CompileError(testsNull
			? "is_null_texture is not lowered on a texture whose [[texture]] index is a function "
				"constant: its flag bit is found by the Metal index"
			: "a write to a float or half colour texture whose [[texture]] index is a function "
				"constant is not lowered: the flag that says it is sRGB is found by the Metal index");
	}
	if (texture.hasMetalIndex) {
		if (texture.metalIndexOffset == InvalidId) {
			return constantU32(texture.metalIndex);
		}
		return texture.metalIndex == 0 ? texture.metalIndexOffset : _builder.emitTyped(spirv::OpIAdd, _uintType,
			{ texture.metalIndexOffset, constantU32(texture.metalIndex) });
	}
	if (testsNull && !awaitsTextureIndex(texture)) {
		throw CompileError("a texture reached through an argument buffer, or an exported helper's parameter, is "
			"handed to a helper function that calls is_null_texture on it, which is not lowered");
	}
	return constantU32(kNoMetalIndex);
}

// Declares the block when this entry point, or a function that may be reached from it, tests a texture for
// null or writes a colour texture through a parameter. It has to be in the interface before OpEntryPoint is
// emitted, so this runs with the other resource declarations.
void Emitter::declareTextureFlags(const std::vector<std::pair<size_t, const Parameter*>>& resources) {
	bool needed = false;
	if (_imageblock && _imageblock->implicit) {
		for (const Imageblock::Attachment& attachment: _imageblock->attachments) {
			needed = needed || attachment.field->type.scalar == ScalarKind::Half
				|| attachment.field->type.scalar == ScalarKind::Float;
		}
	}
	for (const auto& [index, parameter]: resources) {
		(void)index;
		if (writesColour(parameter->type)) {
			needed = true;
		}
	}
	if (!needed && _entryPoint->body && callsFunction(*_entryPoint->body, isNullTextureName)) {
		needed = true;
	}
	for (const FunctionDecl& helper: _unit.helpers) {
		if (!needed && helper.body && callsFunction(*helper.body, isNullTextureName)) {
			needed = true;
		}
	}
	// A template's instance is not among the helpers above.
	for (const auto& [parameter, testsNull]: _textureFlagNeeds) {
		(void)parameter;
		needed = needed || testsNull;
	}
	if (!needed) {
		return;
	}

	// Match Iridium's 32-byte ranges so stages from either compiler can share a pipeline.
	_textureFlags.offset = _entryPoint->stage == Stage::Fragment ? kFlagBytes
		: _entryPoint->stage == Stage::Object ? 2 * kFlagBytes
		: _entryPoint->stage == Stage::Mesh ? 3 * kFlagBytes : 0;
	// With the counts, the block's members are known only after the body, so only its id is taken here.
	_textureFlags.variable = _options.storageMipCounts ? _builder.nextId() : declarePushBlock(InvalidId);
	_interface.push_back(_textureFlags.variable);
}

// The one push constant block an entry point may have: the flag words when it has flags, then the mip counts in
// ascending Metal index order. Declares the variable at the given id, or at a new one, and returns it.
Id Emitter::declarePushBlock(Id variable) {
	// Declared before the body it is for flags alone; after it, the flags have a variable if there are any.
	const bool flags = _textureFlags.variable != InvalidId || _textureFlags.mipCounts.empty();
	std::vector<uint32_t> offsets;
	for (uint32_t word = 0; flags && word < kFlagWords; ++word) {
		offsets.push_back(_textureFlags.offset + 4 * word);
	}
	for (uint32_t count = 0; count < _textureFlags.mipCounts.size(); ++count) {
		offsets.push_back(mipCountOffset(_entryPoint->stage) + 4 * count);
	}
	const std::vector<uint32_t> members(offsets.size(), _uintType);
	const Id block = _builder.emitDecl(spirv::OpTypeStruct, members);
	_builder.emit(spirv::OpDecorate, { block, static_cast<uint32_t>(spirv::Decoration::Block) });
	for (uint32_t member = 0; member < offsets.size(); ++member) {
		_builder.emit(spirv::OpMemberDecorate, { block, member,
			static_cast<uint32_t>(spirv::Decoration::Offset), offsets[member] });
	}
	const Id pointer = _builder.emitDecl(spirv::OpTypePointer,
		{ static_cast<uint32_t>(spirv::StorageClass::PushConstant), block });
	const std::vector<uint32_t> storage { static_cast<uint32_t>(spirv::StorageClass::PushConstant) };
	if (variable == InvalidId) {
		return _builder.emitDeclTyped(spirv::OpVariable, pointer, storage);
	}
	_builder.emitDeclTypedAt(spirv::OpVariable, pointer, variable, storage);
	return variable;
}

// get_num_mip_levels() on a write or read_write texture with ModuleOptions::storageMipCounts: a load of the
// count the host pushed. The member's position depends on every index the entry point asks for, so the access
// chain names a constant that finishPushBlock defines.
Id Emitter::emitStorageMipCount(const Binding& texture) {
	if (texture.indexFromConstant) {
		throw CompileError("get_num_mip_levels with storage mip counts is not lowered on a texture whose [[texture]] "
			"index is a function constant: its count is listed by Metal index");
	}
	if (!texture.hasMetalIndex || texture.metalIndexPassed) {
		throw CompileError("get_num_mip_levels on a write or read_write texture is lowered with storage mip counts "
			"on a texture parameter of the entry point itself, not on one handed to a helper function or reached "
			"through an argument buffer");
	}
	if (texture.metalIndexOffset != InvalidId) {
		throw CompileError("get_num_mip_levels with storage mip counts is lowered on an element of a texture array "
			"picked by a constant index, not by one known only at run time");
	}
	auto found = _textureFlags.mipCounts.find(texture.metalIndex);
	if (found == _textureFlags.mipCounts.end()) {
		const uint32_t capacity = mipCountCapacity(_entryPoint->stage);
		if (_textureFlags.mipCounts.size() == capacity) {
			throw CompileError("get_num_mip_levels is called on more than " + std::to_string(capacity)
				+ " write or read_write textures, the most whose mip counts fit in the push constants of this stage");
		}
		found = _textureFlags.mipCounts.emplace(texture.metalIndex, _builder.nextId()).first;
	}
	if (_textureFlags.mipVariable == InvalidId) {
		_textureFlags.mipVariable = _textureFlags.variable != InvalidId ? _textureFlags.variable : _builder.nextId();
	}
	const Id pointer = _builder.emitTyped(spirv::OpAccessChain,
		_types.pointer(spirv::StorageClass::PushConstant, _uintType), { _textureFlags.mipVariable, found->second });
	return _builder.emitTyped(spirv::OpLoad, _uintType, { pointer });
}

// Declares, after an entry point's body and with ModuleOptions::storageMipCounts, the block that
// declareTextureFlags or emitStorageMipCount took an id for.
void Emitter::finishPushBlock() {
	if (!_options.storageMipCounts) {
		return;
	}
	const bool flags = _textureFlags.variable != InvalidId;
	if (!flags && _textureFlags.mipCounts.empty()) {
		return;
	}
	uint32_t member = flags ? kFlagWords : 0;
	for (const auto& [metalIndex, constant]: _textureFlags.mipCounts) {
		(void)metalIndex;
		_builder.emitDeclTypedAt(spirv::OpConstant, _uintType, constant, { member++ });
	}
	declarePushBlock(flags ? _textureFlags.variable : _textureFlags.mipVariable);
	if (!flags) {
		_builder.appendEntryPointInterface(_entryPointId, _textureFlags.mipVariable);
	}
}

std::string Emitter::storageMipCountsJson() const {
	std::string list;
	uint32_t offset = mipCountOffset(_entryPoint->stage);
	for (const auto& [metalIndex, constant]: _textureFlags.mipCounts) {
		(void)constant;
		list += std::string(list.empty() ? "" : ", ") + "{ \"metal_index\": " + std::to_string(metalIndex)
			+ ", \"push_constant_offset\": " + std::to_string(offset) + " }";
		offset += 4;
	}
	return list.empty() ? std::string() : "\t\t\t\"storage_mip_counts\": [" + list + "],\n";
}

std::string Emitter::textureFlagsJson() const {
	if (_textureFlags.variable == InvalidId) {
		return std::string();
	}
	return "\t\t\t\"texture_flags\": { \"push_constant_offset\": " + std::to_string(_textureFlags.offset)
		+ ", \"push_constant_size\": " + std::to_string(kFlagBytes)
		+ ", \"null_mask_offset\": " + std::to_string(_textureFlags.offset)
		+ ", \"srgb_write_mask_offset\": " + std::to_string(_textureFlags.offset + 4 * kSrgbWordBase) + " },\n";
}

// The bit for a texture's Metal index in one of the two vectors, as a bool.
Id Emitter::textureFlagBit(const Binding& texture, bool srgbVector) {
	const uint32_t base = srgbVector ? kSrgbWordBase : 0;
	const auto load = [&](uint32_t word) {
		const Id pointer = _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::PushConstant, _uintType), { _textureFlags.variable, constantU32(word) });
		return _builder.emitTyped(spirv::OpLoad, _uintType, { pointer });
	};
	Id loaded = InvalidId;
	Id bit = InvalidId;
	const uint32_t metalIndex = texture.metalIndex;
	if (texture.metalIndexOffset == InvalidId) {
		loaded = load(base + metalIndex / 32);
		bit = constantU32(1u << (metalIndex % 32));
	} else {
		// The block's words are struct members, which only a constant selects, so the four are gathered first.
		const Id index = _builder.emitTyped(spirv::OpIAdd, _uintType,
			{ texture.metalIndexOffset, constantU32(metalIndex) });
		const Id words = _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::UInt, 4),
			{ load(base), load(base + 1), load(base + 2), load(base + 3) });
		Id word = _builder.emitTyped(spirv::OpShiftRightLogical, _uintType, { index, constantU32(5) });
		if (texture.metalIndexPassed) {
			word = _builder.emitTyped(spirv::OpBitwiseAnd, _uintType, { word, constantU32(3) });
		}
		loaded = _builder.emitTyped(spirv::OpVectorExtractDynamic, _uintType, { words, word });
		bit = _builder.emitTyped(spirv::OpShiftLeftLogical, _uintType,
			{ constantU32(1), _builder.emitTyped(spirv::OpBitwiseAnd, _uintType, { index, constantU32(31) }) });
		if (texture.metalIndexPassed) {
			const Id inTable = _builder.emitTyped(spirv::OpULessThan, _boolType,
				{ index, constantU32(kTextureIndices) });
			bit = _builder.emitTyped(spirv::OpSelect, _uintType, { inTable, bit, constantU32(0) });
		}
	}
	const Id masked = _builder.emitTyped(spirv::OpBitwiseAnd, _uintType, { loaded, bit });
	return _builder.emitTyped(spirv::OpINotEqual, _boolType, { masked, constantU32(0) });
}

// is_null_texture(t): true when no texture is bound at the entry point's texture argument, which t is, or was
// handed down from through helper parameters.
Id Emitter::emitIsNullTexture(const Expression& call) {
	if (call.arguments.size() != 1) {
		throw CompileError("is_null_texture takes one texture argument, and this call passes "
			+ std::to_string(call.arguments.size()));
	}
	const std::optional<ResolvedResource> resolved = resourceOf(*call.arguments[0]);
	if (!resolved || !resolved->binding.pointeeMsl.isTexture()) {
		throw CompileError("the argument of is_null_texture is not a texture parameter");
	}
	if (resolved->binding.indexFromConstant) {
		throw CompileError("is_null_texture is not lowered on a texture whose [[texture]] index is a function "
			"constant: its flag bit is found by the Metal index");
	}
	noteTextureFlagNeed(resolved->binding, true);
	if (awaitsTextureIndex(resolved->binding)) {
		// This emission is dropped, and the next one gives the parameter its index.
		return _builder.emitTyped(spirv::OpINotEqual, _boolType, { constantU32(0), constantU32(0) });
	}
	if (!resolved->binding.hasMetalIndex || _textureFlags.variable == InvalidId) {
		throw CompileError("is_null_texture is lowered on a texture parameter of the entry point itself, or one "
			"handed from it to a helper function, not on one reached through an argument buffer or taken by an "
			"exported helper");
	}
	return textureFlagBit(resolved->binding, false);
}

// The value a write stores into a float or half colour texture: unchanged when the texture is not sRGB, and
// with the red, green and blue channels encoded from linear when the host says the bound texture is sRGB.
Id Emitter::encodeSrgbWrite(Id texel, const Binding& texture) {
	if (texture.indexFromConstant) {
		throw CompileError("a write to a float or half colour texture whose [[texture]] index is a function "
			"constant is not lowered: the flag that says it is sRGB is found by the Metal index");
	}
	noteTextureFlagNeed(texture, false);
	if (!texture.hasMetalIndex || _textureFlags.variable == InvalidId) {
		return texel;
	}
	constexpr uint32_t kPow = 26;
	constexpr uint32_t kNClamp = 81;
	const Id vector4 = _builder.typeOf(texel);
	const Id bool4 = _types.vector(ScalarKind::Bool, 4);
	const Id zero = packFloatConstant(vector4, 0.0f);
	const Id clamped = glslInstruction(kNClamp, vector4, { texel, zero, packFloatConstant(vector4, 1.0f) });
	const Id low = _builder.emitTyped(spirv::OpFMul, vector4, { clamped, packFloatConstant(vector4, 12.92f) });
	const Id curve = glslInstruction(kPow, vector4, { clamped, packFloatConstant(vector4, 1.0f / 2.4f) });
	const Id high = _builder.emitTyped(spirv::OpFSub, vector4,
		{ _builder.emitTyped(spirv::OpFMul, vector4, { curve, packFloatConstant(vector4, 1.055f) }),
			packFloatConstant(vector4, 0.055f) });
	const Id isLow = _builder.emitTyped(spirv::OpFOrdLessThan, bool4, { clamped, packFloatConstant(vector4, 0.0031308f) });
	const Id encoded = _builder.emitTyped(spirv::OpSelect, vector4, { isLow, low, high });
	const Id floatType = _types.scalar(ScalarKind::Float);
	const Id alpha = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { texel, 3 });
	const Id combined = _builder.emitTyped(spirv::OpCompositeConstruct, vector4,
		{ _builder.emitTyped(spirv::OpCompositeExtract, floatType, { encoded, 0 }),
			_builder.emitTyped(spirv::OpCompositeExtract, floatType, { encoded, 1 }),
			_builder.emitTyped(spirv::OpCompositeExtract, floatType, { encoded, 2 }), alpha });
	return _builder.emitTyped(spirv::OpSelect, vector4, { textureFlagBit(texture, true), combined, texel });
}

Id Emitter::decodeSrgbRead(Id texel, const Binding& texture) {
	if (!texture.hasMetalIndex || _textureFlags.variable == InvalidId) {
		return texel;
	}
	constexpr uint32_t kPow = 26;
	const Id vector4 = _builder.typeOf(texel);
	const Id bool4 = _types.vector(ScalarKind::Bool, 4);
	const Id low = _builder.emitTyped(spirv::OpFDiv, vector4,
		{ texel, packFloatConstant(vector4, 12.92f) });
	const Id shifted = _builder.emitTyped(spirv::OpFDiv, vector4,
		{ _builder.emitTyped(spirv::OpFAdd, vector4, { texel, packFloatConstant(vector4, 0.055f) }),
			packFloatConstant(vector4, 1.055f) });
	const Id high = glslInstruction(kPow, vector4, { shifted, packFloatConstant(vector4, 2.4f) });
	const Id isLow = _builder.emitTyped(spirv::OpFOrdLessThanEqual, bool4,
		{ texel, packFloatConstant(vector4, 0.04045f) });
	const Id decoded = _builder.emitTyped(spirv::OpSelect, vector4, { isLow, low, high });
	const Id floatType = _types.scalar(ScalarKind::Float);
	const Id alpha = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { texel, 3 });
	const Id combined = _builder.emitTyped(spirv::OpCompositeConstruct, vector4,
		{ _builder.emitTyped(spirv::OpCompositeExtract, floatType, { decoded, 0 }),
			_builder.emitTyped(spirv::OpCompositeExtract, floatType, { decoded, 1 }),
			_builder.emitTyped(spirv::OpCompositeExtract, floatType, { decoded, 2 }), alpha });
	return _builder.emitTyped(spirv::OpSelect, vector4, { textureFlagBit(texture, true), combined, texel });
}

} // namespace mslc
