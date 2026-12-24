#include "parser/internal.h"

namespace mslc {

// Parameter packs of function templates. An instance is the template's tokens parsed again, so a pack is expanded
// in the tokens first: for a pack of n elements the template becomes an ordinary one with n template parameters,
// its function parameter pack n parameters, each under a name no source can spell, and every expansion written out.

namespace {

// A token, or a bracketed group: its opener, what is inside, and its closer.
struct Node {
	Token token;
	Token close;
	std::vector<Node> children;
	bool group = false;
	// A name that is not the pack although it is spelled like it: a member, or a local that hides it.
	bool hidden = false;
	// A ">" left ungrouped that may close an argument list after all, so parentheses after it may be a call's.
	bool closer = false;

	bool is(TokenKind kind) const { return token.kind == kind; }
	bool word(std::string_view text) const { return !group && is(TokenKind::Identifier) && token.text == text; }
	bool identifier() const { return !group && is(TokenKind::Identifier); }
};

constexpr const char* kExpandedWhere = "a pack is expanded in a call's arguments, a braced list, a template "
	"argument list, a parenthesised fold and the parameter list";

bool declarationBefore(const std::vector<Node>& nodes, size_t i) {
	const auto typeEnd = [](const Node& node) {
		if (node.group) {
			return node.is(TokenKind::Less);
		}
		return node.is(TokenKind::Greater) || node.is(TokenKind::ShiftRight) || (node.identifier()
			&& !node.word("return") && !node.word("else") && !node.word("do") && !node.word("case")
			&& !node.word("sizeof"));
	};
	if (i == 0) {
		return false;
	}
	const Node& before = nodes[i - 1];
	if (before.is(TokenKind::Star) || before.is(TokenKind::Ampersand)) {
		// "b = a * x" and "return a & x" compute: the type of a declaration is not after an operator.
		return i >= 2 && typeEnd(nodes[i - 2]) && (i == 2 || nodes[i - 3].is(TokenKind::Semicolon)
			|| nodes[i - 3].group || typeEnd(nodes[i - 3]));
	}
	return typeEnd(before);
}

bool endsDeclarator(const Node& next) {
	return next.is(TokenKind::Assign) || next.is(TokenKind::Semicolon) || next.is(TokenKind::LBracket)
		|| next.is(TokenKind::LBrace) || next.is(TokenKind::Comma) || next.is(TokenKind::Colon)
		|| next.word("__attribute__");
}

bool controlKeyword(const Node* node) {
	return node && (node->word("if") || node->word("while") || node->word("for") || node->word("switch")
		|| node->word("constexpr"));
}

// The name a parenthesised declarator declares, as in "(n)", "((n))" or "(&n)[2]"; empty for anything else.
std::string_view parenthesizedName(const std::vector<Node>& inside) {
	size_t i = 0;
	while (i < inside.size() && (inside[i].is(TokenKind::Star) || inside[i].is(TokenKind::Ampersand)
			|| inside[i].is(TokenKind::AndAnd))) {
		++i;
	}
	if (i == inside.size() || (i + 1 < inside.size() && !inside[i + 1].is(TokenKind::LBracket))) {
		return {};
	}
	if (inside[i].identifier()) {
		return inside[i].token.text;
	}
	return inside[i].group && inside[i].is(TokenKind::LParen) ? parenthesizedName(inside[i].children)
		: std::string_view();
}

// The names declared as parameters or locals anywhere in "nodes", which hide a template of the same name.
// Also names some that a comma merely follows; that only refuses more.
void declaredNames(const std::vector<Node>& nodes, std::set<std::string_view>& names, bool inside = false) {
	for (size_t i = 0; i < nodes.size(); ++i) {
		declaredNames(nodes[i].children, names, true);
		const bool ends = i + 1 == nodes.size() || endsDeclarator(nodes[i + 1])
			|| (inside && nodes[i + 1].is(TokenKind::LParen));
		if (nodes[i].identifier() && ends && (declarationBefore(nodes, i)
				|| (i > 0 && i + 1 < nodes.size() && nodes[i - 1].is(TokenKind::Comma)))) {
			names.insert(nodes[i].token.text);
		}
		if (nodes[i].group && nodes[i].is(TokenKind::LParen) && ends && declarationBefore(nodes, i)
				&& !controlKeyword(&nodes[i - 1])) {
			if (const std::string_view name = parenthesizedName(nodes[i].children); !name.empty()) {
				names.insert(name);
			}
		}
	}
}

// The parameters of the function "function": they hide a template of their name in the whole body.
std::set<std::string_view> parameterNames(const std::vector<Node>& nodes, std::string_view function) {
	std::set<std::string_view> names;
	for (size_t i = 1; i < nodes.size(); ++i) {
		if (!nodes[i].group || !nodes[i].is(TokenKind::LParen) || !nodes[i - 1].word(function)) {
			continue;
		}
		const std::vector<Node>& list = nodes[i].children;
		for (size_t j = 0; j < list.size(); ++j) {
			if (list[j].identifier() && declarationBefore(list, j) && (j + 1 == list.size()
					|| list[j + 1].is(TokenKind::Comma) || list[j + 1].is(TokenKind::Assign))) {
				names.insert(list[j].token.text);
			}
		}
		break;
	}
	return names;
}

// What a name before a "<" can be.
struct AngleNames {
	std::function<bool(std::string_view)> isTemplate;
	std::function<bool(std::string_view)> isValue;   // a variable or an enumerator outside every function
	std::set<std::string_view> parameters;
	std::set<std::string_view> declared;
};

// Makes a group of each "<" ... ">" that is an argument list. The tokens keep their order either way; the groups
// say which commas separate the elements of a list. A "<" after the name of a parameter, the function's or a
// constant one of the template, compares, and one after a name
// that is only a template's opens a list. Where both can be, a list with a comma and a "..." after it is an error.
void groupAngles(std::vector<Node>& nodes, const AngleNames& names) {
	for (Node& node: nodes) {
		groupAngles(node.children, names);
	}
	// Right to left, so that an inner list is a group before the one around it looks for its ">".
	for (size_t i = nodes.size(); i-- > 1;) {
		if (nodes[i].group || !nodes[i].is(TokenKind::Less) || !nodes[i - 1].identifier()
				|| !names.isTemplate(nodes[i - 1].token.text)) {
			continue;
		}
		const std::string_view name = nodes[i - 1].token.text;
		const Node* before = i >= 2 ? &nodes[i - 2] : nullptr;
		const bool scoped = before && before->is(TokenKind::ColonColon);
		const bool library = scoped && i >= 3 && nodes[i - 3].word("metal");
		const bool global = scoped && (i < 3 || !(nodes[i - 3].identifier() || nodes[i - 3].is(TokenKind::Greater)
			|| nodes[i - 3].is(TokenKind::ShiftRight)));
		const bool member = before && !library && !global
			&& (scoped || before->is(TokenKind::Dot) || before->is(TokenKind::Arrow));
		const bool keyword = before && before->word("template");
		if (!scoped && !member && !keyword && names.parameters.count(name)) {
			continue;
		}
		const auto closes = [](const Node& node) {
			return !node.group && (node.is(TokenKind::Greater) || node.is(TokenKind::ShiftRight));
		};
		size_t end = i + 1;
		while (end < nodes.size() && !closes(nodes[end]) && !nodes[end].is(TokenKind::Semicolon)) {
			++end;
		}
		if (end == nodes.size() || nodes[end].is(TokenKind::Semicolon)) {
			continue;
		}
		const bool list = keyword || library || nodes[end - 1].is(TokenKind::Ellipsis);
		if (!list && (member || names.isValue(name) || (!global && names.declared.count(name)))) {
			const bool comma = std::any_of(nodes.begin() + i, nodes.begin() + end,
				[](const Node& node) { return !node.group && node.is(TokenKind::Comma); });
			for (size_t j = i; comma && j < nodes.size() && !nodes[j].is(TokenKind::Semicolon); ++j) {
				if (nodes[j].is(TokenKind::Ellipsis) && !nodes[j - 1].word("sizeof")) {
					throw CompileError("whether the \"<\" after \"" + std::string(name) + "\" compares "
						"or opens a template argument list is not decided in a pack expansion; put the call or the "
						"comparison in a function or a variable of its own");
				}
			}
			nodes[end].closer = true;
			continue;
		}
		if (nodes[end].is(TokenKind::ShiftRight)) {
			nodes[end].token.kind = TokenKind::Greater;
			nodes[end].token.text = ">";
			const Node half = nodes[end];
			nodes.insert(nodes.begin() + end, half);
		}
		Node& open = nodes[i];
		open.group = true;
		open.close = nodes[end].token;
		open.children.assign(std::make_move_iterator(nodes.begin() + i + 1), std::make_move_iterator(nodes.begin() + end));
		nodes.erase(nodes.begin() + i + 1, nodes.begin() + end + 1);
	}
}

// The tokens of the function "function" as a tree of bracket groups.
std::vector<Node> tokenTree(const std::vector<Token>& tokens, std::string_view function,
	const std::function<bool(std::string_view)>& isTemplate, const std::function<bool(std::string_view)>& isValue,
	const std::vector<TemplateParameter>& constants) {
	std::vector<Node> stack(1);
	const auto unbalanced = [] {
		return CompileError("the brackets of a template with a parameter pack do not match");
	};
	for (const Token& token: tokens) {
		if (token.kind == TokenKind::EndOfFile) {
			break;
		}
		Node node;
		node.token = token;
		if (token.kind == TokenKind::LParen || token.kind == TokenKind::LBracket || token.kind == TokenKind::LBrace) {
			node.group = true;
			stack.push_back(std::move(node));
			continue;
		}
		if (token.kind == TokenKind::RParen || token.kind == TokenKind::RBracket || token.kind == TokenKind::RBrace) {
			if (!stack.back().group || !stack.back().is(token.kind == TokenKind::RParen ? TokenKind::LParen
					: token.kind == TokenKind::RBracket ? TokenKind::LBracket : TokenKind::LBrace)) {
				throw unbalanced();
			}
			Node done = std::move(stack.back());
			stack.pop_back();
			done.close = token;
			stack.back().children.push_back(std::move(done));
			continue;
		}
		stack.back().children.push_back(std::move(node));
	}
	if (stack.size() != 1) {
		throw unbalanced();
	}
	std::vector<Node> nodes = std::move(stack.front().children);
	std::set<std::string_view> declared;
	declaredNames(nodes, declared);
	std::set<std::string_view> parameters = parameterNames(nodes, function);
	for (const TemplateParameter& constant: constants) {
		if (!constant.isType) {
			parameters.insert(constant.name);
		}
	}
	groupAngles(nodes, AngleNames { isTemplate, isValue, std::move(parameters), std::move(declared) });
	return nodes;
}

bool isBinaryOperator(const Node& node) {
	if (node.group) {
		return false;
	}
	switch (node.token.kind) {
		case TokenKind::Plus: case TokenKind::Minus: case TokenKind::Star: case TokenKind::Slash:
		case TokenKind::Percent: case TokenKind::Ampersand: case TokenKind::Pipe: case TokenKind::Caret:
		case TokenKind::ShiftLeft: case TokenKind::ShiftRight: case TokenKind::AndAnd: case TokenKind::OrOr:
		case TokenKind::Equal: case TokenKind::NotEqual: case TokenKind::Less: case TokenKind::Greater:
		case TokenKind::LessEqual: case TokenKind::GreaterEqual: case TokenKind::Assign:
		case TokenKind::PlusAssign: case TokenKind::MinusAssign: case TokenKind::StarAssign:
		case TokenKind::SlashAssign: case TokenKind::PercentAssign: case TokenKind::AmpersandAssign:
		case TokenKind::PipeAssign: case TokenKind::CaretAssign: case TokenKind::ShiftLeftAssign:
		case TokenKind::ShiftRightAssign: case TokenKind::Comma:
			return true;
		default:
			return false;
	}
}

// Whether a "{" group after "before" is a braced list and not a block, which follows ")", ";", "}",
// "else" or "do", or holds statements.
bool bracedList(const Node& node, const Node* before) {
	return std::none_of(node.children.begin(), node.children.end(),
			[](const Node& child) { return child.is(TokenKind::Semicolon); })
		&& (!before || (!before->word("else") && !before->word("do") && !before->is(TokenKind::Semicolon)
			&& !(before->group && !before->is(TokenKind::Less) && !before->is(TokenKind::LBracket))));
}

// Whether "name" is named in "nodes" other than as the operand of "sizeof...", which deduces nothing.
bool namesOutsideSizeof(const std::vector<Node>& nodes, std::string_view name) {
	for (size_t i = 0; i < nodes.size(); ++i) {
		if (nodes[i].word("sizeof") && i + 1 < nodes.size() && nodes[i + 1].is(TokenKind::Ellipsis)) {
			i += 2;
		} else if (nodes[i].word(name) || namesOutsideSizeof(nodes[i].children, name)) {
			return true;
		}
	}
	return false;
}

// The parameter list of "name": the first "(" group after its unqualified spelling, "last".
Node* parameterList(std::vector<Node>& nodes, const std::string& name, std::string_view last) {
	for (size_t i = 1; i < nodes.size(); ++i) {
		if (nodes[i].group && nodes[i].is(TokenKind::LParen) && nodes[i - 1].word(last)) {
			return &nodes[i];
		}
	}
	throw CompileError("the parameter list of \"" + name + "\", which has a parameter pack, is not found");
}

Token made(TokenKind kind, std::string_view text, const Token& at) {
	Token token;
	token.kind = kind;
	token.text = text;
	token.offset = at.offset;
	token.line = at.line;
	return token;
}

class PackExpander {
	// The template parameter pack and the function parameter pack, the latter empty when there is none.
	std::string_view _type;
	std::string_view _value;
	std::vector<std::string_view> _types;
	std::vector<std::string_view> _values;
	size_t _count;
	std::deque<std::string>& _spellings;

