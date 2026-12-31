#include "parser/internal.h"

namespace mslc {

namespace {

// How a constructor parameter takes part in deduction: the index of the class template parameter it is, by value
// or by const reference; none, when it names no parameter; or a form that mslc does not deduce through.
constexpr int kNotDeducing = -1;
constexpr int kUnsupported = -2;

struct Candidate {
	std::vector<int> parameters;
	size_t required = 0;
};

struct Constructors {
	std::vector<Candidate> candidates;
	bool isTemplate = false;
	// A parameter names the class itself, so a copy may be the user's.
	bool takesSelf = false;
};

// The index past the bracket that closes the one at "open".
size_t pastClosing(const std::vector<Token>& tokens, size_t open) {
	int depth = 0;
	for (size_t i = open; i < tokens.size(); ++i) {
		const TokenKind kind = tokens[i].kind;
		depth += kind == TokenKind::LParen || kind == TokenKind::LBrace || kind == TokenKind::LBracket ? 1 : 0;
		depth -= kind == TokenKind::RParen || kind == TokenKind::RBrace || kind == TokenKind::RBracket ? 1 : 0;
		if (depth == 0) {
			return i + 1;
		}
	}
	return tokens.size();
}

int classify(const std::vector<Token>& tokens, size_t first, size_t last, const ClassTemplate& declaration,
	bool memberTypes, bool& takesSelf) {
	bool depends = false;
	bool unknown = false;
	// Whether a type has been written, which makes a last identifier the parameter's name.
	bool typed = false;
	for (size_t i = first; i < last; ++i) {
		if (tokens[i].kind != TokenKind::Identifier) {
			continue;
		}
		for (const TemplateParameter& parameter: declaration.parameters) {
			depends = depends || tokens[i].text == parameter.name;
		}
		takesSelf = takesSelf || tokens[i].text == declaration.spelled;
		depends = depends || tokens[i].text == declaration.spelled;
		if (isTypeQualifier(tokens[i].text) || addressSpaceFor(tokens[i].text)) {
			continue;
		}
		// Behind a member type a parameter may hide, so only builtin names are certain not to.
		unknown = unknown || (!(typed && i + 1 == last) && !isTypeName(tokens[i].text)
			&& !isIntegerSpecifier(tokens[i].text));
		typed = true;
	}
	if (!depends) {
		return memberTypes && unknown ? kUnsupported : kNotDeducing;
	}
	bool constant = false;
	size_t i = first;
	const auto skipWord = [&](std::string_view word) {
		if (i < last && tokens[i].text == word) {
			constant = constant || word == "const";
			++i;
			return true;
		}
		return false;
	};
	while (skipWord("const") || skipWord("thread")) {
	}
	int deduced = kUnsupported;
	for (size_t p = 0; i < last && p < declaration.parameters.size(); ++p) {
		if (declaration.parameters[p].isType && tokens[i].text == declaration.parameters[p].name) {
			deduced = static_cast<int>(p);
		}
	}
	++i;
	skipWord("const");
	if (i < last && tokens[i].kind == TokenKind::Ampersand) {
		++i;
		if (!constant) {
			return kUnsupported;
		}
	}
	if (i < last && tokens[i].kind == TokenKind::Identifier) {
		++i;
	}
	return i == last ? deduced : kUnsupported;
}

// The constructors of a class template, read from its tokens "struct Name { ... };".
Constructors constructorsOf(const ClassTemplate& declaration) {
	const std::vector<Token>& tokens = declaration.tokens;
	size_t open = declaration.nameOffset;
	while (open < tokens.size() && tokens[open].kind != TokenKind::LBrace) {
		++open;
	}
	const size_t end = pastClosing(tokens, open);
	bool memberTypes = false;
	for (size_t i = open; i < end; ++i) {
		const std::string_view text = tokens[i].text;
		memberTypes = memberTypes || text == "typedef" || text == "using" || text == "struct" || text == "enum"
			|| text == "union";
	}

	Constructors found;
	bool memberStart = true;
	bool isTemplate = false;
	for (size_t i = open + 1; i + 1 < end; ++i) {
		const Token& token = tokens[i];
		if (token.kind == TokenKind::LBrace || token.kind == TokenKind::LParen || token.kind == TokenKind::LBracket) {
			i = pastClosing(tokens, i) - 1;
			memberStart = token.kind == TokenKind::LBrace || (memberStart && token.kind == TokenKind::LBracket);
			continue;
		}
		if (token.kind == TokenKind::Semicolon || token.text == ":") {
			memberStart = true;
			continue;
		}
		if ((token.text == "__attribute__" || token.text == "alignas") && tokens[i + 1].kind == TokenKind::LParen) {
			i = pastClosing(tokens, i + 1) - 1;
			continue;
		}
		if (!memberStart || token.text == "explicit" || token.text == "inline" || token.text == "constexpr"
			|| token.text == "public" || token.text == "private") {
			continue;
		}
		if (token.text == "template") {
			isTemplate = true;
			int angles = 0;
			while (++i + 1 < end) {
				angles += tokens[i].kind == TokenKind::Less ? 1 : tokens[i].kind == TokenKind::Greater ? -1
					: tokens[i].kind == TokenKind::ShiftRight ? -2 : 0;
				if (angles <= 0) {
					break;
				}
			}
			continue;
		}
		memberStart = false;
		const bool templated = isTemplate;
		isTemplate = false;
		if (token.text != declaration.spelled || tokens[i + 1].kind != TokenKind::LParen) {
			continue;
		}
		if (templated) {
			found.isTemplate = true;
			continue;
		}
		Candidate candidate;
		const size_t close = pastClosing(tokens, i + 1) - 1;
		size_t first = i + 2;
		size_t assign = 0;
		int depth = 0;
		for (size_t j = first; j <= close; ++j) {
			const TokenKind kind = tokens[j].kind;
			if (assign && kind == TokenKind::Less && tokens[j - 1].kind == TokenKind::Identifier) {
				if (const size_t closing = closingAngle(tokens, j)) {
					j = closing;
					continue;
				}
			}
			if (j < close && !(kind == TokenKind::Comma && depth == 0)) {
				depth += kind == TokenKind::LParen || kind == TokenKind::LBrace || kind == TokenKind::LBracket ? 1 : 0;
				depth -= kind == TokenKind::RParen || kind == TokenKind::RBrace || kind == TokenKind::RBracket ? 1 : 0;
				// Angles nest in the type only; in a default they may be comparisons.
				depth += !assign && kind == TokenKind::Less ? 1 : 0;
				depth -= !assign && kind == TokenKind::Greater ? 1 : !assign && kind == TokenKind::ShiftRight ? 2 : 0;
				if (!assign && !depth && kind == TokenKind::Assign) {
					assign = j;
				}
				continue;
			}
			const size_t last = assign ? assign : j;
			if (last > first && !(last == first + 1 && tokens[first].text == "void")) {
				candidate.parameters.push_back(classify(tokens, first, last, declaration, memberTypes, found.takesSelf));
				if (!assign) {
					candidate.required = candidate.parameters.size();
				}
			}
			first = j + 1;
			assign = 0;
		}
		found.candidates.push_back(std::move(candidate));
		i = close;
	}
	return found;
}

// Whether an object of class type is a temporary, whose copy C++17 elides.
bool isPrvalue(const Expression& expression) {
	switch (expression.kind) {
	case ExpressionKind::Call:
	case ExpressionKind::Construct:
	case ExpressionKind::InitList:
		return true;
	case ExpressionKind::Comma:
		return isPrvalue(*expression.right);
	case ExpressionKind::Conditional:
		return isPrvalue(*expression.arguments[0]) && isPrvalue(*expression.arguments[1]);
	default:
		return false;
	}
}

// Whether a conditional takes one arm from an object and the other from a temporary: C++ copies only the object.
bool mixesTemporary(const Expression& expression) {
	if (expression.kind == ExpressionKind::Comma) {
		return mixesTemporary(*expression.right);
	}
	if (expression.kind != ExpressionKind::Conditional) {
		return false;
	}
	const Expression& taken = *expression.arguments[0];
	const Expression& other = *expression.arguments[1];
	return isPrvalue(taken) != isPrvalue(other) || mixesTemporary(taken) || mixesTemporary(other);
}

} // namespace

bool Parser::isDeducedClass(const Type& type) const {
	return !type.namedType.empty() && _classTemplates.count(type.namedType) != 0;
}

ExpressionPtr Parser::constructDeduced(const ClassTemplate& primary, std::vector<ExpressionPtr> arguments, Type& type,
	size_t atLine) {
	const std::string quoted = "the class template \"" + primary.name + "\"";
	const std::string write = "; write " + primary.spelled + "<...>";
	if (!primary.defined) {
		throw CompileError(quoted + " is declared and not defined, so its arguments cannot be deduced" + write);
	}
	const Constructors constructors = constructorsOf(primary);
	type.namedType.clear();
	// The copy candidate: an instance of this template keeps its type.
	if (arguments.size() == 1) {
		const std::optional<Type> given = argumentType(*arguments.front());
		const StructDecl* instance = given && !given->isPointer && !given->arrayLength && !given->namedType.empty()
			? _unit.findStruct(given->namedType) : nullptr;
		if (instance && instance->classTemplate == primary.name) {
			type.namedType = instance->name;
			if (constructors.takesSelf && mixesTemporary(*arguments.front())) {
				throw CompileError("a conditional with one temporary arm is not lowered as the source of a class with "
					"a copy constructor; use if and else");
			}
			if (!constructors.takesSelf || isPrvalue(*arguments.front())) {
				return std::move(arguments.front());
			}
		}
	}

	if (type.namedType.empty()) {
		if (constructors.isTemplate) {
			throw CompileError("deducing the arguments of " + quoted + " through a constructor template is not lowered"
				+ write);
		}
		const Candidate* chosen = nullptr;
		for (const Candidate& candidate: constructors.candidates) {
			if (arguments.size() < candidate.required || arguments.size() > candidate.parameters.size()) {
				continue;
			}
			if (chosen) {
				throw CompileError("more than one constructor of " + quoted + " takes these arguments; mslc does not "
					"choose between them to deduce" + write);
			}
			chosen = &candidate;
		}
		if (!chosen && constructors.candidates.empty() && !arguments.empty()) {
			throw CompileError(quoted + " has no constructor to deduce its arguments from; deducing those of an "
				"aggregate is C++20, and Metal is C++17" + write);
		}
		if (!chosen && !constructors.candidates.empty()) {
			throw CompileError("no constructor of " + quoted + " takes " + std::to_string(arguments.size())
				+ " arguments");
		}

		std::vector<std::optional<TemplateArgument>> deduced(primary.parameters.size());
		for (size_t i = 0; i < arguments.size(); ++i) {
			const int parameter = chosen->parameters[i];
			const std::string which = "argument " + std::to_string(i + 1) + " of " + quoted;
			if (parameter == kNotDeducing) {
				continue;
			}
			if (parameter == kUnsupported) {
				throw CompileError("mslc deduces from a constructor parameter \"T\" or \"const T &\" only, and " + which
					+ " has another form" + write);
			}
			std::optional<Type> given = argumentType(*arguments[i]);
			if (!given) {
				throw CompileError("mslc cannot tell the type of " + which + " where it deduces (it types an operator only "
					"between two operands of one type: int, uint, long, ulong, float, half or a vector of those); write "
					"the argument list, as in " + primary.spelled + "<float>");
			}
			if (given->isPointer || given->arrayLength || given->resource != ResourceKind::None || given->isAtomic
				|| !given->enumName.empty() || isDeductionMarker(*given) || !given->vectorWidthParam.empty()) {
				throw CompileError(which + " is a pointer, an array, a resource, an atomic or an enum, which is not "
					"deduced" + write);
			}
			// Deduction by value drops the qualifiers.
			given->isConst = given->isConstexpr = given->isStatic = given->isVolatile = false;
			given->addressSpace = AddressSpace::None;
			given->aligned = 0;
			TemplateArgument argument;
			argument.isType = true;
			argument.type = *given;
			if (deduced[parameter] && typeName(deduced[parameter]->type) != typeName(*given)) {
				throw CompileError("conflicting types for the parameter \"" + primary.parameters[parameter].name + "\" of "
					+ quoted + ": " + typeName(deduced[parameter]->type) + " and " + typeName(*given));
			}
			deduced[parameter] = std::move(argument);
		}
		std::vector<TemplateArgument> made;
		completeTemplateArguments(primary, quoted, made, deduced);
		type.namedType = instantiateClass(primary, std::move(made));
	}

	const bool none = arguments.empty();
	ExpressionPtr call = constructWithConstructor(type, arguments, atLine);
	if (call) {
		return call;
	}
	// A specialization may have no constructor where the primary template, which deduced, has one.
	if (!none) {
		throw CompileError("\"" + type.namedType + "\" has no constructor that takes these arguments");
	}
	call = std::make_unique<Expression>();
	call->kind = ExpressionKind::InitList;
	call->line = atLine;
	call->constructType = type;
	return call;
}

std::vector<ExpressionPtr> Parser::parseBracedArguments() {
	std::vector<ExpressionPtr> arguments;
	const ExpressionPtr list = parseInitializerList();
	for (InitializerElement& element: list->elements) {
		if (!element.fieldName.empty()) {
			throw CompileError("a designated initialiser does not deduce the arguments of a class template");
		}
		arguments.push_back(std::move(element.value));
	}
	return arguments;
}

void Parser::parseDeducedInitializer(VariableDeclaration& declaration) {
	const std::shared_ptr<const ClassTemplate> primary = _classTemplates.at(declaration.type.namedType);
	if (declaration.type.isPointer || declaration.type.arrayLength) {
		throw CompileError("a pointer or an array of the class template \"" + primary->name + "\" needs its arguments");
	}
	const size_t atLine = line();
	std::vector<ExpressionPtr> arguments;
	if (match(TokenKind::Assign)) {
		if (at(TokenKind::LBrace)) {
			arguments = parseBracedArguments();
		} else {
			arguments.push_back(parseAssignment());
		}
	} else if (at(TokenKind::LBrace)) {
		arguments = parseBracedArguments();
	} else if (at(TokenKind::LParen) && lookahead().kind == TokenKind::RParen) {
		throw CompileError("\"" + declaration.name + "()\" declares a function in C++, one that would return the class "
			"template \"" + primary->name + "\" without its arguments; write \"" + declaration.name + "{}\"");
	} else if (match(TokenKind::LParen)) {
		arguments = parseArgumentList("to close a constructor's argument list");
	}
	Type made;
	declaration.initializer = constructDeduced(*primary, std::move(arguments), made, atLine);
	declaration.type.namedType = made.namedType;
}

void Parser::rejectDeductionGuide() const {
	const size_t name = atKeyword("explicit") ? 1 : 0;
	if (lookahead(name).kind != TokenKind::Identifier || lookahead(name + 1).kind != TokenKind::LParen
		|| !_classTemplates.count(qualify(std::string(lookahead(name).text)))) {
		return;
	}
	int depth = 0;
	for (size_t i = name + 1; lookahead(i).kind != TokenKind::EndOfFile; ++i) {
		depth += lookahead(i).kind == TokenKind::LParen ? 1 : lookahead(i).kind == TokenKind::RParen ? -1 : 0;
		if (depth == 0) {
			if (lookahead(i + 1).kind == TokenKind::Arrow) {
				throw CompileError("a deduction guide is not lowered");
			}
			return;
		}
	}
}

} // namespace mslc
