#include "parser/constexpr_eval.h"

namespace mslc {

std::vector<std::string> Parser::ConstexprEvaluator::calleeNames(const Expression& callee) {
	std::vector<std::string> names = callee.overloadNames;
	if (std::find(names.begin(), names.end(), callee.name) == names.end()) {
		names.push_back(callee.name);
	}
	return names;
}

const FunctionDecl* Parser::ConstexprEvaluator::instance(size_t index, const std::vector<TemplateArgument>& given) const {
	const FunctionTemplate& declaration = parser._unit.templates[index];
	if (given.size() > declaration.parameters.size()) {
		return nullptr;
	}
	for (const TemplateArgument& argument: given) {
		if (!argument.isType && argument.unbound) {
			return nullptr;
		}
	}
	// A template learns the file it was declared in at the end of the parse; one evaluated before that reads
	// the names at its declaration from the tokens so far, which a class template instance does not have.
	if (!declaration.names && !declaration.file) {
		if (parser._definedNames) {
			throw unsupported("the function template \"" + declaration.name
				+ "\" is not evaluated while a class template instance is read");
		}
		FunctionTemplate replayed = declaration;
		replayed.file = std::make_shared<const std::vector<Token>>(parser._tokens);
		replayed.seeds = parser._seedList;
		replayed.functionCopies = parser._sharedHelpers;
		declaration.names = namesAt(replayed);
	}
	try {
		std::vector<TemplateArgument> arguments = given;
		while (arguments.size() < declaration.parameters.size()) {
			if (!declaration.parameters[arguments.size()].hasDefault) {
				throw unsupported("the arguments of the function template \"" + declaration.name
					+ "\" are not deduced in a constant; write them all");
			}
			arguments.push_back(templateDefault(declaration, arguments.size(), arguments));
		}
		std::string key = std::to_string(index);
		for (const TemplateArgument& argument: arguments) {
			key += argument.isType ? "," + typeName(argument.type) + "/" + argument.type.enumName
				: "," + std::to_string(argument.value);
		}
		auto found = parser._evaluatorInstances.find(key);
		if (found == parser._evaluatorInstances.end()) {
			found = parser._evaluatorInstances.emplace(key, std::make_shared<const FunctionDecl>(
				instantiateTemplate(declaration, arguments, true, parser._unit))).first;
		}
		return found->second.get();
	} catch (const SubstitutionFailure&) {
		return nullptr;
	}
}

std::optional<int> Parser::ConstexprEvaluator::rank(const ScalarValue& argument, const Type& parameter) const {
	if (isVectorType(parameter)) {
		return scopedEnum(argument.enumName) ? std::nullopt : std::optional(3);
	}
	if (!isScalarValueType(parameter)) {
		return std::nullopt;
	}
	if (!parameter.enumName.empty()) {
		return argument.enumName == parameter.enumName ? std::optional(0) : std::nullopt;
	}
	if (scopedEnum(argument.enumName)) {
		return std::nullopt;
	}
	if (argument.kind == parameter.scalar) {
		return argument.enumName.empty() ? 0 : 1;
	}
	const bool promotes = isFloatKind(argument.kind)
		? argument.kind == ScalarKind::Half && parameter.scalar == ScalarKind::Float
		: parameter.scalar == ScalarKind::Int && mappingFor(argument.kind).width < 32;
	return promotes || (argument.kind == ScalarKind::Bool && parameter.scalar == ScalarKind::Int) ? 1 : 2;
}

void Parser::ConstexprEvaluator::requireNoLibraryRival(const Expression& callee, const FunctionDecl& chosen,
	const std::vector<ScalarValue>& arguments) {
	std::set<std::string> beside = callee.stdlibBeside;
	if (chosen.name.compare(0, stdlibPrefix.size(), stdlibPrefix) == 0) {
		beside.insert(chosen.name.substr(stdlibPrefix.size()));
	}
	std::vector<std::optional<StdlibOperand>> parameters;
	std::vector<std::optional<StdlibOperand>> operands;
	for (const Parameter& parameter: chosen.parameters) {
		parameters.push_back(stdlibOperand(parameter));
	}
	for (const ScalarValue& argument: arguments) {
		operands.push_back(StdlibOperand{argument.kind, 1});
	}
	for (const std::string& name: beside) {
		if (isStdlibSignature(name, parameters) || isStdlibSignature(name, operands)) {
			throw unsupported("\"" + chosen.name + "\" also matches the standard library's \"" + name + "\"");
		}
	}
}

Parser::ConstexprEvaluator::Resolved Parser::ConstexprEvaluator::resolve(const Expression& expression, const std::vector<ScalarValue>& arguments) const {
	const Expression& callee = *expression.left;
	const std::vector<std::string> names = calleeNames(callee);
	const auto named = [&](const std::string& name) {
		return std::find(names.begin(), names.end(), name) != names.end();
	};
	const size_t order = frames.empty() ? SIZE_MAX : frames.back().order;
	const std::string quoted = "\"" + callee.name + "\"";

	// Overload resolution here ranks plain functions, or templates whose arguments are all written. What needs
	// more than that (deduction, or argument-dependent lookup of an enum's namespace) is not guessed at.
	const bool isTemplate = !callee.hasTemplateArguments && std::any_of(names.begin(), names.end(),
		[&](const std::string& name) { return parser._unit.functionTemplates.count(name) != 0; });
	if (isTemplate) {
		throw unsupported("template arguments of " + quoted + " are not deduced in a constant; write them");
	}
	const bool enumArgument = std::any_of(arguments.begin(), arguments.end(),
		[](const ScalarValue& argument) { return !argument.enumName.empty(); });
	if (callee.unqualifiedCall && enumArgument && parser.declaresElsewhere(callee.name, names)) {
		throw unsupported("argument-dependent lookup of " + quoted + " is not evaluated in a constant");
	}

	std::vector<const FunctionDecl*> visible;
	std::vector<const FunctionDecl*> all;
	for (const std::string& name: names) {
		const std::vector<const FunctionDecl*> found = parser.functionsNamed(name);
		all.insert(all.end(), found.begin(), found.end());
	}
	if (callee.hasTemplateArguments) {
		for (const ExplicitSpecialization& specialization: parser._unit.specializations) {
			if (named(specialization.declaration.name)) {
				throw unsupported("the function template " + quoted + " has a specialization, which is not "
					"evaluated in a constant");
			}
		}
		for (size_t i = 0; i < parser._unit.templates.size(); ++i) {
			const FunctionTemplate& declaration = parser._unit.templates[i];
			if (named(declaration.name) && declaration.hasBody && declaration.order <= order) {
				if (const FunctionDecl* found = instance(i, callee.templateArguments)) {
					visible.push_back(found);
				}
			}
		}
	} else {
		for (const FunctionDecl* helper: all) {
			if (helper->order <= order) {
				visible.push_back(helper);
			}
		}
	}

	struct Candidate {
		Resolved resolved;
		std::vector<int> ranks;
	};
	std::map<std::string, Candidate> candidates;
	for (const FunctionDecl* decl: visible) {
		if (!acceptsArgumentCount(decl->parameters, arguments.size(), order)) {
			continue;
		}
		Candidate candidate;
		for (size_t i = 0; i < arguments.size(); ++i) {
			const auto found = rank(arguments[i], decl->parameters[i].type);
			if (!found) {
				break;
			}
			candidate.ranks.push_back(*found);
		}
		if (candidate.ranks.size() != arguments.size()) {
			continue;
		}
		Candidate& kept = candidates.emplace(decl->name + "(" + parameterSignature(*decl), candidate).first->second;
		if (!kept.resolved.definition || decl->body) {
			kept.resolved.definition = decl;
		}
		kept.resolved.isConstexpr = kept.resolved.isConstexpr || decl->isConstexpr;
		// A definition below the declaration the call sees is the same function.
		for (const FunctionDecl* other: all) {
			if (!callee.hasTemplateArguments && other->body && other->name == decl->name
				&& sameParameterTypes(*other, *decl)) {
				kept.resolved.definition = other;
				kept.resolved.isConstexpr = kept.resolved.isConstexpr || other->isConstexpr;
			}
		}
	}
	if (candidates.empty()) {
		if (!all.empty()) {
			throw notConstant("no function " + quoted + " declared before this takes these arguments");
		}
		throw unsupported("it calls " + quoted + ", which is not evaluated in a constant");
	}
	for (const auto& entry: candidates) {
		const Candidate& candidate = entry.second;
		const bool best = std::all_of(candidates.begin(), candidates.end(), [&](const auto& other) {
			if (other.first == entry.first) {
				return true;
			}
			bool better = false;
			for (size_t i = 0; i < candidate.ranks.size(); ++i) {
				if (candidate.ranks[i] > other.second.ranks[i]) {
					return false;
				}
				better = better || candidate.ranks[i] < other.second.ranks[i];
			}
			return better;
		});
		if (best) {
			// Among overloads only an exact match is taken, so that no ranking of conversions can differ from the
			// one the call at run time is lowered with.
			const bool exact = std::all_of(candidate.ranks.begin(), candidate.ranks.end(), [](int r) { return r == 0; });
			if (candidates.size() > 1 && !exact) {
				break;
			}
			requireNoLibraryRival(callee, *candidate.resolved.definition, arguments);
			return candidate.resolved;
		}
	}
	throw unsupported("no overload of " + quoted + " matches these arguments exactly");
}

Parser::ScalarValue Parser::ConstexprEvaluator::call(const Expression& expression) {
	if (!expression.left || expression.left->kind != ExpressionKind::Identifier) {
		throw unsupported("a call of a member of an object is not evaluated");
	}
	std::vector<ScalarValue> arguments;
	for (const ExpressionPtr& argument: expression.arguments) {
		arguments.push_back(eval(*argument));
	}
	const Resolved resolved = resolve(expression, arguments);
	const FunctionDecl& function = *resolved.definition;
	try {
		return invoke(resolved, std::move(arguments));
	} catch (const EvalError& error) {
		if (error.named) {
			throw;
		}
		throw EvalError("in a call of \"" + function.name + "\": " + error.what(), error.unsupported, true);
	}
}

Parser::ScalarValue Parser::ConstexprEvaluator::invoke(const Resolved& resolved, std::vector<ScalarValue> arguments) {
	const FunctionDecl& function = *resolved.definition;
	if (!resolved.isConstexpr) {
		throw notConstant("it is not constexpr");
	}
	if (!function.body) {
		throw notConstant("it is declared and not yet defined");
	}
	if (frames.size() >= kMaxCallDepth) {
		throw notConstant("more than " + std::to_string(kMaxCallDepth) + " calls are active (a recursion "
			"without end?)");
	}
	const Type& result = function.returnType;
	const bool isVoid = !result.isAuto && !result.isPointer && result.scalar == ScalarKind::Void
		&& result.namedType.empty() && result.resource == ResourceKind::None;
	if (function.returnsReference || (!isVoid && !result.isAuto && !isScalarValueType(result))) {
		throw unsupported("it returns " + typeName(result) + ", and only a scalar is evaluated");
	}

	// A default argument is read with no locals, and sees what is declared above the declaration that wrote it.
	for (size_t i = arguments.size(); i < function.parameters.size(); ++i) {
		const Parameter& parameter = function.parameters[i];
		if (!parameter.defaultValue) {
			throw unsupported("the default argument of its parameter \"" + parameter.name + "\" is not known here");
		}
		frames.push_back({{{}}, parameter.defaultOrder});
		arguments.push_back(eval(*parameter.defaultValue));
		frames.pop_back();
	}
	Frame frame{{{}}, function.order, &result};
	for (size_t i = 0; i < function.parameters.size(); ++i) {
		const Parameter& parameter = function.parameters[i];
		if (!isScalarValueType(parameter.type) || parameter.isMutableReference()) {
			throw unsupported("its parameter \"" + parameter.name + "\" is not a scalar taken by value");
		}
		Local& local = frame.scopes.front()[parameter.name];
		local.kind = parameter.type.scalar;
		local.enumName = parameter.type.enumName;
		store(local, arguments[i]);
		local.isConst = parameter.type.isConst;
	}

	// An EvalError ends the whole evaluation, so nothing restores the frames after one.
	frames.push_back(std::move(frame));
	returned = {};
	const Flow flow = exec(*function.body);
	frames.pop_back();
	if (isVoid) {
		return {};
	}
	if (flow != Flow::Return || returned.kind == ScalarKind::Void) {
		throw notConstant("it ends without returning a value");
	}
	return returned;
}

} // namespace mslc
