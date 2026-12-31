#include "parser/internal.h"
#include "translation_budget.h"

namespace mslc {

const Token& Parser::lookahead(size_t offset) const {
	const size_t index = _position + offset;
	return index < _tokens.size() ? _tokens[index] : _tokens.back();
}

// <metal_uniform>'s uniform<T> is a hint that every thread of a group holds the same value, and it
// converts to and from T. mslc treats every value as non-uniform already, so uniform<T> is read as T
// and make_uniform(x) as (x). Only a scalar or vector type name (bool, the integer types including
// "unsigned int", half, float, with an optional 2 to 4) is rewritten, as Apple accepts only those; anything
// else is left, and stops the parse as an unknown name. A user's own make_uniform is kept.
void Parser::stripUniform(std::vector<Token>& tokens) {
	const auto is = [&](size_t i, TokenKind kind, std::string_view text = {}) {
		return i < tokens.size() && tokens[i].kind == kind && (text.empty() || tokens[i].text == text);
	};
	bool anyUniform = false;
	bool userMake = false;
	for (size_t i = 0; i < tokens.size(); ++i) {
		anyUniform = anyUniform || is(i, TokenKind::Identifier, "uniform");
		if (is(i, TokenKind::Identifier, "make_uniform") && is(i + 1, TokenKind::LParen)) {
			size_t depth = 0;
			size_t j = i + 1;
			for (; j < tokens.size(); ++j) {
				depth += tokens[j].kind == TokenKind::LParen;
				depth -= tokens[j].kind == TokenKind::RParen;
				if (depth == 0) {
					break;
				}
			}
			userMake = userMake || is(j + 1, TokenKind::LBrace);
		}
	}
	if (!anyUniform && !userMake && std::none_of(tokens.begin(), tokens.end(),
			[](const Token& token) { return token.text == "make_uniform"; })) {
		return;
	}

	std::vector<Token> out;
	out.reserve(tokens.size());
	for (size_t i = 0; i < tokens.size(); ++i) {
		const bool isType = is(i, TokenKind::Identifier, "uniform");
		const bool isMake = is(i, TokenKind::Identifier, "make_uniform");
		if (!isType && !isMake) {
			out.push_back(tokens[i]);
			continue;
		}
		const size_t n = out.size();
		const bool qualified = n >= 2 && out[n - 1].kind == TokenKind::ColonColon && out[n - 2].text == "metal";
		const size_t before = qualified ? n - 2 : n;
		if (isMake) {
			if (userMake || !is(i + 1, TokenKind::LParen)) {
				out.push_back(tokens[i]);
				continue;
			}
			out.resize(before);
			continue;
		}
		// uniform < T > with T a scalar or vector type name, spelled alone or after "metal::". Any other
		// name may be a variable ("uniform < n >> 1"), so it is never read as a template argument.
		size_t at = i + 2;
		if (is(at, TokenKind::Identifier, "metal") && is(at + 1, TokenKind::ColonColon)) {
			at += 2;
		}
		const auto isScalarName = [&](size_t k) {
			static const std::set<std::string_view> names = {"bool", "char", "uchar", "short", "ushort", "int", "uint",
				"long", "ulong", "half", "float", "bfloat"};
			if (!is(k, TokenKind::Identifier)) {
				return false;
			}
			std::string_view name = tokens[k].text;
			if (!name.empty() && isdigit(static_cast<unsigned char>(name.back())) && name.back() >= '2' && name.back() <= '4') {
				name.remove_suffix(1);
			}
			return names.count(name) != 0;
		};
		if (is(at, TokenKind::Identifier, "unsigned")) {
			static const std::set<std::string_view> follow = {"char", "short", "int", "long"};
			if (is(at + 1, TokenKind::Identifier) && follow.count(tokens[at + 1].text)) {
				++at;
			}
		} else if (!isScalarName(at)) {
			out.push_back(tokens[i]);
			continue;
		}
		if (!is(i + 1, TokenKind::Less) || !(is(at + 1, TokenKind::Greater) || is(at + 1, TokenKind::ShiftRight))) {
			out.push_back(tokens[i]);
			continue;
		}
		out.resize(before);
		out.insert(out.end(), tokens.begin() + i + 2, tokens.begin() + at + 1);
		if (tokens[at + 1].kind == TokenKind::ShiftRight) {
			Token rest = tokens[at + 1];
			rest.kind = TokenKind::Greater;
			rest.text = rest.text.substr(1);
			out.push_back(rest);
		}
		i = at + 1;
	}
	tokens = std::move(out);
}

bool Parser::isDiscardFragment(QualifiedName& name) const {
	if (!peekQualifiedName(name) || name.parts.back() != "discard_fragment"
		|| lookahead(name.tokens).kind != TokenKind::LParen
		|| lookahead(name.tokens + 1).kind != TokenKind::RParen) {
		return false;
	}
	return resolveName(name) == "metal::discard_fragment";
}

const Token& Parser::advance() {
	TranslationBudget::currentStep("parser");
	const Token& token = _tokens[_position];
	if (_position + 1 < _tokens.size()) {
		++_position;
	}
	return token;
}

void Parser::expect(TokenKind expected, const char* context) {
	if (!at(expected)) {
		throw CompileError(std::string("expected ") + tokenKindName(expected) + " " + context
			+ ", found " + tokenKindName(kind()) + " \"" + std::string(current().text) + "\"");
	}

	advance();
}

bool Parser::match(TokenKind expected) {
	if (!at(expected)) {
		return false;
	}

	advance();
	return true;
}

bool Parser::atKeyword(const char* text) const {
	return kind() == TokenKind::Identifier && current().text == text;
}

bool Parser::matchIdentifier(const char* text) {
	if (!atKeyword(text)) {
		return false;
	}

	advance();
	return true;
}

const Token& Parser::expectKeyword(const char* text, const char* context) {
	if (!atKeyword(text)) {
		throw CompileError(std::string("expected \"") + text + "\" " + context
			+ ", found \"" + std::string(current().text) + "\"");
	}

	return advance();
}

size_t Parser::line() const {
	return current().line;
}

std::shared_ptr<const Parser::Names> Parser::namesAt(const FunctionTemplate& declaration) {
	if (!declaration.names) {
		Parser replay(*declaration.file);
		if (declaration.functionCopies) {
			replay._sharedHelpers = declaration.functionCopies;
		}
		replay._stopAt = declaration.endAt;
		replay._typeNamedCoherent = declaresTypeCoherent(replay._tokens);
		if (declaration.seeds) {
			replay.setSeeds(*declaration.seeds);
		}
		try {
			while (!replay.at(TokenKind::EndOfFile)) {
				replay.parseTopLevel();
			}
		} catch (const StopParsing&) {
		}
		declaration.names = replay.captureNames();
	}
	return std::static_pointer_cast<const Names>(declaration.names);
}

void Parser::setSeeds(std::vector<ClassInstanceSeed> seeds) {
	_seeds = std::move(seeds);
	_seeded.assign(_seeds.size(), false);
	_seedKeys.clear();
	for (const ClassInstanceSeed& seed: _seeds) {
		_seedKeys[seed.instance] = seed.notBefore;
	}
	_seedList = std::make_shared<const std::vector<ClassInstanceSeed>>(_seeds);
}

TranslationUnit Parser::parse() {
	// Over the tokens, since a template's body is not parsed until it is instantiated.
	_unit.deviceCoherence = spellsDeviceCoherence(_tokens);
	_typeNamedCoherent = declaresTypeCoherent(_tokens);

	_unit.namesPackedType = std::any_of(_tokens.begin(), _tokens.end(), [](const Token& token) {
		Type type;
		return token.text == "packed_vec" || isPackedVectorName(token.text, type);
	});
	while (!at(TokenKind::EndOfFile)) {
		parseTopLevel();
	}

	// clang makes an instance at the end of the file, and an unqualified call in it finds, by argument-dependent
	// lookup, what is declared below the template. Which argument types reach the call is not modelled, so a
	// later function, function template or using declaration of the name refuses the instance (false refusals
	// for an unrelated function of that name in another namespace are the cost).
	// A seeded instance was made where its class template and arguments first exist, which is above the code that
	// needs it, so a name declared between the two is not seen by the lookup that refuses a late name. clang reads
	// names from the class template's definition, so a file-scope name declared after the template that the
	// template spells (as other than a member, or one of its parameters) is refused whenever it is declared.
	for (size_t i = 0; i < _seeds.size(); ++i) {
		if (!_seeded[i]) {
			continue;
		}
		const ClassTemplate& declaration = *selectDefinition(*_classTemplates.at(_seeds[i].className), _seeds[i].arguments, nullptr);
		if (usingCount(declaration.namespacePath, declaration.mentioned, declaration.aliasTargets) != declaration.usingsBefore) {
			throw CompileError("a using declaration or directive is made after the class template \"" + declaration.name
				+ "\" in a scope it reads names from, and a function template names its instance \""
				+ _seeds[i].instance + "\"; write it above the template");
		}
		std::set<std::string> spelled;
		for (size_t t = 0; t < declaration.tokens.size(); ++t) {
			if (declaration.tokens[t].kind == TokenKind::Identifier
				&& (t == 0 || (declaration.tokens[t - 1].kind != TokenKind::Dot && declaration.tokens[t - 1].kind != TokenKind::Arrow))) {
				spelled.insert(std::string(declaration.tokens[t].text));
			}
		}
		for (const TemplateParameter& parameter: declaration.parameters) {
			spelled.erase(parameter.name);
		}
		for (const auto& [key, kind]: _declared) {
			// A struct's member is reached through its struct, which the template does not spell.
			if (kind != "function" && key.find('<') == std::string::npos && !declaration.declaredBefore.count(key)
				&& !_structMembers->count(key)
				&& spelled.count(unqualifiedName(key))) {
				throw CompileError("the name \"" + key + "\" is declared after the class template \""
					+ declaration.name + "\", whose instance \"" + _seeds[i].instance + "\" a function template "
					"names, and the template spells that name; declare it above the template");
			}
		}
	}
	for (const AdlCheck& check: _adlChecks) {
		const auto refuse = [&](const std::string& what) {
			throw CompileError("the " + what + " \"" + check.call + "\" is declared after the class template \""
				+ check.templateName + "\", which calls \"" + check.call + "\": clang finds it by argument-dependent "
				"lookup where the instance is made (at the end of the file), which mslc does not model; declare it "
				"above the template");
		};
		for (const FunctionDecl& later: _unit.helpers) {
			if (later.order > check.order && later.name.find('<') == std::string::npos
				&& unqualifiedName(later.name) == check.call) {
				refuse("function");
			}
		}
		for (const FunctionTemplate& later: _unit.templates) {
			if (later.order > check.order && unqualifiedName(later.name) == check.call) {
				refuse("function template");
			}
		}
		if (usingDeclarationsOf(check.call) > check.definition->usingDeclarationsBefore.at(check.call)) {
			refuse("using declaration of");
		}
	}
	if (!_unit.templates.empty() || !_unit.entryTemplates.empty() || !_unit.specializations.empty()) {
		const auto file = std::make_shared<const std::vector<Token>>(_tokens);
		for (std::deque<FunctionTemplate>* list: { &_unit.templates, &_unit.entryTemplates }) {
			for (FunctionTemplate& declaration: *list) {
				declaration.file = file;
				declaration.seeds = _seedList;
				declaration.members = _structMembers;
				declaration.functionCopies = _sharedHelpers;
				for (const TemplateParameter& parameter: declaration.parameters) {
					if (parameter.defaultFrom) {
						parameter.defaultFrom->file = file;
						parameter.defaultFrom->seeds = _seedList;
					}
				}
			}
		}
		for (ExplicitSpecialization& specialization: _unit.specializations) {
			specialization.declaration.file = file;
			specialization.declaration.seeds = _seedList;
			specialization.declaration.members = _structMembers;
		}
	}
	resolveEntryInstantiations();
	// A definition spelled like its prototype has replaced it and taken its annotation, so one left here would be lost.
	for (const FunctionTemplate& declaration: _unit.entryTemplates) {
		const bool lost = !declaration.hasBody && declaration.userAnnotation && std::any_of(_unit.entryTemplates.begin(),
			_unit.entryTemplates.end(), [&](const FunctionTemplate& other) {
				return other.hasBody && other.name == declaration.name && other.userAnnotation != declaration.userAnnotation;
			});
		if (lost) {
			throw CompileError("the entry-point template \"" + declaration.name + "\" is declared with "
				"[[user_annotation]] and its definition, which is not spelled the same way (parameter names included), "
				"has no such annotation; put the same one on the definition");
		}
	}
	checkHostNames();
	for (const auto& declaration: _declared) {
		_unit.declaredNames.insert(declaration.first);
	}
	for (const auto& [name, constant]: _enumConstants) {
		_unit.enumMembers[constant.owner].emplace_back(name, constant.value);
	}
	return std::move(_unit);
}

// MSL 5.1.10: a host tells entry points apart by host_name, or the source name without one, so those names differ,
// whether or not a stage is selected. Entry points of one source name are C++ overloads, so their parameter types
// differ too. An instantiation's name is the one a host sees, so it takes no part in the second rule.
void Parser::checkHostNames() const {
	std::set<size_t> instantiations;
	for (const PendingEntryInstantiation& pending: _pendingEntryInstantiations) {
		instantiations.insert(pending.slotIndex);
	}
	std::set<std::string> taken;
	std::multimap<std::string, const FunctionDecl*> declared;
	for (size_t i = 0; i < _unit.functions.size(); ++i) {
		const FunctionDecl& function = _unit.functions[i];
		if (!taken.insert(function.apiName()).second) {
			throw CompileError("two entry points are named \"" + function.apiName()
				+ "\"; entry points are identified by name, so the names must differ");
		}
		if (instantiations.count(i)) {
			continue;
		}
		const auto [first, last] = declared.equal_range(function.name);
		// sameParameterTypes also keys helpers, whose signatures leave volatile out, so it is compared here.
		const auto redefines = [&](const auto& other) {
			return sameParameterTypes(*other.second, function) && std::equal(function.parameters.begin(),
				function.parameters.end(), other.second->parameters.begin(), [](const Parameter& a, const Parameter& b) {
					return a.type.isVolatile == b.type.isVolatile || !(a.type.isPointer || a.isReference);
				});
		};
		if (std::any_of(first, last, redefines)) {
			throw CompileError("redefinition of \"" + function.name
				+ "\": two entry points of this name take the same parameter types, whatever their host names");
		}
		declared.emplace(function.name, &function);
	}
}

void Parser::parseDeclaration() {
	if (at(TokenKind::Semicolon)) {
		advance();
		return;
	}

	if ((atKeyword("alignas") && lookahead().kind == TokenKind::LParen) || atAttributedVariable()) {
		const StructHead leading = parseAlignmentSpecifiers();
		if (!atFileScopeConstant()) {
			throw CompileError("alignas or an attribute at the start of a declaration applies to a variable or a tag "
				"type, and a file-scope one is a constant; on a struct write it after \"struct\"");
		}
		parseGlobalDeclaration(leading.requested, leading.aligned);
		return;
	}

	if (matchIdentifier("using")) {
		parseUsing();
		return;
	}

	if (matchIdentifier("static_assert")) {
		parseStaticAssert(false);
		return;
	}

	if (matchIdentifier("namespace")) {
		if (kind() == TokenKind::Identifier && lookahead().kind == TokenKind::Assign) {
			parseNamespaceAlias();
		} else {
			parseNamespace();
		}
		return;
	}

	if (atKeyword("inline") && lookahead().kind == TokenKind::Identifier && lookahead().text == "namespace") {
		advance();
		advance();
		parseNamespace(true);
		return;
	}

	const size_t headLength = atTagKeyword() ? alignasTokensAhead(1) : 0;
	if (atTagKeyword() && lookahead(1 + headLength).kind == TokenKind::Identifier
		&& lookahead(2 + headLength).kind == TokenKind::Semicolon) {
		// "struct Name;" declares a tag without defining it; a use of the type before a definition is not a type.
		// An alignas or aligned on it has to be repeated on the definition (noteTagDeclaration).
		const bool isUnion = advance().text == "union";
		const StructHead head = parseStructHeadAlignment(true);
		const std::string tag = qualify(std::string(advance().text));
		noteTagKind(tag, isUnion);
		if (head.packed) {
			throw CompileError("packed on the declaration of \"" + tag + "\" without a body is not lowered; write it on the definition");
		}
		noteTagDeclaration(tag, head.requested, head.aligned, false);
		declareForwardStruct(tag);
		advance();
		return;
	}

	// "struct F f() {...}" and "struct F *p" name a struct that exists as the type of a declaration.
	if (!atElaboratedStructLocal() && atTagKeyword()) {
		StructDecl decl = parseStructDeclaration(advance().text == "union");
		declareName(decl.name, "struct");
		_unit.structs.push_back(std::move(decl));
		finishStructFunctions(_unit.structs.back());
		resolvePendingTypedefs(_unit.structs.back().name);
		return;
	}

	if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket && tryParseAttributedEntryPoint()) {
		return;
	}

