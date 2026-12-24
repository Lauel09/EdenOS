#include "parser/internal.h"

#include <functional>

namespace mslc {

void Parser::rejectPack(const std::vector<TemplateParameter>& parameters, const char* owner) {
	if (!parameters.empty() && parameters.back().isPack) {
		throw CompileError(std::string("a parameter pack of ") + owner + " is not lowered; only a function "
			"template takes one");
	}
}

// The parameters of a template, from the "<" to the ">" that closes them.
void Parser::parseTemplateHeader(FunctionTemplate& declaration) {
	expect(TokenKind::Less, "to open a template parameter list");
	std::set<std::string> names;
	for (;;) {
		TemplateParameter parameter;
		if (atKeyword("template")) {
			throw CompileError("a template template parameter is not lowered");
		}
		if (at(TokenKind::Ellipsis)) {
			throw CompileError("a template parameter pack is not lowered");
		}
		if (atKeyword("typename") || atKeyword("class")) {
			advance();
			parameter.isPack = match(TokenKind::Ellipsis);
		} else {
			// A non-type parameter: an integer or a bool. Any other type (a parameter whose type is
			// another parameter, an enum, a pointer) is a template mslc does not instantiate.
			parameter.isType = false;
			const Type type = parseType();
			if (!type.namedType.empty() || type.isVector() || type.isMatrix() || type.isPointer || type.arrayLength
				|| type.resource != ResourceKind::None || !type.enumName.empty() || type.isAtomic || type.isPacked
				|| type.scalar == ScalarKind::Void || type.scalar == ScalarKind::Half || type.scalar == ScalarKind::Float
				|| type.scalar == ScalarKind::Double || type.scalar == ScalarKind::BFloat) {
				throw CompileError("a non-type template parameter of that type is not lowered; mslc takes an "
					"integer or a bool");
			}
			parameter.kind = type.scalar;
			parameter.isPack = match(TokenKind::Ellipsis);
		}
		if (kind() == TokenKind::Identifier) {
			parameter.name = std::string(advance().text);
			if (!names.insert(parameter.name).second) {
				throw CompileError("redeclaration of the template parameter \"" + parameter.name + "\"");
			}
		}
		if (parameter.isPack && (at(TokenKind::Assign) || at(TokenKind::Comma))) {
			throw CompileError("a template parameter pack that is not the last parameter, or has a default, is not "
				"lowered");
		}
		if (match(TokenKind::Assign)) {
			// The default's tokens, up to the "," or ">" that ends it. A "<" inside it opens a nested
			// list; the same ">>" is two closers, and one that would close the header too is refused.
			parameter.hasDefault = true;
			const size_t first = _position;
			size_t angles = 0;
			for (;;) {
				if (at(TokenKind::EndOfFile)) {
					throw CompileError("expected '>' to close a template parameter list");
				}
				if (at(TokenKind::Less)) {
					++angles;
				} else if (at(TokenKind::Greater)) {
					if (angles == 0) {
						break;
					}
					--angles;
				} else if (at(TokenKind::ShiftRight)) {
					if (angles == 0) {
						throw CompileError("unbalanced '>>' in a template parameter list");
					}
					if (angles == 1) {
						// One '>' closes the default's own list and the other the header's: split the token.
						_tokens[_position].kind = TokenKind::Greater;
						_tokens[_position].text = ">";
						_tokens.insert(_tokens.begin() + _position, _tokens[_position]);
						continue;
					}
					angles -= 2;
				} else if (at(TokenKind::Comma) && angles == 0) {
					break;
				} else if (at(TokenKind::LParen)) {
					skipBalanced(TokenKind::LParen, TokenKind::RParen);
					continue;
				}
				advance();
			}
			parameter.defaultTokens.assign(_tokens.begin() + first, _tokens.begin() + _position);
			parameter.defaultTokens.emplace_back();
		}
		declaration.parameters.push_back(std::move(parameter));
		if (match(TokenKind::Comma)) {
			continue;
		}
		if (at(TokenKind::Greater)) {
			advance();
			return;
		}
		throw CompileError("expected '>' to close a template parameter list");
	}
}


Stage stageForKeyword(std::string_view word) {
	return word == "kernel" ? Stage::Kernel : word == "vertex" ? Stage::Vertex
		: word == "fragment" ? Stage::Fragment : Stage::None;
}


namespace {

// One parameter's tokens, its default left out, without its name and a top-level const or volatile. nested
// marks the tokens inside brackets and template arguments, which are kept as they are.
std::string canonicalParameter(std::vector<std::pair<std::string_view, bool>> words, std::string& name) {
	const auto top = [&](size_t i, std::string_view text) { return !words[i].second && words[i].first == text; };
	// Where a const is part of the type: before the last "*", and anywhere with a reference or an array.
	size_t kept = 0;
	for (size_t i = 0; i < words.size(); ++i) {
		// "[[" opens an attribute and no array.
		const bool array = top(i, "[") && i + 1 < words.size() && words[i + 1].first != "[";
		kept = top(i, "&") || top(i, "&&") || array ? words.size() : top(i, "*") ? std::max(kept, i) : kept;
	}
	for (size_t i = words.size(); i-- > kept;) {
		if (top(i, "const") || top(i, "volatile")) {
			words.erase(words.begin() + i);
		}
	}
	// The qualifiers of the type pointed or referred to are written in one order, before it.
	const auto end = std::find_if(words.begin(), words.end(), [](const auto& word) {
		return !word.second && (word.first == "*" || word.first == "&");
	});
	std::sort(words.begin(), std::stable_partition(words.begin(), end, [](const auto& word) {
		return !word.second && (word.first == "const" || word.first == "volatile" || addressSpaceFor(word.first));
	}));
	// The name follows a type, "*" or "&", and ends the parameter or comes before its "[".
	const auto identifier = [](std::string_view word) {
		return std::isalpha(static_cast<unsigned char>(word[0])) || word[0] == '_';
	};
	for (size_t i = 1; i < words.size(); ++i) {
		const std::string_view word = words[i].first;
		const std::string_view before = words[i - 1].first;
		const std::string_view after = i + 1 < words.size() ? words[i + 1].first : std::string_view("[");
		const bool pointed = before == "*" || before == "&" || before == "&&";
		// "const S" and "unsigned int" are types, and so is what follows "::", "struct" or a leading attribute.
		const bool typed = before == ">" || before == "> >" || ((identifier(before) || before[0] == '#')
			&& before != "struct" && before != "enum" && !isTypeQualifier(before) && !addressSpaceFor(before)
			&& !(isIntegerSpecifier(before) && (isTypeName(word) || isIntegerSpecifier(word))));
		if (identifier(word) && !words[i].second && (pointed || typed) && after == "[") {
			name = word;
			words.erase(words.begin() + i);
			break;
		}
	}
	std::string result;
	for (const auto& word: words) {
		result += std::string(word.first) + " ";
	}
	return result == "void " ? std::string() : result;
}

// The last token of the [[...]] list at i, if it names standard attributes only; 0 otherwise.
size_t standardAttributeListEnd(const std::vector<Token>& tokens, size_t i) {
	if (tokens[i].kind != TokenKind::LBracket || tokens[i + 1].kind != TokenKind::LBracket) {
		return 0;
	}
	bool nameExpected = true;
	int depth = 0;
	for (size_t j = i + 2; tokens[j].kind != TokenKind::EndOfFile; ++j) {
		const TokenKind kind = tokens[j].kind;
		if (depth == 0 && kind == TokenKind::RBracket) {
			return j + 1;
		}
		if (depth == 0 && nameExpected) {
			const std::string_view name = tokens[j].text;
			if (name != "maybe_unused" && name != "nodiscard" && name != "deprecated") {
				return 0;
			}
			nameExpected = false;
		}
		if (depth == 0 && kind != TokenKind::Comma && kind != TokenKind::LParen && tokens[j - 1].kind != TokenKind::LBracket
			&& tokens[j - 1].kind != TokenKind::Comma) {
			throw CompileError("expected , or ] after the attribute [[" + std::string(tokens[j - 1].kind == TokenKind::Identifier
				? tokens[j - 1].text : "maybe_unused") + "]]");
		}
		nameExpected = nameExpected || (depth == 0 && kind == TokenKind::Comma);
		depth += kind == TokenKind::LParen ? 1 : kind == TokenKind::RParen ? -1 : 0;
	}
	return 0;
}

// What two declarations of one function template share, from the declarator's tokens [first, end), whose
// parameter list is between open and close. Template parameters are written by position. spans takes where
// the function parameters are, counted from first.
std::string canonicalSignature(const std::vector<Token>& tokens, const std::vector<TemplateParameter>& parameters,
	size_t first, size_t open, size_t close, size_t end, std::vector<FunctionTemplate::ParameterSpan>& spans) {
	std::string result;
	std::deque<std::string> positions;
	for (const TemplateParameter& parameter: parameters) {
		result += parameter.isType ? "typename" : std::string(scalarKindName(parameter.kind));
		result += parameter.isPack ? "...," : ",";
		positions.push_back("#" + std::to_string(positions.size()));
	}
	std::vector<std::pair<std::string_view, bool>> words;
	int depth = 0;
	size_t angleEnd = 0;
	size_t assign = 0;
	for (size_t i = first; i < end; ++i) {
		const TokenKind kind = tokens[i].kind;
		std::string_view text = tokens[i].text;
		if (text == "inline") {
			continue;
		}
		// A list of standard attributes makes no other template.
		if (const size_t last = standardAttributeListEnd(tokens, i)) {
			i = last;
			continue;
		}
		for (size_t p = 0; p < parameters.size() && tokens[i - 1].kind != TokenKind::ColonColon; ++p) {
			text = parameters[p].name == text ? std::string_view(positions[p]) : text;
		}
		text = kind == TokenKind::ShiftRight ? "> >" : text;
		if (i <= open || i > close) {
			result += std::string(text) + " ";
		} else if (i == close || (depth == 0 && i > angleEnd && kind == TokenKind::Comma)) {
			FunctionTemplate::ParameterSpan span { {}, assign, i - first };
			if (const std::string parameter = canonicalParameter(std::move(words), span.name); !parameter.empty()) {
				result += parameter + ",";
				spans.push_back(std::move(span));
			}
			words.clear();
			assign = 0;
		} else {
			depth -= kind == TokenKind::RParen || kind == TokenKind::RBracket || kind == TokenKind::RBrace ? 1 : 0;
			const bool nested = depth > 0 || (angleEnd && i <= angleEnd);
			assign = !assign && !nested && kind == TokenKind::Assign ? i - first : assign;
			if (!assign) {
				words.emplace_back(text, nested);
			}
			if (kind == TokenKind::Less && tokens[i - 1].kind == TokenKind::Identifier) {
				angleEnd = std::max(angleEnd, closingAngle(tokens, i));
			}
			depth += kind == TokenKind::LParen || kind == TokenKind::LBracket || kind == TokenKind::LBrace ? 1 : 0;
		}
	}
	return result;
}

// A dropped declaration's function parameter default, to be read where the kept one stands. Other names may mean
// something else there, so only the declaration's template parameters (renamed to the kept one's), keywords and
// built-in types whose name nothing else has are carried; a default with any other identifier is replaced by a
// refusal to use it.
std::vector<Token> carriedDefault(std::vector<Token> tokens, FunctionTemplate& kept, const FunctionTemplate& dropped,
	const std::function<bool(std::string_view)>& userName, std::deque<std::string>& spellings) {
	static const std::set<std::string_view> keywords = { "sizeof", "alignof", "true", "false", "nullptr",
		"static_cast", "const", "void" };
	const auto builtinType = [&](std::string_view text) {
		ScalarKind kind;
		const auto named = [&](const auto& parameter) { return parameter.name == text; };
		return (isScalarTypeName(text, kind) || isMetalBuiltinTypeName(text)) && !userName(text)
			&& std::none_of(kept.parameters.begin(), kept.parameters.end(), named)
			&& std::none_of(kept.parameterSpans.begin(), kept.parameterSpans.end(), named);
	};
	for (size_t i = 0; i < tokens.size(); ++i) {
		const std::string_view text = tokens[i].text;
		if (tokens[i].kind != TokenKind::Identifier || isRefusedDefault(text)
			|| (i && tokens[i - 1].kind == TokenKind::Dot)) {
			continue;
		}
		const auto own = std::find_if(dropped.parameters.begin(), dropped.parameters.end(),
			[&](const TemplateParameter& parameter) { return parameter.name == text; });
		if (own != dropped.parameters.end()) {
			TemplateParameter& parameter = kept.parameters[own - dropped.parameters.begin()];
			// One the kept declaration leaves unnamed takes a name no source can spell.
			if (parameter.name.empty()) {
				parameter.name = "#" + std::to_string(own - dropped.parameters.begin());
			}
			tokens[i].text = spellings.emplace_back(parameter.name);
		} else if (!builtinType(text) && !isIntegerSpecifier(text) && !keywords.count(text)
			&& !(text == "metal" && i + 1 < tokens.size() && tokens[i + 1].kind == TokenKind::ColonColon)) {
			Token refused = tokens[i];
			refused.text = spellings.emplace_back("#!a default argument of the function template \"" + kept.name
				+ "\" that is given on another declaration and names \"" + std::string(text)
				+ "\" is not lowered; write it on the definition instead");
			// The "=" stays.
			return { tokens.front(), refused };
		}
	}
	return tokens;
}

// Gives the declaration that is kept the default arguments that only the dropped one has.
void mergeDefaults(FunctionTemplate& kept, const FunctionTemplate& dropped,
	const std::function<bool(std::string_view)>& userName, std::deque<std::string>& spellings) {
	std::shared_ptr<FunctionTemplate> giver;
	for (size_t i = 0; i < kept.parameters.size(); ++i) {
		if (!kept.parameters[i].hasDefault && dropped.parameters[i].hasDefault) {
			// One the dropped declaration took from an earlier one is still read there.
			if (!dropped.parameters[i].defaultFrom && !giver) {
				giver = std::make_shared<FunctionTemplate>(dropped);
			}
			kept.parameters[i].defaultFrom = dropped.parameters[i].defaultFrom
				? dropped.parameters[i].defaultFrom : giver;
			kept.parameters[i].hasDefault = true;
		}
	}
	// From the last, so the indices of those before stay good.
	for (size_t i = kept.parameterSpans.size(); i-- > 0;) {
		FunctionTemplate::ParameterSpan& span = kept.parameterSpans[i];
		const FunctionTemplate::ParameterSpan& other = dropped.parameterSpans[i];
		if (span.assign && other.assign) {
			throw CompileError("redefinition of a default argument of the function template \"" + kept.name + "\"");
		}
		if (span.assign || !other.assign) {
			continue;
		}
		const std::vector<Token> added = carriedDefault({ dropped.tokens.begin() + other.assign,
			dropped.tokens.begin() + other.end }, kept, dropped, userName, spellings);
		kept.tokens.insert(kept.tokens.begin() + span.end, added.begin(), added.end());
		span.assign = span.end;
		span.end += added.size();
		for (size_t j = i + 1; j < kept.parameterSpans.size(); ++j) {
			kept.parameterSpans[j].assign += kept.parameterSpans[j].assign ? added.size() : 0;
			kept.parameterSpans[j].end += added.size();
		}
	}
}

} // namespace

// The declarator of a function template, after its header, to the end of its body or ';': fills the
// tokens, the signature and whether it has a body, and returns the name. A member also takes "const" and an
// address space after its parameters.
std::string Parser::readTemplateFunction(FunctionTemplate& declaration, size_t headerStart, bool member,
	std::pair<size_t, size_t>* explicitArguments) {
	// The declarator, up to the parameter list. The name is the identifier right before
	// the first "(" outside angle brackets, and only a group that is followed by what a
	// function can have after its parameters is taken as the list. Attributes are
	// skipped whole, so their own parentheses are never mistaken for it. Any other shape
	// (decltype or typeof in the return type, a parenthesised name) cannot be told apart
	// from it by a rule, so it is refused: a wrong name would let a helper take the call.
	const size_t declaratorStart = _position;
	std::string name;
	size_t angles = 0;
	// An explicit specialization may name its arguments after the name, "f<int>(...)": the name before a
	// "<" at the outermost level, and that group when the parameter list follows it.
	std::string groupName;
	size_t groupStart = 0;
	size_t groupEnd = 0;
	for (;;) {
		if (at(TokenKind::EndOfFile) || at(TokenKind::Semicolon) || at(TokenKind::LBrace)
			|| at(TokenKind::Assign)) {
			throw CompileError("a template declaration that is not a function is not lowered");
		}
		if (at(TokenKind::LParen)) {
			if (angles == 0) {
				if (explicitArguments && !groupName.empty() && name.empty() && groupEnd + 1 == _position) {
					name = groupName;
					*explicitArguments = { groupStart, groupEnd };
				}
				break;
			}
			// A "(" inside the return type's own angle brackets, as in enable_if<(N > 2)>.
			skipBalanced(TokenKind::LParen, TokenKind::RParen);
			continue;
		}
		if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
			skipBalanced(TokenKind::LBracket, TokenKind::RBracket);
			continue;
		}
		if (angles == 0 && atKeyword("alignas") && lookahead().kind == TokenKind::LParen) {
			throw CompileError("alignas does not apply to a function template");
		}
		if (atKeyword("__attribute__") && lookahead().kind == TokenKind::LParen) {
			advance();
			skipBalanced(TokenKind::LParen, TokenKind::RParen);
			continue;
		}
		if (atKeyword("operator")) {
			throw CompileError("an operator template is not lowered");
		}
		if (angles == 0 && !member && kind() == TokenKind::Identifier && declaration.stage == Stage::None
			&& stageForKeyword(current().text) != Stage::None) {
			throw CompileError("an attribute or specifier before \"" + std::string(current().text)
				+ "\" in an entry-point template is not lowered");
		}
		if (at(TokenKind::Less)) {
			if (angles == 0) {
				groupName = name;
				groupStart = _position;
			}
			++angles;
		} else if (at(TokenKind::Greater) && angles > 0) {
			--angles;
			groupEnd = angles == 0 ? _position : groupEnd;
		} else if (at(TokenKind::ShiftRight) && angles > 1) {
			angles -= 2;
			groupEnd = angles == 0 ? _position : groupEnd;
		}
		name = kind() == TokenKind::Identifier ? std::string(current().text) : std::string();
		advance();
	}
	if (name.empty()) {
		throw CompileError("a template declaration that is not a function is not lowered");
	}
	const auto notNameable = [&] {
		return CompileError("the declarator of the template \"" + name + "\" is not a shape mslc can name "
			"the function in (a decltype or typeof return type, or a parenthesised name); it is not lowered");
	};
	// Defence in depth: the follower and second-group checks below already refuse these.
	if (name == "decltype" || name == "__typeof__" || name == "typeof" || name == "sizeof"
		|| name == "alignof" || name == "noexcept") {
		throw notNameable();
	}
	if (declaration.constructorMember && (lookahead().kind == TokenKind::RParen
			|| (lookahead().kind == TokenKind::Identifier && lookahead().text == "void"
				&& lookahead(2).kind == TokenKind::RParen))) {
		throw CompileError("constructor template \"" + name + "\" takes no arguments, which is not lowered yet");
	}