	std::string_view spell(std::string text) {
		_spellings.push_back(std::move(text));
		return _spellings.back();
	}

	bool isPack(const Node& node) const {
		return node.identifier() && !node.hidden && (node.token.text == _type || node.token.text == _value);
	}

	bool mentions(const std::vector<Node>& nodes) const {
		return std::any_of(nodes.begin(), nodes.end(), [&](const Node& node) {
			return isPack(node) || mentions(node.children);
		});
	}

	void substitute(std::vector<Node>& nodes, size_t element) const {
		for (Node& node: nodes) {
			if (isPack(node)) {
				node.token.text = node.token.text == _type ? _types[element] : _values[element];
			}
			substitute(node.children, element);
		}
	}

	// Whether the name at "i" is being declared there, in a statement of "nodes".
	static bool declares(const std::vector<Node>& nodes, size_t i, bool block) {
		// "uint xs(5);" declares too.
		if (i == 0 || i + 1 >= nodes.size()
				|| !(endsDeclarator(nodes[i + 1]) || nodes[i + 1].is(TokenKind::LParen))) {
			return false;
		}
		return declarationBefore(nodes, i) || (block && nodes[i - 1].is(TokenKind::Comma));
	}

	// Marks the uses of the function pack's name that do not name it. "block" holds statements, "header" is
	// the parentheses of a for, if or switch, and "body" the function's own block.
	void hide(std::vector<Node>& nodes, bool block, bool header, bool body, bool hidden) const {
		for (size_t i = 0; i < nodes.size(); ++i) {
			Node& node = nodes[i];
			if (node.group) {
				const Node* before = i ? &nodes[i - 1] : nullptr;
				hide(node.children, node.is(TokenKind::LBrace) && !bracedList(node, before),
					node.is(TokenKind::LParen) && controlKeyword(before), false, hidden);
				continue;
			}
			if (!node.word(_value) && !node.word(_type)) {
				continue;
			}
			const bool member = i > 0 && (nodes[i - 1].is(TokenKind::Dot) || nodes[i - 1].is(TokenKind::Arrow)
				|| nodes[i - 1].is(TokenKind::ColonColon));
			if (!member && node.word(_value) && (block || header) && declares(nodes, i, block)) {
				if (body) {
					throw CompileError("redefinition of the parameter pack \"" + std::string(_value) + "\"");
				}
				if (!block) {
					throw CompileError("declaring \"" + std::string(_value) + "\", the name of a parameter pack, "
						"in a for, if or switch header is not lowered");
				}
				hidden = true;
			}
			node.hidden = member || (hidden && node.word(_value));
		}
	}

