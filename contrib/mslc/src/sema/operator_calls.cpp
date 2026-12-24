#include "sema/emitter.h"

namespace mslc {

Emitter::OperatorCall::~OperatorCall() {
	// The operands belong to the expression this call stands for.
	for (ExpressionPtr& argument: call->arguments) {
		if (!own.count(argument.get())) {
			argument.release();
		}
	}
	if (call->left && call->left->kind == ExpressionKind::Member) {
		call->left->left.release();
	}
}

// The spelling after "operator" of a binary operator that struct operands can overload; empty for the rest.
static const char* overloadableSpelling(BinaryOperator op) {
	switch (op) {
		case BinaryOperator::Add: return "+";
		case BinaryOperator::Subtract: return "-";
		case BinaryOperator::Multiply: return "*";
		case BinaryOperator::Divide: return "/";
		case BinaryOperator::Modulo: return "%";
		case BinaryOperator::BitAnd: return "&";
		case BinaryOperator::BitOr: return "|";
		case BinaryOperator::BitXor: return "^";
		case BinaryOperator::ShiftLeft: return "<<";
		case BinaryOperator::ShiftRight: return ">>";
		case BinaryOperator::Less: return "<";
		case BinaryOperator::LessEqual: return "<=";
		case BinaryOperator::Greater: return ">";
		case BinaryOperator::GreaterEqual: return ">=";
		case BinaryOperator::Equal: return "==";
		case BinaryOperator::NotEqual: return "!=";
		case BinaryOperator::LogicalAnd: return "&&";
		case BinaryOperator::LogicalOr: return "||";
	}
	return "";
}

// The struct an operand is a value of: structOf, except that a buffer or helper parameter that is a pointer to
// a struct is not one, so pointer arithmetic on it keeps its own lowering.
const StructDecl* Emitter::structValueOf(const Expression& operand) {
	if (arrayExpressionType(operand)) {
		return nullptr;
	}
	const StructDecl* decl = structOf(operand);
	if (decl && operand.kind == ExpressionKind::Identifier) {
		const auto& table = operand.fileScope ? _fileScopeBound : _bindings;
		const auto bound = table.find(operand.name);
		if (bound != table.end() && (bound->second.isBuffer || bound->second.elementPointer)) {
			return nullptr;
		}
	}
	return decl;
}

bool Emitter::hasUserCopyAssignment(const std::string& structName) {
	for (const HelperFunction* overload: helpersNamed(structName + "::operator=")) {
		const Type& taken = overload->definition->parameters.back().type;
		if (taken.namedType == structName && !taken.isPointer && !taken.arrayLength) {
			return true;
		}
	}
	return false;
}

bool Emitter::memberHasUserCopyAssignment(const StructDecl& decl, std::string& memberStruct, int depth) {
	if (depth > 32) {
		return false;
	}
	for (const StructField& field: decl.fields) {
		if (field.type.isPointer || field.type.namedType.empty()) {
			continue;
		}
		if (hasUserCopyAssignment(field.type.namedType)) {
			memberStruct = field.type.namedType;
			return true;
		}
		if (const StructDecl* nested = _unit.findStruct(field.type.namedType);
			nested && memberHasUserCopyAssignment(*nested, memberStruct, depth + 1)) {
			return true;
		}
	}
	return false;
}

// The name an operator function of a unary expression has ("operator unary-"), empty for one not lowered.
static std::string unaryName(UnaryOperator op) {
	switch (op) {
		case UnaryOperator::Negate: return "operator unary-";
		case UnaryOperator::Plus: return "operator unary+";
		case UnaryOperator::Not: return "operator unary!";
		case UnaryOperator::BitNot: return "operator unary~";
		case UnaryOperator::PreIncrement: return "operator unary++";
		case UnaryOperator::PreDecrement: return "operator unary--";
		case UnaryOperator::PostIncrement: return "operator postfix++";
		case UnaryOperator::PostDecrement: return "operator postfix--";
		default: return "";
	}
}

// A unary, binary or compound assignment expression with a struct operand is a call to the operator function of that spelling: the left
// operand's member when its struct has one, else a free function found by argument-dependent lookup. The call
// is built once per expression and borrows the operands, so everything that reads a call (overloads, receivers,
// reference arguments) reads this. Null when no operand is a struct.
const Expression* Emitter::operatorCall(const Expression& expression) {
	if (expression.kind == ExpressionKind::Call) {
		if (const Expression* member = arrowMemberCall(expression)) {
			return member;
		}
	}
	// The function's name, and the operand after the object, if any.
	std::string name;
	Expression* second = nullptr;
	switch (expression.kind) {
		case ExpressionKind::Unary: name = unaryName(expression.unaryOperator); break;
		case ExpressionKind::Binary:
			name = std::string("operator") + overloadableSpelling(expression.binaryOperator);
			second = expression.right.get();
			break;
		case ExpressionKind::Call:
			// s(args) on a struct value is s.operator()(args).
			if (structValueOf(*expression.left) && (expression.left->kind == ExpressionKind::Call
					|| expression.left->kind == ExpressionKind::Index
					|| expression.left->kind == ExpressionKind::Member
					|| expression.left->kind == ExpressionKind::InitList
					|| (expression.left->kind == ExpressionKind::Identifier && _bindings.count(expression.left->name)))) {
				name = "operator()";
			}
			break;
		case ExpressionKind::Assign:
			if (expression.compoundOperator && *overloadableSpelling(*expression.compoundOperator)) {
				name = std::string("operator") + overloadableSpelling(*expression.compoundOperator) + "=";
				second = expression.right.get();
			} else if (!expression.compoundOperator && !expression.initialises) {
				name = "operator=";
				second = expression.right.get();
			}
			break;
		default: break;
	}
	if (name.empty() || name == "operator") {
		return nullptr;
	}
	const bool unary = !second && expression.kind != ExpressionKind::Call;
	if (const auto cached = _operatorCalls.find(&expression); cached != _operatorCalls.end()) {
		return cached->second->call.get();
	}
	// Reading an operand's struct can look into calls, so a unit with no operator function never does.
	if (!_declaresOperators) {
		_declaresOperators = std::any_of(_unit.helpers.begin(), _unit.helpers.end(), [](const FunctionDecl& helper) {
			const size_t tail = helper.name.rfind("::");
			const size_t first = tail == std::string::npos ? 0 : tail + 2;
			return helper.name.compare(first, 8, "operator") == 0 && helper.name.compare(first, 10, "operator[]") != 0;
		}) || std::any_of(_unit.templates.begin(), _unit.templates.end(), [](const FunctionTemplate& declaration) {
			return declaration.lambda != nullptr;
		});
	}
	if (!*_declaresOperators) {
		return nullptr;
	}
	const StructDecl* owner = structValueOf(*expression.left);
	if (!owner && (unary || expression.kind == ExpressionKind::Call || expression.kind == ExpressionKind::Assign || !structValueOf(*second))) {
		return nullptr;
	}
	if (expression.kind == ExpressionKind::Assign && owner && owner->lambda) {
		throw CompileError("a lambda cannot be assigned: its type's copy assignment is deleted");
	}
	const bool member = owner && (!helpersNamed(owner->name + "::" + name).empty()
		|| (owner->lambda && !memberTemplatesOf(owner->name, name).empty()));
	if (expression.kind == ExpressionKind::Assign && member && second && second->kind == ExpressionKind::InitList
		&& !second->constructType) {
		throw CompileError("assigning a braced list to a struct with " + name + " is not lowered yet; "
			"write the type name, as " + owner->name + "{...}");
	}
	// operator= is a member only. Without one, or with none that takes the struct when the right side is one, the
	// assignment is the implicit copy.
	if (name == "operator=") {
		const bool copies = member && hasUserCopyAssignment(owner->name);
		if (!member) {
			return nullptr;
		}
		if (!copies) {
			if (structValueOf(*second) == owner) {
				return nullptr;
			}
			// A dependent template or auto-returning RHS has no static struct type yet; emit and lift to check.
			if (secondMayProduceStruct(*second)) {
				Id produced = InvalidId;
				discardLifted([&] { produced = emitExpression(*second); });
				TypeTable::StructForm form;
				if (produced != InvalidId && _types.structForm(_builder.typeOf(produced), form)
					&& form.name == owner->name) {
					return nullptr;
				}
			}
		}
	}
	if (expression.kind == ExpressionKind::Call && !member) {
		throw CompileError("a struct value is called, and its struct has no member operator()");
	}

	auto built = std::make_unique<OperatorCall>();
	built->call = std::make_unique<Expression>();
	Expression& call = *built->call;
	call.kind = ExpressionKind::Call;
	call.line = expression.line;
	call.left = std::make_unique<Expression>();
	call.left->line = expression.line;
	if (member) {
		call.left->kind = ExpressionKind::Member;
		call.left->memberName = name;
		call.left->left.reset(expression.left.get());
	} else {
		call.left->kind = ExpressionKind::Identifier;
		call.left->name = name;
		call.left->unqualifiedCall = true;
		call.arguments.emplace_back(expression.left.get());
	}
	if (second) {
		call.arguments.emplace_back(second);
	}
	if (member && expression.kind == ExpressionKind::Call && owner->lambda) {
		for (ExpressionPtr& argument: hiddenArguments(*owner, expression.line)) {
			built->own.insert(argument.get());
			call.arguments.push_back(std::move(argument));
		}
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		call.arguments.emplace_back(argument.get());
	}
	if (name.compare(0, 16, "operator postfix") == 0) {
		// The int that tells a postfix step from the prefix one.
		built->postfixInt = std::make_unique<Expression>();
		built->postfixInt->kind = ExpressionKind::IntLiteral;
		built->postfixInt->line = expression.line;
		call.arguments.emplace_back(built->postfixInt.get());
	}
	if (!member) {
		// The names argument-dependent lookup adds, so the call is read like any other by what only knows names.
		call.left->overloadNames = namesOfCall(call);
		const bool declared = std::any_of(call.left->overloadNames.begin(), call.left->overloadNames.end(),
			[&](const std::string& found) { return !helpersNamed(found).empty() || !templatesNamed(found).empty(); });
		if (!declared) {
			throw CompileError(std::string("invalid operands to ") + (unary ? "unary" : "binary") + " expression: no "
			+ name + " for a struct operand");
		}
	}
	_operatorCallNodes.insert(built->call.get());
	return _operatorCalls.emplace(&expression, std::move(built)).first->second->call.get();
}


bool Emitter::isAssignmentOperatorCall(const Expression& call) const {
	if (!_operatorCallNodes.count(&call) || !call.left) {
		return false;
	}
	const std::string* name = nullptr;
	if (call.left->kind == ExpressionKind::Member && call.arguments.size() == 1) {
		name = &call.left->memberName;
	} else if (call.left->kind == ExpressionKind::Identifier && call.arguments.size() == 2) {
		name = &call.left->name;
	} else {
		return false;
	}
	const size_t tail = name->rfind("::");
	const std::string_view bare(*name);
	const std::string_view op = tail == std::string::npos ? bare : bare.substr(tail + 2);
	return op == "operator="
		|| (op.size() > 9 && op.compare(0, 8, "operator") == 0 && op.back() == '='
			&& op != "operator==" && op != "operator!=" && op != "operator<=" && op != "operator>=");
}

bool Emitter::secondMayProduceStruct(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::Call: {
			if (expression.left->kind == ExpressionKind::Identifier) {
				if (callsDependentTemplate(expression)) {
					return true;
				}
				for (const HelperFunction* candidate: helpersCalled(expression)) {
					if (returnTypeOf(*candidate->definition).isAuto) {
						return true;
					}
				}
				for (const FunctionTemplate* declaration: templatesCalled(expression)) {
					std::vector<TemplateArgument> arguments;
					const FunctionDecl* pattern = declaredBelow(*declaration) ? nullptr
						: templatePattern(*declaration, expression.left->templateArguments, arguments);
					if (pattern && pattern->returnType.isAuto) {
						return true;
					}
				}
				return false;
			}
			if (expression.left->kind == ExpressionKind::Member) {
				if (const StructDecl* owner = structOf(*expression.left->left)) {
					if (!memberTemplatesOf(owner->name, expression.left->memberName).empty()) {
						return true;
					}
					for (const HelperFunction* overload: helpersNamed(owner->name + "::" + expression.left->memberName)) {
						if (returnTypeOf(*overload->definition).isAuto) {
							return true;
						}
					}
				}
			}
			return false;
		}
		case ExpressionKind::Conditional:
			return secondMayProduceStruct(*expression.arguments[0])
				|| secondMayProduceStruct(*expression.arguments[1]);
		case ExpressionKind::Comma:
			return secondMayProduceStruct(*expression.right);
		case ExpressionKind::Assign:
			return secondMayProduceStruct(*expression.left) || secondMayProduceStruct(*expression.right);
		default:
			return false;
	}
}

