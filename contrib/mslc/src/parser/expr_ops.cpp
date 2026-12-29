#include "parser/internal.h"

namespace mslc {

ExpressionPtr Parser::parseExpression() {
	auto left = parseAssignment();
	while (at(TokenKind::Comma)) {
		advance();
		auto expression = std::make_unique<Expression>();
		expression->kind = ExpressionKind::Comma;
		expression->line = left->line;
		expression->left = std::move(left);
		expression->right = parseAssignment();
		measure(*expression);
		left = std::move(expression);
	}
	return left;
}

ExpressionPtr Parser::parseAssignment() {
	const NestingScope scope(*this);
	auto left = parseConditional();

	static const std::pair<TokenKind, BinaryOperator> compounds[] = {
		{ TokenKind::PlusAssign, BinaryOperator::Add },
		{ TokenKind::MinusAssign, BinaryOperator::Subtract },
		{ TokenKind::StarAssign, BinaryOperator::Multiply },
		{ TokenKind::SlashAssign, BinaryOperator::Divide },
		{ TokenKind::PercentAssign, BinaryOperator::Modulo },
		{ TokenKind::AmpersandAssign, BinaryOperator::BitAnd },
		{ TokenKind::PipeAssign, BinaryOperator::BitOr },
		{ TokenKind::CaretAssign, BinaryOperator::BitXor },
		{ TokenKind::ShiftLeftAssign, BinaryOperator::ShiftLeft },
		{ TokenKind::ShiftRightAssign, BinaryOperator::ShiftRight },
	};

	std::optional<BinaryOperator> compound;
	for (const auto& [token, op]: compounds) {
		if (at(token)) {
			compound = op;
		}
	}

	if (at(TokenKind::Assign) || compound) {
		advance();
		auto expression = std::make_unique<Expression>();
		expression->kind = ExpressionKind::Assign;
		expression->compoundOperator = compound;
		expression->line = left->line;
		expression->left = std::move(left);
		// "a = {1, 2, 3};" assigns a braced list, which the emitter takes for an array<T, N> only.
		expression->right = !compound && at(TokenKind::LBrace) ? parseInitializerList() : parseAssignment();
		measure(*expression);
		return expression;
	}

	return left;
}

// `c ? a : b` binds looser than ||, and right to left: the false arm is itself
// an assignment-expression, so `c ? a : d ? b : e` nests to the right and
// `c ? a : x = b` assigns inside the arm, as C++ parses it.
ExpressionPtr Parser::parseConditional() {
	auto condition = parseLogicalOr();
	if (!at(TokenKind::Question)) {
		return condition;
	}

	advance();
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Conditional;
	expression->line = condition->line;
	expression->left = std::move(condition);
	expression->arguments.push_back(parseExpression());
	expect(TokenKind::Colon, "between the two values of a conditional");
	expression->arguments.push_back(parseAssignment());
	measure(*expression);
	return expression;
}

ExpressionPtr Parser::parseLogicalOr() {
	return parseBinaryLevel([](Parser& p) { return p.parseLogicalAnd(); }, { { TokenKind::OrOr, BinaryOperator::LogicalOr } });
}

ExpressionPtr Parser::parseLogicalAnd() {
	return parseBinaryLevel([](Parser& p) { return p.parseBitwiseOr(); }, { { TokenKind::AndAnd, BinaryOperator::LogicalAnd } });
}

ExpressionPtr Parser::parseBitwiseOr() {
	return parseBinaryLevel([](Parser& p) { return p.parseBitwiseXor(); }, { { TokenKind::Pipe, BinaryOperator::BitOr } });
}

ExpressionPtr Parser::parseBitwiseXor() {
	return parseBinaryLevel([](Parser& p) { return p.parseBitwiseAnd(); }, { { TokenKind::Caret, BinaryOperator::BitXor } });
}

ExpressionPtr Parser::parseBitwiseAnd() {
	return parseBinaryLevel([](Parser& p) { return p.parseEquality(); }, { { TokenKind::Ampersand, BinaryOperator::BitAnd } });
}

ExpressionPtr Parser::parseEquality() {
	return parseBinaryLevel([](Parser& p) { return p.parseRelational(); }, { { TokenKind::Equal, BinaryOperator::Equal }, { TokenKind::NotEqual, BinaryOperator::NotEqual } });
}

// Inside the angle brackets of a trait's argument a ">" closes the list, so it is no operator there
// (C++ reads it the same way); a parenthesised operand is a fresh expression.
ExpressionPtr Parser::parseRelational() {
	if (_noGreater) {
		return parseBinaryLevel([](Parser& p) { return p.parseShift(); }, { { TokenKind::Less, BinaryOperator::Less },
			{ TokenKind::LessEqual, BinaryOperator::LessEqual }, { TokenKind::GreaterEqual, BinaryOperator::GreaterEqual } });
	}
	return parseBinaryLevel([](Parser& p) { return p.parseShift(); }, { { TokenKind::Less, BinaryOperator::Less }, { TokenKind::LessEqual, BinaryOperator::LessEqual },
		  { TokenKind::Greater, BinaryOperator::Greater }, { TokenKind::GreaterEqual, BinaryOperator::GreaterEqual } });
}

ExpressionPtr Parser::parseShift() {
	if (_noGreater) {
		return parseBinaryLevel([](Parser& p) { return p.parseAdditive(); }, { { TokenKind::ShiftLeft, BinaryOperator::ShiftLeft } });
	}
	return parseBinaryLevel([](Parser& p) { return p.parseAdditive(); }, { { TokenKind::ShiftLeft, BinaryOperator::ShiftLeft }, { TokenKind::ShiftRight, BinaryOperator::ShiftRight } });
}

ExpressionPtr Parser::parseAdditive() {
	return parseBinaryLevel([](Parser& p) { return p.parseMultiplicative(); }, { { TokenKind::Plus, BinaryOperator::Add }, { TokenKind::Minus, BinaryOperator::Subtract } });
}

ExpressionPtr Parser::parseMultiplicative() {
	return parseBinaryLevel([](Parser& p) { return p.parseUnary(); }, { { TokenKind::Star, BinaryOperator::Multiply }, { TokenKind::Slash, BinaryOperator::Divide },
		  { TokenKind::Percent, BinaryOperator::Modulo } });
}

// Whether the name here is qualified by something that depends on a template parameter of the function being read,
// as "T::b", "S<T>::b" and "N::S<T*>::I::b" are. Without "typename" such a name is not a type ([temp.res]).
bool Parser::atDependentQualifiedName() const {
	bool dependent = false;
	// After "::" a name is a member, never a template parameter.
	size_t i = at(TokenKind::ColonColon) ? 1 : 0;
	while (lookahead(i).kind == TokenKind::Identifier) {
		dependent = dependent || ((i == 0 || lookahead(i - 1).kind != TokenKind::ColonColon)
			&& _ownTemplateParameters.count(std::string(lookahead(i).text)));
		if (lookahead(++i).kind == TokenKind::Less) {
			// Through the matching ">". A "<" or ">" inside parentheses is an operator.
			int angles = 0;
			int parentheses = 0;
			do {
				const Token& token = lookahead(i);
				if (token.kind == TokenKind::EndOfFile || token.kind == TokenKind::Semicolon) {
					return false;
				}
				parentheses += token.kind == TokenKind::LParen ? 1 : token.kind == TokenKind::RParen ? -1 : 0;
				if (parentheses == 0) {
					angles += token.kind == TokenKind::Less ? 1 : token.kind == TokenKind::Greater ? -1
						: token.kind == TokenKind::ShiftRight ? -2 : 0;
				}
				dependent = dependent || (token.kind == TokenKind::Identifier && lookahead(i - 1).kind != TokenKind::ColonColon
					&& _ownTemplateParameters.count(std::string(token.text)));
				++i;
			} while (angles > 0);
		}
		if (lookahead(i).kind != TokenKind::ColonColon) {
			break;
		}
		if (dependent) {
			return true;
		}
		++i;
		if (lookahead(i).kind == TokenKind::Identifier && lookahead(i).text == "template") {
			++i;
		}
	}
	return false;
}

// "(type-id)" at the current "(", consumed through its ")". A bare type name and a parenthesised expression both
// start with "(", so a type is taken only where one can begin and ")" follows it; otherwise nothing is consumed.
std::optional<Type> Parser::tryParseParenthesizedTypeId() {
	const size_t open = _position;
	advance();

	size_t nameTokens = 0;
	Type probe;
	const std::string name = kind() == TokenKind::Identifier || at(TokenKind::ColonColon)
		? peekResolved(nameTokens) : std::string();
	const bool localHidesStruct = kind() == TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon
		&& isLocal(name);
	const bool inOwnBody = _structBody && name == _structBody->name;
	const bool startsType = inOwnBody || (kind() == TokenKind::Identifier && isIntegerSpecifier(current().text))
		|| ((kind() == TokenKind::Identifier || at(TokenKind::ColonColon)) && !objectHidesTag(name)
			&& !(kind() == TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon && memberHidesName(name))
			&& (resolveTypeName(name, probe) || isTypeQualifier(name) || isResourceTypeName(name)
				|| atCoherentQualifier(_position)
				|| ((_unit.findStruct(name) != nullptr || _forwardStructs.count(name)) && !localHidesStruct) || (!localHidesStruct && (atStdArray(nameTokens) || atLibraryVec(nameTokens) || atLibraryAtomic(nameTokens) || atInterpolant(nameTokens) || atTraitType(nameTokens)))))
		|| atKeyword("typename") || atKeyword("device") || atKeyword("constant") || atKeyword("threadgroup")
		|| atKeyword("threadgroup_imageblock") || atKeyword("thread")
		|| ((atTagKeyword() || atKeyword("enum"))
			&& (lookahead().kind == TokenKind::Identifier || lookahead().kind == TokenKind::ColonColon));
	if (startsType) {
		// C++ drops the candidate whose signature has this.
		// "T::b{...}" is left to the expression, which refuses it.
		if (_signatureOnly && lookahead(nameTokens).kind != TokenKind::LBrace && atDependentQualifiedName()) {
			throw SubstitutionFailure("a member named through a template parameter is a type here only with \"typename\" before it");
		}
		// A class template's parameter in its member template: C++ refuses this where the class is instantiated.
		if (const std::string* bound = kind() == TokenKind::Identifier && lookahead().kind == TokenKind::ColonColon
				? blockName(std::string(current().text)) : nullptr;
			_signatureOnly && bound && bound->rfind("<template ", 0) == 0 && !atDependentQualifiedName()) {
			throw CompileError("\"" + std::string(current().text) + "::...\" names a type here only with \"typename\" before it");
		}
		Type type = parseType(true, false);
		if (at(TokenKind::RParen)) {
			advance();
			return type;
		}
	}
	_position = open;
	return std::nullopt;
}

// sizeof(type) is the type's size under Metal's layout, folded here to a ulong literal so every
// later stage sees a constant. A bare type name and a parenthesised expression both start with
// "(", so a type is taken only where one can begin and ")" follows it.
ExpressionPtr Parser::parseSizeof() {
	const size_t startLine = line();
	const bool wantsAlignment = current().text != "sizeof";
	const auto measureType = [&](const Type& type) {
		requireSizeGiven(type, _unit);
		return wantsAlignment ? alignofType(type, _unit) : sizeofType(type, _unit);
	};
	advance();

	// "sizeof (T){...}" is sizeof of the compound literal, not sizeof(T) and a brace.
	if (at(TokenKind::LParen) && !atCompoundLiteral()) {
		if (const std::optional<Type> parsed = tryParseParenthesizedTypeId()) {
			const Type& type = *parsed;
			if (_structBody && _structBody->name == type.namedType && !type.isPointer) {
				throw CompileError("sizeof of the struct \"" + type.namedType + "\" inside its own body, "
					"where it is incomplete");
			}
			auto expression = std::make_unique<Expression>();
			expression->kind = ExpressionKind::IntLiteral;
			expression->line = startLine;
			expression->intKind = ScalarKind::ULong;
			expression->isSizeof = true;
			if (isDeductionMarker(type) && !type.isPointer && _inEnableIf) {
				// An enable_if condition read before T is deduced: the read with T decides.
				_dependentCondition = true;
				expression->intValue = 1;
				return expression;
			}
			expression->intValue = measureType(type);
			return expression;
		}
	}

	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Sizeof;
	expression->line = startLine;
	const NestingScope scope(*this);
	expression->left = parseUnary();
	// "T::b" and "T::b[i]", a member named without an object, is sized and aligned by its declaration.
	{
		const Expression* base = expression->left.get();
		size_t elements = 0;
		for (; base->kind == ExpressionKind::Index && !base->isDereference; base = base->left.get()) {
			++elements;
		}
		const size_t scope = base->kind == ExpressionKind::Identifier ? base->name.rfind("::") : std::string::npos;
		const StructDecl* owner = scope == std::string::npos || scope == 0 ? nullptr
			: _unit.findStruct(base->name.substr(0, scope));
		const StructField* field = nullptr;
		for (size_t i = 0; owner && i < owner->fields.size(); ++i) {
			field = owner->fields[i].name == base->name.substr(scope + 2) ? &owner->fields[i] : field;
		}
		Type type;
		bool typed = field != nullptr;
		if (field) {
			type = field->type;
			for (size_t i = 0; i < elements && typed; ++i) {
				typed = type.arrayLength.has_value();
				if (typed) {
					type.dropOuterDimension();
				}
			}
		}
		if (typed) {
			expression->kind = ExpressionKind::IntLiteral;
			expression->intKind = ScalarKind::ULong;
			expression->isSizeof = true;
			expression->intValue = measureType(type);
			if (wantsAlignment && elements == 0) {
				expression->intValue = fieldAlignment(*owner, *field, static_cast<uint32_t>(expression->intValue));
			}
			expression->left.reset();
			return expression;
		}
	}
	// An enumerator, "S<T>::b" among them, is a constant here and has its enum's underlying type.
	const Expression& operand = *expression->left;
	// A negative enumerator is a negation that carries the enum's name; a minus written in the source does not.
	const Expression& constant = operand.kind == ExpressionKind::Unary && operand.unaryOperator == UnaryOperator::Negate
		&& !operand.enumName.empty() ? *operand.left : operand;
	const auto aligned = _enumAligned.find(constant.enumName);
	if (constant.kind == ExpressionKind::IntLiteral && !constant.enumName.empty()
		&& (aligned == _enumAligned.end() || !aligned->second)) {
		Type type;
		type.scalar = constant.intKind;
		expression->kind = ExpressionKind::IntLiteral;
		expression->intKind = ScalarKind::ULong;
		expression->isSizeof = true;
		expression->intValue = measureType(type);
		expression->left.reset();
		return expression;
	}
	// A declared name is sized here, where the scope that decides which declaration it finds is open.
	if (const std::optional<Type> declared = declaredObjectType(*expression->left)) {
		expression->kind = ExpressionKind::IntLiteral;
		expression->intKind = ScalarKind::ULong;
		expression->isSizeof = true;
		expression->intValue = measureType(*declared);
		if (wantsAlignment) {
			// An alignas or aligned on the variable is its alignment, whatever its type's is.
			if (const uint32_t declared = declaredObjectAlignment(*expression->left)) {
				expression->intValue = declared;
			}
		}
		expression->left.reset();
		return expression;
	}
	expression->isAlignof = wantsAlignment;
	measure(*expression);
	return expression;
}

ExpressionPtr Parser::parseUnary() {
	if (atKeyword("sizeof") || atKeyword("alignof") || atKeyword("__alignof") || atKeyword("__alignof__")) {
		return parseSizeof();
	}

	// "*this" is the object itself, which a member function holds by value.
	if (at(TokenKind::Star) && lookahead().kind == TokenKind::Identifier && lookahead().text == "this"
		&& isLocal("this")) {
		advance();
		return parseUnary();
	}

	// Only in prefix position: a '*' between two operands never gets here, because
	// parseMultiplicative consumes it after the left operand is complete.
	if (at(TokenKind::Star)) {
		auto dereference = std::make_unique<Expression>();
		dereference->kind = ExpressionKind::Index;
		dereference->isDereference = true;
		dereference->line = line();
		advance();

		const NestingScope scope(*this);
		auto operand = parseUnary();
		// *(p + n) and *(p - n) are the element p[n] reaches; sema checks that p is a pointer.
		if (operand->kind == ExpressionKind::Binary && operand->binaryOperator != BinaryOperator::Add
			&& operand->binaryOperator != BinaryOperator::Subtract) {
			throw CompileError("the operand of unary '*' is arithmetic that is not a pointer step; "
				"*(p + n) and *(p - n) are the forms that are lowered");
		}
		if (operand->isDereference) {
			throw CompileError("dereferencing a pointer to a pointer is not supported");
		}

		auto zero = std::make_unique<Expression>();
		zero->kind = ExpressionKind::IntLiteral;
		zero->line = dereference->line;

		dereference->left = std::move(operand);
		dereference->arguments.push_back(std::move(zero));
		measure(*dereference);
		return dereference;
	}

	if (at(TokenKind::Ampersand)) {
		// The address of an element is not a value mslc holds; the atomic_*_explicit
		// functions take one, and the emitter refuses it anywhere else.
		auto address = std::make_unique<Expression>();
		address->kind = ExpressionKind::Unary;
		address->unaryOperator = UnaryOperator::AddressOf;
		address->line = line();
		advance();
		const NestingScope scope(*this);
		address->left = parseUnary();
		measure(*address);
		return address;
	}

	if (at(TokenKind::Minus) || at(TokenKind::Plus) || at(TokenKind::Bang) || at(TokenKind::Tilde)
		|| at(TokenKind::Increment) || at(TokenKind::Decrement)) {
		auto expression = std::make_unique<Expression>();
		expression->kind = ExpressionKind::Unary;
		expression->line = line();

		switch (kind()) {
			case TokenKind::Minus: expression->unaryOperator = UnaryOperator::Negate; break;
			case TokenKind::Plus: expression->unaryOperator = UnaryOperator::Plus; break;
			case TokenKind::Bang: expression->unaryOperator = UnaryOperator::Not; break;
			case TokenKind::Tilde: expression->unaryOperator = UnaryOperator::BitNot; break;
			case TokenKind::Increment: expression->unaryOperator = UnaryOperator::PreIncrement; break;
			default: expression->unaryOperator = UnaryOperator::PreDecrement; break;
		}

		advance();
		const NestingScope scope(*this);
		expression->left = parseUnary();
		measure(*expression);
		return expression;
	}

	if (at(TokenKind::LParen) && !atCompoundLiteral()) {
		if (auto cast = parseCast()) {
			return cast;
		}
	}

	return parsePostfix();
}

// "(...) {" ahead: a parenthesis whose closing one is followed by a brace, which in an expression only a compound
// literal is.
bool Parser::atCompoundLiteral() const {
	if (!at(TokenKind::LParen)) {
		return false;
	}
	int depth = 0;
	for (size_t i = 0; lookahead(i).kind != TokenKind::EndOfFile; ++i) {
		depth += lookahead(i).kind == TokenKind::LParen ? 1 : lookahead(i).kind == TokenKind::RParen ? -1 : 0;
		if (depth == 0) {
			return lookahead(i + 1).kind == TokenKind::LBrace;
		}
	}
	return false;
}

// C's compound literal, "(T){...}", which Apple takes in C++ as a temporary of T: the braced list "T{...}" is. An
// array one, "(float[2]){1, 2}", is a value array, as array<float, 2>{1, 2} is.
ExpressionPtr Parser::parseCompoundLiteral() {
	const size_t atLine = line();
	std::optional<Type> type = tryParseParenthesizedTypeId();
	if (!type) {
		throw CompileError("expected a type in the parentheses before a braced list (a compound literal)");
	}
	if (type->addressSpace != AddressSpace::None || type->resource != ResourceKind::None || type->isAtomic) {
		throw CompileError("a compound literal of a pointer, a resource, an atomic or a type in an address space is not "
			"lowered");
	}
	type->isStdArray = type->arrayLength.has_value();
	type->isPatchControlPoint = false;
	ExpressionPtr list = parseInitializerList();
	list->constructType = *type;
	list->line = atLine;
	// Typed where it is written, unless the type is a template parameter's: sizeof and deduction read it.
	list->namesConcreteStruct = type->namedType.rfind("<template ", 0) != 0;
	return list;
}

// A nonconsuming null result lets a speculative C-style cast backtrack.
std::optional<Type> Parser::peekCastTargetName(size_t& nameTokens) {
	const std::string head(current().text);
	if (kind() == TokenKind::Identifier) {
		if (isTypeQualifier(head) || addressSpaceFor(head)) {
			throw CompileError("a cast to a qualified, pointer or reference type is not supported");
		}
		// A cast to void evaluates the operand and discards it; the empty type stands
		// for void, which is what a Type holds until something sets it.
		if (head == "void") {
			nameTokens = 1;
			return Type();
		}
	}

	QualifiedName spelled;
	if (!peekQualifiedName(spelled)) {
		return std::nullopt;
	}
	const std::string name = peekResolved(nameTokens);

	Type type;
	if (!resolveTypeName(name, type)) {
		if (!_unit.findStruct(name)) {
			return std::nullopt;
		}
		type.namedType = name;
	}

	return type;
}

// `(T)operand`, where T names a scalar, vector or matrix type, a typedef, an
// enum or a struct, is the functional cast T(operand). Returns null when the
// parenthesis opens an expression, which includes one that starts with a functional
// cast, "(int(x) * 2)": a type name followed by anything but ")" is not a C-style cast.
ExpressionPtr Parser::parseCast() {
	const Token& first = lookahead(1);
	if (first.kind != TokenKind::Identifier && first.kind != TokenKind::ColonColon) {
		return nullptr;
	}

	// "(unsigned int)x" and "(const unsigned char)x": a run of integer specifier
	// words, which only a type can begin. A qualifier may come first.
	{
		size_t skip = 1;
		while (lookahead(skip).kind == TokenKind::Identifier
			&& (lookahead(skip).text == "const" || lookahead(skip).text == "volatile")) {
			++skip;
		}
		if (lookahead(skip).kind == TokenKind::Identifier && isIntegerSpecifier(lookahead(skip).text)) {
			const size_t open = _position;
			advance();
			Type type;
			parseSpecifierRun(type);
			if (at(TokenKind::Star) || at(TokenKind::Ampersand) || at(TokenKind::Less)) {
				throw CompileError("a cast to a pointer, reference or template type is not supported");
			}
			// "(int(x) * 2)": the type name starts a functional cast inside a parenthesised
			// expression, not a C-style cast, so the parenthesis opens an expression.
			if (!at(TokenKind::RParen)) {
				_position = open;
				return nullptr;
			}
			expect(TokenKind::RParen, "to close a cast");
			auto expression = std::make_unique<Expression>();
			expression->kind = ExpressionKind::Construct;
			expression->line = line();
			expression->constructType = type;
			const NestingScope scope(*this);
			expression->arguments.push_back(parseUnary());
			measure(*expression);
			return expression;
		}
	}

	// "(device const T *)p": a qualifier or an address space only a type can begin.
	if (isTypeQualifier(first.text) || addressSpaceFor(first.text) || atCoherentQualifier(_position + 1)) {
		return parsePointerCast();
	}

	// Read the name, which may be namespace-qualified, from just past the '('.
	const size_t open = _position;
	++_position;
	// (vec<T, N>)x and (make_unsigned_t<T>)x; a parenthesis holding more than the type, "(vec<float, 4>(a).x)",
	// is an expression.
	if (size_t vecTokens = 0; atLibraryVec(vecTokens) || atTraitType(vecTokens)) {
		const size_t atLine = line();
		Type target;
		try {
			target = parseType(false, false);
		} catch (...) {
			_position = open;
			throw;
		}
		if (!at(TokenKind::RParen)) {
			_position = open;
			return nullptr;
		}
		advance();
		auto expression = std::make_unique<Expression>();
		expression->kind = ExpressionKind::Construct;
		expression->line = atLine;
		expression->constructType = target;
		const NestingScope scope(*this);
		expression->arguments.push_back(parseUnary());
		measure(*expression);
		return expression;
	}
	size_t nameTokens = 0;
	std::optional<Type> type;
	try {
		type = peekCastTargetName(nameTokens);
		// A variable or function of the name hides the struct or enum tag, so "(S) - 1" is
		// S minus one and not a cast ([basic.scope.hiding]); parseSizeof reads the same rule.
		if (type && (kind() == TokenKind::Identifier || at(TokenKind::ColonColon))) {
			size_t spelledTokens = 0;
			const std::string spelled = peekResolved(spelledTokens);
			Type probe;
			const bool localHidesStruct = kind() == TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon
				&& isLocal(spelled) && !resolveTypeName(spelled, probe);
			const bool memberHides = kind() == TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon
				&& memberHidesName(spelled);
			if (objectHidesTag(spelled) || memberHides || localHidesStruct) {
				type.reset();
			}
		}
	} catch (...) {
		_position = open;
		throw;
	}
	_position = open;
	if (!type) {
		return nullptr;
	}

	const Token& after = lookahead(1 + nameTokens);
	if (after.kind == TokenKind::Star || after.kind == TokenKind::Ampersand || after.kind == TokenKind::Less) {
		throw CompileError("a cast to a pointer, reference or template type is not supported");
	}
	if (after.kind != TokenKind::RParen) {
		return nullptr;
	}

	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Construct;
	expression->line = line();
	expression->constructType = *type;
	advance();
	for (size_t i = 0; i < nameTokens; ++i) {
		advance();
	}
	advance();
	const NestingScope scope(*this);
	expression->arguments.push_back(parseUnary());
	if (auto call = constructWithConstructor(*type, expression->arguments, expression->line)) {
		return call;
	}
	measure(*expression);
	return expression;
}

void Parser::checkPointerCastTarget(const Type& target) const {
	if (target.addressSpace != AddressSpace::Device && target.addressSpace != AddressSpace::Constant
		&& !(target.isAtomic && target.addressSpace == AddressSpace::Threadgroup)) {
		const std::string refusal = "a cast to a pointer is lowered in the device and constant address spaces only";
		if (!_refusedBody) {
			throw CompileError(refusal);
		}
		*_refusedBody = refusal;
	}
	if (target.arrayLength || target.isAuto || target.resource != ResourceKind::None
		|| (target.scalar == ScalarKind::Void && target.namedType.empty())) {
		throw CompileError("a cast to a qualified, pointer or reference type is not supported");
	}
}

// "reinterpret_cast<device T *>(operand)": between pointers, or from an integer, it is the C-style cast.
// Casts of values and to references stay refused.
ExpressionPtr Parser::parseReinterpretCast() {
	static const char* const kUnsupported = "reinterpret_cast is not supported except to a device or constant "
		"pointer; use static_cast or a functional cast for a value conversion";
	const size_t atLine = line();
	advance();
	expect(TokenKind::Less, "after reinterpret_cast");
	const Type target = parseType(false, false);
	if (!target.isPointer) {
		throw CompileError(kUnsupported);
	}
	checkPointerCastTarget(target);
	expect(TokenKind::Greater, "to close the type of reinterpret_cast");
	expect(TokenKind::LParen, "before the operand of reinterpret_cast");
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Construct;
	expression->line = atLine;
	expression->constructType = target;
	expression->isPointerCast = true;
	const NestingScope scope(*this);
	expression->arguments.push_back(parseAssignment());
	expect(TokenKind::RParen, "to close the operand of reinterpret_cast");
	measure(*expression);
	return expression;
}

// "(device const T *)operand": a C-style cast to a device or constant pointer. Any other
// qualified type, a thread or threadgroup pointer, a reference and a pointer to void or
// to an array stay refused. The cast is a Construct whose type is the pointer; sema lowers it
// only where a pointer expression is taken, and refuses it as a value.
ExpressionPtr Parser::parsePointerCast() {
	static const char* const kUnsupported = "a cast to a qualified, pointer or reference type is not supported";
	const size_t open = _position;
	const size_t atLine = line();
	advance();
	Type target;
	try {
		target = parseType(false, false);
	} catch (...) {
		_position = open;
		throw;
	}
	if (!at(TokenKind::RParen) || !target.isPointer) {
		throw CompileError(kUnsupported);
	}
	checkPointerCastTarget(target);
	advance();
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Construct;
	expression->line = atLine;
	expression->constructType = target;
	expression->isPointerCast = true;
	const NestingScope scope(*this);
	expression->arguments.push_back(parseUnary());
	measure(*expression);
	return expression;
}

// Unlike a C-style cast, a named cast cannot backtrack into an expression.
ExpressionPtr Parser::parseNamedCast() {
	auto expression = std::make_unique<Expression>();
	expression->kind = ExpressionKind::Construct;
	expression->line = line();
	expression->convertsOnly = true;

	advance();
	advance();

	Type type;
	while (kind() == TokenKind::Identifier
		&& (current().text == "const" || current().text == "volatile")) {
		advance();
	}
	if (kind() == TokenKind::Identifier && isIntegerSpecifier(current().text)) {
		parseSpecifierRun(type);
	} else if (size_t vecTokens = 0; atLibraryVec(vecTokens)) {
		type = parseType(false, false);
	} else {
		size_t nameTokens = 0;
		auto target = peekCastTargetName(nameTokens);
		if (!target) {
			if (nameTokens > 0 && lookahead(nameTokens).kind == TokenKind::Less) {
				throw CompileError("a cast to a pointer, reference or template type is not supported");
			}
			throw CompileError("expected a type name in \"static_cast<\", found \""
				+ std::string(current().text) + "\"");
		}
		type = *target;
		for (size_t i = 0; i < nameTokens; ++i) {
			advance();
		}
	}

	if (at(TokenKind::Star) || at(TokenKind::Ampersand) || at(TokenKind::Less)) {
		throw CompileError("a cast to a pointer, reference or template type is not supported");
	}
	expect(TokenKind::Greater, "to close the type of a static_cast");
	expect(TokenKind::LParen, "for the operand of a static_cast");
	{
		const NestingScope scope(*this);
		expression->arguments.push_back(parseExpression());
	}
	expect(TokenKind::RParen, "to close a static_cast");
	if (auto call = constructWithConstructor(type, expression->arguments, expression->line)) {
		return call;
	}
	expression->constructType = type;
	measure(*expression);
	return expression;
}

// Apple honours an alignas up to 2^28 bytes, accepts 2^29 to 2^32 and gives it no effect (the object keeps its own
// alignment), and refuses anything larger. The result is the alignment to apply: 0 for an ignored value.
static uint32_t alignasValue(uint64_t requested) {
	if ((requested & (requested - 1)) != 0) {
		throw CompileError("requested alignment is not a power of 2");
	}
	if (requested > (uint64_t(1) << 32)) {
		throw CompileError("requested alignment must be 4294967296 bytes or smaller");
	}
	return requested > (uint64_t(1) << 28) ? 0 : static_cast<uint32_t>(requested);
}

// "(constant-expression)" after alignas or aligned: the alignment to apply, 0 for a value Apple ignores.
uint32_t Parser::parseAlignmentOperand(const std::string& attribute) {
	expect(TokenKind::LParen, ("after " + attribute).c_str());
	const ExpressionPtr operand = parseAssignment();
	int64_t folded = 0;
	if (operand->kind == ExpressionKind::IntLiteral) {
		folded = static_cast<int64_t>(operand->intValue);
	} else {
		try {
			folded = evaluateConstant(*operand, false);
		} catch (const CompileError& error) {
			throw CompileError(attribute + " needs a constant integer argument (" + error.what() + ")");
		}
	}
	// Apple reads a negative int as its unsigned 32-bit pattern, so INT_MIN (1 << 31) is 2^31, which it ignores,
	// and every other negative value is no power of 2.
	if (folded == INT_MIN && constantKind(*operand) == ScalarKind::Int) {
		folded = int64_t(1) << 31;
	}
	if (folded < 0) {
		throw CompileError("requested alignment is not a power of 2");
	}
	if (folded == 0 && attribute == "aligned") {
		throw CompileError("requested alignment is not a power of 2");
	}
	const uint32_t value = alignasValue(static_cast<uint64_t>(folded));
	expect(TokenKind::RParen, ("to close " + attribute).c_str());
	return value;
}

// "alignas(constant-expression)" or "alignas(type-id)", one or several: the greatest alignment asked for. An
// operand of 0, or one Apple ignores for being above 2^28, has no effect but still counts as given, so a place
// that takes no alignas refuses it too.
std::optional<uint32_t> Parser::parseAlignasList() {
	std::optional<uint32_t> result;
	while (atKeyword("alignas") && lookahead().kind == TokenKind::LParen) {
		advance();
		uint64_t value = 0;
		if (const std::optional<Type> type = tryParseParenthesizedTypeId()) {
			if ((!type->isPointer && type->scalar == ScalarKind::Void && type->namedType.empty()
				&& type->resource == ResourceKind::None) || (!type->isPointer && _structBody && _structBody->name == type->namedType)
				|| (!type->isPointer && _forwardStructs.count(type->namedType) && !_unit.findStruct(type->namedType))) {
				throw CompileError("alignas of the incomplete type \"" + typeName(*type) + "\"");
			}
			requireSizeGiven(*type, _unit);
			value = alignofType(*type, _unit);
		} else {
			if (lookahead().kind == TokenKind::Identifier && lookahead(2).kind == TokenKind::RParen
				&& _pendingTypedefs.count(qualify(std::string(lookahead().text)))) {
				throw CompileError("alignas of the incomplete type \"" + std::string(lookahead().text) + "\"");
			}
			value = parseAlignmentOperand("alignas");
		}
		result = std::max(result.value_or(0), static_cast<uint32_t>(value));
	}
	return result;
}

size_t Parser::alignasTokensAhead(size_t offset) const {
	size_t length = 0;
	for (;;) {
		if (lookahead(offset + length).kind == TokenKind::LBracket) {
			const size_t list = attributeTokensAhead(offset + length);
			if (list == 0) {
				break;
			}
			length += list;
			continue;
		}
		if (!(lookahead(offset + length).kind == TokenKind::Identifier
			&& (lookahead(offset + length).text == "alignas" || lookahead(offset + length).text == "__attribute__")
			&& lookahead(offset + length + 1).kind == TokenKind::LParen)) {
			break;
		}
		int depth = 0;
		size_t i = length + 1;
		for (; lookahead(offset + i).kind != TokenKind::EndOfFile; ++i) {
			const TokenKind token = lookahead(offset + i).kind;
			depth += token == TokenKind::LParen ? 1 : token == TokenKind::RParen ? -1 : 0;
			if (depth == 0) {
				break;
			}
		}
		if (lookahead(offset + i).kind == TokenKind::EndOfFile) {
			throw CompileError("expected ) to close " + std::string(lookahead(offset + length).text) + ", found end of file");
		}
		length = i + 1;
	}
	return length;
}

void Parser::checkMinimumAlignment(uint32_t requested, uint64_t natural, const std::string& what) const {
	if (requested != 0 && requested < natural) {
		throw CompileError("alignas(" + std::to_string(requested) + ") on " + what + " is less than its natural "
			"alignment, " + std::to_string(natural));
	}
}

// Apple gives a typedef or an enum the alignment its aligned asks for even below the type's own, and then lays a
// member of it out at an offset that is not a multiple of its size, which a SPIR-V buffer layout cannot express.
void Parser::checkTypeAligned(uint32_t aligned, Type target, const std::string& what) const {
	target.aligned = 0;
	const uint64_t natural = alignofType(target, _unit);
	if (aligned < natural) {
		throw CompileError("aligned(" + std::to_string(aligned) + ") on " + what + " is below the alignment of its type, "
			+ std::to_string(natural) + ", and a member of it would sit at an offset a SPIR-V buffer layout cannot express");
	}
}

// A reference is a pointer to the variable's own alignment, and Apple holds its alignas to a pointer's 8. A type
// not known yet (auto) is checked where it is, by sema.
void Parser::parseVariableAlignment(VariableDeclaration& declaration, std::optional<uint32_t> leading,
	uint32_t leadingAligned) {
	// A Metal attribute follows the name of a file-scope constant only.
	skipStandardAttributes(AttributeTarget::Declaration, _blocks.empty());
	const size_t from = _position;
	const StructHead trailing = parseAlignmentSpecifiers();
	declaration.alignment = std::max(leading.value_or(0), trailing.requested.value_or(0));
	declaration.gnuAligned = std::max(leadingAligned, trailing.aligned);
	// Apple: "expected ';' at end of declaration". An alignas may stand before the length, an attribute may not.
	if (_position != from && !trailing.requested && at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket) {
		throw CompileError("the array length of \"" + declaration.name + "\" goes before its __attribute__, as in "
			"float a[3] __attribute__((aligned(16)))");
	}
}

void Parser::checkVariableAlignment(const VariableDeclaration& declaration) {
	const Type& type = declaration.type;
	if (!declaration.alignment || type.isAuto || isDeductionMarker(type)) {
		return;
	}
	checkMinimumAlignment(declaration.alignment, declaration.isReference ? 8 : alignofType(type, _unit),
		"the variable \"" + declaration.name + "\"");
}

} // namespace mslc