	if (atKeyword("kernel")) {
		advance();
		_unit.functions.push_back(parseFunctionDeclaration(Stage::Kernel));
		return;
	}

	if (atKeyword("vertex")) {
		advance();
		_unit.functions.push_back(parseFunctionDeclaration(Stage::Vertex));
		return;
	}

	if (atKeyword("fragment")) {
		advance();
		_unit.functions.push_back(parseFunctionDeclaration(Stage::Fragment));
		return;
	}

	if (atKeyword("object")) {
		advance();
		_unit.functions.push_back(parseFunctionDeclaration(Stage::Object));
		return;
	}

	if (atKeyword("mesh")) {
		advance();
		_unit.functions.push_back(parseFunctionDeclaration(Stage::Mesh));
		return;
	}

	if (matchIdentifier("typedef")) {
		parseTypedef();
		return;
	}

	if (atKeyword("enum")) {
		bool hadBody = false;
		parseEnumDeclaration(hadBody);
		if (!hadBody) {
			throw CompileError("a bare enum declaration without enumerators is not supported");
		}
		expect(TokenKind::Semicolon, "after an enum declaration; a variable declared with it is not supported");
		return;
	}

	if (atKeyword("template")) {
		parseTemplateDeclaration();
		if (_position == _stopAt) {
			// The instances a function template names are made where it ends, which is where its instance reads them.
			makeSeeds();
			throw StopParsing();
		}
		return;
	}