	const size_t open = _position;
	skipBalanced(TokenKind::LParen, TokenKind::RParen);
	const size_t close = _position - 1;
	if (!(at(TokenKind::EndOfFile) || at(TokenKind::LBrace) || at(TokenKind::Semicolon) || at(TokenKind::Assign)
		|| at(TokenKind::Arrow) || atKeyword("__attribute__")
		|| (member && (atKeyword("const") || atKeyword("volatile") || addressSpaceFor(current().text)))
		|| (declaration.constructorMember && at(TokenKind::Colon)))) {
		throw notNameable();
	}
	// To the body or ';'. A real parameter list is never followed by a second group
	// before a trailing return type, so one means the first was a decltype or a name.
	if (declaration.constructorMember && at(TokenKind::Colon)) {
		advance();
		while (kind() == TokenKind::Identifier
			&& (lookahead().kind == TokenKind::LParen || lookahead().kind == TokenKind::LBrace)) {
			advance();
			if (at(TokenKind::LParen)) {
				skipBalanced(TokenKind::LParen, TokenKind::RParen);
			} else {
				skipBalanced(TokenKind::LBrace, TokenKind::RBrace);
			}
			if (!match(TokenKind::Comma)) {
				break;
			}
		}
	}
	while (!at(TokenKind::LBrace) && !at(TokenKind::Semicolon)) {
		if (at(TokenKind::EndOfFile)) {
			throw CompileError("expected a body or ';' after the template function \"" + name + "\"");
		}
		if (at(TokenKind::Arrow)) {
			while (!at(TokenKind::LBrace) && !at(TokenKind::Semicolon) && !at(TokenKind::EndOfFile)) {
				advance();
			}
			continue;
		}
		if (atKeyword("__attribute__") && lookahead().kind == TokenKind::LParen) {
			advance();
			skipBalanced(TokenKind::LParen, TokenKind::RParen);
		} else if (at(TokenKind::LParen)) {
			throw notNameable();
		} else {
			advance();
		}
	}
	const size_t signatureEnd = _position;
	declaration.hasBody = at(TokenKind::LBrace);
	if (declaration.hasBody) {
		skipBalanced(TokenKind::LBrace, TokenKind::RBrace);
	} else {
		advance();
	}

