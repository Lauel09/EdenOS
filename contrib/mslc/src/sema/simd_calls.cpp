#include "sema/emitter.h"

namespace mslc {

namespace {

// Execution scope Subgroup, which is what Metal's simdgroup is.
constexpr uint32_t kSubgroupScope = 3;

// The GroupOperation operand of an arithmetic group instruction.
constexpr uint32_t kReduce = 0;
constexpr uint32_t kInclusiveScan = 1;
constexpr uint32_t kExclusiveScan = 2;

enum class SimdKind {
	Arithmetic, All, Any, IsFirst, Broadcast, BroadcastFirst, Shuffle, Ballot, QuadBroadcast, QuadSwap,
	// simd_active_threads_mask and quad_active_threads_mask.
	ActiveMask,
	// quad_shuffle: a lane of the quad that may differ per thread.
	QuadShuffle,
	// The shifts, rotates and fills within a group of lanes: Up and Down of an operator, no wrap.
	LaneShift,
	// quad_sum and kin: a reduction over the four lanes of a quad, a clustered reduction.
	QuadReduce,
	// quad_prefix_*: a scan over the four lanes of a quad.
	QuadScan,
	// The quad forms of the votes and elections.
	QuadAll, QuadAny, QuadIsFirst, QuadBroadcastFirst, QuadBallot,
	// quad_is_helper_thread and simd_is_helper_thread: a fragment's helper-invocation flag, constant false in any other stage.
	IsHelperThread,
};
enum class SimdOperator { Sum, Product, Min, Max, And, Or, Xor, Direct, Up, Down, Xored };
// How a LaneShift treats a lane whose source falls outside its group: Keep returns the thread's own value,
// Wrap rotates, Fill takes the lane from a second operand.
enum class ShiftEdge { Keep, Wrap, Fill };

struct SimdFunction {
	const char* name;
	SimdKind kind;
	SimdOperator op;
	uint32_t groupOperation;
	// A function of the four-lane quad rather than the whole simdgroup, and for a LaneShift how its edge behaves.
	bool quad = false;
	ShiftEdge edge = ShiftEdge::Keep;
};

constexpr SimdFunction kSimdFunctions[] = {
	{ "simd_sum", SimdKind::Arithmetic, SimdOperator::Sum, kReduce },
	{ "simd_product", SimdKind::Arithmetic, SimdOperator::Product, kReduce },
	{ "simd_min", SimdKind::Arithmetic, SimdOperator::Min, kReduce },
	{ "simd_max", SimdKind::Arithmetic, SimdOperator::Max, kReduce },
	{ "simd_and", SimdKind::Arithmetic, SimdOperator::And, kReduce },
	{ "simd_or", SimdKind::Arithmetic, SimdOperator::Or, kReduce },
	{ "simd_xor", SimdKind::Arithmetic, SimdOperator::Xor, kReduce },
	{ "simd_prefix_inclusive_sum", SimdKind::Arithmetic, SimdOperator::Sum, kInclusiveScan },
	{ "simd_prefix_exclusive_sum", SimdKind::Arithmetic, SimdOperator::Sum, kExclusiveScan },
	{ "simd_prefix_inclusive_product", SimdKind::Arithmetic, SimdOperator::Product, kInclusiveScan },
	{ "simd_prefix_exclusive_product", SimdKind::Arithmetic, SimdOperator::Product, kExclusiveScan },
	{ "simd_all", SimdKind::All, SimdOperator::Sum, kReduce },
	{ "simd_any", SimdKind::Any, SimdOperator::Sum, kReduce },
	{ "simd_is_first", SimdKind::IsFirst, SimdOperator::Sum, kReduce },
	{ "simd_broadcast", SimdKind::Broadcast, SimdOperator::Sum, kReduce },
	{ "simd_broadcast_first", SimdKind::BroadcastFirst, SimdOperator::Sum, kReduce },
	{ "simd_shuffle", SimdKind::Shuffle, SimdOperator::Direct, kReduce },
	{ "simd_shuffle_up", SimdKind::Shuffle, SimdOperator::Up, kReduce },
	{ "simd_shuffle_down", SimdKind::Shuffle, SimdOperator::Down, kReduce },
	{ "simd_shuffle_xor", SimdKind::Shuffle, SimdOperator::Xored, kReduce },
	{ "simd_ballot", SimdKind::Ballot, SimdOperator::Sum, kReduce },
	{ "quad_broadcast", SimdKind::QuadBroadcast, SimdOperator::Sum, kReduce },
	{ "quad_shuffle_xor", SimdKind::QuadSwap, SimdOperator::Sum, kReduce },
	{ "simd_active_threads_mask", SimdKind::ActiveMask, SimdOperator::Sum, kReduce },
	{ "quad_active_threads_mask", SimdKind::ActiveMask, SimdOperator::Sum, kReduce, true },
	{ "quad_shuffle", SimdKind::QuadShuffle, SimdOperator::Direct, kReduce, true },
	{ "quad_shuffle_up", SimdKind::LaneShift, SimdOperator::Up, kReduce, true, ShiftEdge::Keep },
	{ "quad_shuffle_down", SimdKind::LaneShift, SimdOperator::Down, kReduce, true, ShiftEdge::Keep },
	{ "quad_shuffle_rotate_up", SimdKind::LaneShift, SimdOperator::Up, kReduce, true, ShiftEdge::Wrap },
	{ "quad_shuffle_rotate_down", SimdKind::LaneShift, SimdOperator::Down, kReduce, true, ShiftEdge::Wrap },
	{ "quad_shuffle_and_fill_up", SimdKind::LaneShift, SimdOperator::Up, kReduce, true, ShiftEdge::Fill },
	{ "quad_shuffle_and_fill_down", SimdKind::LaneShift, SimdOperator::Down, kReduce, true, ShiftEdge::Fill },
	{ "simd_shuffle_rotate_up", SimdKind::LaneShift, SimdOperator::Up, kReduce, false, ShiftEdge::Wrap },
	{ "simd_shuffle_rotate_down", SimdKind::LaneShift, SimdOperator::Down, kReduce, false, ShiftEdge::Wrap },
	{ "simd_shuffle_and_fill_up", SimdKind::LaneShift, SimdOperator::Up, kReduce, false, ShiftEdge::Fill },
	{ "simd_shuffle_and_fill_down", SimdKind::LaneShift, SimdOperator::Down, kReduce, false, ShiftEdge::Fill },
	{ "quad_sum", SimdKind::QuadReduce, SimdOperator::Sum, kReduce, true },
	{ "quad_product", SimdKind::QuadReduce, SimdOperator::Product, kReduce, true },
	{ "quad_min", SimdKind::QuadReduce, SimdOperator::Min, kReduce, true },
	{ "quad_max", SimdKind::QuadReduce, SimdOperator::Max, kReduce, true },
	{ "quad_and", SimdKind::QuadReduce, SimdOperator::And, kReduce, true },
	{ "quad_or", SimdKind::QuadReduce, SimdOperator::Or, kReduce, true },
	{ "quad_xor", SimdKind::QuadReduce, SimdOperator::Xor, kReduce, true },
	{ "quad_prefix_inclusive_sum", SimdKind::QuadScan, SimdOperator::Sum, kInclusiveScan, true },
	{ "quad_prefix_exclusive_sum", SimdKind::QuadScan, SimdOperator::Sum, kExclusiveScan, true },
	{ "quad_prefix_inclusive_product", SimdKind::QuadScan, SimdOperator::Product, kInclusiveScan, true },
	{ "quad_prefix_exclusive_product", SimdKind::QuadScan, SimdOperator::Product, kExclusiveScan, true },
	{ "quad_all", SimdKind::QuadAll, SimdOperator::Sum, kReduce, true },
	{ "quad_any", SimdKind::QuadAny, SimdOperator::Sum, kReduce, true },
	{ "quad_is_first", SimdKind::QuadIsFirst, SimdOperator::Sum, kReduce, true },
	{ "quad_broadcast_first", SimdKind::QuadBroadcastFirst, SimdOperator::Sum, kReduce, true },
	{ "quad_ballot", SimdKind::QuadBallot, SimdOperator::Sum, kReduce, true },
	{ "quad_is_helper_thread", SimdKind::IsHelperThread, SimdOperator::Sum, kReduce, true },
	{ "simd_is_helper_thread", SimdKind::IsHelperThread, SimdOperator::Sum, kReduce, true },
};

const SimdFunction* findSimdFunction(const std::string& name) {
	for (const SimdFunction& function: kSimdFunctions) {
		if (name == function.name) {
			return &function;
		}
	}
	return nullptr;
}

} // namespace

bool isSimdFunction(const std::string& name) {
	return findSimdFunction(name) != nullptr;
}

std::string simdVoteTypeOf(const std::string& name) {
	if (name == "simd_ballot" || name == "simd_active_threads_mask") {
		return "metal::simd_vote";
	}
	return name == "quad_ballot" || name == "quad_active_threads_mask" ? "metal::quad_vote" : std::string();
}

// vote.all() and vote.any() of a simd_vote or quad_vote. Apple's all() is true only when every lane
// of the simdgroup (or quad) is active and voted true, so it compares with the full mask.
Id Emitter::emitVoteMember(const Expression& call) {
	const Expression& member = *call.left;
	const std::string tag = enumOf(*member.left).value_or(std::string());
	if (!call.arguments.empty()) {
		throw CompileError("\"." + member.memberName + "\" of a " + tag.substr(7) + " takes no arguments");
	}
	const Id vote = emitExpression(*member.left);
	const Id type = _builder.typeOf(vote);
	const bool simd = tag == "metal::simd_vote";
	const auto constant = [&](uint64_t value) {
		return _builder.emitDeclTyped(spirv::OpConstant, type, simd
			? std::vector<uint32_t>{ uint32_t(value), uint32_t(value >> 32) } : std::vector<uint32_t>{ uint32_t(value) });
	};
	if (member.memberName == "any") {
		return _builder.emitTyped(spirv::OpINotEqual, _boolType, { vote, constant(0) });
	}
	if (!simd) {
		return _builder.emitTyped(spirv::OpIEqual, _boolType, { vote, constant(0xF) });
	}
	// ~0 >> (64 - size) holds one bit per lane, and size is 1 to 64, so the shift is always defined.
	_types.requireCapability(spirv::Capability::Int64);
	const Id size = _builder.emitTyped(spirv::OpLoad, _uintType, { subgroupBuiltin(spirv::BuiltIn::SubgroupSize) });
	const Id wide = _builder.emitTyped(spirv::OpUConvert, type, { size });
	const Id shift = _builder.emitTyped(spirv::OpISub, type, { constant(64), wide });
	const Id full = _builder.emitTyped(spirv::OpShiftRightLogical, type, { constant(~uint64_t(0)), shift });
	return _builder.emitTyped(spirv::OpIEqual, _boolType, { vote, full });
}

// The simd_* functions, as SPIR-V group non-uniform instructions over the Subgroup scope. Each
// capability is declared by the call that needs it.
Id Emitter::emitSimdCall(const Expression& expression, const std::string& name) {
	const SimdFunction& function = *findSimdFunction(name);
	const bool fill = function.kind == SimdKind::LaneShift && function.edge == ShiftEdge::Fill;
	const size_t arity = function.kind == SimdKind::IsFirst || function.kind == SimdKind::ActiveMask
			|| function.kind == SimdKind::QuadIsFirst || function.kind == SimdKind::IsHelperThread ? 0
		: fill ? 3
		: function.kind == SimdKind::Broadcast || function.kind == SimdKind::Shuffle
			|| function.kind == SimdKind::QuadBroadcast || function.kind == SimdKind::QuadSwap
			|| function.kind == SimdKind::QuadShuffle || function.kind == SimdKind::LaneShift ? 2 : 1;
	// The fill forms take an optional fourth argument, the modulo.
	const bool modulo = fill && expression.arguments.size() == 4;
	if (expression.arguments.size() != arity && !modulo) {
		throw CompileError(name + " takes " + std::to_string(arity) + (fill ? " or 4" : "") + " argument"
			+ (arity == 1 ? "" : "s") + ", and this call passes " + std::to_string(expression.arguments.size()));
	}

	if (function.kind == SimdKind::IsHelperThread) {
		if (_entryPoint == &_libraryScope) {
			throw StageError(name + "() lowers differently in fragment and non-fragment stages");
		}
		// Only a fragment has helper threads (Apple accepts the call elsewhere and nothing there is one).
		if (_entryPoint->stage != Stage::Fragment) {
			return _builder.emitDeclTyped(spirv::OpConstantFalse, _boolType, {});
		}
		// Not the HelperInvocation input, which does not change when discard_fragment() demotes the invocation.
		// Read this way whether or not anything discards: a helper compiled before a discard cannot tell.
		requireDemoteToHelper();
		return _builder.emitTyped(spirv::OpIsHelperInvocationEXT, _boolType, {});
	}

	_types.requireCapability(spirv::Capability::GroupNonUniform);
	const Id scope = constantU32(kSubgroupScope);

	if (function.kind == SimdKind::IsFirst) {
		return _builder.emitTyped(spirv::OpGroupNonUniformElect, _boolType, { scope });
	}
	if (function.kind == SimdKind::All || function.kind == SimdKind::Any) {
		// A numeric argument counts as it does in an if, which is what Apple's overloads convert it by.
		_types.requireCapability(spirv::Capability::GroupNonUniformVote);
		const Id predicate = emitCondition(*expression.arguments[0]);
		return _builder.emitTyped(function.kind == SimdKind::All ? spirv::OpGroupNonUniformAll
			: spirv::OpGroupNonUniformAny, _boolType, { scope, predicate });
	}

	const Id ulongType = _types.scalar(ScalarKind::ULong);
	const Id ushortType = _types.scalar(ScalarKind::UShort);
	const auto constantOf = [&](uint32_t value) { return constantU32(value); };
	const auto uintOp = [&](uint16_t opcode, Id a, Id b) { return _builder.emitTyped(opcode, _uintType, { a, b }); };
	const Id lane = function.quad || function.kind == SimdKind::LaneShift || function.kind == SimdKind::QuadShuffle
		|| function.kind == SimdKind::QuadBroadcast || function.kind == SimdKind::QuadSwap
		|| function.kind == SimdKind::QuadScan
		? _builder.emitTyped(spirv::OpLoad, _uintType, { subgroupBuiltin(spirv::BuiltIn::SubgroupLocalInvocationId) })
		: InvalidId;
	const Id quadBase = lane == InvalidId ? InvalidId : uintOp(spirv::OpBitwiseAnd, lane, constantOf(~3u));
	const Id quadLane = lane == InvalidId ? InvalidId : uintOp(spirv::OpBitwiseAnd, lane, constantOf(3));
	// The four vote bits of this thread's quad, from the simdgroup ballot of a predicate.
	const auto quadVotes = [&](Id predicate) {
		_types.requireCapability(spirv::Capability::GroupNonUniformBallot);
		const Id ballot = _builder.emitTyped(spirv::OpGroupNonUniformBallot, _types.vector(ScalarKind::UInt, 4),
			{ scope, predicate });
		const Id wordIndex = uintOp(spirv::OpShiftRightLogical, quadBase, constantOf(5));
		const Id word = _builder.emitTyped(spirv::OpVectorExtractDynamic, _uintType, { ballot, wordIndex });
		return uintOp(spirv::OpBitwiseAnd, uintOp(spirv::OpShiftRightLogical, word,
			uintOp(spirv::OpBitwiseAnd, quadBase, constantOf(31))), constantOf(15));
	};
	const auto trueConstant = [&]() { return _builder.emitDeclTyped(spirv::OpConstantTrue, _boolType, {}); };
	if (function.kind == SimdKind::ActiveMask && function.quad) {
		return _builder.emitTyped(spirv::OpUConvert, ushortType, { quadVotes(trueConstant()) });
	}
	if (function.kind == SimdKind::QuadBallot) {
		return _builder.emitTyped(spirv::OpUConvert, ushortType, { quadVotes(emitCondition(*expression.arguments[0])) });
	}
	if (function.kind == SimdKind::QuadAny) {
		return _builder.emitTyped(spirv::OpINotEqual, _boolType,
			{ quadVotes(emitCondition(*expression.arguments[0])), constantOf(0) });
	}
	if (function.kind == SimdKind::QuadAll) {
		// Every active thread of the quad votes true: the votes equal the active threads.
		return _builder.emitTyped(spirv::OpIEqual, _boolType,
			{ quadVotes(emitCondition(*expression.arguments[0])), quadVotes(trueConstant()) });
	}
	// The first active thread of the quad: the lowest set bit of the active mask.
	const auto firstActiveLane = [&]() {
		const Id active = quadVotes(trueConstant());
		const auto bit = [&](uint32_t index) {
			return _builder.emitTyped(spirv::OpINotEqual, _boolType,
				{ uintOp(spirv::OpBitwiseAnd, active, constantOf(1u << index)), constantOf(0) });
		};
		Id first = constantOf(3);
		for (uint32_t index = 3; index-- > 0;) {
			first = _builder.emitTyped(spirv::OpSelect, _uintType, { bit(index), constantOf(index), first });
		}
		return first;
	};
	if (function.kind == SimdKind::QuadIsFirst) {
		return _builder.emitTyped(spirv::OpIEqual, _boolType, { firstActiveLane(), quadLane });
	}

	if (function.kind == SimdKind::Ballot || (function.kind == SimdKind::ActiveMask && !function.quad)) {
		// A bit per active thread whose argument holds, in the 64-bit mask Apple's simd_vote converts to.
		const Id predicate = function.kind == SimdKind::ActiveMask ? trueConstant()
			: emitCondition(*expression.arguments[0]);
		_types.requireCapability(spirv::Capability::GroupNonUniformBallot);
		_types.requireCapability(spirv::Capability::Int64);
		const Id words = _types.vector(ScalarKind::UInt, 4);
		const Id ballot = _builder.emitTyped(spirv::OpGroupNonUniformBallot, words, { scope, predicate });
		const auto word = [&](uint32_t index) {
			const Id part = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { ballot, index });
			return _builder.emitTyped(spirv::OpUConvert, ulongType, { part });
		};
		const Id high = _builder.emitTyped(spirv::OpShiftLeftLogical, ulongType,
			{ word(1), _builder.emitDeclTyped(spirv::OpConstant, ulongType, { 32u, 0u }) });
		return _builder.emitTyped(spirv::OpBitwiseOr, ulongType, { word(0), high });
	}

