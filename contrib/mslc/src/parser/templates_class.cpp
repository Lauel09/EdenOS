#include "parser/internal.h"

namespace mslc {

// What a definition of a class template (the primary, or a specialization) reads and what was declared above it, which
// decide whether an instance made later sees the names clang would find from the definition.
void Parser::describeClassTemplate(ClassTemplate& declaration) {
	declaration.namespacePath = _namespacePath;
	declaration.order = _functionOrder++;
	declaration.globalsBefore = _unit.globals.size();
	for (const auto& entry: _declared) {
		declaration.declaredBefore.insert(entry.first);
	}
	declaration.declaredBefore.insert(declaration.name);
	for (const Token& token: declaration.tokens) {
		if (token.kind == TokenKind::Identifier) {
			declaration.mentioned.insert(std::string(token.text));
		}
	}
	for (const TemplateParameter& parameter: declaration.parameters) {
		for (const Token& token: parameter.defaultTokens) {
			if (token.kind == TokenKind::Identifier) {
				declaration.mentioned.insert(std::string(token.text));
			}
		}
	}
	// A namespace alias the template names: "A::h(v)" with "namespace A = N;" reads N. Which alias a qualified or
	// directive-reached spelling means is not resolved, so every alias that exists at the definition under a name
	// the template mentions counts (one declared below the template cannot be named by it). A same-named alias in
	// an unrelated namespace is refused too (a documented over-refusal).
	for (const auto& alias: _namespaceAliases) {
		const size_t cut = alias.first.rfind("::");
		if (declaration.mentioned.count(cut == std::string::npos ? alias.first : alias.first.substr(cut + 2))) {
			declaration.aliasTargets.push_back(alias.second);
		}
	}
	declaration.usingsBefore = usingCount(_namespacePath, declaration.mentioned, declaration.aliasTargets);
	for (const std::string& name: declaration.mentioned) {
		declaration.usingDeclarationsBefore[name] = usingDeclarationsOf(name);
	}
}

// "template <...> struct Name { ... };" or "template <...> struct Name;" at file scope, the header read and the name
// the current token. The body is kept as tokens: nothing in it means anything until the parameters are bound, so a
// template that is never named costs nothing, as in clang.
// "} __attribute__((aligned(16)));": the attributes after the body of a class template stay in its tokens, and are
// read as a struct's are, with the parameters bound, when an instance is made. A list that names no parameter is
// also read here, since Apple checks it (aligned(0), say) in a template that is never instantiated.
void Parser::skipClosingAttributes(const std::vector<TemplateParameter>& parameters) {
	const size_t from = _position;
	while (atKeyword("__attribute__") && lookahead().kind == TokenKind::LParen) {
		advance();
		skipBalanced(TokenKind::LParen, TokenKind::RParen);
	}
	for (size_t i = from; i < _position; ++i) {
		if (_tokens[i].kind != TokenKind::Identifier) {
			continue;
		}
		const bool isParam = std::any_of(parameters.begin(), parameters.end(),
			[&](const TemplateParameter& parameter) {
				return !parameter.name.empty() && _tokens[i].text == parameter.name;
			});
		if (!isParam && (_tokens[i].text == "packed" || _tokens[i].text == "__packed__")) {
			throw CompileError("packed is lowered on the definition of a struct and on a field, after its name; here it is not");
		}
	}
	for (size_t i = from; i < _position; ++i) {
		for (const TemplateParameter& parameter: parameters) {
			if (_tokens[i].kind == TokenKind::Identifier && !parameter.name.empty() && _tokens[i].text == parameter.name) {
				return;
			}
		}
	}
	_position = from;
	parseGnuAlignedList();
}

void Parser::parseClassTemplate(ClassTemplate& declaration) {
	if (!atKeyword("struct")) {
		throw CompileError("a class or union template is not lowered; write it as a struct");
	}
	const size_t first = _position;
	advance();
	// An alignas is kept in the tokens and read, with the parameters bound, when an instance is made. Its value is
	// also read here when it names no template parameter, to compare the declarations of the template with each other;
	// a dependent one is only known to be given.
	const size_t alignasLength = alignasTokensAhead(0);
	bool dependent = false;
	bool alignasGiven = false;
	bool packedGiven = false;
	for (size_t i = 0; i < alignasLength; ++i) {
		const Token& token = _tokens[first + 1 + i];
		alignasGiven = alignasGiven || (token.kind == TokenKind::Identifier && token.text == "alignas");
		const bool isParam = std::any_of(declaration.parameters.begin(), declaration.parameters.end(),
			[&](const TemplateParameter& parameter) {
				return token.kind == TokenKind::Identifier && !parameter.name.empty() && token.text == parameter.name;
			});
		packedGiven = packedGiven || (token.kind == TokenKind::Identifier && !isParam
			&& (token.text == "packed" || token.text == "__packed__"));
		dependent = dependent || isParam;
	}
	StructHead head;
	if (alignasLength && !dependent) {
		head = parseStructHeadAlignment(true);
	} else {
		// The alignas part waits for the instance; an attribute is read here, where an instance does not look.
		while (_position < first + 1 + alignasLength) {
			if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
				skipStandardAttributes(AttributeTarget::FunctionOrType);
			} else {
				advance();
			}
		}
		if (alignasGiven) {
			head.requested = 0;
		}
	}
	declaration.nameOffset = 1 + alignasLength;
	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected the name of a class template, found " + std::string(tokenKindName(kind())));
	}
	declaration.spelled = std::string(advance().text);
	const std::string quoted = "the class template \"" + declaration.spelled + "\"";
	if (at(TokenKind::Less)) {
		parseClassSpecialization(declaration, first, head.packed || packedGiven);
		return;
	}
	if (declaration.parameters.empty()) {
		throw CompileError("\"template <>\" before " + quoted + " has to be followed by the arguments it is specialized "
			"for, as in \"" + declaration.spelled + "<int>\"");
	}
	declaration.name = qualify(declaration.spelled);
	const auto earlier = _classTemplates.find(declaration.name);
	if (at(TokenKind::Semicolon)) {
		if (head.packed || packedGiven) {
			throw CompileError("packed on the declaration of \"" + declaration.spelled + "\" without a body; it goes on the definition");
		}
		noteTagDeclaration(declaration.name, head.requested, head.aligned, false, dependent);
		advance();
		if (earlier != _classTemplates.end()) {
			// A declaration of what exists adds nothing, and it cannot add a default.
			checkSameParameters(*earlier->second, declaration, false);
			return;
		}
		declaration.defined = false;
		describeClassTemplate(declaration);
		declareName(declaration.name, "class template");
		const std::string name = declaration.name;
		_classTemplates[name] = std::make_shared<const ClassTemplate>(std::move(declaration));
		return;
	}
	if (!at(TokenKind::LBrace)) {
		throw CompileError("expected the body of " + quoted + "; a base list is not lowered");
	}
	declaration.inheritedAligned = noteTagDeclaration(declaration.name, head.requested, head.aligned, true, dependent);
	skipBalanced(TokenKind::LBrace, TokenKind::RBrace);
	skipClosingAttributes(declaration.parameters);
	if (!at(TokenKind::Semicolon)) {
		throw CompileError("a declarator after the body of " + quoted + " is not lowered");
	}
	advance();
	declaration.tokens.assign(_tokens.begin() + first, _tokens.begin() + _position);
	declaration.tokens.emplace_back();

	if (earlier != _classTemplates.end() && !earlier->second->defined) {
		// The definition of a template that was declared: it takes the defaults the declaration gave, and the
		// specializations declared before it.
		checkSameParameters(*earlier->second, declaration, true);
		declaration.specializations = earlier->second->specializations;
	}
	describeClassTemplate(declaration);
	if (earlier == _classTemplates.end() || earlier->second->defined) {
		declareName(declaration.name, "class template");
	}
	const std::string name = declaration.name;
	_classTemplates[name] = std::make_shared<const ClassTemplate>(std::move(declaration));
}