	rejectDeductionGuide();
	if (tryParseHelperFunction()) {
		return;
	}

	// A file-scope constant. An address space or a type qualifier ahead of the
	// type is what marks one, since a bare "float kX" at file scope is not valid
	// MSL and would otherwise be read as the start of a function's return type.
	if (atFileScopeConstant()) {
		parseGlobalDeclaration();
		return;
	}

	throw CompileError("unexpected \"" + std::string(current().text) + "\" at top level; "
		"expected a struct, kernel, vertex, fragment or helper function declaration");
}

// "__attribute__((aligned(16))) constant float g = 1;": attributes ahead of a declaration that is not a function's,
// which is told by what its declarator reaches first.
bool Parser::atAttributedVariable() const {
	if (!atKeyword("__attribute__")) {
		return false;
	}
	for (size_t i = alignasTokensAhead(0); i != 0; ++i) {
		const TokenKind next = lookahead(i).kind;
		if (next == TokenKind::Assign || next == TokenKind::Semicolon || next == TokenKind::LBracket) {
			return true;
		}
		if (next == TokenKind::LParen || next == TokenKind::LBrace || next == TokenKind::EndOfFile) {
			return false;
		}
	}
	return false;
}

bool Parser::atFileScopeConstant() {
	return libraryResourcePrefixTokens() || (at(TokenKind::Identifier)
		&& (isTypeQualifier(current().text) || addressSpaceFor(current().text) || atCoherentQualifier(_position)
			|| isResourceTypeName(current().text)
			|| (current().text == "metal" && lookahead().kind == TokenKind::ColonColon
				&& lookahead(2).kind == TokenKind::Identifier && isResourceTypeName(lookahead(2).text))));
}

