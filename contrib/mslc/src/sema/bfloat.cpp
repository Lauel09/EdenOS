// bfloat (MSL 2.1, 2.24, 3.1). A value is its 16 bits in a struct of one ushort: a type of its own, which no
// integer or float instruction takes. Arithmetic is done in float and rounded back to nearest even, which is
// the correctly rounded bfloat result for one + - * or /, float having more than twice bfloat's 8 bits.
#include "sema/emitter.h"

namespace mslc {

Id Emitter::perLane(Id value, Id toType, const std::function<Id(Id)>& lane) {
	const Id type = _builder.typeOf(value);
	const uint32_t width = _types.vectorWidth(type);
	if (width == 1) {
		return lane(value);
	}
	const Id component = _types.componentOf(type);
	std::vector<uint32_t> lanes;
	for (uint32_t i = 0; i < width; ++i) {
		lanes.push_back(lane(_builder.emitTyped(spirv::OpCompositeExtract, component, { value, i })));
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, toType, lanes);
}

Id Emitter::widenBFloat(Id value) {
	const uint32_t width = _types.vectorWidth(_builder.typeOf(value));
	return perLane(value, _types.vector(ScalarKind::Float, width), [&](Id lane) { return bfloatToFloat(lane); });
}

Id Emitter::narrowBFloat(Id value) {
	const uint32_t width = _types.vectorWidth(_builder.typeOf(value));
	return perLane(value, _types.vector(ScalarKind::BFloat, width), [&](Id lane) { return floatToBFloat(lane); });
}

// OpVectorShuffle, or lane by lane for a bfloat vector, which is an array.
Id Emitter::shuffle(Id type, Id first, Id second, const std::vector<uint32_t>& lanes) {
	if (!_types.isBFloatVector(type)) {
		std::vector<uint32_t> operands = { first, second };
		operands.insert(operands.end(), lanes.begin(), lanes.end());
		return _builder.emitTyped(spirv::OpVectorShuffle, type, operands);
	}
	const uint32_t width = _types.vectorWidth(_builder.typeOf(first));
	const Id component = _types.componentOf(type);
	std::vector<uint32_t> parts;
	for (const uint32_t lane: lanes) {
		parts.push_back(_builder.emitTyped(spirv::OpCompositeExtract, component,
			{ lane < width ? first : second, lane < width ? lane : lane - width }));
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, type, parts);
}

Id Emitter::bfloatBits(Id value) {
	return _builder.emitTyped(spirv::OpCompositeExtract, _types.scalar(ScalarKind::UShort), { value, 0u });
}

Id Emitter::bfloatFromBits(Id bits) {
	return _builder.emitTyped(spirv::OpCompositeConstruct, _types.scalar(ScalarKind::BFloat), { bits });
}

// Exact: a bfloat is the upper half of a float.
Id Emitter::bfloatToFloat(Id value) {
	const Id word = _builder.emitTyped(spirv::OpUConvert, _uintType, { bfloatBits(value) });
	const Id shifted = _builder.emitTyped(spirv::OpShiftLeftLogical, _uintType, { word, constantU32(16) });
	return _builder.emitTyped(spirv::OpBitcast, _types.scalar(ScalarKind::Float), { shifted });
}

// Ties to even on the float's bits, so no float mode of the driver takes part. A carry out of the largest finite
// value gives infinity. A NaN keeps its upper half with the quiet bit set, so a low payload does not turn into
// an infinity.
Id Emitter::floatToBFloat(Id value) {
	const auto emit = [&](uint16_t opcode, Id a, Id b) { return _builder.emitTyped(opcode, _uintType, { a, b }); };
	const Id word = _builder.emitTyped(spirv::OpBitcast, _uintType, { value });
	const Id upper = emit(spirv::OpShiftRightLogical, word, constantU32(16));
	const Id odd = emit(spirv::OpBitwiseAnd, upper, constantU32(1));
	const Id biased = emit(spirv::OpIAdd, emit(spirv::OpIAdd, word, constantU32(0x7FFF)), odd);
	const Id rounded = emit(spirv::OpShiftRightLogical, biased, constantU32(16));
	const Id isNan = _builder.emitTyped(spirv::OpUGreaterThan, _boolType,
		{ emit(spirv::OpBitwiseAnd, word, constantU32(0x7FFFFFFF)), constantU32(0x7F800000) });
	const Id chosen = _builder.emitTyped(spirv::OpSelect, _uintType,
		{ isNan, emit(spirv::OpBitwiseOr, upper, constantU32(0x40)), rounded });
	return bfloatFromBits(_builder.emitTyped(spirv::OpUConvert, _types.scalar(ScalarKind::UShort), { chosen }));
}

// The float that rounds to bfloat as the integer itself would. A float holds every integer up to 2^24; above
// that, converting and then rounding can cross a tie, so the low bits are first folded into a sticky bit.
Id Emitter::integerForBFloat(Id value, Id type) {
	const Id floatType = _types.scalar(ScalarKind::Float);
	const uint32_t bits = _types.bitWidth(type);
	if (bits < 32) {
		return convert(value, type, floatType);
	}
	const bool wide = bits == 64;
	const Id unsignedType = _types.scalar(wide ? ScalarKind::ULong : ScalarKind::UInt);
	const auto emit = [&](uint16_t opcode, Id a, Id b) { return _builder.emitTyped(opcode, unsignedType, { a, b }); };
	const auto select = [&](Id resultType, Id condition, Id yes, Id no) {
		return _builder.emitTyped(spirv::OpSelect, resultType, { condition, yes, no });
	};
	const auto compare = [&](uint16_t opcode, Id a, Id b) { return _builder.emitTyped(opcode, _boolType, { a, b }); };
	const auto constant = [&](uint64_t word) { return wide ? constantU64(word) : constantU32(static_cast<uint32_t>(word)); };
	const auto floatConstant = [&](uint32_t word) {
		return _builder.emitDeclTyped(spirv::OpConstant, floatType, { word });
	};
	// "low != 0 ? bit : 0"
	const auto sticky = [&](Id word, uint64_t mask, uint64_t bit) {
		return select(unsignedType, compare(spirv::OpINotEqual, emit(spirv::OpBitwiseAnd, word, constant(mask)),
			constant(0)), constant(bit), constant(0));
	};

	Id magnitude = convert(value, type, unsignedType);
	Id negative = InvalidId;
	if (_types.isSignedInt(type)) {
		negative = compare(spirv::OpSLessThan, value, _types.zero(type));
		magnitude = select(unsignedType, negative, emit(spirv::OpISub, constant(0), magnitude), magnitude);
	}
	Id scale = InvalidId;
	if (wide) {
		scale = floatConstant(0x3F800000);
		// Brought under 2^32, 16 bits at a time, and scaled back once it is a float.
		for (const uint64_t limit: { uint64_t{ 1 } << 48, uint64_t{ 1 } << 32 }) {
			const Id large = compare(spirv::OpUGreaterThanEqual, magnitude, constant(limit));
			const Id shifted = emit(spirv::OpBitwiseOr, emit(spirv::OpShiftRightLogical, magnitude, constant(16)),
				sticky(magnitude, 0xFFFF, 1));
			magnitude = select(unsignedType, large, shifted, magnitude);
			scale = _builder.emitTyped(spirv::OpFMul, floatType,
				{ scale, select(floatType, large, floatConstant(0x47800000), floatConstant(0x3F800000)) });
		}
		magnitude = _builder.emitTyped(spirv::OpUConvert, _uintType, { magnitude });
	}
	const auto narrow = [&](uint16_t opcode, Id a, Id b) { return _builder.emitTyped(opcode, _uintType, { a, b }); };
	const Id low = compare(spirv::OpINotEqual, narrow(spirv::OpBitwiseAnd, magnitude, constantU32(0xFF)),
		constantU32(0));
	const Id squeezed = narrow(spirv::OpBitwiseOr, narrow(spirv::OpBitwiseAnd, magnitude, constantU32(0xFFFFFF00)),
		select(_uintType, low, constantU32(0x100), constantU32(0)));
	magnitude = select(_uintType,
		compare(spirv::OpUGreaterThanEqual, magnitude, constantU32(0x1000000)), squeezed, magnitude);
	Id result = _builder.emitTyped(spirv::OpConvertUToF, floatType, { magnitude });
	if (wide) {
		result = _builder.emitTyped(spirv::OpFMul, floatType, { result, scale });
	}
	if (negative != InvalidId) {
		result = select(floatType, negative, _builder.emitTyped(spirv::OpFNegate, floatType, { result }), result);
	}
	return result;
}

// The implicit conversions: to float from a bfloat, and to a bfloat from an integer or a bool.
Id Emitter::convertBFloat(Id value, Id fromType, Id toType) {
	const Id floatType = _types.scalar(ScalarKind::Float);
	if (_types.isBFloat(fromType) && toType == floatType) {
		return bfloatToFloat(value);
	}
	if (_types.isBFloat(toType) && _types.vectorWidth(fromType) <= 1 && _types.bitWidth(fromType) != 0
		&& !_types.isFloat(fromType)) {
		return floatToBFloat(integerForBFloat(value, fromType));
	}
	throw CompileError("a bfloat converts implicitly only to float, and a half or float converts to bfloat "
		"only by a cast");
}

// A cast, which reaches every numeric scalar through float.
Id Emitter::castBFloat(Id value, Id fromType, Id toType) {
	if (fromType == toType) {
		return value;
	}
	const Id floatType = _types.scalar(ScalarKind::Float);
	const uint32_t width = _types.vectorWidth(fromType);
	if (width != _types.vectorWidth(toType)) {
		throw CompileError("a bfloat vector is cast to and from a vector of the same width only");
	}
	if (width > 1) {
		const Id from = _types.componentOf(fromType);
		const Id to = _types.componentOf(toType);
		return perLane(value, toType, [&](Id lane) { return castBFloat(lane, from, to); });
	}
	if (_types.isBFloat(fromType)) {
		return convert(bfloatToFloat(value), floatType, toType);
	}
	if (_types.bitWidth(fromType) == 0) {
		throw CompileError("a bfloat is constructed from a numeric scalar");
	}
	return floatToBFloat(_types.isFloat(fromType)
		? convert(value, fromType, floatType) : integerForBFloat(value, fromType));
}

void Emitter::rejectHalfBesideBFloat(Id left, Id right) const {
	for (const Id type: { left, right }) {
		if (_types.isFloat(type) && _types.bitWidth(type) == 16) {
			throw CompileError("an operator does not take a bfloat beside a half");
		}
	}
}

Id Emitter::emitBFloatUnary(UnaryOperator op, Id operand) {
	switch (op) {
		case UnaryOperator::Plus: return operand;
		case UnaryOperator::Not:
			return _builder.emitTyped(spirv::OpLogicalNot, _boolType, { asCondition(operand) });
		case UnaryOperator::Negate:
			// The sign bit flipped, a NaN's too.
			return perLane(operand, _builder.typeOf(operand), [&](Id lane) {
				const Id ushortType = _types.scalar(ScalarKind::UShort);
				const Id sign = _builder.emitDeclTyped(spirv::OpConstant, ushortType, { 0x8000u });
				return bfloatFromBits(_builder.emitTyped(spirv::OpBitwiseXor, ushortType, { bfloatBits(lane), sign }));
			});
		default:
			throw CompileError("this unary operator is not lowered for a bfloat");
	}
}

// An operator with a bfloat or bfloatN on at least one side. Beside a float or floatN it is a float operator; beside
// a bfloat, a bfloatN or an integer scalar it is a bfloat one, computed in float lane by lane.
Id Emitter::emitBFloatOperation(BinaryOperator op, Id left, Id right) {
	const Id leftType = _builder.typeOf(left);
	const Id rightType = _builder.typeOf(right);
	if (_types.matrixInfo(leftType) || _types.matrixInfo(rightType)) {
		throw CompileError("an operator on a matrix and a bfloat is not lowered");
	}
	const uint32_t leftWidth = _types.vectorWidth(leftType);
	const uint32_t rightWidth = _types.vectorWidth(rightType);
	rejectHalfBesideBFloat(leftWidth > 1 ? _types.componentOf(leftType) : leftType,
		rightWidth > 1 ? _types.componentOf(rightType) : rightType);
	if (leftWidth > 1 && rightWidth > 1 && leftWidth != rightWidth) {
		throw CompileError("the operands of an operator are vectors of different widths");
	}

	const auto widened = [&](Id value) {
		return _types.holdsBFloat(_builder.typeOf(value)) ? widenBFloat(value) : value;
	};
	const bool leftFloat = _types.isFloat(leftType);
	const bool rightFloat = _types.isFloat(rightType);
	if (leftFloat || rightFloat) {
		// MSL 2.24: no vector converts implicitly, so only a bfloat scalar meets a float operand.
		if ((_types.isBFloatVector(leftType) && rightWidth > 1) || (_types.isBFloatVector(rightType) && leftWidth > 1)) {
			throw CompileError("a bfloat vector is not converted implicitly to a float one; write float3(x) or the like");
		}
		// A scalar beside a vector converts to its component, and a float does not convert to bfloat.
		if ((leftFloat && leftWidth == 1 && _types.isBFloatVector(rightType))
			|| (rightFloat && rightWidth == 1 && _types.isBFloatVector(leftType))) {
			throw CompileError("a bfloat converts implicitly only to float, and a half or float converts to bfloat "
				"only by a cast");
		}
		const Id wideLeft = widened(left);
		return emitBinaryOperation(op, wideLeft, widened(right));
	}

	if (!isComparisonOperator(op) && op != BinaryOperator::Add && op != BinaryOperator::Subtract
		&& op != BinaryOperator::Multiply && op != BinaryOperator::Divide) {
		throw CompileError(std::string("operator ") + binaryOperatorSpelling(op) + " needs integer operands");
	}
	const auto asFloat = [&](Id value) {
		const Id type = _builder.typeOf(value);
		if (_types.holdsBFloat(type)) {
			return widenBFloat(value);
		}
		if (_types.vectorWidth(type) > 1) {
			throw CompileError("an integer vector cannot be combined with a bfloat");
		}
		// An integer is a bfloat before it is an operand: 257 is 256 there.
		return bfloatToFloat(convert(value, type, _types.scalar(ScalarKind::BFloat)));
	};
	const Id wideLeft = asFloat(left);
	const Id result = emitBinaryOperation(op, wideLeft, asFloat(right));
	return isComparisonOperator(op) ? result : narrowBFloat(result);
}

} // namespace mslc