	// "sizeof...(pack)" is the number of elements, a size_t.
	void foldSizes(std::vector<Node>& nodes) {
		for (size_t i = 0; i + 2 < nodes.size(); ++i) {
			const Node& names = nodes[i + 2];
			if (nodes[i].word("sizeof") && nodes[i + 1].is(TokenKind::Ellipsis) && names.group
				&& names.is(TokenKind::LParen) && names.children.size() == 1 && isPack(names.children.front())) {
				Node number;
				number.token = made(TokenKind::IntegerLiteral, spell(std::to_string(_count) + "ul"), nodes[i].token);
				number.token.integerValue = _count;
				number.token.integerIsUnsigned = true;
				number.token.integerLongCount = 1;
				nodes[i] = std::move(number);
				nodes.erase(nodes.begin() + i + 1, nodes.begin() + i + 3);
			}
		}
	}

	static Node parentheses(std::vector<Node> inside, const Token& at) {
		Node node;
		node.group = true;
		node.token = made(TokenKind::LParen, "(", at);
		node.close = made(TokenKind::RParen, ")", at);
		node.children = std::move(inside);
		return node;
	}

	// Each element of the list that ends in "..." is written once per element of the pack. In the parameter
	// list a name may follow, the pack's, and each copy declares its element.
	void expandList(std::vector<Node>& nodes, const Token& open, bool declaration) {
		std::vector<std::vector<Node>> elements(1);
		for (Node& node: nodes) {
			if (node.is(TokenKind::Comma) && !node.group) {
				elements.emplace_back();
			} else {
				elements.back().push_back(std::move(node));
			}
		}
		// An element the source left empty stays, to be refused or taken as it would be; an empty pack leaves none.
		std::vector<std::vector<Node>> written;
		const auto append = [&](std::vector<Node> element) { written.push_back(std::move(element)); };
		// Template arguments and parameters may end in "*" or "&".
		const bool types = declaration || open.kind == TokenKind::Less;
		for (std::vector<Node>& element: elements) {
			size_t at = element.size();
			while (at > 0 && !element[at - 1].is(TokenKind::Ellipsis)) {
				--at;
			}
			const bool named = declaration && at > 0 && at + 1 == element.size() && element.back().identifier();
			if (at == 0 || (at != element.size() && !named) || at == 1
					|| (!types && isBinaryOperator(element[at - 2]))) {
				append(std::move(element));
				continue;
			}
			const std::vector<Node> pattern(element.begin(), element.begin() + at - 1);
			if (!mentions(pattern)) {
				throw CompileError("a pack expansion names no parameter pack");
			}
			for (size_t i = 0; i < _count; ++i) {
				std::vector<Node> copy = pattern;
				substitute(copy, i);
				if (named) {
					Node name = element.back();
					name.token.text = _values[i];
					copy.push_back(std::move(name));
				}
				append(std::move(copy));
			}
		}
		if (elements.size() > 1 && written.size() == 1 && written[0].empty() && open.kind != TokenKind::LBrace) {
			throw CompileError("an argument is missing beside the comma of a pack expansion");
		}
		const Node comma { made(TokenKind::Comma, ",", open), {}, {}, false, false };
		nodes.clear();
		for (size_t i = 0; i < written.size(); ++i) {
			if (i) {
				nodes.push_back(comma);
			}
			std::move(written[i].begin(), written[i].end(), std::back_inserter(nodes));
		}
	}