// A declaration that repeats a class template's parameters: the same kinds in the same number. A definition takes
// a default the earlier declaration gave, and neither may give one a second time.
void Parser::checkSameParameters(const ClassTemplate& earlier, ClassTemplate& later, bool take) const {
	const std::string quoted = "the class template \"" + earlier.name + "\"";
	if (earlier.parameters.size() != later.parameters.size()) {
		throw CompileError(quoted + " is declared with " + std::to_string(earlier.parameters.size())
			+ " parameters and again with " + std::to_string(later.parameters.size()));
	}
	for (size_t i = 0; i < earlier.parameters.size(); ++i) {
		TemplateParameter& parameter = later.parameters[i];
		const TemplateParameter& before = earlier.parameters[i];
		if (before.isType != parameter.isType || (!before.isType && before.kind != parameter.kind)) {
			throw CompileError("parameter " + std::to_string(i + 1) + " of " + quoted + " is declared as another kind "
				"of parameter than before");
		}
		if (parameter.hasDefault && before.hasDefault) {
			throw CompileError("the default argument of parameter " + std::to_string(i + 1) + " of " + quoted
				+ " is given twice");
		}
		if (parameter.hasDefault && !take) {
			throw CompileError("a default argument on a repeated declaration of " + quoted + " is not lowered");
		}
		if (parameter.hasDefault || !before.hasDefault || !take) {
			continue;
		}
		// The default is read where its earlier parameters are bound by name.
		if (parameter.name != before.name) {
			throw CompileError("the default argument that the declaration of " + quoted + " gives parameter "
				+ std::to_string(i + 1) + " names the parameters differently than its definition does; use the "
				"same names");
		}
		parameter.hasDefault = true;
		parameter.defaultTokens = before.defaultTokens;
	}
}

// Whether the argument is char or signed char, or an instance of a class template over one, at any depth.
bool Parser::mentionsChar(const TemplateArgument& argument) const {
	if (!argument.isType) {
		return false;
	}
	const Type& type = argument.type;
	if (type.scalar == ScalarKind::Char && type.vectorWidth == 0 && type.matrixColumns == 0 && type.namedType.empty()
		&& type.enumName.empty()) {
		return true;
	}
	const StructDecl* instance = type.namedType.empty() ? nullptr : _unit.findStruct(type.namedType);
	return instance && std::any_of(instance->classArguments.begin(), instance->classArguments.end(),
		[&](const TemplateArgument& inner) { return mentionsChar(inner); });
}

// The arguments after the name in "template <> struct Name<arguments> { ... };", or the pattern after it in
// "template <typename T> struct Name<T, 4> { ... };", the "<" being the current token. A specialization is a class
// template of its own, kept in its primary template: an instance reads the one whose arguments it matches, and the
// most specialized of those that do (selectDefinition). A pattern argument is a concrete argument, or one parameter of
// the specialization standing alone; an argument built from a parameter ("T*", "Box<T>", "N + 1") is not lowered.
void Parser::parseClassSpecialization(ClassTemplate& specialization, size_t first, bool packedHead) {
	const bool partial = !specialization.parameters.empty();
	const std::string what = partial ? "a partial specialization" : "an explicit specialization";
	const std::string quoted = "the class template \"" + specialization.spelled + "\"";
	const std::vector<std::string> spelled { specialization.spelled };
	const ClassTemplate* primary = classTemplateNamed(spelled, false);
	if (!primary) {
		throw CompileError(what + " of " + quoted + " needs the class template declared above it");
	}
	if (primary->namespacePath != _namespacePath) {
		throw CompileError(what + " of " + quoted + " has to be in the namespace of the template");
	}
	for (const TemplateParameter& parameter: specialization.parameters) {
		if (parameter.name.empty() || parameter.hasDefault) {
			throw CompileError("a template parameter of a partial specialization of " + quoted + " needs a name, and "
				"takes no default");
		}
	}

	expect(TokenKind::Less, "to open the arguments of a specialization");
	std::vector<int> parameterCount(specialization.parameters.size(), 0);
	if (!at(TokenKind::Greater) && !at(TokenKind::ShiftRight)) {
		do {
			int parameter = -1;
			for (size_t i = 0; i < specialization.parameters.size(); ++i) {
				if (kind() == TokenKind::Identifier && current().text == specialization.parameters[i].name
					&& (lookahead().kind == TokenKind::Comma || lookahead().kind == TokenKind::Greater
						|| lookahead().kind == TokenKind::ShiftRight)) {
					parameter = static_cast<int>(i);
				}
			}
			if (parameter >= 0) {
				advance();
				++parameterCount[parameter];
				TemplateArgument placeholder;
				placeholder.isType = specialization.parameters[parameter].isType;
				specialization.pattern.push_back(placeholder);
			} else {
				// A parameter inside the argument: up to the "," or ">" that ends it.
				size_t depth = 0;
				for (size_t i = 0;; ++i) {
					const Token& token = lookahead(i);
					if (token.kind == TokenKind::EndOfFile
						|| (depth == 0 && (token.kind == TokenKind::Comma || token.kind == TokenKind::Greater
							|| token.kind == TokenKind::ShiftRight))
						|| (depth == 1 && token.kind == TokenKind::ShiftRight)) {
						break;
					}
					depth += token.kind == TokenKind::Less || token.kind == TokenKind::LParen ? 1 : 0;
					depth -= (token.kind == TokenKind::Greater || token.kind == TokenKind::RParen) && depth > 0 ? 1 : 0;
					depth -= token.kind == TokenKind::ShiftRight && depth > 1 ? 2 : 0;
					for (const TemplateParameter& each: specialization.parameters) {
						if (token.kind == TokenKind::Identifier && token.text == each.name) {
							throw CompileError("an argument of " + what + " of " + quoted + " that is built from the template "
								"parameter \"" + each.name + "\" is not lowered; an argument is a concrete type or constant, or "
								"a parameter alone");
						}
					}
				}
				specialization.pattern.push_back(parseTemplateArgument());
				if (mentionsChar(specialization.pattern.back())) {
					throw CompileError("an argument of " + what + " of " + quoted + " that is or contains char or signed char "
						"is not lowered: mslc does not tell the two types apart, which C++ does");
				}
			}
			specialization.patternParameter.push_back(parameter);
		} while (match(TokenKind::Comma));
	}
	closeAngle(("to close the arguments of " + what + " of " + quoted).c_str());
	if (specialization.pattern.size() != primary->parameters.size()) {
		throw CompileError(what + " of " + quoted + " gives " + std::to_string(specialization.pattern.size())
			+ " arguments, and the template takes " + std::to_string(primary->parameters.size())
			+ "; spell them all, as a default is not applied");
	}
	size_t concrete = 0;
	for (size_t i = 0; i < specialization.pattern.size(); ++i) {
		if (specialization.pattern[i].isType != primary->parameters[i].isType) {
			throw CompileError("argument " + std::to_string(i + 1) + " of " + what + " of " + quoted
				+ " has to be " + (primary->parameters[i].isType ? "a type" : "a constant"));
		}
		concrete += specialization.patternParameter[i] < 0;
	}
	for (size_t i = 0; i < parameterCount.size(); ++i) {
		if (parameterCount[i] != 1) {
			throw CompileError("the template parameter \"" + specialization.parameters[i].name + "\" of a partial "
				"specialization of " + quoted + " has to be an argument of it, once");
		}
	}
	if (partial && concrete == 0) {
		throw CompileError("a partial specialization of " + quoted + " whose arguments are all template parameters "
			"is not more specialized than the template");
	}

	// "template <> struct Name<float>;" declares the specialization: an instance it is chosen for has an incomplete
	// type until its definition is read. Apple compares no alignas between the declarations of a specialization and
	// its definition inherits no aligned from them, so nothing of the head is kept.
	const bool declaredOnly = at(TokenKind::Semicolon);
	if (declaredOnly && packedHead) {
		throw CompileError("packed on the declaration of \"" + specialization.spelled + "\" without a body; it goes on the definition");
	}
	if (!declaredOnly && !at(TokenKind::LBrace)) {
		throw CompileError("expected the body of " + what + " of " + quoted + "; a base list is not lowered");
	}
	const size_t body = _position;
	if (!declaredOnly) {
		skipBalanced(TokenKind::LBrace, TokenKind::RBrace);
		skipClosingAttributes(specialization.parameters);
		if (!at(TokenKind::Semicolon)) {
			throw CompileError("a declarator after the body of " + what + " of " + quoted + " is not lowered");
		}
	}
	advance();

	// The arguments, as "Name<float, 4>" or with "?" for a parameter, name it among the others.
	const auto spell = [&](const ClassTemplate& each) {
		std::string text = each.spelled + "<";
		for (size_t i = 0; i < each.pattern.size(); ++i) {
			const TemplateArgument& argument = each.pattern[i];
			text += (i ? ", " : "") + (each.patternParameter[i] >= 0 ? each.parameters[each.patternParameter[i]].name
				: argument.isType ? typeName(argument.type) : std::to_string(argument.value));
		}
		return text + ">";
	};
	const auto shape = [&](const ClassTemplate& each) {
		std::string text;
		for (size_t i = 0; i < each.pattern.size(); ++i) {
			text += (each.patternParameter[i] >= 0 ? "?"
				: each.pattern[i].isType ? typeName(each.pattern[i].type) : std::to_string(each.pattern[i].value)) + ",";
		}
		return text;
	};
	ClassTemplate updated = *primary;
	for (auto earlier = updated.specializations.begin(); earlier != updated.specializations.end(); ++earlier) {
		if (shape(**earlier) != shape(specialization)) {
			continue;
		}
		if (declaredOnly) {
			return;
		}
		if ((*earlier)->defined) {
			throw CompileError("redefinition of the " + what.substr(what.find(' ') + 1) + " \"" + spell(specialization) + "\"");
		}
		updated.specializations.erase(earlier);
		break;
	}
	for (const StructDecl& made: _unit.structs) {
		if (made.classTemplate == primary->name && specializationMatches(specialization, made.classArguments, nullptr)) {
			throw CompileError(what.substr(what.find(' ') + 1) + " \"" + spell(specialization) + "\" is declared after an "
				"instance of it was made (\"" + made.name + "\"); mslc makes an instance where the code that names it is read "
				"and does not lower a specialization that comes after, so it refuses this order rather than use the "
				"primary template; declare the specialization before the first use");
		}
	}
	// The definition reads as the primary's does: "struct Name { ... };", the arguments left out.
	specialization.name = primary->name;
	specialization.defined = !declaredOnly;
	if (!declaredOnly) {
		specialization.tokens.assign(_tokens.begin() + first, _tokens.begin() + first + specialization.nameOffset + 1);
		specialization.tokens.insert(specialization.tokens.end(), _tokens.begin() + body, _tokens.begin() + _position);
		specialization.tokens.emplace_back();
		describeClassTemplate(specialization);
	}
	updated.specializations.push_back(std::make_shared<const ClassTemplate>(std::move(specialization)));
	_classTemplates[primary->name] = std::make_shared<const ClassTemplate>(std::move(updated));
}