// The checks the by-name walkers make for a call, made for the function an operator call selected: the walkers
// never see an operator, and an overload the call does not choose is not their business.
void Emitter::checkOperatorCallee(const Expression& call, const HelperFunction& helper) {
	if (!_operatorCallNodes.count(&call) || call.left->kind != ExpressionKind::Identifier) {
		return;
	}
	if (!helper.definition->body) {
		throw CompileError("\"" + helper.definition->name + "\" is declared but never defined"
			+ (_options.linkageObject ? "; importing an operator is not lowered" : ""));
	}
	if (!isInstance(_helper) && helper.firstOrder > callerOrder()) {
		throw CompileError("invalid operands to expression: \"" + helper.definition->name
			+ "\" is declared below this use");
	}
}

// Whether an expression is a call, or an operator expression that is one, whose result is a struct value.
bool Emitter::receiverIsStructCall(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::Binary: case ExpressionKind::Unary: case ExpressionKind::Assign:
			return operatorCall(expression) != nullptr;
		case ExpressionKind::Index:
			return indexOperatorOwner(expression) != nullptr && structOf(expression) != nullptr;
		case ExpressionKind::Comma:
			return receiverIsStructCall(*expression.right);
		case ExpressionKind::Conditional:
			return isComputedValue(expression) && structOf(expression) != nullptr;
		case ExpressionKind::Call: case ExpressionKind::InitList: return structOf(expression) != nullptr;
		default: return false;
	}
}