// A struct or enum tag may share its name with a function or a variable.
bool tagBesideObject(std::string_view a, std::string_view b) {
	const auto isTag = [](std::string_view kindName) { return kindName == "struct" || kindName == "enum"; };
	const auto isObject = [](std::string_view kindName) { return kindName == "function" || kindName == "variable"; };
	return (isTag(a) && isObject(b)) || (isObject(a) && isTag(b));
}

// A struct or enum tag beside any other kind at all (a typedef, an enum constant, a
// function or a variable): wider than tagBesideObject. Apple exempts this wherever a
// using declaration brings the tag in, whether beside another using declaration of one
// alias or beside a name the enclosing scope already declared; it does not exempt a tag
// a using declaration already brought in from a later plain declaration of another kind
// (h2/h3), so declareName's own check, and rejectUsingConflict's, keep tagBesideObject.
bool tagBesideNonTag(std::string_view a, std::string_view b) {
	const auto isTag = [](std::string_view kindName) { return kindName == "struct" || kindName == "enum"; };
	return isTag(a) != isTag(b);
}

// "namespace" is consumed. A name declared in the body is stored under its
// qualified name; an anonymous namespace is the namespace "(anonymous namespace)",
// which its enclosing namespace uses, so its names are visible there unqualified.
void Parser::parseNamespace(bool isInline) {
	const NestingScope nesting(*this);

	const size_t outer = _namespacePath.size();
	if (at(TokenKind::LBrace)) {
		_namespacePath.push_back(kAnonymousNamespace);
		NamespaceScope& parent = _scopes[namespacePrefix(outer)];
		const std::string path = namespacePrefix(outer + 1);
		if (std::find(parent.directives.begin(), parent.directives.end(), path) == parent.directives.end()) {
			parent.directives.push_back(path);
		}
		if (isInline && std::find(parent.inlines.begin(), parent.inlines.end(), path) == parent.inlines.end()) {
			if (_namespaces.count(path)) {
				throw CompileError("the anonymous namespace was declared without inline, and a later definition "
					"cannot make it inline");
			}
			parent.inlines.push_back(path);
		}
		if (isInline) {
			_unit.inlineNamespaces.insert(path);
		}
		_namespaces.insert(path);
	} else {
		while (true) {
			if (kind() != TokenKind::Identifier) {
				throw CompileError("expected a namespace name, found " + std::string(tokenKindName(kind())));
			}
			const auto enclosing = _scopes.find(namespacePrefix(_namespacePath.size()));
			if (_namespaceAliases.count(qualify(std::string(current().text)))) {
				throw CompileError("\"" + qualify(std::string(current().text)) + "\" is a namespace alias and cannot also be a namespace");
			}
			if (_declared.count(qualify(std::string(current().text)))
				|| (enclosing != _scopes.end() && enclosing->second.declarations.count(std::string(current().text)))) {
				throw CompileError("\"" + qualify(std::string(current().text)) + "\" is declared and "
					"cannot also be a namespace");
			}
			if (_namespacePath.size() > outer && lookahead().kind == TokenKind::Assign) {
				throw CompileError("a namespace alias is declared with one unqualified name, not \""
					+ namespacePrefix(_namespacePath.size()) + "::" + std::string(current().text) + "\"");
			}
			const std::string path = qualify(std::string(current().text));
			if (_forwardStructs.count(path)) {
				throw CompileError("redefinition of \"" + path + "\" as different kind of symbol: declared as struct "
					"and again as namespace");
			}
			if (isInline) {
				if (lookahead().kind == TokenKind::ColonColon) {
					throw CompileError("a nested namespace definition cannot be inline");
				}
				// The first definition decides: a later one may omit inline, none may add it.
				NamespaceScope& parent = _scopes[namespacePrefix(_namespacePath.size())];
				const auto marked = std::find(parent.inlines.begin(), parent.inlines.end(), path);
				if (marked == parent.inlines.end()) {
					if (_namespaces.count(path)) {
						throw CompileError("\"" + path + "\" was declared as a namespace without inline, and a later "
							"definition cannot make it inline");
					}
					parent.inlines.push_back(path);
				}
				_unit.inlineNamespaces.insert(path);
			}
			_namespacePath.emplace_back(advance().text);
			_namespaces.insert(namespacePrefix(_namespacePath.size()));
			if (!match(TokenKind::ColonColon)) {
				break;
			}
		}
		if (at(TokenKind::LBracket)) {
			throw CompileError("an attribute on a namespace is not supported");
		}
	}

	expect(TokenKind::LBrace, "to open a namespace body");
	while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile)) {
		parseTopLevel();
	}
	expect(TokenKind::RBrace, "to close a namespace body");
	_namespacePath.resize(outer);
}

void Parser::parseNamespaceAlias() {
	const std::string name(advance().text);
	expect(TokenKind::Assign, "after the name of a namespace alias");
	QualifiedName spelledTarget;
	if (!peekQualifiedName(spelledTarget)) {
		throw CompileError("expected the namespace that \"" + name + "\" is an alias of");
	}
	for (size_t i = 0; i < spelledTarget.tokens; ++i) {
		advance();
	}
	expect(TokenKind::Semicolon, "after a namespace alias");
	const std::string spelled = (spelledTarget.global ? "::" : "") + joinParts(spelledTarget.parts, 0, spelledTarget.parts.size());
	std::string target = namespaceOf(spelledTarget, spelledTarget.parts.size(), NamespaceLookup::NamespaceOnly);
	// A lone "metal" no file namespace answers for is the library's, and an alias of it
	// carries that identity (kStdlibNamespace) through chains and nested aliases.
	if (target.empty() && spelledTarget.parts.size() == 1 && spelledTarget.parts.front() == kStdlibNamespace) {
		target = kStdlibNamespace;
	}
	if (target.empty()) {
		throw CompileError("\"" + spelled + "\" is not a namespace the file declares");
	}
	if (!_blocks.empty()) {
		if (_blocks.back().names.count(name)
			|| (_blocks.back().sharesEnclosingScope && _blocks.size() >= 2 && _blocks[_blocks.size() - 2].names.count(name))) {
			throw CompileError("\"" + name + "\" is declared and cannot also be a namespace alias");
		}
		if (const auto [entry, inserted] = _blocks.back().aliases.emplace(name, target); !inserted && entry->second != target) {
			throw CompileError("redefinition of \"" + name + "\" as an alias of another namespace (\"" + target
				+ "\", was \"" + entry->second + "\")");
		}
		return;
	}
	const std::string qualified = qualify(name);
	if (qualified == kStdlibNamespace) {
		throw CompileError("redefinition of \"metal\": it is the standard library's namespace");
	}
	const auto enclosing = _scopes.find(namespacePrefix(_namespacePath.size()));
	if (_declared.count(qualified) || (enclosing != _scopes.end() && enclosing->second.declarations.count(name))) {
		throw CompileError("\"" + qualified + "\" is declared and cannot also be a namespace alias");
	}
	if (_namespaces.count(qualified)) {
		throw CompileError("redefinition of \"" + qualified + "\": a namespace and a namespace alias");
	}
	if (const auto [entry, inserted] = _namespaceAliases.emplace(qualified, target); !inserted && entry->second != target) {
		throw CompileError("redefinition of \"" + name + "\" as an alias of another namespace (\"" + target
			+ "\", was \"" + entry->second + "\")");
	}
}