// Whether the arguments are those a specialization is for, and what its parameters then stand for (in the order of its
// parameters) when bound is given.
bool Parser::specializationMatches(const ClassTemplate& specialization, const std::vector<TemplateArgument>& arguments,
	std::vector<TemplateArgument>* bound) const {
	std::vector<TemplateArgument> taken(specialization.parameters.size());
	for (size_t i = 0; i < arguments.size(); ++i) {
		const int parameter = specialization.patternParameter[i];
		if (parameter >= 0) {
			taken[parameter] = arguments[i];
			continue;
		}
		const TemplateArgument& wanted = specialization.pattern[i];
		if (arguments[i].isType != wanted.isType || (wanted.isType ? typeName(arguments[i].type) != typeName(wanted.type)
			: arguments[i].value != wanted.value)) {
			return false;
		}
	}
	if (bound) {
		*bound = std::move(taken);
	}
	return true;
}

template <typename T> const T* Parser::templateNamed(const std::map<std::string, std::shared_ptr<const T>>& templates,
	const std::vector<std::string>& parts, bool global) const {
	if (templates.empty()) {
		return nullptr;
	}
	std::string resolved;
	if (parts.size() == 1 && !global) {
		if (memberHidesName(parts[0])) {
			return nullptr;
		}
		if (const std::string* bound = blockName(parts[0]); bound && bound->empty()) {
			return nullptr;
		} else if (bound) {
			resolved = *bound;
		}
	}
	if (resolved.empty()) {
		QualifiedName name;
		name.parts = parts;
		name.global = global;
		try {
			resolved = resolveName(name);
		} catch (const CompileError&) {
			return nullptr;
		}
	}
	const auto found = templates.find(resolved);
	return found == templates.end() ? nullptr : found->second.get();
}

const ClassTemplate* Parser::classTemplateNamed(const std::vector<std::string>& parts, bool global) const {
	return templateNamed(_classTemplates, parts, global);
}

const AliasTemplate* Parser::aliasTemplateNamed(const std::vector<std::string>& parts, bool global) const {
	return templateNamed(_aliasTemplates, parts, global);
}

// "<" arguments ">" after the name of a class or alias template, the "<" being the current token.
std::vector<TemplateArgument> Parser::parseTemplateArguments(const std::string& owner) {
	expect(TokenKind::Less, "to open template arguments");
	std::vector<TemplateArgument> arguments;
	if (!at(TokenKind::Greater) && !at(TokenKind::ShiftRight)) {
		do {
			arguments.push_back(parseTemplateArgument(true, true));
		} while (match(TokenKind::Comma));
	}
	closeAngle(("to close the template arguments of \"" + owner + "\"").c_str());
	return arguments;
}

// "using Name = type;" after "template <...>", the "using" being the current token. The type is kept as tokens: what
// it means is known only with the arguments bound.
void Parser::parseAliasTemplate(std::vector<TemplateParameter> parameters) {
	advance();
	if (kind() != TokenKind::Identifier || lookahead().kind != TokenKind::Assign) {
		throw CompileError("expected \"name = type\" after \"using\" in an alias template");
	}
	AliasTemplate alias;
	alias.line = line();
	alias.spelled = std::string(advance().text);
	advance();
	alias.parameters = std::move(parameters);
	for (const TemplateParameter& parameter: alias.parameters) {
		if (parameter.hasDefault) {
			throw CompileError("a default argument of the alias template \"" + alias.spelled + "\" is not lowered");
		}
	}
	const size_t first = _position;
	while (!at(TokenKind::Semicolon)) {
		if (at(TokenKind::EndOfFile)) {
			throw CompileError("expected ';' after the alias template \"" + alias.spelled + "\"");
		}
		advance();
	}
	if (_position == first) {
		throw CompileError("expected a type after the alias template \"" + alias.spelled + " =\"");
	}
	alias.tokens.assign(_tokens.begin() + first, _tokens.begin() + _position);
	alias.tokens.emplace_back();
	advance();
	alias.name = qualify(alias.spelled);
	alias.namespacePath = _namespacePath;
	for (const auto& entry: _declared) {
		alias.declaredBefore.insert(entry.first);
	}
	alias.declaredBefore.insert(alias.name);
	declareName(alias.name, "alias template");
	const std::string name = alias.name;
	_aliasTemplates[name] = std::make_shared<const AliasTemplate>(std::move(alias));
}

// The typedef "Name<arguments>", declared as the alias's type read with the arguments bound, the first time it is
// named. An alias over the parameters of a function template whose signature is being read gets a type that is
// still to be deduced, which a member of an instance cannot be taken from (DependentClassInstance).
std::string Parser::instantiateAlias(const AliasTemplate& alias, std::vector<TemplateArgument> arguments) {
	const std::string quoted = "the alias template \"" + alias.name + "\"";
	if (arguments.size() != alias.parameters.size()) {
		throw ClassTemplateError(quoted + " takes " + std::to_string(alias.parameters.size()) + " arguments, and "
			+ std::to_string(arguments.size()) + " are given");
	}
	for (const TemplateArgument& argument: arguments) {
		if (argument.unbound) {
			throw DependentClassInstance("a use of " + quoted + " that depends on a constant template parameter of a "
				"function template is not lowered yet");
		}
	}
	const auto [spelled, instance] = instanceName(alias, arguments);
	// One first used outside a signature is read again in one, where its target can fail to substitute.
	if (_typedefs.count(instance) && (!_signatureOnly || _substitutedAliases.count(instance))) {
		return instance;
	}
	// An alias that names itself, directly or through others, would never end.
	if (_classDepth >= 64) {
		throw ClassTemplateError("the use of " + quoted + " nests deeper than 64 levels, at \"" + instance + "\"");
	}
	++_classDepth;
	const struct Leave {
		size_t& depth;
		~Leave() { --depth; }
	} leave { _classDepth };
	Type target;
	try {
		const TemplateRead read(*this, alias.tokens, alias, alias.parameters, alias.parameters.size(), arguments);
		ownSubstitutedParameters(alias.parameters, alias.parameters.size());
		target = parseAliasTarget();
		if (!at(TokenKind::EndOfFile)) {
			throw CompileError("unexpected \"" + std::string(current().text) + "\" after the type");
		}
	} catch (const SubstitutionFailure&) {
		throw;
	} catch (const DependentTrait&) {
		throw;
	} catch (const ClassTemplateError&) {
		throw;
	} catch (const CompileError& error) {
		throw ClassTemplateError("in " + quoted + " (declared at line " + std::to_string(alias.line) + "), used as \""
			+ spelled + "\": " + error.what());
	}
	_typedefs[instance] = target;
	_declared[instance] = "typedef";
	if (_signatureOnly) {
		_substitutedAliases.insert(instance);
	}
	return instance;
}