// What a free operator call returns, for what has to know it before the operands are emitted. Overload
// resolution needs the operands' types, so when the overloads that could be chosen, by parameter count and
// struct operands, return one struct, that is the answer. When they differ, the call is emitted once and
// lifted out again (the emission is the resolution, so the two cannot disagree) and the struct it produced
// names the overload.
const Type* Emitter::operatorReturnType(const Expression& call) {
	std::vector<const Type*> fitting;
	for (const std::string& name: call.left->overloadNames) {
		for (const HelperFunction* helper: helpersNamed(name)) {
			const FunctionDecl& definition = *helper->definition;
			bool fits = definition.parameters.size() == call.arguments.size();
			for (size_t i = 0; fits && i < call.arguments.size(); ++i) {
				const StructDecl* operand = structValueOf(*call.arguments[i]);
				fits = !operand || (definition.parameters[i].type.namedType == operand->name
					&& !definition.parameters[i].type.isPointer);
			}
			if (!fits) {
				continue;
			}
			if (returnTypeOf(definition).isAuto) {
				throw CompileError("the overloads of \"" + definition.name + "\" that this call could choose include "
					"one whose return type is deduced, which is known only once the operands are emitted; assign "
					"the result to a variable first");
			}
			fitting.push_back(&returnTypeOf(definition));
		}
	}
	if (fitting.empty()) {
		return nullptr;
	}
	const Type* returned = returnedByChoice(call, fitting);
	return returned && !returned->isPointer && !returned->arrayLength ? returned : nullptr;
}

// The one of these return types the call produces. They agree, or the call is emitted once and lifted out again:
// the emission is the overload resolution, so asking it cannot disagree with the emission that follows. Null
// when the call produces no struct that one of them names.
const Type* Emitter::returnedByChoice(const Expression& call, const std::vector<const Type*>& candidates) {
	const Type* first = candidates.front();
	if (std::all_of(candidates.begin(), candidates.end(), [&](const Type* type) { return type->namedType == first->namedType; })) {
		return first;
	}
	Id produced = InvalidId;
	discardLifted([&] { produced = emitExpression(call); });
	TypeTable::StructForm form;
	if (!_types.structForm(_builder.typeOf(produced), form)) {
		return nullptr;
	}
	const auto match = std::find_if(candidates.begin(), candidates.end(),
		[&](const Type* type) { return type->namedType == form.name; });
	return match == candidates.end() ? nullptr : *match;
}

} // namespace mslc
