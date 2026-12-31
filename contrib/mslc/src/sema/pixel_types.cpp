// The pixel data types of MSL 2.7: a load is the ALU value of the stored bits and a store the reverse, by
// the conversion rules of chapter 8, which the <metal_pack> functions follow too.
#include "sema/emitter.h"

namespace mslc {

const StructDecl* Emitter::pixelOf(Id type) {
	// By name: structForm lays the struct out, which a value struct need not allow.
	const std::string* name = _types.structNameOf(type, nullptr);
	const StructDecl* decl = name ? _unit.findStruct(*name) : nullptr;
	return decl && decl->pixel ? decl : nullptr;
}

Id Emitter::pixelAluType(const StructDecl& decl) {
	return _types.vector(decl.pixelScalar, decl.pixel->channels);
}

Id Emitter::pixelValue(Id value) {
	const StructDecl* decl = pixelOf(_builder.typeOf(value));
	return decl ? pixelLoad(value, *decl) : value;
}

// The linear value of srgba8unorm's four bytes. Apple's GPU decodes a colour byte to a multiple of 1/4095,
// the nearest to 8.7.7's formula (measured on all 256), so it is a table; alpha is c / 255.
Id Emitter::srgbToLinear(Id bytes) {
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id floatType = _types.scalar(ScalarKind::Float);
	std::vector<uint32_t> entries;
	for (uint32_t c = 0; c < 256; ++c) {
		const double x = c / 255.0;
		const double linear = x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
		entries.push_back(packFloatConstant(floatType, float(std::nearbyint(linear * 4095.0)) / 4095.0f));
	}
	const Id array = _types.array(floatType, 256);
	const Id variable = _builder.emitDeclTyped(spirv::OpVariable, _types.pointer(spirv::StorageClass::Function, array),
		{ static_cast<uint32_t>(spirv::StorageClass::Function) });
	_builder.emit(spirv::OpStore, { variable, _builder.emitDeclTyped(spirv::OpConstantComposite, array, entries) });
	std::vector<uint32_t> lanes;
	for (uint32_t i = 0; i < 4; ++i) {
		const Id byte = _builder.emitTyped(spirv::OpCompositeExtract, uintType, { bytes, i });
		if (i == 3) {
			lanes.push_back(normalizedQuotient(byte, 8, 1));
		} else {
			lanes.push_back(loadFrom(_builder.emitTyped(spirv::OpAccessChain,
				_types.pointer(spirv::StorageClass::Function, floatType), { variable, byte }), floatType));
		}
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::Float, 4), lanes);
}

// The stored bits of a pixel data type: one uint, or a uint per channel.
Id Emitter::pixelBits(Id pixel, const StructDecl& decl) {
	const PixelFormat& format = *decl.pixel;
	const uint32_t n = format.bits ? format.channels : 1;
	TypeTable::StructForm form;
	_types.structForm(_builder.typeOf(pixel), form);
	Id stored = _builder.emitTyped(spirv::OpCompositeExtract, form.declared[0], { pixel, 0 });
	// A packed vector in the laid-out form is an array of its components.
	if (form.declared[0] != form.value[0]) {
		std::vector<uint32_t> lanes;
		for (uint32_t i = 0; i < n; ++i) {
			lanes.push_back(_builder.emitTyped(spirv::OpCompositeExtract, _types.componentOf(form.value[0]), { stored, i }));
		}
		stored = _builder.emitTyped(spirv::OpCompositeConstruct, form.value[0], lanes);
	}
	return convert(stored, form.value[0], _types.vector(ScalarKind::UInt, n));
}

Id Emitter::pixelLoad(Id pixel, const StructDecl& decl) {
	const PixelFormat& format = *decl.pixel;
	const uint32_t n = format.channels;
	const Id stored = pixelBits(pixel, decl);
	const Id floatVector = _types.vector(ScalarKind::Float, n);
	Id floats = InvalidId;
	switch (format.encoding) {
		case PixelEncoding::Unorm:
		case PixelEncoding::Snorm:
			floats = unpackNormalized(stored,
				format.encoding == PixelEncoding::Unorm ? PackEncoding::Unorm : PackEncoding::Snorm, format.bits, n);
			break;
		case PixelEncoding::Srgb:
			floats = srgbToLinear(stored);
			break;
		case PixelEncoding::Rgb10a2:
			floats = unpackFields(*findFieldPackBuiltin("unpack_unorm10a2_to_float"), stored);
			break;
		case PixelEncoding::Rg11b10f:
			floats = unpackRg11b10(stored);
			break;
		case PixelEncoding::Rgb9e5:
			floats = unpackRgb9e5(stored);
			break;
	}
	return convert(floats, floatVector, pixelAluType(decl));
}