// In a signature, an alias template's target and a class template's default argument are substituted like the
// signature itself, so a member named through their own parameters needs "typename" there too. A class body does
// not: its S<T>::b names a member of the current instantiation.
void Parser::ownSubstitutedParameters(const std::vector<TemplateParameter>& parameters, size_t count) {
	for (size_t i = 0; _signatureOnly && i < count; ++i) {
		_ownTemplateParameters.insert(parameters[i].name);
	}
}

// Whether the declaration that starts here is "template <...> struct Name<...>", a specialization of the class
// template: an instance made before it would use the primary where the specialization is meant.
bool Parser::atSpecializationOf(const ClassTemplate& declaration) const {
	if (!atKeyword("template") || lookahead().kind != TokenKind::Less) {
		return false;
	}
	// The parameter list ends at the ">" that closes the "<" (a ">>" closes two; a ">" inside parentheses is a
	// comparison in a default argument).
	size_t ahead = 1;
	int angles = 0;
	int parentheses = 0;
	do {
		const TokenKind token = lookahead(ahead).kind;
		parentheses += token == TokenKind::LParen ? 1 : token == TokenKind::RParen ? -1 : 0;
		if (parentheses == 0) {
			angles += token == TokenKind::Less ? 1 : token == TokenKind::Greater ? -1 : token == TokenKind::ShiftRight ? -2 : 0;
		}
		++ahead;
	} while (angles > 0 && lookahead(ahead).kind != TokenKind::EndOfFile);
	if (lookahead(ahead).kind != TokenKind::Identifier || lookahead(ahead).text != "struct") {
		return false;
	}
	const size_t name = ahead + 1 + alignasTokensAhead(ahead + 1);
	return lookahead(name).kind == TokenKind::Identifier && lookahead(name).text == declaration.spelled
		&& lookahead(name + 1).kind == TokenKind::Less;
}

// Makes each seed whose class template and argument structs exist and that is not made yet, in order, at the
// start of a declaration. The instance is read as if the program had spelled it here: the same order and
// the same refusals of a name or a using declaration the class template did not see.
void Parser::makeSeeds() {
	const size_t templatesBefore = _unit.templates.size();
	const size_t structsBefore = _unit.structs.size();
	// The member templates of the instances seeds made read the names as they stand when the last of them is made,
	// so that one instance can name another that is made after it (Pow<N> calling Pow<N-1>), also when a seed
	// that waited for its argument struct is made at a later declaration.
	struct Refresh {
		Parser& parser;
		size_t from;
		size_t structsFrom;
		~Refresh() {
			if (parser._unit.structs.size() > structsFrom && std::uncaught_exceptions() == 0) {
				for (size_t i = from; i < parser._unit.templates.size(); ++i) {
					// A generic lambda's template keeps the names where it is written.
					if (!parser._unit.templates[i].lambda) {
						parser._seedMemberTemplates.push_back(i);
					}
				}
				const std::shared_ptr<const void> names = parser.captureNames();
				for (const size_t index: parser._seedMemberTemplates) {
					parser._unit.templates[index].names = names;
				}
			}
		}
	} refresh { *this, templatesBefore, structsBefore };
	for (size_t i = 0; i < _seeds.size(); ++i) {
		if (_seeded[i]) {
			continue;
		}
		const ClassInstanceSeed& seed = _seeds[i];
		if (_position < seed.notBefore) {
			continue;
		}
		const auto found = _classTemplates.find(seed.className);
		if (found == _classTemplates.end() || atSpecializationOf(*found->second)) {
			break;
		}
		bool known = true;
		for (const TemplateArgument& argument: seed.arguments) {
			known = known && (argument.isType ? argument.type.namedType.empty() || _unit.findStruct(argument.type.namedType)
				: true);
		}
		if (!known) {
			break;
		}
		_seeded[i] = true;
		try {
			instantiateClass(*found->second, seed.arguments);
		} catch (const CompileError& error) {
			throw ClassTemplateError(std::string("the instance \"") + seed.instance + "\", named by a function "
				"template: " + error.what());
		}
	}
}

Parser::TemplateRead::TemplateRead(Parser& owner, std::vector<Token> tokens, const TemplateText& definition,
	const std::vector<TemplateParameter>& parameters, size_t count, const std::vector<TemplateArgument>& arguments)
	: parser(owner), definedNames(owner._definedNames) {
	// Before anything changes: a constructor that throws leaves nothing to put back.
	if (arguments.size() != count) {
		throw CompileError("the template \"" + definition.name + "\" takes " + std::to_string(count)
			+ " arguments, and " + std::to_string(arguments.size()) + " are bound");
	}
	for (size_t i = 0; i < count; ++i) {
		if (arguments[i].isType != parameters[i].isType) {
			throw CompileError("the template argument for \"" + parameters[i].name + "\" of \"" + definition.name
				+ "\" has to be " + (parameters[i].isType ? "a type" : "a constant"));
		}
	}
	for (const TemplateParameter& parameter: parameters) {
		Saved entry;
		entry.key = "<template " + parameter.name + ">";
		if (const auto type = parser._typedefs.find(entry.key); type != parser._typedefs.end()) {
			entry.type = type->second;
		}
		if (const auto constant = parser._enumConstants.find(entry.key); constant != parser._enumConstants.end()) {
			entry.constant = constant->second;
		}
		saved.push_back(std::move(entry));
	}
	parser._definedNames = &definition.declaredBefore;
	context.tokens = std::move(tokens);
	reserveSplits(context.tokens);
	context.namespacePath = definition.namespacePath;
	context.blocks.emplace_back();
	parser.swapContext(context);
	parser.bindParameters(definition.name, std::vector<TemplateParameter>(parameters.begin(), parameters.begin() + count),
		arguments);
}

Parser::TemplateRead::~TemplateRead() {
	parser.swapContext(context);
	parser._definedNames = definedNames;
	for (const Saved& entry: saved) {
		entry.type ? void(parser._typedefs[entry.key] = *entry.type) : void(parser._typedefs.erase(entry.key));
		entry.constant ? void(parser._enumConstants[entry.key] = *entry.constant)
			: void(parser._enumConstants.erase(entry.key));
	}
}

// The spelling "Name<arguments>" of an instance and its qualified name. "::" separates a struct's namespace from its
// members everywhere, so an argument's own is not spelled.
std::pair<std::string, std::string> Parser::instanceName(const TemplateText& declaration,
	const std::vector<TemplateArgument>& arguments) const {
	std::string key;
	for (size_t i = 0; i < arguments.size(); ++i) {
		const TemplateArgument& argument = arguments[i];
		std::string text = argument.isType ? typeName(argument.type)
			: (argument.unbound && !argument.valueParam.empty()) ? argument.valueParam
			: std::to_string(argument.value);
		for (size_t at = text.find("::"); at != std::string::npos; at = text.find("::", at + 1)) {
			text.replace(at, 2, "$");
		}
		key += (i ? "," : "") + text;
	}
	const std::string spelled = declaration.spelled + "<" + key + ">";
	return { spelled, declaration.name.substr(0, declaration.name.size() - declaration.spelled.size()) + spelled };
}

