#include "parser/constexpr_eval.h"

namespace mslc {

Parser::ScalarValue Parser::ConstexprEvaluator::run(const Expression& expression) {
	ScalarValue value = eval(expression);
	if (value.kind == ScalarKind::Void) {
		throw notConstant("a void value is not a constant");
	}
	return value;
}

Parser::ScalarValue Parser::ConstexprEvaluator::implicit(const ScalarValue& value, ScalarKind to, const std::string& enumName) const {
	if (value.enumName != enumName && (!enumName.empty() || scopedEnum(value.enumName))) {
		throw notConstant("a value is converted to or from an enum without a cast");
	}
	ScalarValue converted = convert(value, to);
	converted.enumName = enumName;
	return converted;
}

Parser::ScalarValue Parser::ConstexprEvaluator::initial(const Expression& initializer, ScalarKind kind, const std::string& enumName) {
	const Expression* expression = &initializer;
	bool braced = false;
	while (expression->kind == ExpressionKind::InitList && !expression->constructType) {
		if (expression->elements.empty()) {
			return {kind, 0, 0.0, enumName};
		}
		if (expression->elements.size() != 1 || !expression->elements.front().fieldName.empty()) {
			throw unsupported("a braced list of several values is not evaluated");
		}
		braced = true;
		expression = expression->elements.front().value.get();
	}
	const ScalarValue value = eval(*expression);
	if (braced) {
		const FoldedConstant constant = folded(value);
		try {
			requireNotNarrowing(constant, kind);
		} catch (const CompileError& error) {
			throw notConstant(error.what());
		}
	}
	return implicit(value, kind, enumName);
}

Parser::ScalarValue Parser::ConstexprEvaluator::named(NamedConstant& constant) {
	if (!constant.value) {
		const Guard guard(*this);
		Frame frame{{{}}, SIZE_MAX};
		for (const auto& [name, other]: constant.locals) {
			Local& local = frame.scopes.front()[name];
			local.constant = other;
			local.outside = !other;
			if (other) {
				local.kind = other->kind;
				local.enumName = other->enumName;
			}
		}
		// An EvalError ends the evaluation; kindOf, which goes on after one, drops the frame.
		frames.push_back(std::move(frame));
		constant.value = constant.isAuto ? run(*constant.initializer)
			: initial(*constant.initializer, constant.kind, constant.enumName);
		frames.pop_back();
	}
	return *constant.value;
}

std::optional<Parser::ScalarValue> Parser::ConstexprEvaluator::kindOf(const Expression& expression) {
	const Guard guard(*this);
	const auto of = [](ScalarKind kind, const std::string& enumName = {}) {
		return std::optional(ScalarValue{kind, 0, 0.0, enumName});
	};
	switch (expression.kind) {
		case ExpressionKind::IntLiteral:
			return of(expression.isSizeof ? ScalarKind::ULong : expression.intKind, expression.enumName);
		case ExpressionKind::FloatLiteral: return of(expression.floatIsHalf ? ScalarKind::Half : ScalarKind::Float);
		case ExpressionKind::BoolLiteral: return of(ScalarKind::Bool);
		case ExpressionKind::Identifier: {
			const Local* local = findLocal(expression);
			if (local && (!local->constant || !local->constant->isAuto)) {
				return of(local->kind, local->enumName);
			}
			const size_t depth = frames.size();
			try {
				return local ? named(*std::shared_ptr(local->constant)) : global(expression);
			} catch (const EvalError&) {
				frames.resize(depth);
				return std::nullopt;
			}
		}
		case ExpressionKind::Assign: return kindOf(*expression.left);
		case ExpressionKind::Comma: return kindOf(*expression.right);
		case ExpressionKind::Unary: {
			if (expression.unaryOperator == UnaryOperator::Not) {
				return of(ScalarKind::Bool);
			}
			const auto operand = kindOf(*expression.left);
			const bool step = expression.unaryOperator != UnaryOperator::Negate
				&& expression.unaryOperator != UnaryOperator::Plus && expression.unaryOperator != UnaryOperator::BitNot;
			return !operand || step || isFloatKind(operand->kind) ? operand
				: of(operand->kind == ScalarKind::Bool ? ScalarKind::Int : promotedKind(operand->kind));
		}
		case ExpressionKind::Binary: {
			const BinaryOperator op = expression.binaryOperator;
			if (isComparisonOperator(op) || op == BinaryOperator::LogicalAnd || op == BinaryOperator::LogicalOr) {
				return of(ScalarKind::Bool);
			}
			const auto left = kindOf(*expression.left);
			const auto right = op == BinaryOperator::ShiftLeft || op == BinaryOperator::ShiftRight
				? left : kindOf(*expression.right);
			return left && right ? of(arithmeticKind(left->kind, right->kind)) : std::nullopt;
		}
		case ExpressionKind::Conditional: {
			const auto first = kindOf(*expression.arguments[0]);
			const auto second = kindOf(*expression.arguments[1]);
			if (!first || !second) {
				return std::nullopt;
			}
			return first->kind == second->kind && first->enumName == second->enumName
				? first : of(arithmeticKind(first->kind, second->kind));
		}
		case ExpressionKind::Construct:
		case ExpressionKind::InitList:
			return expression.constructType && isScalarValueType(*expression.constructType)
				? of(expression.constructType->scalar, expression.constructType->enumName) : std::nullopt;
		case ExpressionKind::Index:
			if (const ConstantIntArray* array = findArray(expression)) {
				return of(array->kind);
			}
			return std::nullopt;
		case ExpressionKind::Call: {
			std::vector<ScalarValue> arguments;
			for (const ExpressionPtr& argument: expression.arguments) {
				const auto type = kindOf(*argument);
				if (!type) {
					return std::nullopt;
				}
				arguments.push_back(*type);
			}
			try {
				const Type& type = resolve(expression, arguments).definition->returnType;
				return isScalarValueType(type) && !type.isAuto ? of(type.scalar, type.enumName) : std::nullopt;
			} catch (const EvalError&) {
				return std::nullopt;
			}
		}
		default: return std::nullopt;
	}
}

Parser::ScalarValue Parser::ConstexprEvaluator::binary(BinaryOperator op, const ScalarValue& left, const ScalarValue& right) const {
	if ((scopedEnum(left.enumName) || scopedEnum(right.enumName))
		&& !(isComparisonOperator(op) && left.enumName == right.enumName)) {
		throw notConstant("an operator takes a value of a scoped enum without a cast");
	}
	const FoldedConstant l = folded(left);
	const FoldedConstant r = folded(right);
	const char* domain = op == BinaryOperator::ShiftLeft || op == BinaryOperator::ShiftRight
		? "a shift out of range"
		: (op == BinaryOperator::Divide || op == BinaryOperator::Modulo) && !truth(right) ? "division by zero"
		: "signed overflow, or a result that is not a number";
	return fold(domain, [&](bool& error) { return foldScalarBinary(op, l, r, error); });
}

Parser::ConstexprEvaluator::Local* Parser::ConstexprEvaluator::findLocal(const Expression& identifier) {
	if (frames.empty() || identifier.fileScope) {
		return nullptr;
	}
	auto& scopes = frames.back().scopes;
	for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
		const auto found = scope->find(identifier.name);
		if (found != scope->end()) {
			return &found->second;
		}
	}
	return nullptr;
}