Id Emitter::pixelStore(Id value, const StructDecl& decl, Id pixelType) {
	const PixelFormat& format = *decl.pixel;
	const uint32_t n = format.channels;
	TypeTable::StructForm form;
	_types.structForm(pixelType, form);
	const Id floats = convert(value, _builder.typeOf(value), _types.vector(ScalarKind::Float, n));

	Id stored = InvalidId;
	switch (format.encoding) {
		case PixelEncoding::Unorm:
		case PixelEncoding::Snorm:
		case PixelEncoding::Srgb: {
			const PackEncoding encoding = format.encoding == PixelEncoding::Unorm ? PackEncoding::Unorm
				: format.encoding == PixelEncoding::Snorm ? PackEncoding::Snorm : PackEncoding::Srgb;
			stored = convert(packNormalized(floats, encoding, format.bits, n),
				_types.vector(ScalarKind::UInt, n), form.value[0]);
			break;
		}
		case PixelEncoding::Rgb10a2:
			stored = packFields(*findFieldPackBuiltin("pack_float_to_unorm10a2"), floats);
			break;
		case PixelEncoding::Rg11b10f:
			stored = packRg11b10(floats);
			break;
		case PixelEncoding::Rgb9e5:
			stored = packRgb9e5(floats);
			break;
	}

	if (form.declared[0] != form.value[0]) {
		std::vector<uint32_t> lanes;
		for (uint32_t i = 0; i < n; ++i) {
			lanes.push_back(_builder.emitTyped(spirv::OpCompositeExtract, _types.componentOf(form.value[0]), { stored, i }));
		}
		stored = _builder.emitTyped(spirv::OpCompositeConstruct, form.declared[0], lanes);
	}
	return composeStruct(pixelType, { stored });
}

// 8.7.4: two 11-bit floats and a 10-bit one, the first in the lowest bits, each a 5-bit exponent above a
// mantissa of 6 or 5 bits and no sign.
Id Emitter::unpackRg11b10(Id word) {
	const Id uints = _types.vector(ScalarKind::UInt, 3);
	const Id floats = _types.vector(ScalarKind::Float, 3);
	const Id bools = _types.vector(ScalarKind::Bool, 3);
	const auto constant = [&](uint32_t r, uint32_t g, uint32_t b) {
		return packConstantVector(ScalarKind::UInt, { r, g, b });
	};
	const auto op = [&](spirv::Opcode opcode, Id a, Id b) { return _builder.emitTyped(opcode, uints, { a, b }); };
	const Id words = _builder.emitTyped(spirv::OpCompositeConstruct, uints, std::vector<Id>(3, word));
	const Id fields = op(spirv::OpBitwiseAnd, op(spirv::OpShiftRightLogical, words, constant(0, 11, 22)),
		constant(0x7ff, 0x7ff, 0x3ff));
	// The exponent and mantissa moved to a float's places; the exponent is then rebiased from 15 to 127,
	// or set to all ones for infinity and NaN.
	const Id moved = op(spirv::OpShiftLeftLogical, fields, constant(17, 17, 18));
	const Id exponents = op(spirv::OpShiftRightLogical, moved, constant(23, 23, 23));
	const Id isSpecial = _builder.emitTyped(spirv::OpIEqual, bools, { exponents, constant(31, 31, 31) });
	const Id normal = _builder.emitTyped(spirv::OpSelect, uints, { isSpecial,
		op(spirv::OpBitwiseOr, moved, constant(0x7f800000, 0x7f800000, 0x7f800000)),
		op(spirv::OpIAdd, moved, constant(112u << 23, 112u << 23, 112u << 23)) });
	// A denormal is mantissa / N * 2^-14, exact as a float.
	const Id scales = packConstantVector(ScalarKind::Float, { 0x35800000u, 0x35800000u, 0x36000000u });
	const Id denormal = _builder.emitTyped(spirv::OpFMul, floats,
		{ _builder.emitTyped(spirv::OpConvertUToF, floats, { fields }), scales });
	const Id isDenormal = _builder.emitTyped(spirv::OpIEqual, bools, { exponents, constant(0, 0, 0) });
	return _builder.emitTyped(spirv::OpSelect, floats,
		{ isDenormal, denormal, _builder.emitTyped(spirv::OpBitcast, floats, { normal }) });
}