	declaration.signature = canonicalSignature(_tokens, declaration.parameters, declaratorStart, open, close,
		signatureEnd, declaration.parameterSpans);
	declaration.tokens.assign(_tokens.begin() + declaratorStart, _tokens.begin() + _position);
	declaration.tokens.emplace_back();
	refuseBarePointers(headerStart, typeParameterNames(declaration.parameters));
	return name;
}

std::set<std::string> Parser::typeParameterNames(const std::vector<TemplateParameter>& parameters) {
	std::set<std::string> names;
	for (const TemplateParameter& parameter: parameters) {
		if (parameter.isType && !parameter.name.empty()) {
			names.insert(parameter.name);
		}
	}
	return names;
}

// A template is kept as tokens until it is instantiated, and Apple refuses a pointer without an address space where
// the template is written. So the tokens from first to the cursor are read for the one spelling that is certain to
// be a pointer declarator: a "*" straight after a builtin type name or a type parameter of the template (and its
// const or volatile), neither of which can be the left operand of a multiplication. A pointer to any other type
// (a struct, "Box<T> *") is only found when the template is instantiated.
void Parser::refuseBarePointers(size_t first, const std::set<std::string>& typeParameters) {
	const auto word = [&](size_t i) { return _tokens[i].kind == TokenKind::Identifier ? _tokens[i].text : std::string_view(); };
	for (size_t star = first + 1; star < _position; ++star) {
		if (_tokens[star].kind != TokenKind::Star) {
			continue;
		}
		size_t name = star - 1;
		while (name > first && (word(name) == "const" || word(name) == "volatile")) {
			--name;
		}
		if (!isTypeName(word(name)) && !isIntegerSpecifier(word(name)) && !typeParameters.count(std::string(word(name)))) {
			continue;
		}
		// "metal::float4 *" is the builtin type too; any other qualified or member name is left alone.
		size_t before = name - 1;
		if (_tokens[before].kind == TokenKind::ColonColon && before > first + 1 && word(before - 1) == kStdlibNamespace) {
			before -= 2;
		}
		const TokenKind joined = _tokens[before].kind;
		if (joined == TokenKind::ColonColon || joined == TokenKind::Dot || joined == TokenKind::Arrow) {
			continue;
		}
		bool spaced = false;
		for (; before > first && (addressSpaceFor(word(before)) || isTypeQualifier(word(before))
			|| isIntegerSpecifier(word(before)) || word(before) == "typename" || word(before) == "coherent"); --before) {
			spaced = spaced || addressSpaceFor(word(before)).has_value();
		}
		if (!spaced) {
			_position = star;
			throw CompileError("pointer type must have explicit address space qualifier");
		}
	}
}

