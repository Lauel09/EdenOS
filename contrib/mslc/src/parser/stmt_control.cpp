#include "parser/internal.h"

namespace mslc {

namespace {

// The texts of the tokens that stand in for another while a header is read as a statement: no source token has them.
const char kStandInSemicolon[] = ";";
const char kStandInAssign[] = "=";

StatementPtr compoundOf(size_t line) {
	auto block = std::make_unique<Statement>();
	block->kind = StatementKind::Compound;
	block->line = line;
	return block;
}

// The declarations a header made, then the statement they are for, in a block of their own.
StatementPtr withPrefix(std::vector<StatementPtr> prefix, StatementPtr statement) {
	if (prefix.empty()) {
		return statement;
	}
	StatementPtr block = compoundOf(statement->line);
	block->children = std::move(prefix);
	block->children.push_back(std::move(statement));
	return block;
}

// "while (T x = e) body" declares and tests x on every iteration. The loop itself then has no condition, and its
// body is "{ T x = e; if (x) {} else break; body }", so a continue comes back to the declaration.
StatementPtr declaredConditionBody(std::vector<StatementPtr> declared, ExpressionPtr condition, StatementPtr body) {
	auto test = std::make_unique<Statement>();
	test->kind = StatementKind::If;
	test->line = body->line;
	test->expression = std::move(condition);
	test->thenBranch = compoundOf(body->line);
	test->elseBranch = std::make_unique<Statement>();
	test->elseBranch->kind = StatementKind::Break;
	test->elseBranch->line = body->line;
	declared.push_back(std::move(test));
	return withPrefix(std::move(declared), std::move(body));
}

ExpressionPtr nameOf(const std::string& name, size_t line) {
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Identifier;
	expression->line = line;
	expression->name = name;
	return expression;
}

ExpressionPtr boolLiteral(bool value, size_t line) {
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::BoolLiteral;
	expression->line = line;
	expression->boolValue = value;
	return expression;
}

bool mentions(const Expression& expression, const std::string& name) {
	const auto in = [&](const ExpressionPtr& child) { return child && mentions(*child, name); };
	return (expression.kind == ExpressionKind::Identifier && expression.name == name) || in(expression.left)
		|| in(expression.right) || std::any_of(expression.arguments.begin(), expression.arguments.end(), in)
		|| std::any_of(expression.elements.begin(), expression.elements.end(),
			[&](const InitializerElement& element) { return in(element.value); });
}

ExpressionPtr uintLiteral(uint64_t value, size_t line) {
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::IntLiteral;
	expression->line = line;
	expression->intKind = ScalarKind::UInt;
	expression->intValue = value;
	return expression;
}

}

// A token that stands in for another while a header is read as the statement it means: the ")" of "if (T x = e)" as
// the ";" of "T x = e;". It is found again by its text, since reading may split a ">>" ahead of it and move it.
class Parser::StandIn {
	Parser& _parser;
	size_t _from;
	Token _original;
	const char* _mark;

public:
	StandIn(Parser& parser, size_t at, TokenKind kind, const char* mark)
		: _parser(parser), _from(at), _original(parser._tokens[at]), _mark(mark) {
		parser._tokens[at].kind = kind;
		parser._tokens[at].text = std::string_view(mark, 1);
	}
	~StandIn() {
		for (size_t i = _from; i < _parser._tokens.size(); ++i) {
			if (_parser._tokens[i].text.data() == _mark) {
				_parser._tokens[i] = _original;
				return;
			}
		}
	}
	StandIn(const StandIn&) = delete;
	StandIn& operator=(const StandIn&) = delete;
};

// The offset of the first token of this kind outside every bracket opened from the current token on: the ")" that
// closes a header, or the ";" that ends a part of it. SIZE_MAX when a closing bracket or the end comes first.
size_t Parser::headerEnd(TokenKind closer) const {
	int depth = 0;
	for (size_t i = 0;; ++i) {
		const TokenKind next = lookahead(i).kind;
		if (next == TokenKind::EndOfFile) {
			return SIZE_MAX;
		}
		if (depth == 0 && next == closer) {
			return i;
		}
		if (next == TokenKind::LParen || next == TokenKind::LBracket || next == TokenKind::LBrace) {
			++depth;
		} else if (next == TokenKind::RParen || next == TokenKind::RBracket || next == TokenKind::RBrace) {
			if (depth-- == 0) {
				return SIZE_MAX;
			}
		}
	}
}

// Whether the "end" tokens ahead start a declaration, as in "if (float x = e)", and not an expression: an alignas or
// an attribute, two names side by side, or an initialised name after ">", "*" or "&". An expression taken for one
// ("sizeof x") is still read as an expression.
bool Parser::headerDeclares(size_t end) const {
	if (atKeyword("alignas") || atKeyword("__attribute__")
		|| (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket)) {
		return true;
	}
	int depth = 0;
	for (size_t i = 0; i + 1 < end; ++i) {
		const TokenKind token = lookahead(i).kind;
		if (token == TokenKind::LParen || token == TokenKind::LBracket || token == TokenKind::LBrace) {
			++depth;
		} else if (token == TokenKind::RParen || token == TokenKind::RBracket || token == TokenKind::RBrace) {
			--depth;
		}
		if (depth != 0 || lookahead(i + 1).kind != TokenKind::Identifier) {
			continue;
		}
		const TokenKind after = lookahead(i + 2).kind;
		if (token == TokenKind::Identifier || ((token == TokenKind::Greater || token == TokenKind::ShiftRight
				|| token == TokenKind::Star || token == TokenKind::Ampersand) && (after == TokenKind::Assign || after == TokenKind::LBrace))) {
			return true;
		}
	}
	return false;
}

// Whether the header of an if, a switch or a while, after its "(", declares anything: an init-statement or a
// declaration as the condition. Its names then live in a scope the statement's bodies share.
bool Parser::headerOpensScope() const {
	const size_t end = headerEnd(TokenKind::RParen);
	return end != SIZE_MAX && (headerEnd(TokenKind::Semicolon) != SIZE_MAX || headerDeclares(end));
}

// "if (init; condition)" and "switch (init; selector)", C++17: the statement ahead of the condition.
void Parser::parseHeaderInit(std::vector<StatementPtr>& prefix) {
	if (headerEnd(TokenKind::Semicolon) == SIZE_MAX) {
		return;
	}
	StatementPtr init = parseStatement();
	if (init->kind != StatementKind::DeclarationStatement && init->kind != StatementKind::ExpressionStatement) {
		throw CompileError("the init-statement of an if or a switch is a declaration or an expression");
	}
	prefix.push_back(std::move(init));
	for (StatementPtr& tail: _declaratorTail) {
		prefix.push_back(std::move(tail));
	}
	_declaratorTail.clear();
}

// The condition of an if, a switch or a while (closer ")") or of a for (closer ";"), through its closer. "T x = e"
// there declares x for the statement and tests it: the declaration is added to "declared" and the condition is x.
ExpressionPtr Parser::parseCondition(TokenKind closer, const char* where, std::vector<StatementPtr>& declared) {
	const size_t end = headerEnd(closer);
	if (end == SIZE_MAX || !headerDeclares(end)) {
		ExpressionPtr condition = parseExpression();
		expect(closer, where);
		return condition;
	}
	bool initialised = false;
	int depth = 0;
	for (size_t i = 0; i < end; ++i) {
		const TokenKind token = lookahead(i).kind;
		depth += token == TokenKind::LParen || token == TokenKind::LBracket ? 1
			: token == TokenKind::RParen || token == TokenKind::RBracket ? -1 : 0;
		initialised = initialised || (depth == 0 && (token == TokenKind::Assign || token == TokenKind::LBrace));
	}
	StatementPtr statement;
	{
		// Read as the statement "T x = e;".
		const StandIn semicolon(*this, _position + end, TokenKind::Semicolon, kStandInSemicolon);
		statement = parseStatement();
		if (_tokens[_position - 1].text.data() != kStandInSemicolon || !_declaratorTail.empty()) {
			throw CompileError(std::string("expected an expression or the declaration of one variable, and its end, ") + where);
		}
	}
	if (statement->kind == StatementKind::ExpressionStatement && statement->expression) {
		return std::move(statement->expression);
	}
	if (statement->kind != StatementKind::DeclarationStatement) {
		throw CompileError(std::string("expected an expression or the declaration of a variable ") + where);
	}
	if (!initialised) {
		// Apple: "variable declaration in condition must have an initializer", "cannot have a parenthesized initializer".
		throw CompileError("the variable \"" + statement->declaration->name + "\" declared in a condition needs an "
			"initialiser written with = or braces");
	}
	ExpressionPtr name = nameOf(statement->declaration->name, statement->line);
	declared.push_back(std::move(statement));
	return name;
}

// "for (init; T x = e; step)" whose step names x: x is declared in the body (declaredConditionBody), so the step moves
// there too, after the statements of the body. A continue has to reach it and a break has to skip it, so the body
// runs as a loop of one iteration whose own step clears "stop": a continue and the end of the body get there, a
// break does not, and the outer loop is then left. The result is
// "{ bool stop = true; for (bool once = true; once; once = false, stop = false) body; if (stop) break; step; }".
StatementPtr Parser::bodyThenIncrement(StatementPtr body, ExpressionPtr increment) {
	const size_t line = body->line;
	const std::string stop = "<stop " + std::to_string(_rangeForCount++) + ">";
	const std::string once = "<once " + std::to_string(_rangeForCount++) + ">";
	const auto flag = [&](const std::string& name) {
		VariableDeclaration declaration;
		declaration.type.scalar = ScalarKind::Bool;
		declaration.name = name;
		declaration.initializer = boolLiteral(true, line);
		return declaration;
	};
	const auto clear = [&](const std::string& name) {
		auto assign = std::make_unique<Expression>();
		assign->kind = ExpressionKind::Assign;
		assign->line = line;
		assign->left = nameOf(name, line);
		assign->right = boolLiteral(false, line);
		measure(*assign);
		return assign;
	};
	StatementPtr block = compoundOf(line);
	auto declared = std::make_unique<Statement>();
	declared->kind = StatementKind::DeclarationStatement;
	declared->line = line;
	declared->declaration = flag(stop);
	block->children.push_back(std::move(declared));

	auto inner = std::make_unique<Statement>();
	inner->kind = StatementKind::For;
	inner->line = line;
	inner->forInitializer = flag(once);
	inner->forCondition = nameOf(once, line);
	inner->forIncrement = std::make_unique<Expression>();
	inner->forIncrement->kind = ExpressionKind::Comma;
	inner->forIncrement->line = line;
	inner->forIncrement->left = clear(once);
	inner->forIncrement->right = clear(stop);
	measure(*inner->forIncrement);
	inner->forBody = std::move(body);
	block->children.push_back(std::move(inner));

	auto leave = std::make_unique<Statement>();
	leave->kind = StatementKind::If;
	leave->line = line;
	leave->expression = nameOf(stop, line);
	leave->thenBranch = std::make_unique<Statement>();
	leave->thenBranch->kind = StatementKind::Break;
	leave->thenBranch->line = line;
	block->children.push_back(std::move(leave));

	auto step = std::make_unique<Statement>();
	step->kind = StatementKind::ExpressionStatement;
	step->line = line;
	step->expression = std::move(increment);
	block->children.push_back(std::move(step));
	return block;
}

// The offset of the ":" of "for (T a : range)", or SIZE_MAX for any other for header.
size_t Parser::rangeForColon() const {
	const size_t end = headerEnd(TokenKind::RParen);
	if (end == SIZE_MAX || headerEnd(TokenKind::Semicolon) != SIZE_MAX) {
		return SIZE_MAX;
	}
	int depth = 0;
	for (size_t i = 0; i < end; ++i) {
		const TokenKind token = lookahead(i).kind;
		depth += token == TokenKind::LParen || token == TokenKind::LBracket || token == TokenKind::LBrace ? 1
			: token == TokenKind::RParen || token == TokenKind::RBracket || token == TokenKind::RBrace ? -1 : 0;
		if (depth == 0 && token == TokenKind::Question) {
			return SIZE_MAX;
		}
		if (depth == 0 && token == TokenKind::Colon) {
			return i;
		}
	}
	return SIZE_MAX;
}

// "for (T a : range) body", after its "(": the loop "for (uint i = 0; i < N; ++i) { T a = range[i]; body }" over an
// array whose length N the declarations give. Apple takes no other range but a braced list (no array<T, N>, vector
// or pointer has a begin()).
StatementPtr Parser::parseRangeFor(StatementPtr statement, size_t colon) {
	StatementPtr element;
	{
		// Read as the statement "T a = range;", which gives the variable its type, its alignment and its name.
		const StandIn assign(*this, _position + colon, TokenKind::Assign, kStandInAssign);
		const StandIn semicolon(*this, _position + headerEnd(TokenKind::RParen), TokenKind::Semicolon, kStandInSemicolon);
		element = parseStatement();
		if (_tokens[_position - 1].text.data() != kStandInSemicolon || !_declaratorTail.empty()
			|| element->kind != StatementKind::DeclarationStatement || !element->declaration->initializer) {
			throw CompileError("expected the declaration of one variable, a colon and a range in a range-based for");
		}
	}
	VariableDeclaration& variable = *element->declaration;
	ExpressionPtr range = std::move(variable.initializer);
	const Expression* root = range.get();
	while (root->kind == ExpressionKind::Member || root->kind == ExpressionKind::Index) {
		root = root->left.get();
	}
	if (root->kind == ExpressionKind::Identifier && (root->name == variable.name
			|| std::count(variable.bindings.begin(), variable.bindings.end(), root->name) != 0)) {
		throw CompileError("a range-based for whose variable has the name of its range (\"" + root->name
			+ "\") is not lowered; rename the variable");
	}
	const std::optional<Type> type = declaredPartType(*range);
	if (!type || !type->arrayLength || type->isStdArray || type->isPointer) {
		throw CompileError("the range of a range-based for has to be an array whose length its declaration gives: a "
			"local, a constant, or a member of one; no other range is lowered (Apple also takes a braced list)");
	}

	// The names of a structured binding were given the types of the range's parts; they take an element's.
	Type elementType = *type;
	elementType.dropOuterDimension();
	recordBindingTypes(variable, elementType);

	// The range is evaluated once, before the loop and outside the scope of its variable, as "auto &&r = range" is
	// in C++: each index in it is read into a local ahead of the loop, so "m[c++]" counts once and "m[i]" keeps its
	// row when the body changes i or the variable is itself named i.
	std::vector<StatementPtr> hoisted;
	for (Expression* part = range.get(); part->kind == ExpressionKind::Member || part->kind == ExpressionKind::Index;
		part = part->left.get()) {
		if (part->kind != ExpressionKind::Index || part->arguments.empty()
			|| part->arguments.front()->kind == ExpressionKind::IntLiteral) {
			continue;
		}
		auto held = std::make_unique<Statement>();
		held->kind = StatementKind::DeclarationStatement;
		held->line = statement->line;
		held->declaration.emplace();
		held->declaration->type.isAuto = true;
		held->declaration->name = "<range " + std::to_string(_rangeForCount++) + ">";
		held->declaration->initializer = std::move(part->arguments.front());
		part->arguments.front() = nameOf(held->declaration->name, statement->line);
		// The walk goes from the last index to the first, and they are evaluated first to last.
		hoisted.insert(hoisted.begin(), std::move(held));
	}

	const std::string index = "<range " + std::to_string(_rangeForCount++) + ">";
	auto read = std::make_unique<Expression>();
	read->kind = ExpressionKind::Index;
	read->line = statement->line;
	read->left = std::move(range);
	read->arguments.push_back(nameOf(index, statement->line));
	measure(*read);
	variable.initializer = std::move(read);

	VariableDeclaration counter;
	counter.type.scalar = ScalarKind::UInt;
	counter.name = index;
	counter.initializer = uintLiteral(0, statement->line);
	statement->forInitializer = std::move(counter);
	statement->forCondition = std::make_unique<Expression>();
	statement->forCondition->kind = ExpressionKind::Binary;
	statement->forCondition->line = statement->line;
	statement->forCondition->binaryOperator = BinaryOperator::Less;
	statement->forCondition->left = nameOf(index, statement->line);
	statement->forCondition->right = uintLiteral(*type->arrayLength, statement->line);
	measure(*statement->forCondition);
	statement->forIncrement = std::make_unique<Expression>();
	statement->forIncrement->kind = ExpressionKind::Unary;
	statement->forIncrement->line = statement->line;
	statement->forIncrement->unaryOperator = UnaryOperator::PreIncrement;
	statement->forIncrement->left = nameOf(index, statement->line);
	measure(*statement->forIncrement);

	std::vector<StatementPtr> prefix;
	prefix.push_back(std::move(element));
	statement->forBody = withPrefix(std::move(prefix), parseBody(true));
	return withPrefix(std::move(hoisted), std::move(statement));
}

StatementPtr Parser::parseIfStatement() {
	auto statement = std::make_unique<Statement>();
	statement->kind = StatementKind::If;
	statement->line = line();

	expectKeyword("if", "at the start of an if");
	const bool constexprIf = matchIdentifier("constexpr");
	expect(TokenKind::LParen, "after 'if'");
	std::optional<LocalScope> locals;
	const bool scoped = headerOpensScope();
	if (scoped) {
		locals.emplace(*this);
	}
	std::vector<StatementPtr> prefix;
	parseHeaderInit(prefix);
	statement->expression = parseCondition(TokenKind::RParen, "after an if condition", prefix);
	if (constexprIf && !prefix.empty()) {
		throw CompileError("an if constexpr with a declaration or an init-statement in its header is not lowered");
	}

	// The condition of if constexpr is a constant expression ([stmt.if]). In a template instance (of a function, or a member
	// function of a class template instance) the branch it does not take is not instantiated, so it is skipped unread (it may name what only the other branch can, such as
	// the recursion's last step). Outside a template both branches are checked, and read as a plain if.
	if (constexprIf) {
		int64_t value = 0;
		try {
			value = evaluateConstant(*statement->expression, false);
		} catch (const CompileError& error) {
			throw CompileError(std::string("the condition of an if constexpr is not a constant expression: ") + error.what());
		}
		if (!_inInstance && !_classMemberInstance && _classDepth == 0) {
			// The condition stays in the statement, which reads as a plain if.
			annotateConstant(*statement->expression, true);
		} else {
			StatementPtr taken;
			if (value != 0) {
				taken = parseBody();
				if (matchIdentifier("else")) {
					skipStatement();
				}
			} else {
				skipStatement();
				if (matchIdentifier("else")) {
					taken = parseBody();
				}
			}
			if (!taken) {
				taken = std::make_unique<Statement>();
				taken->kind = StatementKind::Compound;
				taken->line = statement->line;
			}
			return taken;
		}
	}

	statement->thenBranch = parseBody(scoped);

	if (matchIdentifier("else")) {
		statement->elseBranch = parseBody(scoped);
	}

	return withPrefix(std::move(prefix), std::move(statement));
}

StatementPtr Parser::parseForStatement() {
	auto statement = std::make_unique<Statement>();
	statement->kind = StatementKind::For;
	statement->line = line();
	const LocalScope locals(*this);

	expectKeyword("for", "at the start of a for");
	expect(TokenKind::LParen, "after 'for'");
	if (const size_t colon = rangeForColon(); colon != SIZE_MAX) {
		return parseRangeFor(std::move(statement), colon);
	}

	std::vector<StatementPtr> extraDeclarators;
	{
		// Read ahead of the type test, as in parseStatement, so "alignas(16) return;" is refused, not misread.
		const std::string attributed = skipDeclarationAttributes();
		const StructHead leading = parseAlignmentSpecifiers();
		const std::optional<uint32_t> leadingAlignment = leading.requested;
		uint32_t leadingAligned = leading.aligned;
		Type probe;
		size_t nameTokens = 0;
		const std::string name = kind() == TokenKind::Identifier || at(TokenKind::ColonColon)
			? peekResolved(nameTokens) : std::string();
		// A local hides a struct tag of its own spelling only where it is not
		// qualified with "::" (j8, j9; see parseStatement's identical guard).
		const bool localHidesStruct = kind() == TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon
			&& isLocal(name);
		size_t vecTokens = 0;
		const bool looksLikeType = (kind() == TokenKind::Identifier
				&& (isIntegerSpecifier(current().text) || current().text == "auto"))
			|| ((kind() == TokenKind::Identifier || at(TokenKind::ColonColon))
				&& !objectHidesTag(name) && (resolveTypeName(name, probe) || isTypeQualifier(name)
					|| atCoherentQualifier(_position)
					|| (_unit.findStruct(name) != nullptr && !localHidesStruct)))
			|| atKeyword("device") || atKeyword("constant") || atKeyword("threadgroup") || atKeyword("thread")
			|| atLibraryVec(vecTokens) || atLibraryAtomic(vecTokens) || atInterpolant(vecTokens) || atTraitType(vecTokens)
			|| atElaboratedStructLocal();

		if ((leadingAlignment || leadingAligned) && !looksLikeType) {
			throw CompileError("alignas applies to a variable declaration, and \"" + std::string(current().text)
				+ "\" does not start one");
		}
		if (!attributed.empty() && (!looksLikeType || castExpressionAhead())) {
			throw CompileError("the attribute [[" + attributed + "]] applies to a declaration here, not to an expression");
		}
		if (looksLikeType && !leadingAlignment && !leadingAligned && castExpressionAhead()) {
			statement->expression = parseExpression();
		} else if (looksLikeType && bindingAhead()) {
			statement->forInitializer = parseBindingDeclaration();
		} else if (looksLikeType) {
			VariableDeclaration declaration;
			Type base;
			const size_t typeFrom = _position;
			declaration.type = parseType(false, true, &base);
			leadingAligned = std::max(leadingAligned, parseGnuAlignedList());
			_localIndependent = typeTokensIndependent(typeFrom);
			_localInjected = namesInjectedClass(typeFrom);
			rejectLocalQualifiers(declaration.type, at(TokenKind::Ampersand));
			if (declaration.type.isAuto && (declaration.type.isPointer || declaration.type.arrayLength)) {
				throw CompileError("a pointer or an array declared with auto is not lowered yet");
			}
			if (kind() != TokenKind::Identifier && !atParenthesizedDeclarator()) {
				throw CompileError("expected a loop variable name in a for initialiser");
			}
			declaration.name = parseDeclaratorName();
			declareLocal(declaration.name);
			noteLocal(declaration.name);
			parseVariableAlignment(declaration, leadingAlignment, leadingAligned);
			if (declaration.type.isAuto) {
				rejectParameterListInitializer(declaration);
				parseAutoInitializer(declaration);
			} else if (_constructors.count(declaration.type.namedType)) {
				// A struct with constructors takes every form a local of a block does.
				parseLocalInitializer(declaration);
			} else if (match(TokenKind::Assign)) {
				declaration.initializer = parseInitializer();
			} else if (at(TokenKind::LBrace)) {
				declaration.initializer = parseInitializerList();
			}
			checkVariableAlignment(declaration);
			recordObjectType(declaration.name, declaration.type, declaration.declaredAlignment());
			statement->forInitializer = std::move(declaration);

			// "for (int i = 0, j = 1; ...)" : the further declarators are declared
			// ahead of the loop, in a block of its own, so the names stay its own.
			while (at(TokenKind::Comma)) {
				if (base.isAuto) {
					throw CompileError("several declarators after auto are not lowered yet; Apple requires each "
						"to deduce the same type, so declare each variable on its own line");
				}
				advance();
				auto next = std::make_unique<Statement>();
				next->kind = StatementKind::DeclarationStatement;
				next->line = line();
				next->declaration = parseNextLocalDeclarator(base, leadingAlignment, leadingAligned);
				extraDeclarators.push_back(std::move(next));
			}
		} else if (!at(TokenKind::Semicolon)) {
			statement->expression = parseExpression();
		}
	}

	expect(TokenKind::Semicolon, "after a for initialiser");

	std::vector<StatementPtr> declared;
	if (!match(TokenKind::Semicolon)) {
		statement->forCondition = parseCondition(TokenKind::Semicolon, "after a for condition", declared);
	}

	if (!at(TokenKind::RParen)) {
		statement->forIncrement = parseExpression();
	}
	expect(TokenKind::RParen, "after a for header");

	statement->forBody = parseBody(true);
	if (!declared.empty() && statement->forIncrement
		&& mentions(*statement->forIncrement, declared.front()->declaration->name)) {
		statement->forBody = bodyThenIncrement(std::move(statement->forBody), std::move(statement->forIncrement));
	}
	if (!declared.empty()) {
		statement->forBody = declaredConditionBody(std::move(declared), std::move(statement->forCondition),
			std::move(statement->forBody));
	}

	if (extraDeclarators.empty()) {
		return statement;
	}

	auto block = std::make_unique<Statement>();
	block->kind = StatementKind::Compound;
	block->line = statement->line;
	auto first = std::make_unique<Statement>();
	first->kind = StatementKind::DeclarationStatement;
	first->line = statement->line;
	first->declaration = std::move(statement->forInitializer);
	statement->forInitializer.reset();
	block->children.push_back(std::move(first));
	for (StatementPtr& extra: extraDeclarators) {
		block->children.push_back(std::move(extra));
	}
	block->children.push_back(std::move(statement));
	return block;
}

StatementPtr Parser::parseWhileStatement() {
	auto statement = std::make_unique<Statement>();
	statement->kind = StatementKind::While;
	statement->line = line();

	expectKeyword("while", "at the start of a while");
	expect(TokenKind::LParen, "after 'while'");
	std::optional<LocalScope> locals;
	const bool scoped = headerOpensScope();
	if (scoped) {
		locals.emplace(*this);
	}
	std::vector<StatementPtr> declared;
	statement->whileCondition = parseCondition(TokenKind::RParen, "after a while condition", declared);

	statement->whileBody = parseBody(scoped);
	if (!declared.empty()) {
		statement->whileBody = declaredConditionBody(std::move(declared), std::move(statement->whileCondition),
			std::move(statement->whileBody));
		statement->whileCondition = std::make_unique<Expression>();
		statement->whileCondition->kind = ExpressionKind::BoolLiteral;
		statement->whileCondition->line = statement->line;
		statement->whileCondition->boolValue = true;
	}

	return statement;
}

StatementPtr Parser::parseDoWhileStatement() {
	auto statement = std::make_unique<Statement>();
	statement->kind = StatementKind::While;
	statement->isDoWhile = true;
	statement->line = line();

	expectKeyword("do", "at the start of a do statement");
	statement->whileBody = parseBody();
	expectKeyword("while", "after the body of a do statement");
	expect(TokenKind::LParen, "after 'while'");
	statement->whileCondition = parseExpression();
	expect(TokenKind::RParen, "after a do-while condition");
	expect(TokenKind::Semicolon, "after a do-while statement");

	return statement;
}

// A statement that does nothing: a null statement or a block of them.
static bool isEmptyStatement(const Statement& statement) {
	if (statement.kind == StatementKind::ExpressionStatement) {
		return !statement.expression && !statement.isFallthrough;
	}
	return statement.kind == StatementKind::Compound
		&& std::all_of(statement.children.begin(), statement.children.end(),
			[](const StatementPtr& child) { return isEmptyStatement(*child); });
}

// Control never reaches the statement after one of these, and Apple ignores a marker there
// (discard_fragment() does not count: Apple still checks what follows it).
static bool leavesTheBlock(const Statement& statement) {
	return statement.kind == StatementKind::Return || statement.kind == StatementKind::Break
		|| statement.kind == StatementKind::Continue;
}

[[noreturn]] static void rejectFallthroughPlacement() {
	throw CompileError("fallthrough annotation does not directly precede switch label");
}

// Whether a [[fallthrough]]; is anywhere in this statement, reachable or not.
static bool containsFallthrough(const Statement& statement) {
	switch (statement.kind) {
		case StatementKind::ExpressionStatement:
			return statement.isFallthrough;
		case StatementKind::Compound:
			return std::any_of(statement.children.begin(), statement.children.end(),
				[](const StatementPtr& child) { return containsFallthrough(*child); });
		case StatementKind::If:
			return containsFallthrough(*statement.thenBranch)
				|| (statement.elseBranch && containsFallthrough(*statement.elseBranch));
		case StatementKind::For:
			return containsFallthrough(*statement.forBody);
		case StatementKind::While:
			return containsFallthrough(*statement.whileBody);
		case StatementKind::Switch:
			return statement.switchFallsOut;
		default:
			return false;
	}
}

// What the statements after a jump have shown so far: a marker was seen (only the last marker
// of the run is ignored), and a marker was seen on the way to here (so what follows must flow
// plainly on to the label).
struct UnreachableRun {
	bool seenMarker = false;
	bool afterMarker = false;
};

// A statement after a jump. Apple ignores a marker there, except that only the last marker of
// such a run is ignored, it still has to reach the label through plain statements (no jump,
// loop, switch or if with an else after it), and a marker in a loop body is an error whether it
// is reached or not.
static void checkUnreachable(const Statement& statement, UnreachableRun& run) {
	const bool branches = statement.kind == StatementKind::For || statement.kind == StatementKind::While
		|| statement.kind == StatementKind::Switch
		|| (statement.kind == StatementKind::If && statement.elseBranch);
	if (run.afterMarker && (branches || leavesTheBlock(statement))) rejectFallthroughPlacement();
	switch (statement.kind) {
		case StatementKind::ExpressionStatement:
			if (statement.isFallthrough) {
				if (run.seenMarker) rejectFallthroughPlacement();
				run.seenMarker = run.afterMarker = true;
			}
			return;
		case StatementKind::Compound:
			for (const StatementPtr& child: statement.children) checkUnreachable(*child, run);
			return;
		case StatementKind::If: {
			// A jump in a branch leaves only that branch, so a branch starts without the
			// "after a marker" demand and the if as a whole carries a marker out of either.
			UnreachableRun inThen{ run.seenMarker, false };
			UnreachableRun inElse{ run.seenMarker, false };
			checkUnreachable(*statement.thenBranch, inThen);
			if (statement.elseBranch) checkUnreachable(*statement.elseBranch, inElse);
			run.seenMarker = inThen.seenMarker || inElse.seenMarker;
			run.afterMarker = run.afterMarker || inThen.afterMarker || inElse.afterMarker;
			return;
		}
		default:
			if (containsFallthrough(statement)) rejectFallthroughPlacement();
			return;
	}
}

// Whether a [[fallthrough]]; inside this statement is the last thing it does, so that
// control leaves the statement straight from the marker. A marker anywhere else, or in a
// loop (whose body goes back to the head, not on to a label), is an error.
static bool endsWithFallthrough(const Statement& statement) {
	const auto reject = rejectFallthroughPlacement;
	switch (statement.kind) {
		case StatementKind::ExpressionStatement:
			return statement.isFallthrough;
		case StatementKind::Compound: {
			bool ends = false;
			UnreachableRun run;
			bool jumped = false;
			for (const StatementPtr& child: statement.children) {
				if (jumped) {
					checkUnreachable(*child, run);
					continue;
				}
				if (ends && !isEmptyStatement(*child)) reject();
				if (leavesTheBlock(*child)) {
					jumped = true;
					continue;
				}
				ends = ends || endsWithFallthrough(*child);
			}
			return ends;
		}
		case StatementKind::If: {
			const bool inThen = endsWithFallthrough(*statement.thenBranch);
			const bool inElse = statement.elseBranch && endsWithFallthrough(*statement.elseBranch);
			return inThen || inElse;
		}
		case StatementKind::For:
			if (containsFallthrough(*statement.forBody)) reject();
			return false;
		case StatementKind::While:
			if (containsFallthrough(*statement.whileBody)) reject();
			return false;
		case StatementKind::Switch:
			// A marker ending the last case of this switch falls out of it.
			return statement.switchFallsOut;
		default:
			return false;
	}
}

// A switch parses into a flat list of labels, each holding the statements up
// to the next label: the block structure the lowering wants is one block per
// label, branching to the next for a fall-through. Statements before the first
// label are reachable from nowhere, as C++ says, and are kept in the preamble.
StatementPtr Parser::parseSwitchStatement() {
	auto statement = std::make_unique<Statement>();
	statement->kind = StatementKind::Switch;
	statement->line = line();
	const LocalScope locals(*this);

	expectKeyword("switch", "at the start of a switch");
	expect(TokenKind::LParen, "after 'switch'");
	std::vector<StatementPtr> prefix;
	parseHeaderInit(prefix);
	statement->expression = parseCondition(TokenKind::RParen, "after a switch selector", prefix);

	// C++ takes any statement for a body, but a case label can only live inside
	// a block, so the block is the only body that holds a switch's meaning.
	if (!at(TokenKind::LBrace)) {
		throw CompileError("a switch body needs braces around its case labels");
	}
	advance();

	struct DepthGuard {
		int& depth;
		explicit DepthGuard(int& value): depth(value) { ++depth; }
		~DepthGuard() { --depth; }
	} depthGuard(_switchDepth);

	SwitchCase* kase = nullptr;
	bool markerPending = false;
	bool unreachable = false;
	UnreachableRun unreachableRun;
	while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile)) {
		if (atKeyword("case")) {
			advance();
			SwitchCase next;
			next.line = line();
			next.value = parseAssignment();
			annotateConstant(*next.value, true);
			expect(TokenKind::Colon, "after a case value");
			statement->switchCases.push_back(std::move(next));
			kase = &statement->switchCases.back();
			markerPending = false;
			unreachable = false;
			unreachableRun = UnreachableRun();
			continue;
		}
		if (atKeyword("default")) {
			advance();
			SwitchCase next;
			next.line = line();
			expect(TokenKind::Colon, "after 'default'");
			statement->switchCases.push_back(std::move(next));
			kase = &statement->switchCases.back();
			markerPending = false;
			unreachable = false;
			unreachableRun = UnreachableRun();
			continue;
		}

		// A [[fallthrough]]; has to reach the next label with nothing in between, as Apple
		// requires: it may end a nested block or an if branch, but not be followed by a
		// statement, and a loop body never reaches a label. Null statements and empty
		// blocks do not count.
		std::vector<StatementPtr>& into = kase ? kase->body : statement->switchPreamble;
		const size_t before = into.size();
		appendStatement(into);
		for (size_t index = before; index < into.size(); ++index) {
			const Statement& added = *into[index];
			// Nothing after a jump, and nothing before the first label, is reached.
			if (!kase) continue;
			if (unreachable) {
				checkUnreachable(added, unreachableRun);
				continue;
			}
			if (markerPending && !isEmptyStatement(added)) {
				throw CompileError("fallthrough annotation does not directly precede switch label");
			}
			if (leavesTheBlock(added)) {
				unreachable = true;
				continue;
			}
			markerPending = markerPending || endsWithFallthrough(added);
		}
	}

	// In a nested switch the marker falls out to whatever follows the switch, which the
	// enclosing switch checks; in the outermost one no label can follow it.
	if (markerPending && _switchDepth == 1) {
		throw CompileError("fallthrough annotation does not directly precede switch label");
	}
	statement->switchFallsOut = markerPending;
	expect(TokenKind::RBrace, "to close a switch body");

	return withPrefix(std::move(prefix), std::move(statement));
}

StatementPtr Parser::parseReturnStatement() {
	auto statement = std::make_unique<Statement>();
	statement->kind = StatementKind::Return;
	statement->line = line();

	expectKeyword("return", "at the start of a return");

	if (!at(TokenKind::Semicolon)) {
		// "return {1, 2, 3};" copy-initialises the returned value from a braced list.
		statement->expression = at(TokenKind::LBrace) ? parseInitializerList() : parseExpression();
	}

	expect(TokenKind::Semicolon, "after a return");

	return statement;
}

} // namespace mslc