// To the nearest value of the field, a tie to even (8.7.4 asks for at most half a unit). Below zero gives
// 0 (8.7.4), a NaN stays a NaN, and, as on Apple's GPU, a finite value too large stays the largest finite one.
Id Emitter::packRg11b10(Id value) {
	constexpr uint32_t kRoundEven = 2;
	constexpr uint32_t kUMin = 38;
	constexpr uint32_t kNClamp = 81;
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id uints = _types.vector(ScalarKind::UInt, 3);
	const Id floats = _types.vector(ScalarKind::Float, 3);
	const Id bools = _types.vector(ScalarKind::Bool, 3);
	const auto constant = [&](uint32_t r, uint32_t g, uint32_t b) {
		return packConstantVector(ScalarKind::UInt, { r, g, b });
	};
	const auto op = [&](spirv::Opcode opcode, Id a, Id b) { return _builder.emitTyped(opcode, uints, { a, b }); };
	const auto select = [&](Id condition, Id a, Id b) {
		return _builder.emitTyped(spirv::OpSelect, uints, { condition, a, b });
	};
	const Id bits = _builder.emitTyped(spirv::OpBitcast, uints, { value });
	const Id shift = constant(17, 17, 18);
	const Id infinity = constant(31u << 6, 31u << 6, 31u << 5);
	const Id largestFinite = constant((31u << 6) - 1, (31u << 6) - 1, (31u << 5) - 1);
	// A normal result: rebias, then add just under half a unit, plus one when the kept part is odd.
	const Id rebased = op(spirv::OpISub, bits, constant(112u << 23, 112u << 23, 112u << 23));
	const Id odd = op(spirv::OpBitwiseAnd, op(spirv::OpShiftRightLogical, rebased, shift), constant(1, 1, 1));
	const Id rounded = op(spirv::OpShiftRightLogical,
		op(spirv::OpIAdd, op(spirv::OpIAdd, rebased, constant(0xffff, 0xffff, 0x1ffff)), odd), shift);
	const Id normal = glslInstruction(kUMin, uints, { rounded, largestFinite });
	// Below 2^-14 the field is the value in units of 2^-20 or 2^-19.
	const Id scales = packConstantVector(ScalarKind::Float, { 0x49800000u, 0x49800000u, 0x49000000u });
	// Clamped first: OpConvertFToU of a NaN or an out of range value is undefined, even where not selected.
	const Id clamped = glslInstruction(kNClamp, floats,
		{ value, packFloatConstant(floats, 0.0f), packFloatConstant(floats, 0x1p-14f) });
	const Id denormal = _builder.emitTyped(spirv::OpConvertFToU, uints, { glslInstruction(kRoundEven, floats,
		{ _builder.emitTyped(spirv::OpFMul, floats, { clamped, scales }) }) });
	const Id small = _builder.emitTyped(spirv::OpULessThan, bools,
		{ bits, constant(113u << 23, 113u << 23, 113u << 23) });
	const Id large = _builder.emitTyped(spirv::OpUGreaterThanEqual, bools,
		{ bits, constant(0x7f800000, 0x7f800000, 0x7f800000) });
	const Id finite = select(small, denormal, select(large, infinity, normal));
	// The sign bit set: below zero (or -0).
	const Id negative = _builder.emitTyped(spirv::OpUGreaterThanEqual, bools,
		{ bits, constant(0x80000000u, 0x80000000u, 0x80000000u) });
	const Id isNan = _builder.emitTyped(spirv::OpIsNan, bools, { value });
	const Id fields = select(isNan, op(spirv::OpBitwiseOr, infinity, constant(32, 32, 16)),
		select(negative, constant(0, 0, 0), finite));
	const Id placed = op(spirv::OpShiftLeftLogical, fields, constant(0, 11, 22));
	Id word = _builder.emitTyped(spirv::OpCompositeExtract, uintType, { placed, 0 });
	for (uint32_t i = 1; i < 3; ++i) {
		word = _builder.emitTyped(spirv::OpBitwiseOr, uintType,
			{ word, _builder.emitTyped(spirv::OpCompositeExtract, uintType, { placed, i }) });
	}
	return word;
}

// 8.7.5: three 9-bit mantissas, the first in the lowest bits, under one 5-bit exponent; each value is
// mantissa * 2^(exponent - 24).
Id Emitter::unpackRgb9e5(Id word) {
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id uints = _types.vector(ScalarKind::UInt, 3);
	const Id floats = _types.vector(ScalarKind::Float, 3);
	const auto op = [&](spirv::Opcode opcode, Id type, Id a, Id b) { return _builder.emitTyped(opcode, type, { a, b }); };
	const Id words = _builder.emitTyped(spirv::OpCompositeConstruct, uints, std::vector<Id>(3, word));
	const Id mantissas = op(spirv::OpBitwiseAnd, uints,
		op(spirv::OpShiftRightLogical, uints, words, packConstantVector(ScalarKind::UInt, { 0, 9, 18 })),
		packConstantVector(ScalarKind::UInt, { 0x1ff, 0x1ff, 0x1ff }));
	const Id exponent = op(spirv::OpShiftRightLogical, uintType, word, constantU32(27));
	// The float 2^(exponent - 24), from its bits.
	const Id scale = _builder.emitTyped(spirv::OpBitcast, _types.scalar(ScalarKind::Float),
		{ op(spirv::OpShiftLeftLogical, uintType, op(spirv::OpIAdd, uintType, exponent, constantU32(103)),
			constantU32(23)) });
	return op(spirv::OpVectorTimesScalar, floats, _builder.emitTyped(spirv::OpConvertUToF, floats, { mantissas }),
		scale);
}