// "typedef decltype(entry<args>) name;" after "typedef": the function type of one specialisation of an
// entry-point template. Its only use is the type of an explicit instantiation ("template [[host_name]] kernel
// name entry<args>;"), where it stands for the parameter list, so that is all that is kept. A decltype of
// anything else (an expression, a helper) is refused rather than guessed.
void Parser::parseFunctionTypeTypedef() {
	advance();
	expect(TokenKind::LParen, "after decltype");
	QualifiedName spelled;
	if (!peekQualifiedName(spelled) || lookahead(spelled.tokens).kind != TokenKind::Less) {
		throw CompileError("a typedef of decltype is lowered only for an entry-point template and its arguments, "
			"as in decltype(kernel_name<float, 1>)");
	}
	for (size_t i = 0; i < spelled.tokens; ++i) {
		advance();
	}
	const std::string spelledText = (spelled.global ? "::" : "") + joinParts(spelled.parts, 0, spelled.parts.size());
	std::vector<std::string> alternatives;
	std::set<std::string> candidateNames { resolveName(spelled, &alternatives) };
	candidateNames.insert(alternatives.begin(), alternatives.end());
	if (std::none_of(candidateNames.begin(), candidateNames.end(),
		[&](const std::string& each) { return _entryTemplateNames.count(each) != 0; })) {
		throw CompileError("a typedef of decltype(\"" + spelledText + "<...>\") is lowered only for an "
			"entry-point template, and \"" + spelledText + "\" is not one");
	}
	std::vector<TemplateArgument> explicitArgs;
	advance();
	if (!at(TokenKind::Greater) && !at(TokenKind::ShiftRight)) {
		do { explicitArgs.push_back(parseTemplateArgument()); } while (match(TokenKind::Comma));
	}
	closeAngle(("to close the template arguments of \"" + spelledText + "\"").c_str());
	expect(TokenKind::RParen, "to close decltype");
	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected a typedef name after decltype(...)");
	}
	const size_t line = this->line();
	const std::string name = qualify(std::string(advance().text));
	expect(TokenKind::Semicolon, "after a typedef of decltype");

	declareName(name, "typedef");
	_functionTypedefs[name] = { std::move(candidateNames), std::move(explicitArgs), spelledText, line, std::nullopt };
}

