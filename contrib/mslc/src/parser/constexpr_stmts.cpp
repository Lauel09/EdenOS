#include "parser/constexpr_eval.h"

namespace mslc {

void Parser::ConstexprEvaluator::declare(const VariableDeclaration& declaration) {
	const Type& type = declaration.type;
	if ((!type.isAuto && !isScalarValueType(type)) || declaration.isReference || type.isStatic || declaration.sampler
		|| type.addressSpace == AddressSpace::Threadgroup || !declaration.deferredLengths.empty()) {
		throw unsupported("the local \"" + declaration.name + "\" is not a scalar");
	}
	// The name is in scope in its own initialiser, where it has no value yet ([basic.scope.pdecl]).
	frames.back().scopes.back()[declaration.name] = {type.scalar, type.enumName};
	if (!declaration.initializer) {
		return;
	}
	const ScalarValue value = type.isAuto ? run(*declaration.initializer)
		: initial(*declaration.initializer, type.scalar, type.enumName);
	frames.back().scopes.back()[declaration.name] = {value.kind, value.enumName, value};
	frames.back().scopes.back()[declaration.name].isConst = type.isConst || type.isConstexpr;
}

Parser::ConstexprEvaluator::Flow Parser::ConstexprEvaluator::scoped(const Statement& statement) {
	frames.back().scopes.emplace_back();
	const Flow flow = exec(statement);
	frames.back().scopes.pop_back();
	return flow;
}

Parser::ConstexprEvaluator::Flow Parser::ConstexprEvaluator::exec(const Statement& statement) {
	const Guard guard(*this);
	switch (statement.kind) {
		case StatementKind::Compound: {
			frames.back().scopes.emplace_back();
			Flow flow = Flow::Normal;
			for (const StatementPtr& child: statement.children) {
				flow = exec(*child);
				if (flow != Flow::Normal) {
					break;
				}
			}
			frames.back().scopes.pop_back();
			return flow;
		}
		case StatementKind::ExpressionStatement:
			if (!statement.refusal.empty() || statement.assertCondition) {
				throw notConstant(statement.refusal.empty() ? "a static_assert waits for lowering" : statement.refusal);
			}
			if (statement.expression) {
				eval(*statement.expression);
			}
			return Flow::Normal;
		case StatementKind::DeclarationStatement:
			declare(*statement.declaration);
			return Flow::Normal;
		case StatementKind::If:
			if (truth(eval(*statement.expression))) {
				return scoped(*statement.thenBranch);
			}
			return statement.elseBranch ? scoped(*statement.elseBranch) : Flow::Normal;
		case StatementKind::For: {
			frames.back().scopes.emplace_back();
			if (statement.forInitializer) {
				declare(*statement.forInitializer);
			}
			Flow flow = Flow::Normal;
			while (!statement.forCondition || truth(eval(*statement.forCondition))) {
				flow = scoped(*statement.forBody);
				if (flow == Flow::Break || flow == Flow::Return) {
					break;
				}
				if (statement.forIncrement) {
					eval(*statement.forIncrement);
				}
			}
			frames.back().scopes.pop_back();
			return flow == Flow::Return ? flow : Flow::Normal;
		}
		case StatementKind::While: {
			bool enter = statement.isDoWhile || truth(eval(*statement.whileCondition));
			while (enter) {
				const Flow flow = scoped(*statement.whileBody);
				if (flow == Flow::Return) {
					return flow;
				}
				enter = flow != Flow::Break && truth(eval(*statement.whileCondition));
			}
			return Flow::Normal;
		}
		case StatementKind::Switch: return execSwitch(statement);
		case StatementKind::Return: {
			returned = {};
			if (!statement.expression) {
				return Flow::Return;
			}
			const Expression& expression = *statement.expression;
			const Type& result = *frames.back().result;
			if (expression.kind == ExpressionKind::InitList && !expression.constructType) {
				if (result.isAuto) {
					throw unsupported("a braced list returned as auto is not evaluated");
				}
				returned = initial(expression, result.scalar, result.enumName);
			} else {
				const ScalarValue value = eval(expression);
				returned = result.isAuto || value.kind == ScalarKind::Void || !isScalarValueType(result)
					? value : implicit(value, result.scalar, result.enumName);
			}
			return Flow::Return;
		}
		case StatementKind::Break: return Flow::Break;
		case StatementKind::Continue: return Flow::Continue;
		case StatementKind::Discard: throw notConstant("discard_fragment is not a constant expression");
	}
	throw unsupported("this statement is not evaluated");
}

Parser::ConstexprEvaluator::Flow Parser::ConstexprEvaluator::execSwitch(const Statement& statement) {
	ScalarValue selector = eval(*statement.expression);
	selector = convert(selector, arithmeticKind(selector.kind, selector.kind));
	frames.back().scopes.emplace_back();
	size_t chosen = statement.switchCases.size();
	for (size_t i = 0; i < statement.switchCases.size(); ++i) {
		const SwitchCase& label = statement.switchCases[i];
		if (!label.value) {
			if (chosen == statement.switchCases.size()) {
				chosen = i;
			}
		} else if (convert(eval(*label.value), selector.kind).integer == selector.integer) {
			chosen = i;
			break;
		}
	}
	// A jump past a declaration would leave its name to an outer object.
	const auto declares = [](const StatementPtr& child) { return child->kind == StatementKind::DeclarationStatement; };
	const auto caseDeclares = [&](const SwitchCase& label) {
		return std::any_of(label.body.begin(), label.body.end(), declares);
	};
	if (std::any_of(statement.switchPreamble.begin(), statement.switchPreamble.end(), declares)
		|| std::any_of(statement.switchCases.begin(), statement.switchCases.end(), caseDeclares)) {
		throw unsupported("a declaration in a switch outside a block of its own is not evaluated");
	}
	Flow flow = Flow::Normal;
	for (size_t i = chosen; i < statement.switchCases.size() && flow == Flow::Normal; ++i) {
		for (const StatementPtr& child: statement.switchCases[i].body) {
			flow = exec(*child);
			if (flow != Flow::Normal) {
				break;
			}
		}
	}
	frames.back().scopes.pop_back();
	return flow == Flow::Break ? Flow::Normal : flow;
}

} // namespace mslc