	const Id value = emitNonComponent(*expression.arguments[0], name);
	const Id type = _builder.typeOf(value);
	const Id component = _types.vectorWidth(type) > 1 ? _types.componentOf(type) : type;
	const uint32_t bits = _types.bitWidth(type);
	// Scalars and vectors of integers and floats, never a bool: the quad functions up to 64-bit integers (MSL 6.10.3),
	// the simdgroup ones up to 32 bits (6.10.2).
	const bool quadCall = name.rfind("quad_", 0) == 0;
	const bool wide = bits == 64 && quadCall && !_types.isFloat(type);
	if (_types.matrixInfo(type) || _types.isBool(component) || (bits != 8 && bits != 16 && bits != 32 && !wide)) {
		throw CompileError(name + " takes a scalar or a vector of an " + (quadCall ? "8, 16, 32 or 64" : "8, 16 or 32")
			+ "-bit integer or " + (quadCall ? "an 8, 16 or 32-bit " : "") + "floating-point type, which this argument is not");
	}
	// The value of the source lane. A 64-bit operand of a group instruction needs the shaderSubgroupExtendedTypes
	// device feature, so it travels as two 32-bit halves, which need nothing.
	const auto shuffle = [&](Id data, Id source) {
		_types.requireCapability(spirv::Capability::GroupNonUniformShuffle);
		const auto lanes = [&](Id resultType, Id operand) {
			return _builder.emitTyped(spirv::OpGroupNonUniformShuffle, resultType, { scope, operand, source });
		};
		if (!wide) {
			return lanes(type, data);
		}
		const uint32_t width = _types.vectorWidth(type);
		const Id ulongs = width > 1 ? _types.vector(ScalarKind::ULong, width) : ulongType;
		const Id uints = width > 1 ? _types.vector(ScalarKind::UInt, width) : _uintType;
		Id half = constantU32(32);
		if (width > 1) {
			half = _builder.emitDeclTyped(spirv::OpConstantComposite, uints, std::vector<uint32_t>(width, half));
		}
		const Id whole = type == ulongs ? data : _builder.emitTyped(spirv::OpBitcast, ulongs, { data });
		const auto narrow = [&](Id value) { return _builder.emitTyped(spirv::OpUConvert, uints, { value }); };
		const auto widen = [&](Id value) { return _builder.emitTyped(spirv::OpUConvert, ulongs, { value }); };
		const Id low = lanes(uints, narrow(whole));
		const Id high = lanes(uints, narrow(_builder.emitTyped(spirv::OpShiftRightLogical, ulongs, { whole, half })));
		const Id joined = _builder.emitTyped(spirv::OpBitwiseOr, ulongs,
			{ widen(low), _builder.emitTyped(spirv::OpShiftLeftLogical, ulongs, { widen(high), half }) });
		return type == ulongs ? joined : _builder.emitTyped(spirv::OpBitcast, type, { joined });
	};

