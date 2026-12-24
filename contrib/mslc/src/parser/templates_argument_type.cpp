#include "parser/internal.h"

namespace mslc {

// Operators are typed only where C++ needs no promotion or conversion: both operands of one of these types.
// Anything else is refused, so that the rules for it live in sema alone.
std::optional<Type> Parser::argumentType(const Expression& expression) const {
	const auto scalar = [](ScalarKind kind) {
		Type type;
		type.scalar = kind;
		return type;
	};
	const auto isOperand = [](const std::optional<Type>& type) {
		return type && !type->isPointer && !type->arrayLength && !type->isMatrix() && type->namedType.empty()
			&& type->enumName.empty() && type->resource == ResourceKind::None && !type->isAtomic && !type->isPacked
			&& (type->scalar == ScalarKind::Int || type->scalar == ScalarKind::UInt || type->scalar == ScalarKind::Long
				|| type->scalar == ScalarKind::ULong || type->scalar == ScalarKind::Float
				|| type->scalar == ScalarKind::Half);
	};
	// An operator's result: unqualified.
	const auto value = [](const Type& type) {
		Type result;
		result.scalar = type.scalar;
		result.vectorWidth = type.vectorWidth;
		return result;
	};

	switch (expression.kind) {
	case ExpressionKind::IntLiteral:
		if (!expression.enumName.empty()) {
			return std::nullopt;
		}
		return scalar(expression.isSizeof ? ScalarKind::ULong : expression.intKind);
	case ExpressionKind::Sizeof:
		return scalar(ScalarKind::ULong);
	case ExpressionKind::FloatLiteral:
		return scalar(expression.floatIsHalf ? ScalarKind::Half : ScalarKind::Float);
	case ExpressionKind::BoolLiteral:
		return scalar(ScalarKind::Bool);
	case ExpressionKind::Construct:
	case ExpressionKind::InitList:
		return expression.constructType;
	case ExpressionKind::Comma:
		return argumentType(*expression.right);
	case ExpressionKind::Identifier:
	case ExpressionKind::Index:
	case ExpressionKind::Member:
		// The parameter of a function template's instance has the instance's type here.
		return declaredPartType(expression, true);
	case ExpressionKind::Call: {
		// A constructor's call makes its struct; no other call is typed here.
		for (const auto& [name, info]: _constructors) {
			if (!info.hasTemplate && expression.left && expression.left->kind == ExpressionKind::Identifier
				&& info.helper == expression.left->name) {
				Type type;
				type.namedType = name;
				return type;
			}
		}
		return std::nullopt;
	}
	case ExpressionKind::Conditional: {
		if (expression.arguments.size() != 2) {
			return std::nullopt;
		}
		const std::optional<Type> a = argumentType(*expression.arguments[0]);
		const std::optional<Type> b = argumentType(*expression.arguments[1]);
		return a && b && typeName(*a) == typeName(*b) ? a : std::nullopt;
	}
	case ExpressionKind::Unary: {
		const std::optional<Type> operand = argumentType(*expression.left);
		const UnaryOperator op = expression.unaryOperator;
		if (!isOperand(operand) || op == UnaryOperator::AddressOf) {
			return std::nullopt;
		}
		if (op == UnaryOperator::Not) {
			return operand->vectorWidth ? std::nullopt : std::optional<Type>(scalar(ScalarKind::Bool));
		}
		return value(*operand);
	}
	case ExpressionKind::Binary: {
		const std::optional<Type> a = argumentType(*expression.left);
		const std::optional<Type> b = argumentType(*expression.right);
		if (!isOperand(a) || !isOperand(b) || a->scalar != b->scalar || a->vectorWidth != b->vectorWidth) {
			return std::nullopt;
		}
		switch (expression.binaryOperator) {
		case BinaryOperator::Add:
		case BinaryOperator::Subtract:
		case BinaryOperator::Multiply:
		case BinaryOperator::Divide:
		case BinaryOperator::Modulo:
		case BinaryOperator::BitAnd:
		case BinaryOperator::BitOr:
		case BinaryOperator::BitXor:
			return value(*a);
		case BinaryOperator::Less:
		case BinaryOperator::LessEqual:
		case BinaryOperator::Greater:
		case BinaryOperator::GreaterEqual:
		case BinaryOperator::Equal:
		case BinaryOperator::NotEqual:
			return a->vectorWidth ? std::nullopt : std::optional<Type>(scalar(ScalarKind::Bool));
		default:
			return std::nullopt;
		}
	}
	default:
		return std::nullopt;
	}
}

} // namespace mslc