// The definition an instance over these arguments reads: the most specialized of the specializations whose arguments
// they match, and the primary template when none does. Null when that is only declared. bound takes what the chosen
// definition's own parameters stand for.
std::shared_ptr<const ClassTemplate> Parser::selectDefinition(const ClassTemplate& primary,
	const std::vector<TemplateArgument>& arguments, std::vector<TemplateArgument>* bound) const {
	// One is more specialized than another when it is concrete wherever the other is: of the ones that match, the
	// one that is concrete at every position another is.
	const auto concreteAt = [](const ClassTemplate& each, size_t i) { return each.patternParameter[i] < 0; };
	std::vector<const ClassTemplate*> matching;
	for (const auto& specialization: primary.specializations) {
		if (specializationMatches(*specialization, arguments, nullptr)) {
			matching.push_back(specialization.get());
		}
	}
	for (const ClassTemplate* candidate: matching) {
		bool best = true;
		for (const ClassTemplate* other: matching) {
			for (size_t i = 0; i < arguments.size(); ++i) {
				best = best && (!concreteAt(*other, i) || concreteAt(*candidate, i));
			}
		}
		if (best) {
			for (const auto& specialization: primary.specializations) {
				if (specialization.get() == candidate) {
					specializationMatches(*candidate, arguments, bound);
					return specialization;
				}
			}
		}
	}
	if (!matching.empty()) {
		throw CompileError("the instance \"" + instanceName(primary, arguments).second + "\" matches " + std::to_string(matching.size())
			+ " specializations of \"" + primary.name + "\", and none of them is more specialized than the others");
	}
	const std::shared_ptr<const ClassTemplate>& own = _classTemplates.at(primary.name);
	if (bound) {
		*bound = arguments;
	}
	return own->defined ? own : nullptr;
}

void Parser::completeTemplateArguments(const ClassTemplate& declaration, const std::string& quoted,
	std::vector<TemplateArgument>& arguments, const std::vector<std::optional<TemplateArgument>>& deduced) {
	const std::vector<TemplateParameter>& parameters = declaration.parameters;
	try {
		for (size_t index = arguments.size(); index < parameters.size(); ++index) {
			const TemplateParameter& parameter = parameters[index];
			if (index < deduced.size() && deduced[index]) {
				arguments.push_back(*deduced[index]);
				continue;
			}
			if (!parameter.hasDefault) {
				throw CompileError("too few template arguments for " + quoted + ": \"" + parameter.name
					+ "\" has no default" + (deduced.empty() ? "" : " and is not deduced"));
			}
			// Only the parameters before this one are in scope.
			const TemplateRead read(*this, parameter.defaultTokens, declaration, parameters, index, arguments);
			ownSubstitutedParameters(parameters, index);
			TemplateArgument argument;
			argument.isType = parameter.isType;
			if (parameter.isType) {
				argument.type = parseType();
				argument.type.aligned = 0;
				if (argument.type.isPointer || argument.type.arrayLength || argument.type.resource != ResourceKind::None
					|| !argument.type.enumName.empty() || argument.type.addressSpace != AddressSpace::None
					|| argument.type.isVolatile) {
					throw CompileError("a default that is a pointer, an array, a resource, an enum, volatile or in "
						"an address space is not lowered");
				}
			} else {
				const ExpressionPtr value = parseAssignment();
				argument.value = value->kind == ExpressionKind::BoolLiteral ? (value->boolValue ? 1 : 0)
					: evaluateConstant(*value, false);
			}
			if (!at(TokenKind::EndOfFile)) {
				throw CompileError("unexpected \"" + std::string(current().text) + "\" in a default argument");
			}
			if (argument.isType && isDeductionMarker(argument.type)) {
				throw CompileError("a default that depends on a function template parameter is not lowered yet");
			}
			arguments.push_back(std::move(argument));
		}
	} catch (const CompileError& error) {
		// In a signature a default that does not substitute takes the template out of the candidates.
		if (_signatureOnly && dynamic_cast<const SubstitutionFailure*>(&error)) {
			throw;
		}
		throw ClassTemplateError("in " + quoted + " (declared at line " + std::to_string(declaration.line) + "): "
			+ error.what());
	}
}