	if (function.kind == SimdKind::QuadBroadcastFirst) {
		return shuffle(value, uintOp(spirv::OpIAdd, quadBase, firstActiveLane()));
	}
	if (function.kind == SimdKind::QuadShuffle) {
		const Id operand = emitNonComponent(*expression.arguments[1], name);
		const Id other = uintOp(spirv::OpBitwiseAnd, convert(operand, _builder.typeOf(operand), _uintType), constantOf(3));
		return shuffle(value, uintOp(spirv::OpIAdd, quadBase, other));
	}
	// A value chosen by one condition for the thread, whatever the width of the vector.
	const auto pick = [&](Id condition, Id yes, Id no) {
		const Id valueType = _builder.typeOf(yes);
		if (_types.vectorWidth(valueType) > 1) {
			const uint32_t width = _types.vectorWidth(valueType);
			condition = _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::Bool, width),
				std::vector<uint32_t>(width, condition));
		}
		return _builder.emitTyped(spirv::OpSelect, valueType, { condition, yes, no });
	};
	if (function.kind == SimdKind::LaneShift) {
		// Within a group of M lanes (the quad, the simdgroup, or the modulo), the source lane is this lane
		// plus or minus delta, wrapped inside the group. Where the sum or difference falls outside the
		// group, the thread keeps its own value, takes the wrapped lane (rotate), or takes the wrapped lane
		// of the filling operand. M is a power of two, which Apple requires of a modulo.
		Id width = InvalidId;
		if (modulo) {
			const Id given = emitNonComponent(*expression.arguments[3], name);
			// The parameter is a ushort: a wider argument is truncated to it.
			width = convert(given, _builder.typeOf(given), _uintType);
			if (const auto constant = checkModulo(*expression.arguments[3], name, function.quad)) {
				width = constantOf(*constant);
			} else if (_types.bitWidth(_builder.typeOf(given)) > 16) {
				width = uintOp(spirv::OpBitwiseAnd, width, constantOf(0xFFFF));
			}
		} else if (function.quad) {
			width = constantOf(4);
		} else {
			width = _builder.emitTyped(spirv::OpLoad, _uintType, { subgroupBuiltin(spirv::BuiltIn::SubgroupSize) });
		}
		const Id mask = uintOp(spirv::OpISub, width, constantOf(1));
		const Id inGroup = uintOp(spirv::OpBitwiseAnd, lane, mask);
		const Id base = uintOp(spirv::OpISub, lane, inGroup);
		const Expression& deltaArgument = *expression.arguments[fill ? 2 : 1];
		const Id deltaValue = emitNonComponent(deltaArgument, name);
		const Id delta = convert(deltaValue, _builder.typeOf(deltaValue), _uintType);
		const bool down = function.op == SimdOperator::Down;
		const Id moved = down ? uintOp(spirv::OpIAdd, inGroup, delta) : uintOp(spirv::OpISub, inGroup, delta);
		const Id source = uintOp(spirv::OpIAdd, base, uintOp(spirv::OpBitwiseAnd, moved, mask));
		const Id inRange = down ? _builder.emitTyped(spirv::OpULessThan, _boolType, { moved, width })
			: _builder.emitTyped(spirv::OpULessThanEqual, _boolType, { delta, inGroup });
		const Id shuffled = shuffle(value, source);
		if (function.edge == ShiftEdge::Wrap) {
			return shuffled;
		}
		if (function.edge == ShiftEdge::Keep) {
			return pick(inRange, shuffled, value);
		}
		const Id filling = emitNonComponent(*expression.arguments[1], name);
		if (_builder.typeOf(filling) != type) {
			throw CompileError(name + " takes a filling operand of the same type as the data");
		}
		return pick(inRange, shuffled, shuffle(filling, source));
	}
	// A 64-bit reduction is combined here like a scan: a group arithmetic instruction cannot be split into halves.
	const bool reduces = function.kind == SimdKind::QuadReduce && wide;
	if (function.kind == SimdKind::QuadScan || reduces) {
		// The combination, in lane order, of the values of the active lanes of the quad up to this one (before
		// it, for the exclusive form; all of them for a reduction): each lane's value is shuffled in and used only
		// if its lane is active.
		const bool floating = _types.isFloat(type);
		const bool product = function.op == SimdOperator::Product;
		const bool isSigned = _types.isSignedInt(type);
		uint16_t combine = 0;
		switch (function.op) {
			case SimdOperator::Sum: combine = floating ? spirv::OpFAdd : spirv::OpIAdd; break;
			case SimdOperator::Product: combine = floating ? spirv::OpFMul : spirv::OpIMul; break;
			// Core SPIR-V has no minimum: the comparison that picks the other operand.
			case SimdOperator::Min: combine = isSigned ? spirv::OpSLessThan : spirv::OpULessThan; break;
			case SimdOperator::Max: combine = isSigned ? spirv::OpSGreaterThan : spirv::OpUGreaterThan; break;
			case SimdOperator::And: combine = spirv::OpBitwiseAnd; break;
			case SimdOperator::Or: combine = spirv::OpBitwiseOr; break;
			case SimdOperator::Xor: combine = spirv::OpBitwiseXor; break;
			default: break;
		}
		// The operator's identity: 0 for a sum (-0.0 for a float one, which leaves a -0.0 term as it is, as Apple's
		// scan does), 1 for a product, the far end of the type's range for a minimum or maximum, all bits for and.
		uint64_t identityBits = product ? (!floating ? 1u : bits == 32 ? 0x3f800000u : 0x3c00u)
			: !floating ? 0u : bits == 32 ? 0x80000000u : 0x8000u;
		const uint64_t signBit = uint64_t(1) << 63;
		if (function.op == SimdOperator::And) {
			identityBits = ~uint64_t(0);
		} else if (function.op == SimdOperator::Min) {
			identityBits = isSigned ? signBit - 1 : ~uint64_t(0);
		} else if (function.op == SimdOperator::Max) {
			identityBits = isSigned ? signBit : 0;
		}
		std::vector<uint32_t> words = { uint32_t(identityBits) };
		if (wide) {
			words.push_back(uint32_t(identityBits >> 32));
		}
		Id identity = _builder.emitDeclTyped(spirv::OpConstant, component, words);
		if (_types.vectorWidth(type) > 1) {
			identity = _builder.emitDeclTyped(spirv::OpConstantComposite, type,
				std::vector<uint32_t>(_types.vectorWidth(type), identity));
		}
		const Id bools = _types.vectorWidth(type) > 1 ? _types.vector(ScalarKind::Bool, _types.vectorWidth(type))
			: _boolType;
		const auto combined = [&](Id running, Id next) {
			if (function.op == SimdOperator::Min || function.op == SimdOperator::Max) {
				const Id better = _builder.emitTyped(combine, bools, { next, running });
				return _builder.emitTyped(spirv::OpSelect, type, { better, next, running });
			}
			return _builder.emitTyped(combine, type, { running, next });
		};
		const Id active = quadVotes(trueConstant());
		const bool inclusive = function.groupOperation == kInclusiveScan;
		Id running = identity;
		for (uint32_t other = 0; other < 4; ++other) {
			const Id contribution = shuffle(value, uintOp(spirv::OpIAdd, quadBase, constantOf(other)));
			Id included = _builder.emitTyped(spirv::OpINotEqual, _boolType,
				{ uintOp(spirv::OpBitwiseAnd, active, constantOf(1u << other)), constantOf(0) });
			if (!reduces) {
				const Id before = _builder.emitTyped(inclusive ? spirv::OpUGreaterThanEqual : spirv::OpUGreaterThan,
					_boolType, { quadLane, constantOf(other) });
				included = _builder.emitTyped(spirv::OpLogicalAnd, _boolType, { before, included });
			}
			running = pick(included, combined(running, contribution), running);
		}
		return running;
	}
	if (function.kind == SimdKind::QuadBroadcast || function.kind == SimdKind::QuadSwap) {
		// SPIR-V takes the quad lane and the swap direction as constants, so only a literal is lowered.
		// ushort(1), the spelling Apple's own overloads invite, is a literal in a cast.
		const Expression* laneExpression = expression.arguments[1].get();
		while (laneExpression->kind == ExpressionKind::Construct && laneExpression->constructType
			&& laneExpression->constructType->vectorWidth == 0 && laneExpression->arguments.size() == 1) {
			laneExpression = laneExpression->arguments[0].get();
		}
		int32_t literal = 0;
		const bool isLiteral = literalInteger(*laneExpression, literal);
		if (isLiteral && (literal < 0 || literal > 3)) {
			throw CompileError(name + " takes a lane from 0 to 3 as its second argument, and this one is " + std::to_string(literal));
		}
		if (!isLiteral || wide) {
			// Any other lane or mask is a shuffle inside the quad, and so is a 64-bit value, which travels in halves.
			const Id operand = emitNonComponent(*expression.arguments[1], name);
			const Id other = uintOp(spirv::OpBitwiseAnd, convert(operand, _builder.typeOf(operand), _uintType), constantOf(3));
			const Id source = function.kind == SimdKind::QuadBroadcast ? other
				: uintOp(spirv::OpBitwiseXor, quadLane, other);
			return shuffle(value, uintOp(spirv::OpIAdd, quadBase, source));
		}
		const int32_t quadIndex = literal;
		_types.requireCapability(spirv::Capability::GroupNonUniformQuad);
		if (function.kind == SimdKind::QuadBroadcast) {
			return _builder.emitTyped(spirv::OpGroupNonUniformQuadBroadcast, type,
				{ scope, value, constantU32(static_cast<uint32_t>(quadIndex)) });
		}
		// Swapping with the lane whose index is this one xor 1, 2 or 3 is the horizontal, vertical or diagonal swap.
		return quadIndex == 0 ? value : _builder.emitTyped(spirv::OpGroupNonUniformQuadSwap, type,
			{ scope, value, constantU32(static_cast<uint32_t>(quadIndex - 1)) });
	}
	if (function.kind == SimdKind::Shuffle) {
		// The lane, delta or mask is any value that converts to ushort, and differs per thread.
		const Id operand = emitNonComponent(*expression.arguments[1], name);
		const Id index = convert(operand, _builder.typeOf(operand), _uintType);
		const bool relative = function.op == SimdOperator::Up || function.op == SimdOperator::Down;
		_types.requireCapability(relative ? spirv::Capability::GroupNonUniformShuffleRelative
			: spirv::Capability::GroupNonUniformShuffle);
		const uint16_t opcode = function.op == SimdOperator::Direct ? spirv::OpGroupNonUniformShuffle
			: function.op == SimdOperator::Up ? spirv::OpGroupNonUniformShuffleUp
			: function.op == SimdOperator::Down ? spirv::OpGroupNonUniformShuffleDown
			: spirv::OpGroupNonUniformShuffleXor;
		return _builder.emitTyped(opcode, type, { scope, value, index });
	}
	if (function.kind == SimdKind::Broadcast) {
		_types.requireCapability(spirv::Capability::GroupNonUniformBallot);
		// The lane is any value that converts to ushort, and has to be the same in every active thread.
		const Id lane = emitNonComponent(*expression.arguments[1], name);
		return _builder.emitTyped(spirv::OpGroupNonUniformBroadcast, type,
			{ scope, value, convert(lane, _builder.typeOf(lane), _uintType) });
	}
	if (function.kind == SimdKind::BroadcastFirst) {
		_types.requireCapability(spirv::Capability::GroupNonUniformBallot);
		return _builder.emitTyped(spirv::OpGroupNonUniformBroadcastFirst, type, { scope, value });
	}

	const bool isFloat = _types.isFloat(type);
	const bool isSigned = _types.isSignedInt(type);
	uint16_t opcode = 0;
	switch (function.op) {
		case SimdOperator::Sum: opcode = isFloat ? spirv::OpGroupNonUniformFAdd : spirv::OpGroupNonUniformIAdd; break;
		case SimdOperator::Product: opcode = isFloat ? spirv::OpGroupNonUniformFMul : spirv::OpGroupNonUniformIMul; break;
		case SimdOperator::Min:
			opcode = isFloat ? spirv::OpGroupNonUniformFMin
				: isSigned ? spirv::OpGroupNonUniformSMin : spirv::OpGroupNonUniformUMin;
			break;
		case SimdOperator::Max:
			opcode = isFloat ? spirv::OpGroupNonUniformFMax
				: isSigned ? spirv::OpGroupNonUniformSMax : spirv::OpGroupNonUniformUMax;
			break;
		case SimdOperator::And:
		case SimdOperator::Or:
		case SimdOperator::Xor:
			if (isFloat) {
				throw CompileError(name + " takes an integer type; Apple declares no float overload");
			}
			opcode = function.op == SimdOperator::And ? spirv::OpGroupNonUniformBitwiseAnd
				: function.op == SimdOperator::Or ? spirv::OpGroupNonUniformBitwiseOr
				: spirv::OpGroupNonUniformBitwiseXor;
			break;
	}
	if (function.kind == SimdKind::QuadReduce) {
		// A clustered reduction over clusters of four, which are the quads.
		_types.requireCapability(spirv::Capability::GroupNonUniformClustered);
		return _builder.emitTyped(opcode, type, { scope, 3u, value, constantOf(4) });
	}
	_types.requireCapability(spirv::Capability::GroupNonUniformArithmetic);
	return _builder.emitTyped(opcode, type, { scope, function.groupOperation, value });
}