	// An operand of a fold is a cast-expression: one with an operator of its own needs parentheses.
	static void requireOperand(const std::vector<Node>& operand) {
		for (size_t i = 1; i < operand.size(); ++i) {
			const Node& before = operand[i - 1];
			const bool op = isBinaryOperator(operand[i]) || operand[i].is(TokenKind::Question)
				|| operand[i].is(TokenKind::Colon);
			if (op && (before.group || before.identifier()
					|| before.is(TokenKind::IntegerLiteral) || before.is(TokenKind::FloatLiteral)
					|| before.is(TokenKind::Increment) || before.is(TokenKind::Decrement))) {
				throw CompileError("an operand of a fold expression with an operator needs parentheses");
			}
		}
		if (operand.empty()) {
			throw CompileError("a fold expression is missing an operand");
		}
	}

	// "(E op ...)", "(... op E)", "(E op ... op I)" and "(I op ... op E)", as the parenthesised chain C++
	// gives each. False when "nodes", the inside of parentheses, is not a fold.
	bool fold(std::vector<Node>& nodes, const Token& open) {
		size_t at = 0;
		while (at < nodes.size() && !nodes[at].is(TokenKind::Ellipsis)) {
			++at;
		}
		const bool after = at > 0 && at < nodes.size() && isBinaryOperator(nodes[at - 1]);
		if (!after && !(at == 0 && nodes.size() > 2 && isBinaryOperator(nodes[1]))) {
			return false;
		}
		std::vector<Node> pack;
		std::vector<Node> init;
		bool leftwards = false;
		const Node op = after ? nodes[at - 1] : nodes[1];
		if (!after) {
			pack.assign(nodes.begin() + 2, nodes.end());
			leftwards = true;
		} else if (at + 1 == nodes.size()) {
			pack.assign(nodes.begin(), nodes.begin() + at - 1);
		} else {
			if (nodes[at + 1].token.kind != op.token.kind || at + 2 >= nodes.size()) {
				throw CompileError("a binary fold expression has the same operator on both sides of \"...\"");
			}
			pack.assign(nodes.begin(), nodes.begin() + at - 1);
			init.assign(nodes.begin() + at + 2, nodes.end());
			if (mentions(pack) == mentions(init)) {
				throw CompileError("exactly one operand of a binary fold expression names a parameter pack");
			}
			leftwards = !mentions(pack);
			if (leftwards) {
				std::swap(pack, init);
			}
			requireOperand(init);
		}
		requireOperand(pack);
		if (!mentions(pack)) {
			throw CompileError("a fold expression names no parameter pack");
		}

		std::vector<Node> operands;
		for (size_t i = 0; i < _count; ++i) {
			std::vector<Node> copy = pack;
			substitute(copy, i);
			operands.push_back(parentheses(std::move(copy), open));
		}
		if (!init.empty()) {
			operands.insert(leftwards ? operands.begin() : operands.end(), parentheses(std::move(init), open));
		}
		const auto name = [&](std::string_view text) {
			return Node { made(TokenKind::Identifier, text, open), {}, {}, false, false };
		};
		if (operands.empty()) {
			if (op.is(TokenKind::AndAnd)) {
				nodes = { name("true") };
			} else if (op.is(TokenKind::OrOr)) {
				nodes = { name("false") };
			} else if (op.is(TokenKind::Comma)) {
				Node zero { made(TokenKind::IntegerLiteral, "0", open), {}, {}, false, false };
				nodes = { parentheses({ name("void") }, open), std::move(zero) };
			} else {
				// An error only if the body is read: an overload the call does not choose may have this fold.
				nodes = { Node { made(TokenKind::Invalid, spell("a unary fold over \"" + std::string(op.token.text)
					+ "\" of an empty pack has no value"), open), {}, {}, false, false } };
			}
			return true;
		}
		Node chain = std::move(leftwards ? operands.front() : operands.back());
		for (size_t i = 1; i < operands.size(); ++i) {
			Node& next = operands[leftwards ? i : operands.size() - 1 - i];
			chain = leftwards ? parentheses({ std::move(chain), op, std::move(next) }, open)
				: parentheses({ std::move(next), op, std::move(chain) }, open);
		}
		nodes = { std::move(chain) };
		return true;
	}