// The struct "Name<arguments>", declared as the template's tokens read with the arguments bound. It is
// an ordinary struct once declared: its fields and its member functions and constructors, which become
// helpers named after it, are read where the template is used, and each distinct argument list is one
// struct. A member function sees what the template's declaration sees: it counts as declared where the
// template is, so a function written after the template is not one it can call.
std::string Parser::instantiateClass(const ClassTemplate& declaration, std::vector<TemplateArgument> arguments,
	const std::string& member) {
	const std::string quoted = "the class template \"" + declaration.name + "\"";
	const std::vector<TemplateParameter>& parameters = declaration.parameters;
	if (arguments.size() > parameters.size()) {
		throw ClassTemplateError(quoted + " takes " + std::to_string(parameters.size()) + " arguments, and "
			+ std::to_string(arguments.size()) + " are given");
	}
	bool dependent = false;
	for (const TemplateArgument& argument: arguments) {
		if (argument.unbound) {
			if (_deducingSignature && !argument.valueParam.empty()) {
				dependent = true;
				continue;
			}
			throw DependentClassInstance("an instance of " + quoted + " that depends on a constant template parameter of a "
				"function template is not lowered yet");
		}
		dependent = dependent || (argument.isType
			&& (isDeductionMarker(argument.type) || argument.type.hasSizeParam()));
	}
	if (dependent && arguments.size() < parameters.size()) {
		throw ClassTemplateError("an instance of " + quoted + " that depends on the parameters of a function "
			"template and leaves an argument to its default is not lowered yet");
	}

	completeTemplateArguments(declaration, quoted, arguments);

	const auto [spelled, instance] = instanceName(declaration, arguments);
	if (dependent) {
		// While a function template's signature is read to deduce its parameters, an instance over one of them
		// is a marker type, like the parameter itself; deduction matches an argument's struct against what it
		// records. No struct is made.
		Type marker;
		marker.namedType = "<" + instance + ">";
		_typedefs[instance] = marker;
		_declared[instance] = "typedef";
		_dependentInstances[marker.namedType] = DependentInstance { declaration.name, arguments };
		return instance;
	}
	if ((_unit.findStruct(instance) && !_broughtStructs.count(instance)) || _classInProgress.count(instance)) {
		return instance;
	}
	if (_frozenClasses) {
		// "Box<T>::k" needs only the member, which an instance made after this template's names were taken has too.
		// A member type that names a struct or enum this parser does not have needs the instance, as any other name.
		if (const auto found = member.empty() ? _structMembers->end() : _structMembers->find(instance + "::" + member);
			found != _structMembers->end()) {
			const std::optional<Type>& alias = found->second.alias;
			if (!alias || (alias->enumName.empty() && (alias->namedType.empty() || _unit.findStruct(alias->namedType)))) {
				return instance;
			}
		}
		if (const auto seeded = _seedKeys.find(instance); seeded != _seedKeys.end() && seeded->second <= _frozenAt) {
			throw ClassTemplateError("the instance \"" + instance + "\" of " + quoted + " is named inside a function "
				"template, but its argument types are declared after the template; declare them above it");
		}
		// Another function template, declared after this one, asked for it first: it is made earlier now.
		throw NeedClassInstance({ declaration.name, arguments, instance, _frozenAt });
	}
	std::vector<TemplateArgument> bound;
	const std::shared_ptr<const ClassTemplate> chosen = selectDefinition(declaration, arguments, &bound);
	if (!chosen) {
		throw ClassTemplateError(quoted + " is declared and not defined, and no specialization of it matches \""
			+ instance + "\"");
	}
	if (!chosen->defined) {
		throw ClassTemplateError("the specialization of " + quoted + " that \"" + instance + "\" names is declared and "
			"not defined");
	}
	const ClassTemplate& definition = *chosen;
	// clang reads a name from the definition, and a function again by argument-dependent lookup where the
	// instance is made. Neither is modelled for what was declared after the template, so a program that
	// could tell the two apart is refused rather than given another function's or constant's value.
	if (usingCount(definition.namespacePath, definition.mentioned, definition.aliasTargets) != definition.usingsBefore) {
		throw ClassTemplateError("a using declaration or directive is made after " + quoted + " in a scope it reads "
			"names from; write it above the template");
	}
	{
		// An unqualified call that is not a member call or a declarator (a member of this is one too) of a name the file declares
		// a function of above the template (a library function is not found this way). Whether anything of that
		// name comes later is known only at the end of the file.
		for (size_t i = 0; i + 1 < definition.tokens.size(); ++i) {
			if (definition.tokens[i].kind != TokenKind::Identifier || definition.tokens[i + 1].kind != TokenKind::LParen
				|| (i > 0 && definition.tokens[i - 1].kind == TokenKind::Identifier
					&& !std::set<std::string_view>{ "return", "else", "case", "do", "throw", "sizeof", "new" }.count(definition.tokens[i - 1].text))
				|| (i > 0 && (definition.tokens[i - 1].kind == TokenKind::Dot || definition.tokens[i - 1].kind == TokenKind::Arrow
					|| definition.tokens[i - 1].kind == TokenKind::ColonColon))) {
				continue;
			}
			const std::string call(definition.tokens[i].text);
			bool declaredAbove = false;
			for (const std::string& key: definition.declaredBefore) {
				const auto kind = _declared.find(key);
				declaredAbove = declaredAbove || (kind != _declared.end() && kind->second == "function"
					&& unqualifiedName(key) == call);
			}
			if (declaredAbove) {
				_adlChecks.push_back({ definition.name, definition.order, call, chosen });
			}
		}
	}
	// Apple stops at 1024.
	if (_classDepth >= 64) {
		throw ClassTemplateError("the instantiation of " + quoted + " nests deeper than 64 levels, at \"" + instance + "\"");
	}

	_spellings->push_back(spelled);
	const std::string_view view = _spellings->back();
	std::vector<Token> tokens = definition.tokens;
	tokens[definition.nameOffset].text = view;
	// The name inside the body means the instance (the injected class name), and is what a constructor is
	// declared by.
	for (size_t i = definition.nameOffset + 1; i + 1 < tokens.size(); ++i) {
		const TokenKind before = tokens[i - 1].kind;
		if (tokens[i].kind == TokenKind::Identifier && tokens[i].text == definition.spelled
			&& before != TokenKind::Dot && before != TokenKind::Arrow && before != TokenKind::ColonColon
			&& tokens[i + 1].kind != TokenKind::Less) {
			tokens[i].text = view;
		}
	}

	const size_t helpersBefore = _unit.helpers.size();
	const size_t templatesBefore = _unit.templates.size();
	const size_t orderBefore = _functionOrder;
	_classInProgress.insert(instance);
	++_classDepth;
	struct Done {
		Parser& parser;
		const std::string& instance;
		~Done() {
			--parser._classDepth;
			parser._classInProgress.erase(instance);
		}
	} done { *this, instance };
	try {
		const TemplateRead read(*this, std::move(tokens), definition, definition.parameters, definition.parameters.size(), bound);
		parseDeclaration();
		if (!at(TokenKind::EndOfFile)) {
			throw CompileError("unexpected \"" + std::string(current().text) + "\" after the template's struct");
		}
	} catch (const CompileError& error) {
		throw ClassTemplateError("in " + quoted + " (declared at line " + std::to_string(definition.line)
			+ "), instantiated as \"" + spelled + "\": " + error.what());
	}
	_functionOrder = orderBefore;
	if (!_unit.findStruct(instance)) {
		throw ClassTemplateError("the instance \"" + instance + "\" of " + quoted + " did not declare a struct");
	}
	for (StructDecl& made: _unit.structs) {
		if (made.name == instance) {
			made.classTemplate = definition.name;
			made.alignment = std::max(made.alignment, definition.inheritedAligned);
			made.classArguments = arguments;
		}
	}
	// An instance's members are where its definition (the primary or the specialization) is declared, so they
	// call the free functions declared above it. A member is visible wherever it can be named (sema).
	const size_t instanceOrder = definition.order;
	for (size_t i = helpersBefore; i < _unit.helpers.size(); ++i) {
		// A nested instance's helpers were stamped with their own template's order when it was made.
		if (!_instanceHelpers.insert(i).second) {
			continue;
		}
		FunctionDecl& member = _unit.helpers[i];
		member.isLocal = true;
		member.order = instanceOrder;
		for (Parameter& parameter: member.parameters) {
			if (parameter.hasDefault) {
				parameter.defaultOrder = instanceOrder;
			}
		}
		member.globalsBefore = definition.globalsBefore;
	}
	// A member function template of the instance is declared where the class template is, and reads the
	// class template's parameters as the instance bound them.
	for (size_t i = templatesBefore; i < _unit.templates.size(); ++i) {
		FunctionTemplate& member = _unit.templates[i];
		// A generic lambda in a member function is declared where that function is.
		if (member.lambda && !member.instanceStamped) {
			member.instanceStamped = true;
			member.order = member.bodyOrder = instanceOrder;
			member.globalsBefore = definition.globalsBefore;
		} else if (member.memberOf == instance) {
			member.order = member.bodyOrder = instanceOrder;
			member.globalsBefore = definition.globalsBefore;
			member.ownerTemplate = chosen;
			member.ownerArguments = bound;
		}
	}
	return instance;
}