// The signature a decltype typedef names, read from the entry template once every template is known
// (the templates hold no tokens to instantiate from until the file ends).
const FunctionDecl& Parser::functionTypedefSignature(FunctionTypedef& typedefinition) {
	if (typedefinition.signature) {
		return *typedefinition.signature;
	}
	const std::string& spelledText = typedefinition.spelled;
	std::optional<FunctionDecl> chosen;
	for (const FunctionTemplate& tmpl: _unit.entryTemplates) {
		if (!typedefinition.candidateNames.count(tmpl.name) || typedefinition.arguments.size() > tmpl.parameters.size()) {
			continue;
		}
		std::vector<TemplateArgument> arguments(tmpl.parameters.size());
		bool fits = true;
		for (size_t i = 0; i < tmpl.parameters.size() && fits; ++i) {
			const TemplateParameter& parameter = tmpl.parameters[i];
			if (i < typedefinition.arguments.size()) {
				arguments[i] = typedefinition.arguments[i];
				fits = arguments[i].isType == parameter.isType
					&& (parameter.isType || fitsNonTypeTemplateConstant(parameter.kind, arguments[i].value));
			} else if (parameter.hasDefault) {
				try {
					arguments[i] = templateDefault(tmpl, i, arguments);
				} catch (const SubstitutionFailure&) {
					fits = false;
				}
			} else {
				fits = false;
			}
		}
		if (!fits) {
			continue;
		}
		try {
			FunctionDecl signature = instantiateTemplate(tmpl, arguments, false, _unit);
			if (chosen) {
				throw CompileError("decltype(\"" + spelledText + "<...>\") names more than one entry-point template");
			}
			chosen = std::move(signature);
		} catch (const SubstitutionFailure&) {
		}
	}
	if (!chosen) {
		throw CompileError("decltype(\"" + spelledText + "<...>\") at line " + std::to_string(typedefinition.line)
			+ " does not name an entry-point template that these arguments fully specify");
	}
	typedefinition.signature = std::move(chosen);
	return *typedefinition.signature;
}

