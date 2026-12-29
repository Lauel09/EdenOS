#include "parser/constexpr_eval.h"

namespace mslc {

std::vector<const FunctionDecl*> Parser::functionsNamed(const std::string& name) const {
	if (_carriedIndex.empty()) {
		for (const auto& helper: _carriedHelpers) {
			_carriedIndex[helper->name].push_back(helper.get());
		}
	}
	std::vector<const FunctionDecl*> found;
	if (const auto carried = _carriedIndex.find(name); carried != _carriedIndex.end()) {
		found = carried->second;
	}
	// A member function is renamed after it is added, so the index stops while a class is read.
	while (_classDepth == 0 && _indexedHelpers < _unit.helpers.size()) {
		_helperIndex[_unit.helpers[_indexedHelpers].name].push_back(_indexedHelpers);
		++_indexedHelpers;
	}
	if (const auto own = _helperIndex.find(name); own != _helperIndex.end()) {
		for (size_t i: own->second) {
			found.push_back(&_unit.helpers[i]);
		}
	}
	for (size_t i = _indexedHelpers; i < _unit.helpers.size(); ++i) {
		if (_unit.helpers[i].name == name) {
			found.push_back(&_unit.helpers[i]);
		}
	}
	return found;
}

bool Parser::declaresElsewhere(const std::string& name, const std::vector<std::string>& listed) const {
	const auto unqualified = [](const std::string& full) {
		const size_t colon = full.rfind("::");
		return colon == std::string::npos ? full : full.substr(colon + 2);
	};
	const std::string base = unqualified(name);
	const auto other = [&](const std::string& full) {
		return unqualified(full) == base && std::find(listed.begin(), listed.end(), full) == listed.end();
	};
	return std::any_of(_unit.helpers.begin(), _unit.helpers.end(), [&](const FunctionDecl& f) { return other(f.name); })
		|| std::any_of(_carriedHelpers.begin(), _carriedHelpers.end(), [&](const auto& f) { return other(f->name); })
		|| std::any_of(_unit.functionTemplates.begin(), _unit.functionTemplates.end(), other);
}

const Parser::NamedConstant* Parser::findNamed(const Expression& identifier) const {
	if (!identifier.fileScope) {
		for (auto block = _blocks.rbegin(); block != _blocks.rend(); ++block) {
			if (block->names.count(identifier.name)) {
				const auto found = block->values.find(identifier.name);
				return found == block->values.end() ? nullptr : found->second.get();
			}
		}
	}
	const auto found = _constantValues.find(identifier.name);
	return found == _constantValues.end() ? nullptr : found->second.get();
}

bool Parser::mentionsCall(const Expression& expression) const {
	// The operand of sizeof is not evaluated.
	if (expression.kind == ExpressionKind::Sizeof) {
		return false;
	}
	if (expression.kind == ExpressionKind::Identifier) {
		const NamedConstant* constant = findNamed(expression);
		return constant && constant->calls;
	}
	if (expression.kind == ExpressionKind::Call && expression.left
		&& expression.left->kind == ExpressionKind::Identifier) {
		const Expression& callee = *expression.left;
		const auto declares = [&](const std::string& name) {
			return _unit.functionTemplates.count(name) != 0 || !functionsNamed(name).empty();
		};
		if (declares(callee.name) || std::any_of(callee.overloadNames.begin(), callee.overloadNames.end(), declares)) {
			return true;
		}
	}
	// A callee name is a function, not a constant that is read.
	const bool named = expression.kind == ExpressionKind::Call && expression.left
		&& expression.left->kind == ExpressionKind::Identifier;
	const auto below = [&](const ExpressionPtr& child) { return child && mentionsCall(*child); };
	return (!named && below(expression.left)) || below(expression.right)
		|| std::any_of(expression.arguments.begin(), expression.arguments.end(), below)
		|| std::any_of(expression.elements.begin(), expression.elements.end(),
			[&](const InitializerElement& element) { return below(element.value); });
}

int64_t Parser::evaluateCall(const Expression& expression, bool attribute) const {
	ScalarValue value;
	try {
		value = ConstexprEvaluator(*this).run(expression);
	} catch (const EvalError& error) {
		// A plain CompileError: static_assert reads a subclass as something to act on.
		throw CompileError(error.what());
	}
	if (isFloatKind(value.kind)) {
		throw CompileError("a float is not an integer constant expression");
	}
	if (_unit.scopedEnums.count(value.enumName)) {
		throw CompileError("a value of scoped enum " + value.enumName + " is not an integer constant expression");
	}
	if (value.kind == ScalarKind::ULong && value.integer > INT64_MAX) {
		throw CompileError("an integer constant is too large");
	}
	if (attribute && (value.kind == ScalarKind::Bool || value.kind == ScalarKind::Long
		|| value.kind == ScalarKind::ULong)) {
		throw CompileError("a bool or a long is not an index; use an int or a uint");
	}
	return static_cast<int64_t>(value.integer);
}

ScalarKind Parser::callKind(const Expression& expression) const {
	const auto kind = ConstexprEvaluator(*this).kindOf(expression);
	return !kind || kind->kind == ScalarKind::Bool ? ScalarKind::Int : promotedKind(kind->kind);
}

void Parser::annotateConstant(Expression& expression, bool required) {
	if (!mentionsCall(expression)) {
		return;
	}
	if (expression.kind == ExpressionKind::InitList) {
		for (InitializerElement& element: expression.elements) {
			annotateConstant(*element.value, required);
		}
		return;
	}
	if (expression.kind == ExpressionKind::Construct && expression.constructType
		&& !isScalarValueType(*expression.constructType)) {
		for (ExpressionPtr& argument: expression.arguments) {
			annotateConstant(*argument, required);
		}
		return;
	}
	try {
		const ScalarValue value = ConstexprEvaluator(*this).run(expression);
		auto literal = std::make_shared<Expression>();
		literal->line = expression.line;
		if (isFloatKind(value.kind)) {
			literal->kind = ExpressionKind::FloatLiteral;
			literal->floatValue = value.number;
			literal->floatIsHalf = value.kind == ScalarKind::Half;
		} else if (value.kind == ScalarKind::Bool) {
			literal->kind = ExpressionKind::BoolLiteral;
			literal->boolValue = value.integer != 0;
		} else {
			literal->kind = ExpressionKind::IntLiteral;
			literal->intKind = value.kind;
			literal->intValue = value.integer;
			literal->enumName = value.enumName;
		}
		expression.constantValue = std::move(literal);
	} catch (const EvalError& error) {
		if (required || !error.unsupported) {
			throw CompileError(error.what());
		}
	}
}

void Parser::noteConstexprValue(const VariableDeclaration& declaration, bool local) {
	const Type& type = declaration.type;
	Expression* initializer = declaration.initializer.get();
	if (!initializer || type.isPointer || type.resource != ResourceKind::None || type.isAtomic) {
		return;
	}
	const bool calls = mentionsCall(*initializer);
	// A constant at file scope and a constexpr local have to be constant. A const integer local is one if it can
	// be, which is found out only when a constant expression reads it.
	const bool required = !local || type.isConstexpr;
	if (required && calls) {
		annotateConstant(*initializer, false);
	}
	const bool scalar = type.isAuto ? type.isConstexpr : isScalarValueType(type);
	if (!scalar || !(required || (type.isConst && !isFloatKind(type.scalar)))) {
		return;
	}
	auto constant = std::make_shared<NamedConstant>();
	constant->kind = type.scalar;
	constant->enumName = type.enumName;
	constant->isAuto = type.isAuto;
	constant->calls = calls;
	constant->initializer = cloneExpression(*initializer);
	const auto capture = [&](const auto& self, const Expression& expression) -> void {
		if (expression.kind == ExpressionKind::Identifier && !expression.fileScope) {
			for (auto block = _blocks.rbegin(); block != _blocks.rend(); ++block) {
				if (block->names.count(expression.name)) {
					const auto found = block->values.find(expression.name);
					constant->locals[expression.name] = found == block->values.end() ? nullptr : found->second;
					break;
				}
			}
		}
		for (const ExpressionPtr* child: {&expression.left, &expression.right}) {
			if (*child) {
				self(self, **child);
			}
		}
		for (const ExpressionPtr& argument: expression.arguments) {
			self(self, *argument);
		}
		for (const InitializerElement& element: expression.elements) {
			self(self, *element.value);
		}
	};
	if (local) {
		capture(capture, *initializer);
		_blocks.back().values[declaration.name] = std::move(constant);
	} else {
		_constantValues[declaration.name] = std::move(constant);
	}
}

} // namespace mslc