// The name in the standard library's namespace that a resolved name denotes, or none when the
// file declares its own: an unqualified name is resolved as spelled, so a local or a declaration
// of that spelling hides the library's.
std::string Parser::libraryName(const std::string& resolved) const {
	if (resolved.rfind("metal::", 0) == 0) {
		return resolved.substr(7);
	}
	if (resolved.find("::") == std::string::npos && kindsOf(resolved).empty() && !isLocal(resolved)
		&& !memberHidesName(resolved)) {
		return resolved;
	}
	return std::string();
}
// numeric_limits<T>::min(), max(), lowest(), epsilon() and infinity() of a scalar T, as a constant T(value), with
// the values C++ gives them ([numeric.limits.members]): min() of a floating-point type is its least positive normal
// value. Only a spelling whose last name is numeric_limits and is followed by "<" is resolved.
ExpressionPtr Parser::tryParseNumericLimit() {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return nullptr;
	}
	size_t last = at(TokenKind::ColonColon) ? 1 : 0;
	while (lookahead(last).kind == TokenKind::Identifier && lookahead(last + 1).kind == TokenKind::ColonColon) {
		last += 2;
	}
	if (lookahead(last).kind != TokenKind::Identifier || lookahead(last).text != "numeric_limits"
		|| lookahead(last + 1).kind != TokenKind::Less) {
		return nullptr;
	}
	if (kind() == TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon
		&& (isLocal("numeric_limits") || memberHidesName("numeric_limits"))) {
		return nullptr;
	}
	size_t nameTokens = 0;
	if (libraryName(peekResolved(nameTokens)) != "numeric_limits") {
		return nullptr;
	}
	const size_t atLine = line();
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	expect(TokenKind::Less, "after \"numeric_limits\"");
	Type type;
	{
		const RestoreFlag noGreater(_noGreater, true);
		type = parseType();
	}
	closeAngle("to close \"numeric_limits<\"");
	expect(TokenKind::ColonColon, "after \"numeric_limits<...>\"");
	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected a member of numeric_limits after \"numeric_limits<...>::\"");
	}
	const std::string member(advance().text);
	if (isDeductionMarker(type)) {
		throw DependentTrait("numeric_limits depends on a type that is not deduced yet");
	}
	const bool lowered = member == "min" || member == "max" || member == "lowest" || member == "epsilon"
		|| member == "infinity";
	if (!lowered) {
		throw CompileError("numeric_limits<...>::" + member + " is not lowered yet; mslc lowers min(), max(), "
			"lowest(), epsilon() and infinity()");
	}
	expect(TokenKind::LParen, ("after \"numeric_limits<...>::" + member + "\"").c_str());
	expect(TokenKind::RParen, ("to close \"numeric_limits<...>::" + member + "(\"").c_str());
	if (type.isPointer || type.arrayLength || type.resource != ResourceKind::None || type.isAtomic
		|| !type.namedType.empty() || !type.enumName.empty() || type.isMatrix()
		|| type.scalar == ScalarKind::Void || type.scalar == ScalarKind::BFloat) {
		throw CompileError("numeric_limits of " + typeName(type) + " is not lowered; mslc takes an "
			"integer, bool or floating-point scalar or vector");
	}

	auto literal = std::make_unique<Expression>();
	literal->line = atLine;
	// A vector type has its element's limits in every component (measured on macOS).
	const ScalarKind scalar = type.scalar;
	const bool floating = scalar == ScalarKind::Half || scalar == ScalarKind::Float || scalar == ScalarKind::Double;
	if (scalar == ScalarKind::Bool && type.vectorWidth == 0) {
		if (member == "epsilon" || member == "infinity") {
			throw CompileError("numeric_limits<bool>::" + member + "() is false; it is not lowered");
		}
		literal->kind = ExpressionKind::BoolLiteral;
		literal->boolValue = member == "max";
		return literal;
	}
	if (scalar == ScalarKind::Bool) {
		throw CompileError("numeric_limits of " + typeName(type) + " is not lowered");
	}
	if (scalar == ScalarKind::Double) {
		throw CompileError("numeric_limits<double> is not lowered yet; mslc has no double literal to hold its values");
	}
	if (floating) {
		const int mantissa = scalar == ScalarKind::Half ? 10 : scalar == ScalarKind::Float ? 23 : 52;
		const int maxExponent = scalar == ScalarKind::Half ? 15 : scalar == ScalarKind::Float ? 127 : 1023;
		const double largest = std::ldexp(2.0 - std::ldexp(1.0, -mantissa), maxExponent);
		literal->kind = ExpressionKind::FloatLiteral;
		literal->floatIsHalf = scalar == ScalarKind::Half;
		literal->floatValue = member == "max" ? largest : member == "lowest" ? -largest
			: member == "min" ? std::ldexp(1.0, 1 - maxExponent) : member == "epsilon" ? std::ldexp(1.0, -mantissa)
			: std::numeric_limits<double>::infinity();
	} else {
		if (member == "epsilon" || member == "infinity") {
			throw CompileError("numeric_limits<" + typeName(type) + ">::" + member + "() is zero for an integer "
				"type; it is not lowered");
		}
		const bool isSigned = scalar == ScalarKind::Char || scalar == ScalarKind::Short || scalar == ScalarKind::Int
			|| scalar == ScalarKind::Long;
		const int bits = scalar == ScalarKind::Char || scalar == ScalarKind::UChar ? 8
			: scalar == ScalarKind::Short || scalar == ScalarKind::UShort ? 16
			: scalar == ScalarKind::Int || scalar == ScalarKind::UInt ? 32 : 64;
		const bool high = member == "max";
		uint64_t value = 0;
		if (isSigned) {
			const int64_t extreme = bits == 64 ? (high ? INT64_MAX : INT64_MIN)
				: (high ? (int64_t(1) << (bits - 1)) - 1 : -(int64_t(1) << (bits - 1)));
			value = static_cast<uint64_t>(extreme);
		} else {
			value = high ? (bits == 64 ? UINT64_MAX : (uint64_t(1) << bits) - 1) : 0;
		}
		// A limit of a type up to 32 bits is an int or uint literal holding its bits, so it needs no 64-bit
		// integers and can take part in a function constant's initialiser.
		literal->kind = ExpressionKind::IntLiteral;
		literal->intValue = bits == 64 ? value : static_cast<uint32_t>(value);
		literal->intKind = bits == 64 ? (isSigned ? ScalarKind::Long : ScalarKind::ULong)
			: (isSigned ? ScalarKind::Int : ScalarKind::UInt);
	}
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Construct;
	expression->line = atLine;
	Type result = type;
	result.isConst = false;
	result.isVolatile = false;
	result.addressSpace = AddressSpace::None;
	expression->constructType = result;
	expression->arguments.push_back(std::move(literal));
	measure(*expression);
	return expression;
}


// "is_same<A, B>::value", "is_same_v<A, B>" and the other one- and two-type predicates, as a bool.
ExpressionPtr Parser::tryParseTraitValue() {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)) {
		return nullptr;
	}
	// Only a spelling that ends in "is_...<" is resolved: resolving every identifier here would throw
	// for a function name that is ambiguous until its arguments choose the overload.
	const auto tokenAt = [&](size_t offset) -> const Token& {
		return _tokens[std::min(_position + offset, _tokens.size() - 1)];
	};
	size_t end = at(TokenKind::ColonColon) ? 1 : 0;
	while (tokenAt(end + 1).kind == TokenKind::ColonColon && tokenAt(end + 2).kind == TokenKind::Identifier) {
		end += 2;
	}
	if (tokenAt(end).kind != TokenKind::Identifier || tokenAt(end).text.rfind("is_", 0) != 0
		|| tokenAt(end + 1).kind != TokenKind::Less) {
		return nullptr;
	}
	size_t nameTokens = 0;
	std::string name = peekResolved(nameTokens);
	name = libraryName(name);
	if (name.rfind("is_", 0) != 0 || lookahead(nameTokens).kind != TokenKind::Less) {
		return nullptr;
	}
	const bool variable = name.size() > 2 && name.compare(name.size() - 2, 2, "_v") == 0;
	const std::string trait = variable ? name.substr(0, name.size() - 2) : name;
	static const std::set<std::string> kTraits = { "is_same", "is_floating_point", "is_integral", "is_arithmetic",
		"is_signed", "is_unsigned", "is_scalar", "is_vector", "is_class", "is_enum", "is_const" };
	if (!kTraits.count(trait)) {
		throw CompileError("the trait \"" + trait + "\" is not lowered; mslc folds is_same, is_floating_point, "
			"is_integral, is_arithmetic, is_signed, is_unsigned, is_scalar, is_vector, is_class, is_enum and is_const");
	}
	const size_t startLine = line();
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	advance();
	std::vector<Type> operands;
	const size_t wanted = trait == "is_same" ? 2 : 1;
	for (;;) {
		const bool outer = _traitOperand;
		_traitOperand = true;
		operands.push_back(parseType());
		_traitOperand = outer;
		if (operands.size() < wanted) {
			expect(TokenKind::Comma, ("between the types of \"" + trait + "\"").c_str());
			continue;
		}
		break;
	}
	closeAngle(("to close the types of \"" + trait + "\"").c_str());
	if (!variable) {
		expect(TokenKind::ColonColon, ("after \"" + trait + "<...>\"").c_str());
		if (!atKeyword("value")) {
			throw CompileError("expected \"value\" after \"" + trait + "<...>::\"");
		}
		advance();
	}
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::BoolLiteral;
	expression->line = startLine;
	try {
		expression->boolValue = traitHolds(trait, operands, _unit);
	} catch (const DependentTrait&) {
		if (!_inEnableIf) {
			throw;
		}
		_dependentCondition = true;
		expression->boolValue = true;
	}
	return expression;
}