Parser::ScalarValue Parser::ConstexprEvaluator::global(const Expression& identifier) {
	const std::string& name = identifier.name;
	// The value the parser folded without this evaluator comes first; only an enum's keeps no tag there.
	const auto known = [&](const auto& values, const auto& constants) -> std::optional<ScalarValue> {
		const auto value = values.find(name);
		const bool isEnum = value != values.end() && !value->second->enumName.empty();
		if (const auto constant = constants.find(name); !isEnum && constant != constants.end()) {
			return ScalarValue{constant->second.kind, static_cast<uint64_t>(constant->second.value), 0.0, {}};
		}
		return value == values.end() ? std::nullopt : std::optional(named(*std::shared_ptr(value->second)));
	};
	if (frames.empty() && !identifier.fileScope) {
		for (auto block = parser._blocks.rbegin(); block != parser._blocks.rend(); ++block) {
			if (!block->names.count(name)) {
				continue;
			}
			if (const auto value = known(block->values, block->constants)) {
				return *value;
			}
			// A constexpr or non-scalar local is a constant that only is not kept here.
			const auto type = block->objectTypes.find(name);
			if (type != block->objectTypes.end() && (type->second.isConstexpr || !isScalarValueType(type->second))) {
				throw unsupported("the value of \"" + name + "\" is not evaluated");
			}
			throw notConstant("\"" + name + "\" is read, which is not a constant");
		}
	}
	if (const auto value = known(parser._constantValues, parser._constantInts)) {
		return *value;
	}
	const auto declared = parser._declared.find(name);
	if (declared != parser._declared.end() && declared->second == "variable") {
		for (const VariableDeclaration& other: parser._unit.globals) {
			if (other.name == name && other.functionConstantIndex) {
				throw notConstant("\"" + name + "\" is a function constant, whose value is given at pipeline creation");
			}
		}
		throw unsupported("the value of \"" + name + "\" is not evaluated");
	}
	throw notConstant("\"" + name + "\" is read, which is not a constant declared before this");
}