// "template RET name<arguments>(parameters);" of a helper function template, or
// "template [[host_name("...")]] stage RET name<arguments>(parameters);" of an entry point.
// Entry-point instantiations are queued and lowered into _unit.functions at the end of parse().
void Parser::parseExplicitInstantiation() {
	const size_t startLine = line();
	std::optional<std::string> hostName;
	std::optional<std::string> annotation;
	Stage stage = Stage::None;
	const auto takeStage = [&](Stage named) {
		if (stage != Stage::None && stage != named) {
			throw CompileError("an explicit template instantiation names two stages");
		}
		stage = named;
	};
	std::set<std::string> seen;
	while (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
		parseAttributeList(seen, [&](const std::string& name, std::optional<uint32_t> argument, const std::string& text) {
			if (name == "host_name") {
				if (text.empty()) { throw CompileError("[[host_name]] needs a string literal argument"); }
				hostName = text;
			} else if (name == "user_annotation") {
				if (text.empty()) { throw CompileError("[[user_annotation]] needs a string literal argument"); }
				annotation = text;
			} else if (!argument && stageForKeyword(name) != Stage::None) {
				takeStage(stageForKeyword(name));
			} else {
				throw CompileError("attribute \"" + name + "\" on an explicit template instantiation is not lowered");
			}
		});
	}
	if (const Stage keyword = kind() == TokenKind::Identifier ? stageForKeyword(current().text) : Stage::None;
		keyword != Stage::None) {
		takeStage(keyword);
		advance();
	}
	if (stage != Stage::None) {
		if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
			throw CompileError("an attribute list cannot appear after the stage keyword; write it before the keyword");
		}
		if (atKeyword("inline") || atKeyword("static") || atKeyword("constexpr") || at(TokenKind::LBracket) || atKeyword("auto")) {
			throw CompileError("invalid specifier or attribute in an explicit template instantiation");
		}
		// "template kernel name_t entry<args>;": the type is a decltype typedef, and stands for the parameter list.
		std::string functionType;
		QualifiedName typeSpelled;
		if (kind() == TokenKind::Identifier && peekQualifiedName(typeSpelled)) {
			const auto found = _functionTypedefs.find(resolveName(typeSpelled));
			if (found != _functionTypedefs.end()) {
				functionType = found->first;
				for (size_t i = 0; i < typeSpelled.tokens; ++i) { advance(); }
			}
		}
		const Type returnType = functionType.empty() ? parseType() : Type();
		QualifiedName spelled;
		if (!peekQualifiedName(spelled)) { throw CompileError("expected a function template name in an explicit template instantiation"); }
		for (size_t i = 0; i < spelled.tokens; ++i) { advance(); }
		const std::string spelledText = (spelled.global ? "::" : "") + joinParts(spelled.parts, 0, spelled.parts.size());
		std::vector<std::string> alternatives;
		std::set<std::string> candidateNames { resolveName(spelled, &alternatives) };
		candidateNames.insert(alternatives.begin(), alternatives.end());
		if (std::none_of(candidateNames.begin(), candidateNames.end(),
			[&](const std::string& each) { return _entryTemplateNames.count(each) != 0; })) {
			throw CompileError("an explicit instantiation of \"" + spelledText + "\" does not name an entry-point template");
		}
		std::vector<TemplateArgument> explicitArgs;
		if (match(TokenKind::Less)) {
			if (!at(TokenKind::Greater) && !at(TokenKind::ShiftRight)) {
				do { explicitArgs.push_back(parseTemplateArgument()); } while (match(TokenKind::Comma));
			}
			closeAngle(("to close explicit template arguments of \"" + spelledText + "\"").c_str());
		}
		std::vector<Parameter> instParams;
		if (functionType.empty()) {
			expect(TokenKind::LParen, "to open the parameters of an explicit template instantiation");
			const LocalScope parameters(*this);
			parseEntryParameterList(instParams, "explicit instantiation \"" + spelledText + "\"", true);
		}
		if (at(TokenKind::LBrace) || at(TokenKind::LBracket) || at(TokenKind::Arrow)) {
			throw CompileError(at(TokenKind::LBrace) ? "an explicit template instantiation cannot have a definition"
				: "an attribute or trailing return type after an explicit template instantiation is not lowered");
		}
		expect(TokenKind::Semicolon, "after an explicit template instantiation");
		_pendingEntryInstantiations.push_back({ _unit.functions.size(), startLine, stage, hostName,
			spelledText, std::move(candidateNames), returnType, std::move(explicitArgs), std::move(instParams), functionType,
			std::move(annotation) });
		_unit.functions.push_back({ stage, {}, hostName.value_or(std::string()), {}, {}, startLine });
		return;
	}
	if (hostName) { throw CompileError("[[host_name]] is only supported on an explicit instantiation of an entry point"); }
	if (annotation) { throw CompileError("[[user_annotation]] is only supported on an explicit instantiation of an entry point"); }

	// The parameter list is the first "(" outside template argument lists; list is where the last of those opens.
	size_t open = 0;
	size_t list = 0;
	for (size_t angles = 0, parentheses = 0;; ++open) {
		const Token& token = lookahead(open);
		if (token.kind == TokenKind::EndOfFile || token.kind == TokenKind::Semicolon) {
			throw CompileError("an explicit template instantiation is not lowered");
		}
		if (token.kind == TokenKind::LBracket || (token.kind == TokenKind::Identifier
			&& (token.text == "kernel" || token.text == "vertex" || token.text == "fragment"))) {
			throw CompileError("an explicit template instantiation of an entry point is not lowered");
		}
		if (token.kind == TokenKind::LParen) {
			if (angles == 0 && parentheses == 0) {
				break;
			}
			++parentheses;
		} else if (token.kind == TokenKind::RParen) {
			parentheses -= parentheses > 0;
		} else if (parentheses == 0) {
			if (token.kind == TokenKind::Less && angles++ == 0) {
				list = open;
			} else if (token.kind == TokenKind::Greater && angles > 0) {
				--angles;
			} else if (token.kind == TokenKind::ShiftRight && angles > 1) {
				angles -= 2;
			}
		}
	}
	size_t name = open;
	if (name > 0 && (lookahead(name - 1).kind == TokenKind::Greater || lookahead(name - 1).kind == TokenKind::ShiftRight)) {
		name = list;
	}
	if (name == 0 || lookahead(name - 1).kind != TokenKind::Identifier
		|| (name > 1 && lookahead(name - 2).kind == TokenKind::ColonColon)) {
		throw CompileError("an explicit template instantiation is not lowered");
	}
	const std::string spelled(lookahead(name - 1).text);
	if (!_unit.functionTemplates.count(qualify(spelled)) && !_unit.functionTemplates.count(spelled)) {
		if (_entryTemplateNames.count(qualify(spelled)) || _entryTemplateNames.count(spelled)) {
			throw CompileError("an explicit template instantiation of entry-point template \"" + spelled
				+ "\" needs its stage keyword");
		}
		throw CompileError("an explicit instantiation of \"" + spelled + "\" does not name a function template");
	}
	while (!at(TokenKind::Semicolon)) {
		if (at(TokenKind::EndOfFile)) {
			throw CompileError("an explicit template instantiation is not terminated");
		}
		advance();
	}
	advance();
}