// The type a "using N = type;" names, up to the ";".
Type Parser::parseAliasTarget() {
	const size_t from = _position;
	const Type target = parseType();
	if (target.isPointer && target.arrayLength) {
		throw CompileError("a type alias of an array of pointers is not supported");
	}
	if (target.addressSpace != AddressSpace::None && !target.isPointer) {
		throw CompileError("a type alias of a type with an address space is not supported");
	}
	// "using U = T;" in an instance, T bound to a struct declared below the template: the target has to be spelled
	// through a parameter or an alias in a block.
	const auto spelledThroughBound = [&] {
		for (size_t i = from; i < _position; ++i) {
			const std::string* bound = _tokens[i].kind == TokenKind::Identifier
				? blockName(std::string(_tokens[i].text)) : nullptr;
			if (bound && (bound->rfind("<template ", 0) == 0 || bound->rfind("<alias ", 0) == 0)) {
				return true;
			}
		}
		return false;
	};
	if (!target.namedType.empty() && !_unit.findStruct(target.namedType) && !isDeductionMarker(target)
		&& !spelledThroughBound()) {
		throw CompileError("unknown type name \"" + target.namedType + "\" in a type alias");
	}
	return target;
}

// "using Name = type;" and "typedef type Name;": a local of the block it is written in, or a name of the namespace.
void Parser::declareAlias(const std::string& spelled, const Type& target) {
	const std::string alias = qualify(spelled);
	if (!_blocks.empty()) {
		// Only a name nothing else has: one that hid or redefined another would need the
		// scope rules the file-scope table does not have. The block's end removes it.
		Type existing;
		if (blockName(spelled) || _blocks.back().aliases.count(spelled) || _declared.count(alias)
			|| _unit.findStruct(alias) || resolveTypeName(alias, existing)) {
			throw CompileError("the alias \"" + spelled + "\" in a function names something already "
				"declared, which mslc does not support");
		}
		// Bound as a template parameter is: a key no spelling reaches, and the block's name for it,
		// so that a namespace's own or an outer T cannot be found instead.
		const std::string key = "<alias " + spelled + ">";
		_typedefs[key] = target;
		_blocks.back().names[spelled] = key;
		_blocks.back().typedefs.push_back(key);
		return;
	}
	registerTypedef(alias, target);
}