	// Inner expansions first, so that an outer pattern repeats them whole.
	void rewrite(std::vector<Node>& nodes, const Node* parameters) {
		for (size_t i = 0; i < nodes.size(); ++i) {
			Node& node = nodes[i];
			if (!node.group) {
				continue;
			}
			rewrite(node.children, parameters);
			foldSizes(node.children);
			if (std::none_of(node.children.begin(), node.children.end(),
					[](const Node& child) { return child.is(TokenKind::Ellipsis); })) {
				continue;
			}
			const Node* before = i ? &nodes[i - 1] : nullptr;
			const bool control = controlKeyword(before);
			// After a ">" that may close a list, "(xs + ...)" is not taken for a fold: C++ needs its own
			// parentheses inside a call's.
			const bool callee = before && !control && !before->word("return") && !before->word("else")
				&& !before->word("do") && !before->word("case") && (before->identifier() || before->closer
					|| (before->group && (before->is(TokenKind::Less) || before->is(TokenKind::LBracket))));
			bool list = node.is(TokenKind::Less) || (node.is(TokenKind::LParen) && callee);
			if (node.is(TokenKind::LParen) && !callee && !control && fold(node.children, node.token)) {
				continue;
			}
			if (node.is(TokenKind::LBrace)) {
				list = bracedList(node, before);
			}
			// "f<1>(xs...)" with a "<" that was left alone: parentheses after ">" that are no fold are a call's.
			list = list || (node.is(TokenKind::LParen) && before && !before->group
				&& (before->is(TokenKind::Greater) || before->is(TokenKind::ShiftRight)));
			if (list) {
				expandList(node.children, node.token, &node == parameters);
			}
		}
	}