// The steps of 8.7.5, with floor(log2(maxc)) read from the float's exponent bits and floor(x + 0.5) taken
// without rounding the sum.
Id Emitter::packRgb9e5(Id value) {
	constexpr uint32_t kTrunc = 3;
	constexpr uint32_t kUMax = 41;
	constexpr uint32_t kFMax = 40;
	constexpr uint32_t kNClamp = 81;
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id floatType = _types.scalar(ScalarKind::Float);
	const Id uints = _types.vector(ScalarKind::UInt, 3);
	const Id floats = _types.vector(ScalarKind::Float, 3);
	const Id bools = _types.vector(ScalarKind::Bool, 3);
	const auto op = [&](spirv::Opcode opcode, Id type, Id a, Id b) { return _builder.emitTyped(opcode, type, { a, b }); };
	// A NaN is 0; the largest value is 511/512 * 2^16.
	const Id zero = packFloatConstant(floats, 0.0f);
	const Id cleaned = _builder.emitTyped(spirv::OpSelect, floats,
		{ _builder.emitTyped(spirv::OpIsNan, bools, { value }), zero, value });
	const Id clamped = glslInstruction(kNClamp, floats, { cleaned, zero, packFloatConstant(floats, 65408.0f) });
	Id largest = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { clamped, 0 });
	for (uint32_t i = 1; i < 3; ++i) {
		largest = glslInstruction(kFMax, floatType,
			{ largest, _builder.emitTyped(spirv::OpCompositeExtract, floatType, { clamped, i }) });
	}
	// max(-16, floor(log2(maxc))) + 16 is the biased float exponent less 111, and at least 0.
	const Id biased = op(spirv::OpShiftRightLogical, uintType,
		_builder.emitTyped(spirv::OpBitcast, uintType, { largest }), constantU32(23));
	const Id preliminary = op(spirv::OpISub, uintType,
		glslInstruction(kUMax, uintType, { biased, constantU32(111) }), constantU32(111));
	// floor(x / 2^(exponent - 24) + 0.5), x not negative.
	const auto scaled = [&](Id x, Id type, Id exponent) {
		const Id scale = _builder.emitTyped(spirv::OpBitcast, floatType,
			{ op(spirv::OpShiftLeftLogical, uintType, op(spirv::OpISub, uintType, constantU32(151), exponent),
				constantU32(23)) });
		const bool vector = type == floats;
		const Id units = op(vector ? spirv::OpVectorTimesScalar : spirv::OpFMul, type, x, scale);
		const Id whole = glslInstruction(kTrunc, type, { units });
		const Id half = packFloatConstant(type, 0.5f);
		const Id up = op(spirv::OpFOrdGreaterThanEqual, vector ? bools : _boolType,
			op(spirv::OpFSub, type, units, whole), half);
		return _builder.emitTyped(spirv::OpConvertFToU, vector ? uints : uintType,
			{ op(spirv::OpFAdd, type, whole, _builder.emitTyped(spirv::OpSelect, type,
				{ up, packFloatConstant(type, 1.0f), packFloatConstant(type, 0.0f) })) });
	};
	const Id carries = op(spirv::OpIEqual, _boolType, scaled(largest, floatType, preliminary), constantU32(512));
	const Id exponent = _builder.emitTyped(spirv::OpSelect, uintType,
		{ carries, op(spirv::OpIAdd, uintType, preliminary, constantU32(1)), preliminary });
	const Id placed = op(spirv::OpShiftLeftLogical, uints, scaled(clamped, floats, exponent),
		packConstantVector(ScalarKind::UInt, { 0, 9, 18 }));
	Id word = op(spirv::OpShiftLeftLogical, uintType, exponent, constantU32(27));
	for (uint32_t i = 0; i < 3; ++i) {
		word = op(spirv::OpBitwiseOr, uintType, word,
			_builder.emitTyped(spirv::OpCompositeExtract, uintType, { placed, i }));
	}
	return word;
}

} // namespace mslc