// A constant modulo, converted to the ushort it is passed as, has to be one the specification lists (MSL 6.10.2,
// 6.10.3): that value. Empty for one held at run time, which cannot be checked here.
std::optional<uint32_t> Emitter::checkModulo(const Expression& argument, const std::string& function, bool quad) {
	if (!canFoldExpression(argument)) {
		return std::nullopt;
	}
	const FoldedConstant constant = foldExpression(argument);
	const bool isBool = constant.scalar == ScalarKind::Bool;
	const bool isFloat = !isBool && isFloatKind(constant.scalar);
	// A float outside ushort's range has no conversion, and stays 0, which is refused.
	const uint32_t m = isBool ? (constant.boolean ? 1 : 0)
		: !isFloat ? static_cast<uint32_t>(constant.integer & 0xFFFF)
		: constant.number >= 0 && constant.number < 65536 ? static_cast<uint32_t>(constant.number) : 0;
	if (m != 2 && m != 4 && (quad || (m != 8 && m != 16 && m != 32))) {
		const std::string given = isBool ? (constant.boolean ? "true" : "false")
			: isFloat ? std::to_string(constant.number) : integerText(constant);
		throw CompileError(function + " takes a modulo of " + (quad ? "2 or 4" : "2, 4, 8, 16 or 32")
			+ ", and this one is " + given);
	}
	return m;
}