	void requireExpanded(const std::vector<Node>& nodes) const {
		for (const Node& node: nodes) {
			if (node.is(TokenKind::Ellipsis)) {
				throw CompileError(std::string("this pack expansion is not lowered; ") + kExpandedWhere);
			}
			if (isPack(node)) {
				throw CompileError("\"" + std::string(node.token.text) + "\" names a parameter pack that is not "
					"expanded here; " + kExpandedWhere);
			}
			requireExpanded(node.children);
		}
	}

public:
	PackExpander(std::string_view type, size_t count, std::deque<std::string>& spellings):
		_type(type), _count(count), _spellings(spellings) {
		for (size_t i = 0; i < count; ++i) {
			_types.push_back(spell(std::string(type) + "#" + std::to_string(i)));
		}
	}

	const std::vector<std::string_view>& types() const { return _types; }

	void expand(std::vector<Node>& nodes, const std::string& name, std::string_view last) {
		Node* parameters = parameterList(nodes, name, last);
		const std::vector<Node>& list = parameters->children;
		for (size_t i = 0; i + 1 < list.size(); ++i) {
			if (list[i].is(TokenKind::Ellipsis) && list[i + 1].identifier()) {
				_value = list[i + 1].token.text;
				for (size_t n = 0; n < _count; ++n) {
					_values.push_back(spell(std::string(_value) + "#" + std::to_string(n)));
				}
			}
		}
		for (Node& node: nodes) {
			if (node.group) {
				const bool body = node.is(TokenKind::LBrace);
				hide(node.children, body, false, body, false);
			}
		}
		rewrite(nodes, parameters);
		requireExpanded(nodes);
	}
};

void flatten(std::vector<Node>& nodes, std::vector<Token>& tokens) {
	for (Node& node: nodes) {
		tokens.push_back(node.token);
		if (node.group) {
			flatten(node.children, tokens);
			tokens.push_back(node.close);
		}
	}
}

} // namespace

std::optional<size_t> functionPackPosition(const std::vector<Token>& tokens, const std::string& name,
	const std::string& pack) {
	// Only the name and its parameters are read: the body may hold anything.
	const std::string last = Parser::unqualifiedName(name);
	std::vector<Token> list;
	int open = 0;
	for (size_t i = 0; i + 1 < tokens.size(); ++i) {
		if (list.empty() && !(tokens[i].kind == TokenKind::Identifier && tokens[i].text == last
				&& tokens[i + 1].kind == TokenKind::LParen)) {
			continue;
		}
		list.push_back(tokens[i]);
		open += tokens[i].kind == TokenKind::LParen ? 1 : 0;
		if (tokens[i].kind == TokenKind::RParen && --open == 0) {
			break;
		}
	}
	// A declarator holds types, so every "<" after a name in it opens a list.
	std::vector<Node> nodes = tokenTree(list, last, [](std::string_view) { return true; },
		[](std::string_view) { return false; }, {});
	const std::vector<Node>& parameters = parameterList(nodes, name, last)->children;
	std::optional<size_t> found;
	size_t index = 0;
	std::vector<Node> parameter;
	bool isPack = false;
	for (size_t i = 0; i <= parameters.size(); ++i) {
		if (i == parameters.size() || (parameters[i].is(TokenKind::Comma) && !parameters[i].group)) {
			// A pack deduced through another parameter's type would need that type matched element by element.
			if (!isPack && !pack.empty() && namesOutsideSizeof(parameter, pack)) {
				throw CompileError("\"" + name + "\" names its parameter pack \"" + pack + "\" in a parameter that "
					"is not the function parameter pack; deducing a pack from inside a type is not lowered");
			}
			if (i < parameters.size() && found) {
				throw CompileError("a function parameter pack that is not the last parameter is not lowered, in \""
					+ name + "\"");
			}
			++index;
			parameter.clear();
			isPack = false;
			continue;
		}
		if (parameters[i].is(TokenKind::Ellipsis) && !(i > 0 && parameters[i - 1].word("sizeof"))) {
			found = index;
			isPack = true;
		}
		parameter.push_back(parameters[i]);
	}
	return found;
}

size_t packSizeFor(const FunctionTemplate& declaration, size_t given, size_t arguments) {
	const size_t fixed = declaration.parameters.size() - 1;
	const size_t explicitly = given > fixed ? given - fixed : 0;
	const size_t deduced = declaration.packAt && arguments > *declaration.packAt ? arguments - *declaration.packAt : 0;
	return std::max(explicitly, deduced);
}

std::unique_ptr<FunctionTemplate> expandParameterPack(const FunctionTemplate& declaration, size_t count,
	const std::deque<FunctionTemplate>& templates) {
	if (count > kMaxPackSize) {
		throw CompileError("a parameter pack of more than " + std::to_string(kMaxPackSize) + " elements is not "
			"lowered");
	}
	// The names a "<" opens an argument list after; after any other it compares.
	std::set<std::string, std::less<>> words { "static_cast", "reinterpret_cast", "as_type", "vec", "packed_vec",
		"array", "matrix", "atomic", "simdgroup_matrix", "make_filled_simdgroup_matrix", "numeric_limits",
		"enable_if", "enable_if_t", "conditional", "conditional_t", "make_scalar", "make_scalar_t", "make_signed",
		"make_signed_t", "make_unsigned", "make_unsigned_t", "is_arithmetic", "is_class", "is_const", "is_enum",
		"is_floating_point", "is_integral", "is_same", "is_same_v", "is_scalar", "is_signed", "is_unsigned",
		"is_vector", "is_arithmetic_v", "is_class_v", "is_const_v", "is_enum_v", "is_floating_point_v",
		"is_integral_v", "is_scalar_v", "is_signed_v", "is_unsigned_v", "is_vector_v" };
	const auto add = [&](const std::string& name) { words.insert(Parser::unqualifiedName(name)); };
	for (const FunctionTemplate& each: templates) {
		add(each.name);
	}
	const auto names = Parser::namesAt(declaration);
	for (const auto& each: names->classTemplates) {
		add(each.first);
	}
	for (const auto& each: names->aliasTemplates) {
		add(each.first);
	}
	const std::string last = Parser::unqualifiedName(declaration.name);
	std::set<std::string, std::less<>> values;
	for (const auto& [name, what]: names->declared) {
		if (what == "variable" || what == "enum constant") {
			values.insert(Parser::unqualifiedName(name));
		}
	}
	std::vector<Node> nodes = tokenTree(declaration.tokens, last, [&](std::string_view word) {
		return words.count(word) > 0 || isResourceTypeName(word);
	}, [&](std::string_view word) { return values.count(word) > 0; }, declaration.parameters);

	auto spellings = std::make_shared<std::deque<std::string>>();
	const TemplateParameter pack = declaration.parameters.back();
	PackExpander expander(pack.name, count, *spellings);
	expander.expand(nodes, declaration.name, last);

	auto expanded = std::make_unique<FunctionTemplate>(declaration);
	expanded->packOrigin = &declaration;
	expanded->spellings = spellings;
	expanded->tokens.clear();
	flatten(nodes, expanded->tokens);
	expanded->tokens.emplace_back();
	expanded->parameters.pop_back();
	for (const std::string_view element: expander.types()) {
		TemplateParameter parameter = pack;
		parameter.name = std::string(element);
		parameter.isPack = false;
		expanded->parameters.push_back(std::move(parameter));
	}
	return expanded;
}

} // namespace mslc