// "template" at file scope: a function template. It is parsed far enough to know its parameters,
// its name and where it ends; the tokens and the name state are kept, and a call that selects it
// has it re-parsed with its arguments bound (instantiateTemplate). A body is only meaningful with
// arguments (a dependent name has no type until then), so one that is never instantiated needs
// nothing more, as in clang.
void Parser::parseTemplateDeclaration() {
	advance();
	if (!at(TokenKind::Less)) {
		parseExplicitInstantiation();
		return;
	}
	if (lookahead().kind == TokenKind::Greater) {
		const size_t headerStart = _position;
		parseExplicitSpecialization(headerStart);
		refuseBarePointers(headerStart, {});
		return;
	}

	FunctionTemplate declaration;
	declaration.line = line();
	const size_t headerStart = _position;
	parseTemplateHeader(declaration);

	if (atKeyword("struct") || atKeyword("class") || atKeyword("union")) {
		const std::set<std::string> typeParameters = typeParameterNames(declaration.parameters);
		ClassTemplate classDeclaration;
		classDeclaration.line = declaration.line;
		classDeclaration.parameters = std::move(declaration.parameters);
		rejectPack(classDeclaration.parameters, "a class template");
		parseClassTemplate(classDeclaration);
		refuseBarePointers(headerStart, typeParameters);
		return;
	}
	if (atKeyword("using")) {
		const std::set<std::string> typeParameters = typeParameterNames(declaration.parameters);
		rejectPack(declaration.parameters, "an alias template");
		parseAliasTemplate(std::move(declaration.parameters));
		refuseBarePointers(headerStart, typeParameters);
		return;
	}
	if (atKeyword("template")) {
		throw CompileError("a template template declaration is not lowered");
	}
	rejectDeductionGuide();
	if (variableTemplateDeclarator()) {
		const std::set<std::string> typeParameters = typeParameterNames(declaration.parameters);
		ClassTemplate variable;
		variable.line = declaration.line;
		variable.parameters = std::move(declaration.parameters);
		parseVariableTemplate(variable);
		refuseBarePointers(headerStart, typeParameters);
		return;
	}

	const size_t listStart = _position;
	declaration.stage = parseEntryTemplateAttributes(declaration);
	const size_t listEnd = _position;
	const std::string stageName = declaration.stage == Stage::Kernel ? "kernel"
		: declaration.stage == Stage::Vertex ? "vertex" : "fragment";
	if (declaration.stage != Stage::None
		&& std::find(_namespacePath.begin(), _namespacePath.end(), kAnonymousNamespace) != _namespacePath.end()) {
		throw CompileError(stageName + " function cannot be declared in anonymous namespace");
	}
	const bool keyword = kind() == TokenKind::Identifier && stageForKeyword(current().text) != Stage::None;

	const std::string name = readTemplateFunction(declaration, headerStart, false);
	// A prototype and its definition spell one signature whether the stage is in a list or a keyword. The list is
	// not part of the signature and the keyword is, after the template parameters.
	if (listEnd != listStart && !keyword) {
		size_t prefix = 0;
		for (size_t i = 0; i < declaration.parameters.size(); ++i) {
			prefix = declaration.signature.find(',', prefix) + 1;
		}
		declaration.signature.insert(prefix, stageName + " ");
	}

	const std::string qualified = qualify(name);
	if (declaration.stage == Stage::None) { refuseMain(qualified); }
	declaration.name = qualified;
	if (!declaration.parameters.empty() && declaration.parameters.back().isPack) {
		if (declaration.stage != Stage::None) {
			rejectPack(declaration.parameters, "an entry-point template");
		}
		declaration.packAt = functionPackPosition(declaration.tokens, qualified,
			declaration.parameters.back().name);
	}
	declaration.order = declaration.bodyOrder = _functionOrder++;
	declaration.globalsBefore = _unit.globals.size();
	if (const auto kinds = kindsOf(qualified); !kinds.empty() && std::any_of(kinds.begin(), kinds.end(),
		[](std::string_view kindName) { return kindName != "function"; })) {
		throw CompileError("the function template \"" + qualified + "\" shares its name with a type or a "
			"variable, which is not lowered: a call spelled like a construction would not reach it");
	}
	declareName(qualified, "function");
	if (declaration.stage != Stage::None) { rejectUsingConflict(qualified, "function", nullptr); }
	(declaration.stage == Stage::None ? _unit.functionTemplates : _entryTemplateNames).insert(qualified);
	std::deque<FunctionTemplate>& targetList = declaration.stage == Stage::None
		? _unit.templates : _unit.entryTemplates;
	declaration.endAt = _position;

	// Whether something declared so far has the name, in any namespace.
	const auto userName = [&](std::string_view name) {
		for (const auto* names: { &_declared, &_declaredBesideTag }) {
			for (const auto& entry: *names) {
				if (unqualifiedName(entry.first) == name) {
					return true;
				}
			}
		}
		return false;
	};
	// A prototype and its definition are one template, found at the prototype's place in the file.
	for (FunctionTemplate& earlier: targetList) {
		if (earlier.name != qualified || earlier.signature != declaration.signature) {
			continue;
		}
		if (earlier.hasBody && declaration.hasBody) {
			throw CompileError("redefinition of the function template \"" + qualified + "\"");
		}
		// MSL 5.1.12 does not say which of two annotations of one template would hold.
		if (earlier.userAnnotation && declaration.userAnnotation
			&& earlier.userAnnotation != declaration.userAnnotation) {
			throw CompileError("the entry-point template \"" + qualified + "\" is declared with two different "
				"[[user_annotation]] strings");
		}
		const std::optional<std::string> annotation = declaration.userAnnotation
			? declaration.userAnnotation : earlier.userAnnotation;
		declaration.userAnnotation = earlier.userAnnotation = annotation;
		if (declaration.hasBody) {
			mergeDefaults(declaration, earlier, userName, *_spellings);
			declaration.order = earlier.order;
			earlier = std::move(declaration);
			earlier.spellings = _spellings;
		} else {
			mergeDefaults(earlier, declaration, userName, *_spellings);
			earlier.spellings = _spellings;
		}
		return;
	}
	targetList.push_back(std::move(declaration));
}

