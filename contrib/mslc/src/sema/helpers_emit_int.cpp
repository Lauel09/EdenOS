#include "sema/emitter.h"

namespace mslc {

// The integer and three-operand builtins that GLSL.std.450 has no single instruction for. values are
// already one type; type is that type.
Id Emitter::emitIntegerBuiltin(const MathBuiltin& builtin, std::vector<Id>& values, Id type) {
	const std::string name = builtin.name;
	const uint32_t width = _types.vectorWidth(type);
	const Id component = width > 1 ? _types.componentOf(type) : type;
	const uint32_t bits = _types.bitWidth(type);
	const bool isFloat = _types.isFloat(type);
	const bool isSigned = _types.isSignedInt(type);
	const ScalarKind kind = *_types.scalarKindOf(component);

	if (_glslSet == InvalidId) {
		std::vector<uint32_t> setName;
		spirv::Builder::appendString(setName, "GLSL.std.450");
		_glslSet = _builder.emitDecl(spirv::OpExtInstImport, setName);
	}
	const auto shaped = [&](ScalarKind scalarKind) {
		return width > 1 ? _types.vector(scalarKind, width) : _types.scalar(scalarKind);
	};
	const auto ext = [&](Id resultType, uint32_t instruction, std::vector<Id> operands) {
		operands.insert(operands.begin(), { _glslSet, instruction });
		return _builder.emitTyped(spirv::OpExtInst, resultType, operands);
	};
	// A constant of the argument's integer type, the same in every lane. A narrow signed type holds
	// its value sign-extended in the literal word.
	const auto constant = [&](Id constantType, ScalarKind scalarKind, uint64_t value) {
		const Id scalarType = _types.scalar(scalarKind);
		const uint32_t scalarBits = _types.bitWidth(scalarType);
		std::vector<uint32_t> words { static_cast<uint32_t>(value) };
		if (scalarBits == 64) {
			words.push_back(static_cast<uint32_t>(value >> 32));
		} else if (scalarBits < 32) {
			const uint32_t mask = (1u << scalarBits) - 1;
			words[0] &= mask;
			if (isSignedInteger(scalarKind) && (words[0] >> (scalarBits - 1))) {
				words[0] |= ~mask;
			}
		}
		Id id = _builder.emitDeclTyped(spirv::OpConstant, scalarType, words);
		if (_types.vectorWidth(constantType) > 1) {
			id = _builder.emitDeclTyped(spirv::OpConstantComposite, constantType,
				std::vector<uint32_t>(_types.vectorWidth(constantType), id));
		}
		return id;
	};
	const auto boolShape = [&] { return width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType; };
	const auto bitcast = [&](Id value, Id to) { return _builder.emitTyped(spirv::OpBitcast, to, { value }); };

	if (builtin.shape == MathShape::Min3 || builtin.shape == MathShape::Max3 || builtin.shape == MathShape::Median3) {
		// NMin and NMax (79, 80) answer the other operand for a NaN, as min and max do.
		const auto pick = [&](bool larger, Id a, Id b) {
			const uint32_t instruction = isFloat ? (larger ? 80 : 79)
				: isSigned ? (larger ? 42 : 39) : (larger ? 41 : 38);
			return ext(type, instruction, { a, b });
		};
		if (builtin.shape == MathShape::Median3) {
			const Id low = pick(false, values[0], values[1]);
			const Id high = pick(true, values[0], values[1]);
			const Id median = pick(true, low, pick(false, high, values[2]));
			if (!isFloat) {
				return median;
			}
			// QUIRK: a float median3 whose third operand is NaN is the smaller of the first two, where the plain
			// formula above (NMin and NMax answer the other operand for a NaN) gives the larger. A NaN first or
			// second operand already agrees: it is ignored. Not documented. Evidence: black-box observation of
			// median3 and fmedian3 on an Apple M2 GPU, macOS 27.0.1 (tier 2): for each of the 26 pairs of finite,
			// infinite, denormal and signed-zero values tried as the first two operands with NaN as the third, the
			// result is their minimum (a probe kernel on that GPU, slot median3_f); other GPUs were not observed.
			// Test: the guest test msl_math_builtin_edges (darling-metal), median3 with a NaN third operand.
			const Id thirdIsNaN = _builder.emitTyped(spirv::OpIsNan, boolShape(), { values[2] });
			return _builder.emitTyped(spirv::OpSelect, type, { thirdIsNaN, low, median });
		}
		const bool larger = builtin.shape == MathShape::Max3;
		return pick(larger, pick(larger, values[0], values[1]), values[2]);
	}

	if (isFloat || bits < 8) {
		throw CompileError(name + " takes integer scalars or vectors");
	}
	const ScalarKind unsignedKind = *integerKind(bits, false);
	const Id unsignedType = shaped(unsignedKind);

	if (builtin.shape == MathShape::AbsDiff) {
			const Id greater = _builder.emitTyped(isSigned ? spirv::OpSGreaterThan : spirv::OpUGreaterThan,
				boolShape(), { values[0], values[1] });
			const Id forward = _builder.emitTyped(spirv::OpISub, type, { values[0], values[1] });
			const Id backward = _builder.emitTyped(spirv::OpISub, type, { values[1], values[0] });
			const Id result = _builder.emitTyped(spirv::OpSelect, type, { greater, forward, backward });
			return isSigned ? bitcast(result, unsignedType) : result;
	}

	if ((builtin.shape == MathShape::AddSat || builtin.shape == MathShape::SubSat) && !isSigned && bits == 64) {
		// NVIDIA's driver (seen with 620.73) recognizes "compare, then select the limit" on 64-bit operands as its
		// saturating instruction and then drops the high half of a result that needs no saturation. The carry or
		// borrow out of the top bit is therefore computed with bit operations.
		const bool adding = builtin.shape == MathShape::AddSat;
		const auto binary = [&](auto op, Id a, Id b) { return _builder.emitTyped(op, type, { a, b }); };
		const Id all = constant(type, kind, ~0ull);
		const Id result = binary(adding ? spirv::OpIAdd : spirv::OpISub, values[0], values[1]);
		const Id first = adding ? values[0] : binary(spirv::OpBitwiseXor, values[0], all);
		const Id second = adding ? binary(spirv::OpBitwiseXor, result, all) : result;
		const Id carry = binary(spirv::OpBitwiseOr, binary(spirv::OpBitwiseAnd, first, values[1]),
			binary(spirv::OpBitwiseAnd, binary(spirv::OpBitwiseOr, first, values[1]), second));
		const Id mask = binary(spirv::OpISub, constant(type, kind, 0),
			binary(spirv::OpShiftRightLogical, carry, constant(type, kind, 63)));
		return adding ? binary(spirv::OpBitwiseOr, result, mask)
			: binary(spirv::OpBitwiseAnd, result, binary(spirv::OpBitwiseXor, mask, all));
	}

	if (builtin.shape == MathShape::SubSat && !isSigned) {
		const Id greater = _builder.emitTyped(spirv::OpUGreaterThan, boolShape(), { values[0], values[1] });
		const Id difference = _builder.emitTyped(spirv::OpISub, type, { values[0], values[1] });
		return _builder.emitTyped(spirv::OpSelect, type, { greater, difference, constant(type, kind, 0) });
	}

	if (builtin.shape == MathShape::AddSat || builtin.shape == MathShape::SubSat) {
		const bool adding = builtin.shape == MathShape::AddSat;
		const Id result = _builder.emitTyped(adding ? spirv::OpIAdd : spirv::OpISub, type, { values[0], values[1] });
		if (!isSigned) {
			const Id wrapped = _builder.emitTyped(spirv::OpULessThan, boolShape(), { result, values[0] });
			return _builder.emitTyped(spirv::OpSelect, type, { wrapped, constant(type, kind, ~0ull), result });
		}
		// Overflow is a sign change the operands do not explain: for a + b both operands differ in sign
		// from the sum; for a - b the operands differ and the difference's sign is not a's.
		const Id zero = constant(type, kind, 0);
		const Id aXorR = _builder.emitTyped(spirv::OpBitwiseXor, type, { values[0], result });
		const Id other = adding ? _builder.emitTyped(spirv::OpBitwiseXor, type, { values[1], result })
			: _builder.emitTyped(spirv::OpBitwiseXor, type, { values[0], values[1] });
		const Id both = _builder.emitTyped(spirv::OpBitwiseAnd, type, { aXorR, other });
		const Id overflow = _builder.emitTyped(spirv::OpSLessThan, boolShape(), { both, zero });
		const Id negative = _builder.emitTyped(spirv::OpSLessThan, boolShape(), { values[0], zero });
		const uint64_t max = (1ull << (bits - 1)) - 1;
		const Id limit = _builder.emitTyped(spirv::OpSelect, type,
			{ negative, constant(type, kind, max + 1), constant(type, kind, max) });
		return _builder.emitTyped(spirv::OpSelect, type, { overflow, limit, result });
	}

	// Vulkan allows OpBitCount, OpBitReverse, OpBitFieldInsert and the extracts, FindILsb and FindUMsb on
	// 32-bit operands only. A narrower value is widened, and a 64-bit one is split into 32-bit words.
	const ScalarKind wide = ScalarKind::UInt;
	const Id wideType = shaped(wide);
	const auto wideConstant = [&](uint64_t value) { return constant(wideType, wide, value); };
	const auto toUnsigned = [&](Id value) { return isSigned ? bitcast(value, unsignedType) : value; };
	const auto toResult = [&](Id value) { return isSigned ? bitcast(value, type) : value; };
	const auto lowWord = [&](Id value) { return _builder.emitTyped(spirv::OpUConvert, wideType, { value }); };
	const auto highWord = [&](Id value) {
		return lowWord(_builder.emitTyped(spirv::OpShiftRightLogical, unsignedType,
			{ value, constant(unsignedType, unsignedKind, 32) }));
	};
	const auto joinWords = [&](Id low, Id high) {
		const Id upper = _builder.emitTyped(spirv::OpShiftLeftLogical, unsignedType,
			{ _builder.emitTyped(spirv::OpUConvert, unsignedType, { high }), constant(unsignedType, unsignedKind, 32) });
		return _builder.emitTyped(spirv::OpBitwiseOr, unsignedType,
			{ upper, _builder.emitTyped(spirv::OpUConvert, unsignedType, { low }) });
	};
	const auto narrowed = [&](Id value) { return toResult(_builder.emitTyped(spirv::OpUConvert, unsignedType, { value })); };

	if (builtin.shape == MathShape::Popcount) {
		if (bits == 32) {
			return _builder.emitTyped(spirv::OpBitCount, type, { values[0] });
		}
		const Id operand = toUnsigned(values[0]);
		if (bits < 32) {
			return narrowed(_builder.emitTyped(spirv::OpBitCount, wideType, { lowWord(operand) }));
		}
		const Id low = _builder.emitTyped(spirv::OpBitCount, wideType, { lowWord(operand) });
		const Id high = _builder.emitTyped(spirv::OpBitCount, wideType, { highWord(operand) });
		return narrowed(_builder.emitTyped(spirv::OpIAdd, wideType, { low, high }));
	}

	if (builtin.shape == MathShape::ReverseBits) {
		if (bits == 32) {
			return _builder.emitTyped(spirv::OpBitReverse, type, { values[0] });
		}
		const Id operand = toUnsigned(values[0]);
		if (bits < 32) {
			const Id reversed = _builder.emitTyped(spirv::OpBitReverse, wideType, { lowWord(operand) });
			return narrowed(_builder.emitTyped(spirv::OpShiftRightLogical, wideType, { reversed, wideConstant(32 - bits) }));
		}
		const Id low = _builder.emitTyped(spirv::OpBitReverse, wideType, { lowWord(operand) });
		const Id high = _builder.emitTyped(spirv::OpBitReverse, wideType, { highWord(operand) });
		return toResult(joinWords(high, low));
	}

	if (builtin.shape == MathShape::ExtractBits || builtin.shape == MathShape::InsertBits) {
		const bool extracting = builtin.shape == MathShape::ExtractBits;
		const Id offset = values[extracting ? 1 : 2];
		const Id count = values[extracting ? 2 : 3];
		const auto emit32 = [&](Id operandType, std::vector<Id> operands) {
			operands.push_back(offset);
			operands.push_back(count);
			return _builder.emitTyped(extracting ? (isSigned ? spirv::OpBitFieldSExtract : spirv::OpBitFieldUExtract)
				: spirv::OpBitFieldInsert, operandType, operands);
		};
		if (bits == 32) {
			return emit32(type, extracting ? std::vector<Id> { values[0] } : std::vector<Id> { values[0], values[1] });
		}
		if (bits < 32) {
			// The field lies inside the narrow value, so the low bits of the 32-bit result are the answer.
			const Id signedWide = shaped(isSigned ? ScalarKind::Int : ScalarKind::UInt);
			std::vector<Id> operands { convert(values[0], type, signedWide) };
			if (!extracting) {
				operands.push_back(convert(values[1], type, signedWide));
			}
			return convert(emit32(signedWide, operands), signedWide, type);
		}
		// 64 bits: shifts and a mask. A shift by the full width is undefined, so each is selected away
		// where it would happen (a zero-wide field).
		const auto laneWide = [&](Id value) {
			const Id word = width > 1 ? broadcast(value, wideType) : value;
			return _builder.emitTyped(spirv::OpUConvert, unsignedType, { word });
		};
		const Id fieldCount = laneWide(count);
		const Id fieldOffset = laneWide(offset);
		const Id zero = constant(unsignedType, unsignedKind, 0);
		const Id sixtyFour = constant(unsignedType, unsignedKind, 64);
		const Id countIsZero = _builder.emitTyped(spirv::OpIEqual, boolShape(), { fieldCount, zero });
		if (extracting) {
			const Id left = _builder.emitTyped(spirv::OpISub, unsignedType,
				{ sixtyFour, _builder.emitTyped(spirv::OpIAdd, unsignedType, { fieldOffset, fieldCount }) });
			const Id right = _builder.emitTyped(spirv::OpISub, unsignedType, { sixtyFour, fieldCount });
			const Id shifted = _builder.emitTyped(spirv::OpShiftLeftLogical, type, { values[0], left });
			const Id field = _builder.emitTyped(isSigned ? spirv::OpShiftRightArithmetic : spirv::OpShiftRightLogical,
				type, { shifted, right });
			return _builder.emitTyped(spirv::OpSelect, type, { countIsZero, constant(type, kind, 0), field });
		}
		const Id one = constant(unsignedType, unsignedKind, 1);
		const Id allOnes = constant(unsignedType, unsignedKind, ~0ull);
		const Id fullWidth = _builder.emitTyped(spirv::OpIEqual, boolShape(), { fieldCount, sixtyFour });
		const Id lowMask = _builder.emitTyped(spirv::OpSelect, unsignedType, { fullWidth, allOnes,
			_builder.emitTyped(spirv::OpISub, unsignedType,
				{ _builder.emitTyped(spirv::OpShiftLeftLogical, unsignedType, { one, fieldCount }), one }) });
		const Id shift = _builder.emitTyped(spirv::OpBitwiseAnd, unsignedType,
			{ fieldOffset, constant(unsignedType, unsignedKind, 63) });
		const Id mask = _builder.emitTyped(spirv::OpShiftLeftLogical, unsignedType, { lowMask, shift });
		const Id inserted = _builder.emitTyped(spirv::OpShiftLeftLogical, unsignedType, { toUnsigned(values[1]), shift });
		const Id kept = _builder.emitTyped(spirv::OpBitwiseAnd, unsignedType,
			{ toUnsigned(values[0]), _builder.emitTyped(spirv::OpNot, unsignedType, { mask }) });
		return toResult(_builder.emitTyped(spirv::OpBitwiseOr, unsignedType,
			{ kept, _builder.emitTyped(spirv::OpBitwiseAnd, unsignedType, { inserted, mask }) }));
	}

	if (builtin.shape == MathShape::Ctz || builtin.shape == MathShape::Clz) {
		const bool trailing = builtin.shape == MathShape::Ctz;
		const auto isNonZero = [&](Id value) {
			return _builder.emitTyped(spirv::OpINotEqual, boolShape(), { value, wideConstant(0) });
		};
		// The count for a 32-bit value: FindUMsb(0) is -1, which gives 32 for a leading count (31 - -1);
		// FindILsb(0) is -1 too, so a trailing count needs a select.
		const auto count32 = [&](Id value) {
			if (!trailing) {
				return _builder.emitTyped(spirv::OpISub, wideType, { wideConstant(31), ext(wideType, 75, { value }) });
			}
			return _builder.emitTyped(spirv::OpSelect, wideType, { isNonZero(value), ext(wideType, 73, { value }),
				wideConstant(32) });
		};
		const Id operand = toUnsigned(values[0]);
		if (bits == 32) {
			return toResult(count32(operand));
		}
		if (bits < 32) {
			Id widened = lowWord(operand);
			if (trailing) {
				// A set bit just past the width makes ctz(0) the width, as Metal defines it.
				widened = _builder.emitTyped(spirv::OpBitwiseOr, wideType, { widened, wideConstant(1ull << bits) });
			}
			Id result = count32(widened);
			if (!trailing) {
				result = _builder.emitTyped(spirv::OpISub, wideType, { result, wideConstant(32 - bits) });
			}
			return narrowed(result);
		}
		const Id low = lowWord(operand);
		const Id high = highWord(operand);
		const Id first = trailing ? low : high;
		const Id second = trailing ? high : low;
		const Id inSecond = _builder.emitTyped(spirv::OpIAdd, wideType, { count32(second), wideConstant(32) });
		return narrowed(_builder.emitTyped(spirv::OpSelect, wideType, { isNonZero(first), count32(first), inSecond }));
	}

	if (builtin.shape == MathShape::Hadd || builtin.shape == MathShape::Rhadd) {
		// The average without the carry out of the sum: (x & y) + ((x ^ y) >> 1), and for the rounding
		// form (x | y) - ((x ^ y) >> 1). The shift keeps the sign of a signed operand.
		const Id half = _builder.emitTyped(isSigned ? spirv::OpShiftRightArithmetic : spirv::OpShiftRightLogical, type,
			{ _builder.emitTyped(spirv::OpBitwiseXor, type, { values[0], values[1] }), constant(type, kind, 1) });
		if (builtin.shape == MathShape::Hadd) {
			return _builder.emitTyped(spirv::OpIAdd, type,
				{ _builder.emitTyped(spirv::OpBitwiseAnd, type, { values[0], values[1] }), half });
		}
		return _builder.emitTyped(spirv::OpISub, type,
			{ _builder.emitTyped(spirv::OpBitwiseOr, type, { values[0], values[1] }), half });
	}

	if (builtin.shape == MathShape::Mulhi || builtin.shape == MathShape::Madhi || builtin.shape == MathShape::Madsat) {
		const Id word = shaped(ScalarKind::UInt);
		// A 32-bit extended multiply: the high word of the 64-bit product.
		const auto pairOf = [&](Id operandType) {
			Id& pair = _mulExtendedPairs[operandType];
			if (pair == InvalidId) {
				pair = _builder.emitDecl(spirv::OpTypeStruct, { operandType, operandType });
			}
			return pair;
		};
		const auto high32 = [&](Id a, Id b, bool signedProduct, Id operandType) {
			const Id pair = pairOf(operandType);
			const Id product = _builder.emitTyped(signedProduct ? spirv::OpSMulExtended : spirv::OpUMulExtended, pair, { a, b });
			return _builder.emitTyped(spirv::OpCompositeExtract, operandType, { product, 1u });
		};
		const auto mulhi = [&](Id a, Id b) {
			if (bits == 32) {
				return high32(a, b, isSigned, type);
			}
			if (bits < 32) {
				const Id wideType = shaped(isSigned ? ScalarKind::Int : ScalarKind::UInt);
				const ScalarKind wideKind = isSigned ? ScalarKind::Int : ScalarKind::UInt;
				const Id product = _builder.emitTyped(spirv::OpIMul, wideType,
					{ convert(a, type, wideType), convert(b, type, wideType) });
				const Id high = _builder.emitTyped(isSigned ? spirv::OpShiftRightArithmetic : spirv::OpShiftRightLogical,
					wideType, { product, constant(wideType, wideKind, bits) });
				return convert(high, wideType, type);
			}
			// 64 bits: the four 32-bit word products, carrying what the middle ones overflow.
			const auto unsignedOf = [&](Id value) { return isSigned ? bitcast(value, unsignedType) : value; };
			const Id aU = unsignedOf(a);
			const Id bU = unsignedOf(b);
			const auto low = [&](Id value) { return _builder.emitTyped(spirv::OpUConvert, word, { value }); };
			const auto high = [&](Id value) {
				return low(_builder.emitTyped(spirv::OpShiftRightLogical, unsignedType,
					{ value, constant(unsignedType, unsignedKind, 32) }));
			};
			const auto extended = [&](Id x, Id y) {
				return _builder.emitTyped(spirv::OpUMulExtended, pairOf(word), { x, y });
			};
			const auto part = [&](Id product, uint32_t index) {
				return _builder.emitTyped(spirv::OpCompositeExtract, word, { product, index });
			};
			const auto widen = [&](Id value) { return _builder.emitTyped(spirv::OpUConvert, unsignedType, { value }); };
			const Id al = low(aU);
			const Id ah = high(aU);
			const Id bl = low(bU);
			const Id bh = high(bU);
			const Id p0 = extended(al, bl);
			const Id p1 = extended(al, bh);
			const Id p2 = extended(ah, bl);
			const Id sum1 = _builder.emitTyped(spirv::OpIAdd, word, { part(p0, 1), part(p1, 0) });
			const Id sum2 = _builder.emitTyped(spirv::OpIAdd, word, { sum1, part(p2, 0) });
			const Id zeroWord = constant(word, ScalarKind::UInt, 0);
			const Id oneWord = constant(word, ScalarKind::UInt, 1);
			const auto carry = [&](Id sum, Id addend) {
				const Id wrapped = _builder.emitTyped(spirv::OpULessThan, boolShape(), { sum, addend });
				return widen(_builder.emitTyped(spirv::OpSelect, word, { wrapped, oneWord, zeroWord }));
			};
			Id result = _builder.emitTyped(spirv::OpIMul, unsignedType, { widen(ah), widen(bh) });
			for (const Id addend: { widen(part(p1, 1)), widen(part(p2, 1)), carry(sum1, part(p0, 1)), carry(sum2, sum1) }) {
				result = _builder.emitTyped(spirv::OpIAdd, unsignedType, { result, addend });
			}
			if (!isSigned) {
				return result;
			}
			// The signed high word is the unsigned one less each operand whose sign is negative.
			const Id zero = constant(type, kind, 0);
			const Id zeroU = constant(unsignedType, unsignedKind, 0);
			const auto whenNegative = [&](Id value, Id other) {
				const Id negative = _builder.emitTyped(spirv::OpSLessThan, boolShape(), { value, zero });
				return _builder.emitTyped(spirv::OpSelect, unsignedType, { negative, unsignedOf(other), zeroU });
			};
			result = _builder.emitTyped(spirv::OpISub, unsignedType, { result, whenNegative(a, b) });
			return bitcast(_builder.emitTyped(spirv::OpISub, unsignedType, { result, whenNegative(b, a) }), type);
		};
		if (builtin.shape == MathShape::Madsat) {
			if (bits < 32) {
				// The product and the sum fit in 32 bits; clamp to the narrow range.
				const ScalarKind wideKind = isSigned ? ScalarKind::Int : ScalarKind::UInt;
				const Id wideType = shaped(wideKind);
				const auto widen = [&](Id value) { return convert(value, type, wideType); };
				const Id product = _builder.emitTyped(spirv::OpIMul, wideType, { widen(values[0]), widen(values[1]) });
				const Id sum = _builder.emitTyped(spirv::OpIAdd, wideType, { product, widen(values[2]) });
				const uint64_t max = (1ull << (isSigned ? bits - 1 : bits)) - 1;
				const Id low = constant(wideType, wideKind, isSigned ? ~max : 0);
				const Id clamped = isSigned
					? ext(wideType, 45, { sum, low, constant(wideType, wideKind, max) })
					: ext(wideType, 38, { sum, constant(wideType, wideKind, max) });
				return convert(clamped, wideType, type);
			}
			// The product's low and high words are added to the addend with the carry, and the result
			// holds only if the high word is what the low one sign-extends to (zero for unsigned).
			Id low;
			Id highWordOfProduct;
			if (bits == 32) {
				const Id product = _builder.emitTyped(isSigned ? spirv::OpSMulExtended : spirv::OpUMulExtended,
					pairOf(type), { values[0], values[1] });
				low = _builder.emitTyped(spirv::OpCompositeExtract, type, { product, 0u });
				highWordOfProduct = _builder.emitTyped(spirv::OpCompositeExtract, type, { product, 1u });
			} else {
				low = _builder.emitTyped(spirv::OpIMul, type, { values[0], values[1] });
				highWordOfProduct = mulhi(values[0], values[1]);
			}
			const Id sum = _builder.emitTyped(spirv::OpIAdd, type, { low, values[2] });
			const Id wrapped = _builder.emitTyped(spirv::OpULessThan, boolShape(), { sum, low });
			const Id carry = _builder.emitTyped(spirv::OpSelect, type,
				{ wrapped, constant(type, kind, 1), constant(type, kind, 0) });
			if (!isSigned) {
				const Id overflow = _builder.emitTyped(spirv::OpINotEqual, boolShape(),
					{ _builder.emitTyped(spirv::OpIAdd, type, { highWordOfProduct, carry }), constant(type, kind, 0) });
				return _builder.emitTyped(spirv::OpSelect, type, { overflow, constant(type, kind, ~0ull), sum });
			}
			const Id shift = constant(type, kind, bits - 1);
			const Id addendSign = _builder.emitTyped(spirv::OpShiftRightArithmetic, type, { values[2], shift });
			const Id high = _builder.emitTyped(spirv::OpIAdd, type,
				{ _builder.emitTyped(spirv::OpIAdd, type, { highWordOfProduct, addendSign }), carry });
			const Id fits = _builder.emitTyped(spirv::OpIEqual, boolShape(),
				{ high, _builder.emitTyped(spirv::OpShiftRightArithmetic, type, { sum, shift }) });
			const uint64_t max = (1ull << (bits - 1)) - 1;
			const Id negative = _builder.emitTyped(spirv::OpSLessThan, boolShape(), { high, constant(type, kind, 0) });
			const Id limit = _builder.emitTyped(spirv::OpSelect, type,
				{ negative, constant(type, kind, max + 1), constant(type, kind, max) });
			return _builder.emitTyped(spirv::OpSelect, type, { fits, sum, limit });
		}
		const Id high = mulhi(values[0], values[1]);
		return builtin.shape == MathShape::Mulhi ? high : _builder.emitTyped(spirv::OpIAdd, type, { high, values[2] });
	}

	if (builtin.shape == MathShape::Rotate) {
		// Left by the count modulo the width: x << (n & (w - 1)) | x >> (-n & (w - 1)). The right shift is
		// logical, so the value goes through the unsigned type.
		const Id value = isSigned ? bitcast(values[0], unsignedType) : values[0];
		const Id count = isSigned ? bitcast(values[1], unsignedType) : values[1];
		const Id mask = constant(unsignedType, unsignedKind, bits - 1);
		const Id left = _builder.emitTyped(spirv::OpBitwiseAnd, unsignedType, { count, mask });
		const Id negated = _builder.emitTyped(spirv::OpISub, unsignedType, { constant(unsignedType, unsignedKind, 0), count });
		const Id right = _builder.emitTyped(spirv::OpBitwiseAnd, unsignedType, { negated, mask });
		const Id rotated = _builder.emitTyped(spirv::OpBitwiseOr, unsignedType, {
			_builder.emitTyped(spirv::OpShiftLeftLogical, unsignedType, { value, left }),
			_builder.emitTyped(spirv::OpShiftRightLogical, unsignedType, { value, right }) });
		return isSigned ? bitcast(rotated, type) : rotated;
	}

	if (builtin.shape == MathShape::Mul24 || builtin.shape == MathShape::Mad24) {
		if (bits == 64) {
			throw CompileError(name + " takes 8, 16 or 32-bit integers");
		}
		if (bits < 32) {
			// Apple promotes a narrow scalar to int, multiplies there and returns an int; its narrow vector
			// forms do not exist.
			if (_types.vectorWidth(type) > 1) {
				throw CompileError(name + " of a vector of 8 or 16-bit integers has no overload; take a scalar, "
					"or a vector of 32-bit integers");
			}
			std::vector<Id> promoted;
			for (const Id value: values) {
				promoted.push_back(convert(value, type, _intType));
			}
			const Id product = _builder.emitTyped(spirv::OpIMul, _intType, { promoted[0], promoted[1] });
			return builtin.shape == MathShape::Mul24 ? product
				: _builder.emitTyped(spirv::OpIAdd, _intType, { product, promoted[2] });
		}
		// Only the low 24 bits of each factor count; a signed factor is sign-extended from bit 23.
		const auto low24 = [&](Id value) {
			if (isSigned) {
				const Id eight = constant(type, kind, 8);
				const Id shifted = _builder.emitTyped(spirv::OpShiftLeftLogical, type, { value, eight });
				return _builder.emitTyped(spirv::OpShiftRightArithmetic, type, { shifted, eight });
			}
			return _builder.emitTyped(spirv::OpBitwiseAnd, type, { value, constant(type, kind, 0xFFFFFF) });
		};
		const Id product = _builder.emitTyped(spirv::OpIMul, type, { low24(values[0]), low24(values[1]) });
		return builtin.shape == MathShape::Mul24 ? product
			: _builder.emitTyped(spirv::OpIAdd, type, { product, values[2] });
	}

	throw CompileError(name + " is not lowered yet");
}

// interleave and deinterleave (MSL 6.4): the even bits of the wide value are the first operand or element, the
// odd bits the second. Worked in 32-bit words, so only the uint pairs touch a ulong, by a bitcast from or to
// its two words. They are Metal 4.1 and __METAL_VERSION__ is 400, so a file's helper of either name is called
// instead, with no ambiguity check.
Id Emitter::emitInterleaveBuiltin(const std::string& name, const std::vector<ExpressionPtr>& arguments) {
	std::vector<Id> values;
	std::vector<StdlibOperand> operands;
	for (const ExpressionPtr& argument: arguments) {
		values.push_back(emitNonComponent(*argument, name));
		const Id type = _builder.typeOf(values.back());
		const uint32_t width = _types.vectorWidth(type);
		const std::optional<ScalarKind> kind = _types.scalarKindOf(width > 1 ? _types.componentOf(type) : type);
		operands.push_back({ kind.value_or(ScalarKind::Void), width });
	}
	// No conversions: an int literal or two different types would be ambiguous or unlisted.
	const auto taken = [&] {
		if (operands.empty()) {
			return false;
		}
		const StdlibOperand a = operands[0];
		if (name == "deinterleave") {
			return operands.size() == 1 && a.width == 1 && (a.scalar == ScalarKind::UShort
				|| a.scalar == ScalarKind::UInt || a.scalar == ScalarKind::ULong);
		}
		const bool narrow = a.scalar == ScalarKind::UChar || a.scalar == ScalarKind::UShort || a.scalar == ScalarKind::UInt;
		return narrow && (operands.size() == 1 ? a.width == 2
			: operands.size() == 2 && a.width == 1 && operands[1] == a);
	};
	if (!taken()) {
		throw CompileError(name == "interleave"
			? "interleave takes two uchar, ushort or uint values of one type, or one uchar2, ushort2 or uint2"
			: "deinterleave takes one ushort, uint or ulong");
	}

	const ScalarKind kind = operands[0].scalar;
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id uintPair = _types.vector(ScalarKind::UInt, 2);
	const auto constant = [&](uint32_t word) { return packConstantVector(ScalarKind::UInt, { word }); };
	const auto op = [&](spirv::Opcode opcode, Id a, Id b) { return _builder.emitTyped(opcode, uintType, { a, b }); };
	const auto extract = [&](Id vector, Id type, uint32_t index) {
		return _builder.emitTyped(spirv::OpCompositeExtract, type, { vector, index });
	};

	if (name == "interleave") {
		// The low 16 bits of x moved to the even positions.
		const auto spread = [&](Id x) {
			const std::pair<uint32_t, uint32_t> steps[] = { { 8, 0x00FF00FFu }, { 4, 0x0F0F0F0Fu },
				{ 2, 0x33333333u }, { 1, 0x55555555u } };
			for (const auto& [shift, mask]: steps) {
				x = op(spirv::OpBitwiseAnd, op(spirv::OpBitwiseOr, x,
					op(spirv::OpShiftLeftLogical, x, constant(shift))), constant(mask));
			}
			return x;
		};
		const auto merge = [&](Id even, Id odd) {
			const Id evenBits = spread(even);
			const Id oddBits = spread(odd);
			return op(spirv::OpBitwiseOr, evenBits, op(spirv::OpShiftLeftLogical, oddBits, constant(1)));
		};
		const Id element = _types.scalar(kind);
		Id lanes[2];
		for (uint32_t i = 0; i < 2; ++i) {
			lanes[i] = convert(values.size() == 2 ? values[i] : extract(values[0], element, i), element, uintType);
		}
		if (kind != ScalarKind::UInt) {
			const Id word = merge(lanes[0], lanes[1]);
			return kind == ScalarKind::UShort ? word : convert(word, uintType, _types.scalar(ScalarKind::UShort));
		}
		const auto low = [&](Id x) { return op(spirv::OpBitwiseAnd, x, constant(0xFFFF)); };
		const auto high = [&](Id x) { return op(spirv::OpShiftRightLogical, x, constant(16)); };
		const auto mergeHalves = [&](const auto& part) {
			const Id even = part(lanes[0]);
			const Id odd = part(lanes[1]);
			return merge(even, odd);
		};
		const Id lowWord = mergeHalves(low);
		const Id highWord = mergeHalves(high);
		const Id words = _builder.emitTyped(spirv::OpCompositeConstruct, uintPair, { lowWord, highWord });
		return _builder.emitTyped(spirv::OpBitcast, _types.scalar(ScalarKind::ULong), { words });
	}

	// The even bits of x gathered into its low 16 bits.
	const auto gather = [&](Id x) {
		x = op(spirv::OpBitwiseAnd, x, constant(0x55555555u));
		const std::pair<uint32_t, uint32_t> steps[] = { { 1, 0x33333333u }, { 2, 0x0F0F0F0Fu },
			{ 4, 0x00FF00FFu }, { 8, 0x0000FFFFu } };
		for (const auto& [shift, mask]: steps) {
			x = op(spirv::OpBitwiseAnd, op(spirv::OpBitwiseOr, x,
				op(spirv::OpShiftRightLogical, x, constant(shift))), constant(mask));
		}
		return x;
	};
	const auto odd = [&](Id x) { return op(spirv::OpShiftRightLogical, x, constant(1)); };
	const ScalarKind half = kind == ScalarKind::UShort ? ScalarKind::UChar
		: kind == ScalarKind::UInt ? ScalarKind::UShort : ScalarKind::UInt;
	Id lanes[2];
	if (kind != ScalarKind::ULong) {
		const Id word = convert(values[0], _types.scalar(kind), uintType);
		lanes[0] = convert(gather(word), uintType, _types.scalar(half));
		lanes[1] = convert(gather(odd(word)), uintType, _types.scalar(half));
	} else {
		const Id words = _builder.emitTyped(spirv::OpBitcast, uintPair, { values[0] });
		const Id low = extract(words, uintType, 0);
		const Id high = extract(words, uintType, 1);
		const auto join = [&](Id a, Id b) {
			const Id lowBits = gather(a);
			const Id highBits = gather(b);
			return op(spirv::OpBitwiseOr, lowBits, op(spirv::OpShiftLeftLogical, highBits, constant(16)));
		};
		lanes[0] = join(low, high);
		const Id oddLow = odd(low);
		const Id oddHigh = odd(high);
		lanes[1] = join(oddLow, oddHigh);
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(half, 2), { lanes[0], lanes[1] });
}

} // namespace mslc