const ConstantIntArray* Parser::ConstexprEvaluator::findArray(const Expression& element) {
	if (element.isDereference || !element.left || element.left->kind != ExpressionKind::Identifier
		|| element.arguments.size() != 1 || findLocal(*element.left)) {
		return nullptr;
	}
	const std::string& name = element.left->name;
	if (frames.empty() && !element.left->fileScope) {
		for (auto block = parser._blocks.rbegin(); block != parser._blocks.rend(); ++block) {
			if (block->names.count(name)) {
				const auto array = block->constantArrays.find(name);
				return array == block->constantArrays.end() ? nullptr : &array->second;
			}
		}
	}
	const auto array = parser._constantIntArrays.find(name);
	return array == parser._constantIntArrays.end() ? nullptr : &array->second;
}

Parser::ScalarValue Parser::ConstexprEvaluator::eval(const Expression& expression) {
	const Guard guard(*this);
	if (expression.constantValue) {
		return eval(*expression.constantValue);
	}
	switch (expression.kind) {
		case ExpressionKind::IntLiteral: {
			const ScalarKind kind = expression.isSizeof ? ScalarKind::ULong : expression.intKind;
			return {kind, normalizeInteger(kind, expression.intValue), 0.0, expression.enumName};
		}
		case ExpressionKind::FloatLiteral: {
			const ScalarKind kind = expression.floatIsHalf ? ScalarKind::Half : ScalarKind::Float;
			return {kind, 0, roundedToKind(kind, expression.floatValue), {}};
		}
		case ExpressionKind::BoolLiteral: return {ScalarKind::Bool, expression.boolValue, 0.0, {}};
		case ExpressionKind::Identifier:
			if (const Local* local = findLocal(expression)) {
				if (local->constant) {
					return named(*std::shared_ptr(local->constant));
				}
				if (!local->value) {
					throw notConstant("\"" + expression.name + (local->outside
						? "\" is read, which is not a constant" : "\" is read before it has a value"));
				}
				return *local->value;
			}
			return global(expression);
		case ExpressionKind::Unary: return unary(expression);
		case ExpressionKind::Binary: {
			const BinaryOperator op = expression.binaryOperator;
			const ScalarValue left = eval(*expression.left);
			if (op == BinaryOperator::LogicalAnd || op == BinaryOperator::LogicalOr) {
				const bool isAnd = op == BinaryOperator::LogicalAnd;
				const bool result = truth(left) != isAnd ? !isAnd : truth(eval(*expression.right));
				return {ScalarKind::Bool, result, 0.0, {}};
			}
			return binary(op, left, eval(*expression.right));
		}
		case ExpressionKind::Assign: {
			ScalarValue value = expression.right->kind == ExpressionKind::InitList
				? initialOfTarget(expression) : eval(*expression.right);
			Local& target = assigned(*expression.left);
			if (expression.compoundOperator) {
				value = binary(*expression.compoundOperator, eval(*expression.left), value);
			}
			return store(target, value);
		}
		case ExpressionKind::Comma:
			eval(*expression.left);
			return eval(*expression.right);
		case ExpressionKind::Conditional: {
			if (expression.arguments.size() != 2) {
				throw unsupported("this conditional is not evaluated");
			}
			const bool taken = truth(eval(*expression.left));
			ScalarValue value = eval(*expression.arguments[taken ? 0 : 1]);
			const auto other = kindOf(*expression.arguments[taken ? 1 : 0]);
			if (!other) {
				throw unsupported("the type of the arm not taken of a conditional is not known here");
			}
			if (value.kind == ScalarKind::Void || (other->kind == value.kind && other->enumName == value.enumName)) {
				return value;
			}
			return convert(value, arithmeticKind(value.kind, other->kind));
		}
		case ExpressionKind::Construct:
		case ExpressionKind::InitList: return construct(expression);
		case ExpressionKind::Index: {
			const ConstantIntArray* array = findArray(expression);
			if (!array) {
				throw unsupported("an element of this array is not evaluated");
			}
			const ScalarValue index = eval(*expression.arguments.front());
			if (isFloatKind(index.kind) || index.integer >= array->values.size()) {
				throw notConstant("an index is outside the array \"" + expression.left->name + "\"");
			}
			return {array->kind, static_cast<uint64_t>(array->values[index.integer]), 0.0, {}};
		}
		case ExpressionKind::Call: return call(expression);
		case ExpressionKind::Member: throw unsupported("a member or a vector component is not evaluated");
		case ExpressionKind::Sizeof: throw unsupported("the size of an expression is not evaluated");
		default: throw unsupported("this expression is not evaluated");
	}
}