Stage Parser::parseEntryTemplateAttributes(FunctionTemplate& declaration) {
	std::optional<std::string>& annotation = declaration.userAnnotation;
	const size_t start = _position;
	Stage stage = Stage::None;
	const auto takeStage = [&](Stage named) {
		if (stage != Stage::None && stage != named) {
			throw CompileError("an entry-point template names two stages");
		}
		stage = named;
	};
	// Whether any of the lists ahead names a stage or an annotation; otherwise they are left to readTemplateFunction.
	const auto mine = [&] {
		size_t i = 0;
		while (lookahead(i).kind == TokenKind::LBracket && lookahead(i + 1).kind == TokenKind::LBracket) {
			for (i += 2; lookahead(i).kind != TokenKind::EndOfFile && !(lookahead(i).kind == TokenKind::RBracket
				&& lookahead(i + 1).kind == TokenKind::RBracket); ++i) {
				if (lookahead(i).kind == TokenKind::Identifier
					&& (lookahead(i).text == "user_annotation" || stageForKeyword(lookahead(i).text) != Stage::None)) {
					return true;
				}
			}
			i += 2;
		}
		return false;
	};
	const bool read = mine();
	while (read && at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
		_deferredMaxThreads = &declaration.maxThreads;
		std::set<std::string> seen;
		parseAttributeList(seen, [&](const std::string& name, std::optional<uint32_t> argument, const std::string& text) {
			if (name == "user_annotation") {
				if (annotation) { throw CompileError("attribute \"user_annotation\" cannot appear more than once on a declaration"); }
				if (text.empty()) { throw CompileError("[[user_annotation]] needs a string literal argument"); }
				annotation = text;
			} else if (!argument && stageForKeyword(name) != Stage::None) {
				takeStage(stageForKeyword(name));
			} else if (!(name == "maybe_unused" && !argument)
				&& !(name == "max_total_threads_per_threadgroup" && argument && *argument != 0)) {
				throw CompileError("attribute \"" + name + "\" on an entry-point template is not lowered");
			}
		});
		_deferredMaxThreads = nullptr;
	}
	if (kind() == TokenKind::Identifier && stageForKeyword(current().text) != Stage::None) {
		takeStage(stageForKeyword(current().text));
	}
	if (stage == Stage::None) {
		_position = start;
		annotation.reset();
		declaration.maxThreads.clear();
	}
	if (stage != Stage::Kernel && !declaration.maxThreads.empty()) {
		throw CompileError("the attribute \"max_total_threads_per_threadgroup\" only applies to kernel functions");
	}
	return stage;
}

// "template <>" and a function: an explicit specialization of a function template declared above. It is
// kept as a template of no parameters, the explicit arguments taken out of its declarator, for sema to
// match against the primary templates of its name.
void Parser::parseExplicitSpecialization(size_t headerStart) {
	advance();
	advance();
	if (atKeyword("struct") || atKeyword("class") || atKeyword("union")) {
		ClassTemplate specialization;
		specialization.line = line();
		parseClassTemplate(specialization);
		return;
	}
	if (atKeyword("template")) {
		throw CompileError("an explicit specialization of a member template is not lowered");
	}
	if (variableTemplateDeclarator()) {
		throw CompileError("a specialization of a variable template is not lowered");
	}
	ExplicitSpecialization specialization;
	FunctionTemplate& declaration = specialization.declaration;
	declaration.line = line();
	std::pair<size_t, size_t> group { 0, 0 };
	const size_t declaratorStart = _position;
	const std::string name = readTemplateFunction(declaration, headerStart, false, &group);
	const std::string qualified = qualify(name);
	if (!_unit.functionTemplates.count(qualified)) {
		throw CompileError("\"" + qualified + "\" is explicitly specialized, and no function template of that name "
			"is declared above it");
	}
	if (!declaration.hasBody) {
		throw CompileError("the explicit specialization of \"" + qualified + "\" is declared and not defined here; "
			"a declaration without a body is not lowered");
	}
	const size_t end = _position;
	if (group.second) {
		_position = group.first + 1;
		const size_t before = _tokens.size();
		while (!at(TokenKind::Greater) && !at(TokenKind::ShiftRight)) {
			specialization.given.push_back(parseTemplateArgument());
			if (!match(TokenKind::Comma)) {
				break;
			}
		}
		// closeAngle splits a ">>" that closes the last argument and this list into two tokens.
		const size_t inserted = _tokens.size() - before;
		if (_position != group.second + inserted || (!at(TokenKind::Greater) && !at(TokenKind::ShiftRight))) {
			throw CompileError("the template arguments of the explicit specialization of \"" + qualified
				+ "\" are not lowered: expected \">\" where \"" + std::string(current().text) + "\" is");
		}
		_position = end + inserted;
		// The tokens without the arguments, so the declarator reads as a function's.
		const size_t from = group.first - declaratorStart;
		const size_t to = group.second + 1 - declaratorStart;
		declaration.tokens.erase(declaration.tokens.begin() + from, declaration.tokens.begin() + to);
	}
	declaration.name = qualified;
	declaration.order = declaration.bodyOrder = _functionOrder++;
	declaration.globalsBefore = _unit.globals.size();
	declaration.endAt = _position;
	_unit.specializations.push_back(std::move(specialization));
}

// Binds the template's parameters in the innermost block: a type is a typedef, a constant an
// enumerator-like value, each under a key no spelling in the source can reach, and the
// parameter's own name is mapped to it as a using declaration is, so a local of that name in a
// nested block still hides it.
void Parser::bindTemplateArguments(const FunctionTemplate& declaration, const std::vector<TemplateArgument>& arguments) {
	bindParameters(declaration.name, declaration.parameters, arguments);
}

void Parser::bindParameters(const std::string& owner, const std::vector<TemplateParameter>& parameters,
	const std::vector<TemplateArgument>& arguments) {
	if (arguments.size() != parameters.size()) {
		throw CompileError("the template \"" + owner + "\" takes " + std::to_string(parameters.size())
			+ " arguments, and " + std::to_string(arguments.size()) + " are bound");
	}
	for (size_t i = 0; i < arguments.size(); ++i) {
		const TemplateParameter& parameter = parameters[i];
		const TemplateArgument& argument = arguments[i];
		if (argument.isType != parameter.isType) {
			throw CompileError("the template argument for \"" + parameter.name + "\" of \"" + owner
				+ "\" has to be " + (parameter.isType ? "a type" : "a constant"));
		}
		if (parameter.name.empty()) {
			continue;
		}
		const std::string key = "<template " + parameter.name + ">";
		if (parameter.isType) {
			_typedefs[key] = argument.type;
		} else if (!argument.unbound) {
			_enumConstants[key] = EnumConstant { argument.value, parameter.kind, std::string() };
		}
		_blocks.back().names[parameter.name] = key;
	}
}

} // namespace mslc