// "using" is consumed: "using namespace N;" or "using N::x;".
void Parser::parseUsing() {
	const std::string scope = namespacePrefix(_namespacePath.size());

	if (matchIdentifier("namespace")) {
		QualifiedName name;
		if (!peekQualifiedName(name)) {
			throw CompileError("expected a namespace name after \"using namespace\"");
		}
		for (size_t i = 0; i < name.tokens; ++i) {
			advance();
		}
		const std::string spelled = (name.global ? "::" : "") + joinParts(name.parts, 0, name.parts.size());
		expect(TokenKind::Semicolon, "after a using directive");

		std::vector<std::string>& directives = _blocks.empty() ? _scopes[scope].directives : _blocks.back().directives;
		// A directive for a namespace its scope already nominates changes no lookup ([namespace.udir]), so it is
		// not recorded again: what counts the usings after a class template sees nothing new.
		const auto record = [&directives](const std::string& nominated) {
			if (std::find(directives.begin(), directives.end(), nominated) == directives.end()) {
				directives.push_back(nominated);
			}
		};

		const std::string target = namespaceOf(name, name.parts.size(), NamespaceLookup::NamespaceOnly);
		// A lone "metal" no file namespace answers for is the standard library's own namespace,
		// which nothing is looked up through; a nearer namespace of that name wins over it.
		if (target.empty() && name.parts.size() == 1 && name.parts.front() == kStdlibNamespace) {
			record(kStdlibNamespace);
			return;
		}
		if (target.empty()) {
			throw CompileError("\"" + spelled + "\" is not a namespace the file declares");
		}
		record(target);
		return;
	}

	// "using T = type;" is "typedef type T;".
	if (at(TokenKind::Identifier) && (lookahead().kind == TokenKind::Assign || lookahead().kind == TokenKind::LBracket)) {
		const std::string spelled(advance().text);
		skipStandardAttributes(AttributeTarget::Declaration);
		expect(TokenKind::Assign, "after the name of a type alias");
		// "using B = A;" where A is a struct that is declared and not yet defined, or a typedef that waits for one:
		// B waits for the same struct.
		if (_blocks.empty() && at(TokenKind::Identifier) && lookahead().kind == TokenKind::Semicolon) {
			const std::string waitingOn = qualify(std::string(current().text));
			const auto pending = _pendingTypedefs.find(waitingOn);
			const bool declaredOnly = _forwardStructs.count(waitingOn) && !_unit.findStruct(waitingOn);
			if (pending != _pendingTypedefs.end() || declaredOnly) {
				_pendingTypedefs[qualify(spelled)] = pending != _pendingTypedefs.end() ? pending->second : waitingOn;
				advance();
				advance();
				return;
			}
		}
		// "using B = struct Tag;" before Tag is defined, as "typedef struct Tag B;": both names stay incomplete.
		if (_blocks.empty() && atKeyword("struct") && lookahead().kind == TokenKind::Identifier
			&& lookahead(2).kind == TokenKind::Semicolon) {
			QualifiedName tag;
			tag.parts = {std::string(lookahead().text)};
			// A name declared as something else (an enum, a typedef) is left to the elaborated-type check.
			if (const std::string resolved = resolveName(tag);
				!_unit.findStruct(resolved) && (!_declared.count(resolved) || _forwardStructs.count(resolved))) {
				const std::string declaredTag = _forwardStructs.count(resolved) ? resolved : qualify(tag.parts.front());
				declareForwardStruct(declaredTag);
				_pendingTypedefs[qualify(spelled)] = declaredTag;
				advance();
				advance();
				advance();
				return;
			}
		}
		const Type target = parseAliasTarget();
		expect(TokenKind::Semicolon, "after a type alias");
		declareAlias(spelled, target);
		return;
	}

	QualifiedName name;
	if (!peekQualifiedName(name) || name.parts.size() < 2) {
		throw CompileError("a using declaration has to name a member of a namespace, as \"using N::x;\"");
	}
	for (size_t i = 0; i < name.tokens; ++i) {
		advance();
	}
	expect(TokenKind::Semicolon, "after a using declaration");
	const std::string resolved = resolveName(name);
	// [namespace.udecl]: the library's namespace has to have the name, and each namespace on
	// the way to it, as for any other one. A namespace the file added to metal is its own.
	const std::string libraryPrefix = std::string(kStdlibNamespace) + "::";
	if (resolved.rfind(libraryPrefix, 0) == 0 && !_declared.count(resolved)) {
		std::string scope = kStdlibNamespace;
		size_t at = libraryPrefix.size();
		while (true) {
			const size_t end = resolved.find("::", at);
			const bool last = end == std::string::npos;
			const std::string member = resolved.substr(at, last ? end : end - at);
			const std::string inner = scope + "::" + member;
			const bool libraryHas = stdlibLookup(scope, member).hasName;
			const bool namespaceOfFile = _namespaces.count(inner) > 0;
			if (last ? !libraryHas : !namespaceOfFile && !(libraryHas && stdlibLookup(inner, "").scopeExists)) {
				throw CompileError(std::string(libraryHas || namespaceOfFile ? "\"" + inner + "\" is not a namespace"
					: "no member named \"" + member + "\" in the namespace \"" + scope + "\"")
					+ " (in the using declaration of \"" + resolved + "\")");
			}
			if (last) {
				break;
			}
			scope = inner;
			at = end + 2;
		}
	}
	if (_blocks.empty() && !_declared.count(resolved) && resolved != "metal::discard_fragment") {
		_scopes[scope].stdlibDeclarations[name.parts.back()].insert(resolved);
		return; // a name of the standard library, which is visible already
	}
	if (_blocks.empty()) {
		// [namespace.udecl]: the name must not already be another declaration of this namespace.
		const std::string& last = name.parts.back();
		const std::string own = scope.empty() ? last : scope + "::" + last;
		std::set<std::string>& brought = _scopes[scope].declarations[last];
		// Functions brought in under one name overload, and a tag may sit beside a function
		// or variable; any other pair of kinds is a clash. metal::discard_fragment, which has
		// no kinds, is a function.
		const auto kindsOrFunction = [&](const std::string& target) {
			std::vector<std::string_view> kinds = kindsOf(target);
			if (kinds.empty()) {
				kinds.push_back("function");
			}
			return kinds;
		};
		const auto clash = [&](const std::string& a, const std::string& b) {
			for (const std::string_view x : kindsOrFunction(a)) {
				for (const std::string_view y : kindsOrFunction(b)) {
					if (!(x == "function" && y == "function") && !tagBesideNonTag(x, y)) {
						return true;
					}
				}
			}
			return false;
		};
		for (const std::string& earlier : brought) {
			if (earlier != resolved && clash(earlier, resolved)) {
				throw CompileError("the using declaration of \"" + resolved + "\" conflicts with the using "
					"declaration of \"" + earlier + "\" in the same namespace");
			}
		}
		// An already-declared name's tag is exempt beside any new using-declared kind, not
		// only a function or variable (g6/h1/h4): a using declaration is the direction
		// Apple accepts this in; the other order (h2/h3) stays narrow, in rejectUsingConflict.
		if (const std::vector<std::string_view> kinds = kindsOf(own);
			!kinds.empty() && conflictsWithUsing(own, kinds, resolved, nullptr, true)) {
			throw CompileError("the using declaration of \"" + resolved + "\" conflicts with \"" + own
				+ "\" declared earlier in the same namespace");
		}
		brought.insert(resolved);
		return;
	}
	if (_blocks.back().sharesEnclosingScope && _blocks.size() >= 2) {
		const auto& outer = _blocks[_blocks.size() - 2].names;
		if (const auto found = outer.find(name.parts.back()); found != outer.end() && found->second != resolved) {
			throw CompileError("the using declaration of \"" + resolved + "\" conflicts with \"" + name.parts.back()
				+ "\" declared earlier in the same scope");
		}
	}
	const auto [entry, inserted] = _blocks.back().names.emplace(name.parts.back(), resolved);
	if (!inserted && entry->second != resolved) {
		throw CompileError("the using declaration of \"" + resolved + "\" conflicts with \"" + name.parts.back()
			+ "\" declared earlier in the same scope");
	}
}

// "thread T&" after a function's return type: the function returns a reference, which is read as a T. Apple requires
// the address space. A reference in another space is read the same way; a pointer is not returned here.
void takeReferenceReturn(FunctionDecl& decl, const std::string& quoted) {
	if (decl.returnType.addressSpace == AddressSpace::None) {
		throw CompileError(quoted + " returns a reference without an address space, which MSL requires");
	}
	if (decl.returnType.isPointer) {
		throw CompileError(quoted + " returns a reference to a pointer, which is not lowered yet");
	}
	decl.referenceSpace = decl.returnType.addressSpace;
	decl.returnType.addressSpace = AddressSpace::None;
	decl.returnsReference = true;
}

// A thread pointer to a texture or sampler is a return type: what the function returns is resolved while compiling
// (see the emitter's resourceOf), as a texture local is.
// MSL requires the address space (Apple: "pointer type must have explicit address space qualifier").
bool isResourcePointer(const Type& type) {
	return type.isPointer && type.resource != ResourceKind::None && !type.arrayLength
		&& type.addressSpace == AddressSpace::Thread;
}

void rejectUnloweredReturn(const Type& returned, const std::string& quoted, bool allowStdArray) {
	if (isResourcePointer(returned) || returned.widthNotDeduced() || returned.isUnloweredVector()) {
		return;
	}
	if (returned.isPointer || (returned.arrayLength && !(allowStdArray && returned.isStdArray))
		|| returned.resource != ResourceKind::None
		|| returned.addressSpace != AddressSpace::None) {
		throw CompileError(quoted + " returns a pointer, an array, a texture or sampler, or a value "
			"in an address space, which is not lowered yet; a helper returns a scalar, vector, "
			"matrix or struct value");
	}
}