Parser::ScalarValue Parser::ConstexprEvaluator::construct(const Expression& expression) {
	if (!expression.constructType || !isScalarValueType(*expression.constructType) || expression.isPointerCast) {
		throw unsupported("only a scalar is constructed in a constant");
	}
	const Type& type = *expression.constructType;
	const size_t count = expression.kind == ExpressionKind::InitList
		? expression.elements.size() : expression.arguments.size();
	if (count == 0) {
		return {type.scalar, 0, 0.0, type.enumName};
	}
	if (count != 1) {
		throw unsupported("only a scalar is constructed in a constant");
	}
	const ScalarValue operand = eval(expression.kind == ExpressionKind::InitList
		? *expression.elements.front().value : *expression.arguments.front());
	if (!type.enumName.empty() && isFloatKind(operand.kind)) {
		throw unsupported("a float converted to an enum is not evaluated in a function");
	}
	if (expression.kind == ExpressionKind::InitList) {
		const FoldedConstant constant = folded(operand);
		try {
			requireNotNarrowing(constant, type.scalar);
		} catch (const CompileError& error) {
			throw notConstant(error.what());
		}
	}
	ScalarValue value = convert(operand, type.scalar);
	value.enumName = type.enumName;
	return value;
}

Parser::ConstexprEvaluator::Local& Parser::ConstexprEvaluator::assigned(const Expression& target) {
	if (target.kind != ExpressionKind::Identifier) {
		throw unsupported("only a scalar local is assigned in a constant");
	}
	Local* local = findLocal(target);
	if (!local || local->outside || local->constant) {
		throw notConstant("\"" + target.name + "\" is assigned, which is not a local of the function");
	}
	if (local->isConst) {
		throw notConstant("\"" + target.name + "\" is assigned, which is const");
	}
	return *local;
}

Parser::ScalarValue Parser::ConstexprEvaluator::initialOfTarget(const Expression& assignment) {
	const Local& target = assigned(*assignment.left);
	return initial(*assignment.right, target.kind, target.enumName);
}

Parser::ScalarValue Parser::ConstexprEvaluator::store(Local& target, const ScalarValue& value) {
	target.value = implicit(value, target.kind, target.enumName);
	return *target.value;
}

Parser::ScalarValue Parser::ConstexprEvaluator::unary(const Expression& expression) {
	const UnaryOperator op = expression.unaryOperator;
	if (op == UnaryOperator::AddressOf) {
		throw unsupported("an address is not evaluated");
	}
	if (op == UnaryOperator::Negate || op == UnaryOperator::Plus || op == UnaryOperator::Not
		|| op == UnaryOperator::BitNot) {
		const ScalarValue operand = eval(*expression.left);
		if (scopedEnum(operand.enumName)) {
			throw notConstant("an operator takes a value of a scoped enum without a cast");
		}
		const FoldedConstant constant = folded(operand);
		return fold("signed overflow", [&](bool& error) { return foldScalarUnary(op, constant, error); });
	}
	Local& target = assigned(*expression.left);
	const ScalarValue old = eval(*expression.left);
	if (old.kind == ScalarKind::Bool || !target.enumName.empty()) {
		throw notConstant("++ and -- take no bool and no enum");
	}
	const bool increment = op == UnaryOperator::PreIncrement || op == UnaryOperator::PostIncrement;
	const ScalarValue next = store(target, binary(increment ? BinaryOperator::Add : BinaryOperator::Subtract,
		old, {ScalarKind::Int, 1, 0.0, {}}));
	return op == UnaryOperator::PreIncrement || op == UnaryOperator::PreDecrement ? next : old;
}

} // namespace mslc
