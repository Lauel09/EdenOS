#include "parser/internal.h"

#include <cmath>

namespace mslc {

namespace {

constexpr size_t kMostNodes = 4096;

size_t nodeCount(const Expression& expression) {
	size_t count = 1;
	for (const Expression* child: { expression.left.get(), expression.right.get() }) {
		count += child ? nodeCount(*child) : 0;
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		count += nodeCount(*argument);
	}
	for (const InitializerElement& element: expression.elements) {
		count += nodeCount(*element.value);
	}
	return count;
}

// An integer literal, or a negated int or long one, as the float it converts to.
std::optional<float> integerAsFloat(const Expression& expression) {
	if (expression.kind == ExpressionKind::IntLiteral && expression.enumName.empty()) {
		return static_cast<float>(expression.intValue);
	}
	if (expression.kind == ExpressionKind::Unary && expression.unaryOperator == UnaryOperator::Negate
		&& expression.left->kind == ExpressionKind::IntLiteral && expression.left->enumName.empty()
		&& (expression.left->intKind == ScalarKind::Int || expression.left->intKind == ScalarKind::Long)) {
		return -static_cast<float>(expression.left->intValue);
	}
	return std::nullopt;
}

// The value of a float expression made of literals by conversions and + - * /, in float arithmetic. Nothing for
// any other expression, an int one included: its operators are not these.
std::optional<float> foldFloat(const Expression& expression) {
	const auto converted = [](const Expression& operand) {
		const std::optional<float> number = foldFloat(operand);
		return number ? number : integerAsFloat(operand);
	};
	const bool toFloat = expression.constructType && expression.constructType->isScalar()
		&& expression.constructType->scalar == ScalarKind::Float && !expression.constructType->isPointer;
	switch (expression.kind) {
	case ExpressionKind::FloatLiteral:
		return expression.floatIsHalf ? std::nullopt : std::optional(static_cast<float>(expression.floatValue));
	case ExpressionKind::Construct:
		return toFloat && expression.arguments.size() == 1 ? converted(*expression.arguments[0]) : std::nullopt;
	case ExpressionKind::InitList:
		return toFloat && expression.elements.size() == 1 && expression.elements[0].fieldName.empty()
			? converted(*expression.elements[0].value) : std::nullopt;
	case ExpressionKind::Unary: {
		const std::optional<float> operand = foldFloat(*expression.left);
		return operand && expression.unaryOperator == UnaryOperator::Negate ? std::optional(-*operand) : std::nullopt;
	}
	case ExpressionKind::Binary: {
		std::optional<float> a = foldFloat(*expression.left);
		std::optional<float> b = foldFloat(*expression.right);
		if (!a && !b) {
			return std::nullopt;
		}
		a = a ? a : integerAsFloat(*expression.left);
		b = b ? b : integerAsFloat(*expression.right);
		if (!a || !b) {
			return std::nullopt;
		}
		switch (expression.binaryOperator) {
		case BinaryOperator::Add: return *a + *b;
		case BinaryOperator::Subtract: return *a - *b;
		case BinaryOperator::Multiply: return *a * *b;
		case BinaryOperator::Divide: return *a / *b;
		default: return std::nullopt;
		}
	}
	default:
		return std::nullopt;
	}
}

ExpressionPtr floatConstant(float number, size_t line) {
	auto literal = std::make_unique<Expression>();
	literal->kind = ExpressionKind::FloatLiteral;
	literal->line = line;
	literal->floatValue = std::fabs(number);
	if (!std::signbit(number)) {
		return literal;
	}
	auto negated = std::make_unique<Expression>();
	negated->kind = ExpressionKind::Unary;
	negated->line = line;
	negated->unaryOperator = UnaryOperator::Negate;
	negated->left = std::move(literal);
	negated->height = 2;
	return negated;
}

} // namespace

size_t Parser::variableTemplateDeclarator() const {
	int angles = 0;
	for (size_t i = 0;; ++i) {
		const TokenKind token = lookahead(i).kind;
		const std::string_view text = lookahead(i).text;
		if (token == TokenKind::EndOfFile || text == "operator") {
			return 0;
		}
		const bool attribute = (text == "__attribute__" || text == "alignas") && lookahead(i + 1).kind == TokenKind::LParen;
		if (attribute || token == TokenKind::LParen || token == TokenKind::LBracket) {
			// A "(" outside angle brackets opens a function's parameters; one inside them, an attribute's and a
			// bracketed list are skipped whole.
			if (!attribute && token == TokenKind::LParen && angles == 0) {
				return 0;
			}
			i += attribute ? 1 : 0;
			int depth = 0;
			for (;; ++i) {
				const TokenKind each = lookahead(i).kind;
				depth += each == TokenKind::LParen || each == TokenKind::LBracket ? 1
					: each == TokenKind::RParen || each == TokenKind::RBracket ? -1 : 0;
				if (depth == 0 || each == TokenKind::EndOfFile) {
					break;
				}
			}
			continue;
		}
		if (token == TokenKind::Less) {
			++angles;
		} else if (token == TokenKind::Greater && angles > 0) {
			--angles;
		} else if (token == TokenKind::ShiftRight && angles > 1) {
			angles -= 2;
		} else if (angles == 0 && (token == TokenKind::Assign || token == TokenKind::LBrace
			|| token == TokenKind::Semicolon)) {
			return i;
		}
	}
}

void Parser::parseVariableTemplate(ClassTemplate& declaration) {
	const size_t first = _position;
	const size_t declarator = variableTemplateDeclarator();
	const Token& named = lookahead(declarator - 1);
	if (named.kind == TokenKind::Greater || named.kind == TokenKind::ShiftRight) {
		throw CompileError("a specialization of a variable template is not lowered");
	}
	if (named.kind != TokenKind::Identifier) {
		throw CompileError("a variable template that is an array, or has an attribute after its name, is not lowered");
	}
	declaration.spelled = std::string(named.text);
	const std::string quoted = "the variable template \"" + declaration.spelled + "\"";
	if (lookahead(declarator).kind == TokenKind::Semicolon) {
		throw CompileError(quoted + " needs an initialiser; a declaration without one is not lowered");
	}
	bool constant = false;
	for (size_t i = 0; i < declarator; ++i) {
		constant = constant || lookahead(i).text == "constant";
	}
	if (!constant) {
		throw CompileError("only a constant can be declared at file scope, and " + quoted + " is not one");
	}
	while (!at(TokenKind::Semicolon)) {
		if (at(TokenKind::EndOfFile)) {
			throw CompileError("expected ';' after " + quoted);
		}
		if (at(TokenKind::LBrace)) {
			skipBalanced(TokenKind::LBrace, TokenKind::RBrace);
		} else if (at(TokenKind::LParen)) {
			skipBalanced(TokenKind::LParen, TokenKind::RParen);
		} else {
			advance();
		}
	}
	advance();
	declaration.tokens.assign(_tokens.begin() + first, _tokens.begin() + _position);
	declaration.tokens.emplace_back();
	declaration.name = qualify(declaration.spelled);
	describeClassTemplate(declaration);
	declareName(declaration.name, "variable template");
	const std::string name = declaration.name;
	_variableTemplates[name] = std::make_shared<const ClassTemplate>(std::move(declaration));
}

ExpressionPtr Parser::instantiateVariable(const ClassTemplate& declaration, std::vector<TemplateArgument> arguments) {
	const std::string quoted = "the variable template \"" + declaration.name + "\"";
	const size_t useLine = line();
	if (arguments.size() > declaration.parameters.size()) {
		throw ClassTemplateError(quoted + " takes " + std::to_string(declaration.parameters.size())
			+ " arguments, and " + std::to_string(arguments.size()) + " are given");
	}
	for (const TemplateArgument& argument: arguments) {
		if (argument.unbound || (argument.isType
			&& (isDeductionMarker(argument.type) || !argument.type.vectorWidthParam.empty()))) {
			throw DependentClassInstance("a use of " + quoted + " in a function template's signature that depends on "
				"its parameters is not lowered yet");
		}
	}
	completeTemplateArguments(declaration, quoted, arguments);
	const auto [spelled, instance] = instanceName(declaration, arguments);
	if (usingCount(declaration.namespacePath, declaration.mentioned, declaration.aliasTargets) != declaration.usingsBefore) {
		throw ClassTemplateError("a using declaration or directive is made after " + quoted + " in a scope it reads "
			"names from; write it above the template");
	}
	auto cached = _variableValues.find(instance);
	if (cached == _variableValues.end()) {
		std::shared_ptr<const Expression> value = readVariable(declaration, arguments, spelled, instance);
		// A use writes the value out, so one that doubles along a chain of templates has to be stopped.
		if (nodeCount(*value) > kMostNodes) {
			throw ClassTemplateError("the initialiser of \"" + instance + "\" written out, as each use of a variable "
				"template writes it, has more than " + std::to_string(kMostNodes) + " operations");
		}
		cached = _variableValues.emplace(instance, std::move(value)).first;
	}
	ExpressionPtr result = cloneExpression(*cached->second);
	result->line = useLine;
	keepFileScopeNames(*result);
	return result;
}

ExpressionPtr Parser::readVariable(const ClassTemplate& declaration, const std::vector<TemplateArgument>& arguments,
	const std::string& spelled, const std::string& instance) {
	const std::string quoted = "the variable template \"" + declaration.name + "\"";
	const size_t useLine = line();
	// An initialiser that names its own template, with no specialization to end it, would never end.
	if (_classDepth >= 64) {
		throw ClassTemplateError("the use of " + quoted + " nests deeper than 64 levels, at \"" + instance + "\"");
	}
	++_classDepth;
	const struct Leave {
		size_t& depth;
		~Leave() { --depth; }
	} leave { _classDepth };

	VariableDeclaration variable;
	try {
		const TemplateRead read(*this, declaration.tokens, declaration, declaration.parameters,
			declaration.parameters.size(), arguments);
		variable.type = parseType(true, false);
		const Type& type = variable.type;
		if (type.addressSpace != AddressSpace::Constant || type.isPointer || type.arrayLength || type.isAuto
			|| type.isAtomic || type.resource != ResourceKind::None || type.isMatrix() || !type.namedType.empty()
			|| !type.enumName.empty() || type.scalar == ScalarKind::Void) {
			throw CompileError("a variable template is lowered as a constant of a scalar or vector type, and this "
				"one has the type " + typeName(type));
		}
		if (kind() != TokenKind::Identifier || current().text != declaration.spelled) {
			throw CompileError("a declarator that is not \"type name = value\" is not lowered");
		}
		advance();
		if (!match(TokenKind::Assign) && !at(TokenKind::LBrace)) {
			throw CompileError("expected '=' or '{' after the name, found \"" + std::string(current().text) + "\"");
		}
		variable.name = instance;
		variable.initializer = parseInitializer();
		if (!at(TokenKind::Semicolon)) {
			throw CompileError("unexpected \"" + std::string(current().text) + "\" after the initialiser");
		}
		// An integer one is then a constant, as an ordinary constant of this initialiser is.
		recordConstant(variable, false);
	} catch (const SubstitutionFailure&) {
		throw;
	} catch (const DependentTrait&) {
		throw;
	} catch (const ClassTemplateError&) {
		throw;
	} catch (const CompileError& error) {
		throw ClassTemplateError("in " + quoted + " (declared at line " + std::to_string(declaration.line)
			+ "), used as \"" + spelled + "\": " + error.what());
	}

	auto result = std::make_unique<Expression>();
	result->line = useLine;
	const ScalarKind scalar = variable.type.scalar;
	if (const auto folded = _constantInts.find(instance); folded != _constantInts.end()) {
		const int64_t value = folded->second.value;
		if (scalar == ScalarKind::Bool) {
			result->kind = ExpressionKind::BoolLiteral;
			result->boolValue = value != 0;
			return result;
		}
		// A negated char or short literal would be an int, so those are converted below instead.
		if (value >= 0 || scalar == ScalarKind::Int || scalar == ScalarKind::Long) {
			result->kind = ExpressionKind::IntLiteral;
			result->intKind = scalar;
			result->intValue = value < 0 ? 0 - static_cast<uint64_t>(value) : static_cast<uint64_t>(value);
			if (value >= 0) {
				return result;
			}
			auto negated = std::make_unique<Expression>();
			negated->kind = ExpressionKind::Unary;
			negated->line = useLine;
			negated->unaryOperator = UnaryOperator::Negate;
			negated->left = std::move(result);
			measure(*negated);
			return negated;
		}
	}

	Type type = variable.type;
	type.isConst = false;
	type.isConstexpr = false;
	type.isVolatile = false;
	type.addressSpace = AddressSpace::None;
	if (variable.initializer->kind == ExpressionKind::InitList && !variable.initializer->constructType) {
		result = std::move(variable.initializer);
		result->constructType = type;
	} else {
		result->kind = ExpressionKind::Construct;
		result->constructType = type;
		result->arguments.push_back(std::move(variable.initializer));
		measure(*result);
	}
	// A float is kept as the number where it is one, which keeps a chain of them small.
	if (type.scalar == ScalarKind::Float && !type.vectorWidth) {
		if (const std::optional<float> number = foldFloat(*result); number && std::isfinite(*number)) {
			return floatConstant(*number, useLine);
		}
	}
	return result;
}

void Parser::keepFileScopeNames(Expression& expression) const {
	// Sema would pick among all the overloads the use can see, those declared after the template too.
	if (expression.kind == ExpressionKind::Call) {
		throw ClassTemplateError("a function call in the initialiser of a variable template is not lowered");
	}
	if (expression.kind == ExpressionKind::Identifier && isLocal(expression.name)) {
		expression.fileScope = true;
		expression.unqualifiedCall = false;
	}
	for (Expression* child: { expression.left.get(), expression.right.get() }) {
		if (child) {
			keepFileScopeNames(*child);
		}
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		keepFileScopeNames(*argument);
	}
	for (const InitializerElement& element: expression.elements) {
		keepFileScopeNames(*element.value);
	}
}

} // namespace mslc