// The parameters of a helper function, after its opening parenthesis and through
// the closing one.
void Parser::parseHelperParameters(FunctionDecl& decl, const std::string& quoted, bool checkDefaultGap) {
	// "(void)" is an empty parameter list.
	if (atKeyword("void") && lookahead().kind == TokenKind::RParen) {
		advance();
	}

	std::set<std::string> names;
	bool seenDefault = false;
	while (!at(TokenKind::RParen) && !at(TokenKind::EndOfFile)) {
		decl.parameters.push_back(parseParameter(decl.name));
		const Parameter& parameter = decl.parameters.back();
		if (!parameter.name.empty() && !names.insert(parameter.name).second) {
			throw CompileError("redefinition of parameter \"" + parameter.name + "\" of " + quoted);
		}
		if (at(TokenKind::Assign)) {
			parseDefaultArgument(decl.parameters, quoted);
			Parameter& added = decl.parameters.back();
			added.defaultOrder = decl.order;
			if (!_skipDefaults) {
				auto scope = std::make_shared<std::vector<std::pair<std::string, Type>>>();
				scope->reserve(decl.parameters.size());
				for (const Parameter& entry: decl.parameters) {
					scope->emplace_back(entry.name, entry.type);
				}
				added.defaultParameters = std::move(scope);
			}
			seenDefault = true;
		} else if (seenDefault && checkDefaultGap) {
			throw CompileError("the parameter \"" + parameter.name + "\" of " + quoted + " follows one with a default "
				"argument and has none");
		}
		if (!match(TokenKind::Comma)) {
			break;
		}
	}

	expect(TokenKind::RParen, "to close a parameter list");
}

// Every parameter after the first one with a default has one, counting those an earlier declaration gave.
void Parser::requireDefaultsContiguous(const FunctionDecl& decl, const std::string& quoted) {
	bool seenDefault = false;
	for (const Parameter& parameter: decl.parameters) {
		if (parameter.hasDefault) {
			seenDefault = true;
		} else if (seenDefault) {
			throw CompileError("the parameter \"" + parameter.name + "\" of " + quoted + " follows one with a default "
				"argument and has none");
		}
	}
}

// A default may not name a parameter ([dcl.fct.default]), though an unevaluated sizeof operand may.
static void rejectParameterNames(const Expression& expression, const std::vector<Parameter>& parameters,
	const std::string& quoted) {
	if (expression.kind == ExpressionKind::Sizeof) {
		return;
	}
	if (expression.kind == ExpressionKind::Identifier && !expression.fileScope) {
		for (size_t i = 0; i < parameters.size(); ++i) {
			const Parameter& parameter = parameters[i];
			if (!parameter.name.empty() && parameter.name == expression.name) {
				throw CompileError("default argument references parameter \"" + parameter.name + "\" of " + quoted);
			}
		}
	}
	for (const Expression* child: { expression.left.get(), expression.right.get() }) {
		if (child) {
			rejectParameterNames(*child, parameters, quoted);
		}
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		rejectParameterNames(*argument, parameters, quoted);
	}
	for (const InitializerElement& element: expression.elements) {
		rejectParameterNames(*element.value, parameters, quoted);
	}
}

size_t closingAngle(const std::vector<Token>& tokens, size_t less) {
	int angles = 1;
	int parentheses = 0;
	size_t close = less + 1;
	for (; close < tokens.size() && angles > 0; ++close) {
		const TokenKind token = tokens[close].kind;
		if (token == TokenKind::LParen) {
			++parentheses;
		} else if (token == TokenKind::RParen && --parentheses < 0) {
			break;
		} else if (token == TokenKind::EndOfFile) {
			break;
		} else if (parentheses == 0 && (token == TokenKind::Assign || token == TokenKind::Semicolon)) {
			// Template arguments hold no "=": this is the next parameter's default, so the "<" is an operator.
			break;
		} else if (parentheses == 0) {
			angles += token == TokenKind::Less ? 1 : 0;
			angles -= token == TokenKind::Greater ? 1 : 0;
			angles -= token == TokenKind::ShiftRight ? 2 : 0;
		}
	}
	// A ">>" that closes more than was opened ("N < M >> 1") is a shift.
	return angles == 0 ? close - 1 : 0;
}

// "= value" after a helper's parameter. It is read here, where the declaration's names are in scope, and a call
// that leaves the parameter out copies it. A function template's signature read to deduce its parameters has T
// unbound, so the value is skipped and only the flag is kept.
void Parser::parseDefaultArgument(std::vector<Parameter>& parameters, const std::string& quoted) {
	Parameter& parameter = parameters.back();
	advance();
	if (parameter.type.isPointer || parameter.type.arrayLength || parameter.type.resource != ResourceKind::None
		|| parameter.isMutableReference()) {
		throw CompileError("a default argument on the pointer, array, texture, sampler or non-const reference "
			+ (parameter.name.empty() ? std::string("type of an unnamed parameter")
				: "parameter \"" + parameter.name + "\"") + " of " + quoted + " is not lowered");
	}
	parameter.hasDefault = true;
	// Refused where a call takes it, so it is kept as a name for that call to find.
	if (!_skipDefaults && isRefusedDefault(current().text)) {
		const size_t line = current().line;
		parameter.defaultValue = std::shared_ptr<const Expression>(makeIdentifier(std::string(advance().text), line));
		return;
	}
	if (!_skipDefaults) {
		// A default argument is not part of the signature a candidate is removed for.
		const RestoreFlag value(_signatureOnly, false);
		parameter.defaultValue = std::shared_ptr<const Expression>(parseAssignment());
		rejectParameterNames(*parameter.defaultValue, parameters, quoted);
		return;
	}
	// Only brackets nest. A "<" after a name that closes with a ">" before the parameter ends is template
	// arguments, whose commas do not end the default; any other "<" or ">" is an operator.
	int depth = 0;
	TokenKind previous = TokenKind::Assign;
	while (!at(TokenKind::EndOfFile) && !(depth == 0 && (at(TokenKind::Comma) || at(TokenKind::RParen)))) {
		if (at(TokenKind::LParen) || at(TokenKind::LBracket) || at(TokenKind::LBrace)) {
			++depth;
		} else if (at(TokenKind::RParen) || at(TokenKind::RBracket) || at(TokenKind::RBrace)) {
			--depth;
		} else if (at(TokenKind::Less) && previous == TokenKind::Identifier) {
			if (const size_t close = closingAngle(_tokens, _position)) {
				_position = close;
			}
		}
		previous = kind();
		advance();
	}
}