// A subgroup builtin's Input variable, for the functions that read a lane's index or the subgroup's size. A helper
// is emitted once per stage, so there is one per stage and builtin, shared with the entry points' own attribute
// parameters. A template or other function may first read it after OpEntryPoint is written, so the reads are noted
// and appendSubgroupBuiltins adds the variables to each interface afterwards.
Id Emitter::subgroupBuiltin(spirv::BuiltInValue builtin) {
	if (builtin != spirv::BuiltIn::LocalInvocationIndex) {
		_types.requireCapability(spirv::Capability::GroupNonUniform);
	}
	_builtinReads[{ _entryPoint->stage, _helper ? _helper : _entryPoint }].insert(static_cast<uint32_t>(builtin));
	Id& variable = _subgroupBuiltins[{ _entryPoint->stage, static_cast<uint32_t>(builtin) }];
	if (variable == InvalidId) {
		const spirv::Section section = _builder.section();
		_builder.setSection(spirv::Section::TypesGlobals);
		variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Input, _uintType),
			{ static_cast<uint32_t>(spirv::StorageClass::Input) });
		_builder.setSection(spirv::Section::Annotations);
		_builder.emit(spirv::OpDecorate, { variable, static_cast<uint32_t>(spirv::Decoration::BuiltIn),
			static_cast<uint32_t>(builtin) });
		if (_entryPoint->stage == Stage::Fragment) {
			_builder.emit(spirv::OpDecorate, { variable, static_cast<uint32_t>(spirv::Decoration::Flat) });
		}
		_builder.setSection(section);
	}
	return variable;
}

// The builtins that the entry point or a function it reaches reads, added to its interface.
void Emitter::appendSubgroupBuiltins() {
	// In id order: the functions are a set of pointers, whose order changes from run to run.
	std::set<Id> read;
	for (const FunctionDecl* function: reachedFunctions()) {
		for (uint32_t builtin: _builtinReads[{ _entryPoint->stage, function }]) {
			read.insert(_subgroupBuiltins.at({ _entryPoint->stage, builtin }));
		}
	}
	for (Id variable: read) {
		if (std::find(_interface.begin(), _interface.end(), variable) == _interface.end()) {
			_builder.appendEntryPointInterface(_entryPointId, variable);
		}
	}
}

// SPIR-V 1.5, which mslc emits, has demotion and the helper query from an extension.
void Emitter::requireDemoteToHelper() {
	_types.requireCapability(spirv::Capability::DemoteToHelperInvocation);
	if (!_demoteExtensionDeclared) {
		std::vector<uint32_t> extension;
		spirv::Builder::appendString(extension, "SPV_EXT_demote_to_helper_invocation");
		_builder.emit(spirv::OpExtension, extension);
		_demoteExtensionDeclared = true;
	}
}

} // namespace mslc