// static_assert(condition) or static_assert(condition, "message"), the keyword consumed ([dcl.pre]): the condition is
// an integral constant expression, checked where it is read. A function template's body is read once per instance,
// with its arguments bound, so each instance checks its own; a false one is an error naming the message.
// In a statement (inStatement), two checks are left to the statement's lowering, and returned as the error that
// lowering it is: one in a member function of a class template's instance, whose body is instantiated only where
// the function is used ([temp.inst]) although mslc reads it with the class, and a condition the evaluator cannot
// fold, so a function never lowered is not refused for it. A condition that waits for sizeof of an expression is
// kept on the statement, and lowering folds it.
std::string Parser::parseStaticAssert(bool inStatement, Statement* waiting) {
	const size_t assertLine = line();
	expect(TokenKind::LParen, "after \"static_assert\"");
	ExpressionPtr condition = parseConditional();
	std::string message;
	if (match(TokenKind::Comma)) {
		if (!at(TokenKind::StringLiteral)) {
			throw CompileError("the message of a static_assert has to be a string literal");
		}
		// Adjacent literals are one string ([lex.string]).
		while (at(TokenKind::StringLiteral)) {
			std::string_view text = current().text;
			if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
				text = text.substr(1, text.size() - 2);
			}
			// The simple escapes are read as the characters they stand for ([lex.ccon]); any other is kept as spelled.
			for (size_t i = 0; i < text.size(); ++i) {
				if (text[i] != '\\' || i + 1 == text.size()) {
					message += text[i];
					continue;
				}
				const char escaped = text[++i];
				switch (escaped) {
					case 'n': message += '\n'; break;
					case 't': message += '\t'; break;
					case '"': case '\'': case '\\': case '?': message += escaped; break;
					default: message += '\\'; message += escaped; break;
				}
			}
			advance();
		}
	}
	std::string failure;
	try {
		if (evaluateConstant(*condition, false) == 0) {
			failure = "static assertion failed" + (message.empty() ? std::string() : ": " + message)
				+ " (line " + std::to_string(assertLine) + ")";
		}
	} catch (const CompileError& error) {
		// Only the evaluator's own refusal: a subclass carries something its catcher acts on.
		if (!inStatement || typeid(error) != typeid(CompileError)) {
			throw;
		}
		failure = error.what();
		// The size of an expression is known only to lowering, which folds the condition then.
		if (waiting && failure.rfind("the size of an expression", 0) == 0) {
			waiting->assertCondition = std::move(condition);
			waiting->assertFailure = "static assertion failed" + (message.empty() ? std::string() : ": " + message)
				+ " (line " + std::to_string(assertLine) + ")";
		}
	}
	const bool deferred = inStatement && (!_classInProgress.empty() || failure.rfind("static assertion failed", 0) != 0);
	if (!failure.empty() && !deferred) {
		throw CompileError(failure);
	}
	expect(TokenKind::RParen, "to close \"static_assert(\"");
	expect(TokenKind::Semicolon, "after \"static_assert(...)\"");
	return failure;
}
// QUIRK: Metal's make_signed and make_unsigned map an integer scalar, vector or packed vector to the same shape of
// the other signedness (make_signed of uchar is signed char, and of char is char, which mslc does not tell apart
// from signed char), and drop const and volatile, where C++ keeps them.
// make_unsigned keeps a bool and refuses a floating-point type; make_signed keeps a floating-point type and refuses a
// bool. C++ refuses bool and floating-point in both. The MSL specification lists the traits but not these cases.
// Evidence: black-box observation of Apple's compiler with static_assert(is_same_v<...>) (tier 2; metal 32023.883,
// macOS 26), which reports "no type named 'type' in 'metal::_make_unsigned_impl<float>'" for the refused ones.
// Test: probes trait_make_signed_unsigned and trait_make_*_rejected.
static void changeSignedness(bool toSigned, const Type& operand, Type& result) {
	const std::string name = toSigned ? "make_signed" : "make_unsigned";
	if (operand.matrixColumns || !operand.namedType.empty() || !operand.enumName.empty()) {
		throw CompileError(name + " of " + typeName(operand) + " is not lowered: it takes an integer, bool or "
			"floating-point scalar or vector");
	}
	switch (operand.scalar) {
		case ScalarKind::Char: case ScalarKind::UChar: result.scalar = toSigned ? ScalarKind::Char : ScalarKind::UChar; break;
		case ScalarKind::Short: case ScalarKind::UShort: result.scalar = toSigned ? ScalarKind::Short : ScalarKind::UShort; break;
		case ScalarKind::Int: case ScalarKind::UInt: result.scalar = toSigned ? ScalarKind::Int : ScalarKind::UInt; break;
		case ScalarKind::Long: case ScalarKind::ULong: result.scalar = toSigned ? ScalarKind::Long : ScalarKind::ULong; break;
		case ScalarKind::Bool:
			if (toSigned) {
				throw CompileError("make_signed of bool has no type");
			}
			break;
		case ScalarKind::Half: case ScalarKind::Float: case ScalarKind::Double: case ScalarKind::BFloat:
			if (!toSigned) {
				throw CompileError("make_unsigned of the floating-point type " + typeName(operand) + " has no type");
			}
			break;
		case ScalarKind::Void:
			throw CompileError(name + " of void has no type");
	}
}

// enable_if, make_scalar, make_signed, make_unsigned and conditional, or the _t alias of one, the name consumed and
// "<" next. conditional<B, T, F> is T where the constant B holds and F where it does not ([meta.trans.other]).

// enable_if, enable_if_t, make_scalar and make_scalar_t, the name consumed and "<" next.
void Parser::parseTraitType(const std::string& name, Type& type) {
	const bool alias = name.size() > 2 && name.compare(name.size() - 2, 2, "_t") == 0;
	const bool enableIf = name.rfind("enable_if", 0) == 0;
	expect(TokenKind::Less, ("after \"" + name + "\"").c_str());
	Type result;
	if (enableIf) {
		bool holds = false;
		{
			const RestoreFlag noGreater(_noGreater, true);
			const RestoreFlag inside(_inEnableIf, true);
			const RestoreFlag dependent(_dependentCondition, false);
			const ExpressionPtr condition = parseConditional();
			// A condition that names a type parameter being deduced holds for now: the instance's own
			// signature is read again with the type, and that read decides.
			holds = _dependentCondition || evaluateConstant(*condition, false) != 0;
		}
		result.scalar = ScalarKind::Void;
		if (match(TokenKind::Comma)) {
			result = parseType();
		}
		closeAngle(("to close \"" + name + "<\"").c_str());
		if (!holds) {
			throw SubstitutionFailure("enable_if is not satisfied");
		}
	} else if (name.rfind("conditional", 0) == 0) {
		bool holds = false;
		bool waits = false;
		{
			const RestoreFlag noGreater(_noGreater, true);
			const RestoreFlag dependent(_dependentCondition, false);
			const ExpressionPtr condition = parseConditional();
			waits = _dependentCondition;
			if (waits && !_inEnableIf) {
				throw DependentTrait("conditional depends on a type that is not deduced yet");
			}
			// A condition read before T is deduced, inside an enable_if, holds for now: the instance's signature
			// is read again with the type, and that read decides.
			holds = waits || (condition->kind == ExpressionKind::BoolLiteral ? condition->boolValue
				: evaluateConstant(*condition, false) != 0);
		}
		if (waits) {
			_dependentCondition = true;
		}
		expect(TokenKind::Comma, ("after the condition of \"" + name + "<\"").c_str());
		const Type chosen = parseType();
		expect(TokenKind::Comma, ("between the types of \"" + name + "<\"").c_str());
		const Type other = parseType();
		closeAngle(("to close \"" + name + "<\"").c_str());
		for (const Type* operand: { &chosen, &other }) {
			if (operand->isPointer || operand->arrayLength || operand->resource != ResourceKind::None
				|| operand->isAtomic || operand->addressSpace != AddressSpace::None) {
				throw CompileError(name + " of a pointer, array, texture, sampler, atomic or address-space-qualified "
					"type is not lowered");
			}
		}
		result = holds ? chosen : other;
	} else {
		const Type operand = parseType();
		closeAngle(("to close \"" + name + "<\"").c_str());
		if (isDeductionMarker(operand)) {
			if (!_inEnableIf) {
				throw DependentTrait(name + " depends on a type that is not deduced yet");
			}
			type = operand;
			if (!alias) {
				expect(TokenKind::ColonColon, ("after \"" + name + "<...>\"").c_str());
				if (!atKeyword("type")) {
					throw CompileError("expected \"type\" after \"" + name + "<...>::\"");
				}
				advance();
			}
			return;
		}
		const std::string trait = alias ? name.substr(0, name.size() - 2) : name;
		if (operand.isPointer || operand.arrayLength || operand.resource != ResourceKind::None || operand.isAtomic
			|| operand.addressSpace != AddressSpace::None) {
			throw CompileError(trait + " of a pointer, array, texture, sampler, atomic or address-space-qualified "
				"type is not lowered");
		}
		result = operand;
		result.isConst = false;
		if (trait != "make_scalar") {
			result.isVolatile = false;
		}
		if (trait == "make_scalar") {
			if (result.matrixColumns == 0 && result.namedType.empty() && result.enumName.empty()) {
				result.vectorWidth = 0;
				result.isPacked = false;
			}
		} else {
			changeSignedness(trait == "make_signed", operand, result);
		}
	}
	if (!alias) {
		expect(TokenKind::ColonColon, ("after \"" + name + "<...>\"").c_str());
		if (!atKeyword("type")) {
			throw CompileError("expected \"type\" after \"" + name + "<...>::\"");
		}
		advance();
	}
	const Type qualifiers = type;
	type = result;
	type.isConst = type.isConst || qualifiers.isConst;
	type.isConstexpr = qualifiers.isConstexpr;
	type.addressSpace = qualifiers.addressSpace;
}

} // namespace mslc