// Skips one bracketed group: the opener is the current token, and the token
// after its closer is the current one on return.
void Parser::skipBalanced(TokenKind open, TokenKind close) {
	int depth = 0;
	while (!at(TokenKind::EndOfFile)) {
		if (at(open)) {
			++depth;
		} else if (at(close) && --depth == 0) {
			advance();
			return;
		}
		advance();
	}
	throw CompileError("unbalanced brackets in a template declaration");
}

// Skips one statement without reading it: a block, a control statement with its body (and else), or tokens up
// to the next ';' outside brackets. For the branch "if constexpr" discards, which is not instantiated.
void Parser::skipStatement() {
	// "[[likely]] {...}": without this the search for ";" below runs past the block into what follows it.
	while (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
		skipBalanced(TokenKind::LBracket, TokenKind::RBracket);
	}
	if (at(TokenKind::LBrace)) {
		skipBalanced(TokenKind::LBrace, TokenKind::RBrace);
		return;
	}
	const auto skipCondition = [&] {
		if (matchIdentifier("constexpr")) {}
		if (!at(TokenKind::LParen)) {
			throw CompileError("expected ( in a statement that an if constexpr discards");
		}
		skipBalanced(TokenKind::LParen, TokenKind::RParen);
	};
	if (atKeyword("if")) {
		advance();
		skipCondition();
		skipStatement();
		if (matchIdentifier("else")) {
			skipStatement();
		}
		return;
	}
	if (atKeyword("for") || atKeyword("while") || atKeyword("switch")) {
		advance();
		skipCondition();
		skipStatement();
		return;
	}
	if (atKeyword("do")) {
		advance();
		skipStatement();
		if (!matchIdentifier("while")) {
			throw CompileError("expected while after the body of a do statement that an if constexpr discards");
		}
		skipCondition();
		expect(TokenKind::Semicolon, "after do-while");
		return;
	}
	int depth = 0;
	while (!at(TokenKind::EndOfFile)) {
		if (at(TokenKind::LParen) || at(TokenKind::LBracket) || at(TokenKind::LBrace)) {
			++depth;
		} else if (at(TokenKind::RParen) || at(TokenKind::RBracket) || at(TokenKind::RBrace)) {
			--depth;
		} else if (at(TokenKind::Semicolon) && depth == 0) {
			advance();
			return;
		}
		advance();
	}
	throw CompileError("unterminated statement that an if constexpr discards");
}

std::shared_ptr<const Parser::Names> Parser::captureNames() const {
	auto names = std::make_shared<Names>();
	names->typedefs = _typedefs;
	names->enumTypes = _enumTypes;
	names->enumConstants = _enumConstants;
	names->enumUnderlying = _enumUnderlying;
	names->enumAligned = _enumAligned;
	names->declared = _declared;
	names->declaredBesideTag = _declaredBesideTag;
	names->namespacePath = _namespacePath;
	names->namespaces = _namespaces;
	names->namespaceAliases = _namespaceAliases;
	names->scopes = _scopes;
	names->structs = _unit.structs;
	names->functionTemplates = _unit.functionTemplates;
	names->entryTemplateNames = _entryTemplateNames;
	names->helperNames = _helperNames;
	names->constructors = _constructors;
	names->classTemplates = _classTemplates;
	names->aliasTemplates = _aliasTemplates;
	names->variableTemplates = _variableTemplates;
	names->memberTypeNames = _memberTypeNames;
	names->constantInts = _constantInts;
	names->globalAlignments = _globalAlignments;
	names->constantIntArrays = _constantIntArrays;
	names->memberTemplateNames = _memberTemplateNames;
	names->seedKeys = _seedKeys;
	names->constantIndexes = _constantIndexes;
	names->typeNamedCoherent = _typeNamedCoherent;
	names->constantValues = _constantValues;
	names->helpers = _carriedHelpers;
	// Each function is copied once, also over the replays of the file that read the names at each template. A later
	// declaration adds defaults to it, so the copy of one with another number of them is replaced, for the names read
	// from there on. Nothing is kept while a class is read, which renames its members afterwards.
	const auto defaults = [](const FunctionDecl& function) {
		return std::count_if(function.parameters.begin(), function.parameters.end(),
			[](const Parameter& parameter) { return parameter.hasDefault; });
	};
	std::vector<std::shared_ptr<const FunctionDecl>>& copies = *_sharedHelpers;
	for (size_t i = 0; i < _unit.helpers.size(); ++i) {
		const FunctionDecl& helper = _unit.helpers[i];
		const std::shared_ptr<const FunctionDecl> copy = i < copies.size() && defaults(*copies[i]) == defaults(helper)
			? copies[i] : std::make_shared<const FunctionDecl>(helper);
		if (_classDepth == 0) {
			if (i < copies.size()) {
				copies[i] = copy;
			} else {
				copies.push_back(copy);
			}
		}
		names->helpers.push_back(copy);
	}
	names->constantSteps = _constantSteps;
	return names;
}

void Parser::restoreNames(const Names& names) {
	_typedefs = names.typedefs;
	_enumTypes = names.enumTypes;
	_enumConstants = names.enumConstants;
	_enumUnderlying = names.enumUnderlying;
	_enumAligned = names.enumAligned;
	_declared = names.declared;
	_declaredBesideTag = names.declaredBesideTag;
	_namespacePath = names.namespacePath;
	_namespaces = names.namespaces;
	_namespaceAliases = names.namespaceAliases;
	_scopes = names.scopes;
	_unit.structs = names.structs;
	_unit.functionTemplates = names.functionTemplates;
	_entryTemplateNames = names.entryTemplateNames;
	_helperNames = names.helperNames;
	_constructors = names.constructors;
	_classTemplates = names.classTemplates;
	_aliasTemplates = names.aliasTemplates;
	_variableTemplates = names.variableTemplates;
	_memberTypeNames = names.memberTypeNames;
	_constantInts = names.constantInts;
	_globalAlignments = names.globalAlignments;
	_constantIntArrays = names.constantIntArrays;
	_memberTemplateNames = names.memberTemplateNames;
	_seedKeys = names.seedKeys;
	_constantIndexes = names.constantIndexes;
	_typeNamedCoherent = names.typeNamedCoherent;
	_constantValues = names.constantValues;
	_carriedHelpers = names.helpers;
	_carriedIndex.clear();
	_constantSteps = names.constantSteps;
	_frozenClasses = true;
}

} // namespace mslc
