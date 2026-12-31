#include "parser/internal.h"

namespace mslc {

void Parser::parseTrailingReturnType(FunctionDecl& decl, const std::string& quoted, bool allowStdArray,
	bool checkLowered) {
	if (!at(TokenKind::Arrow)) {
		return;
	}
	if (!decl.returnType.isAuto) {
		throw CompileError(quoted + " has a trailing return type, which needs \"auto\" before its name");
	}
	advance();
	if (atKeyword("decltype")) {
		advance();
		expect(TokenKind::LParen, "after decltype");
		if (at(TokenKind::LParen)) {
			throw CompileError(quoted + " returns decltype((...)), which is a reference; that is not lowered");
		}
		decl.decltypeReturn = std::shared_ptr<const Expression>(parseExpression());
		expect(TokenKind::RParen, "to close decltype");
		return;
	}
	decl.returnType = parseType(true);
	if (at(TokenKind::Ampersand) || at(TokenKind::AndAnd)) {
		throw CompileError(quoted + " has a reference as its trailing return type, which is not lowered");
	}
	if (checkLowered) {
		rejectUnloweredReturn(decl.returnType, quoted, allowStdArray);
	}
}

void Parser::addCapture(LambdaFrame& frame, const std::string& name, bool byReference, ExpressionPtr value) {
	LambdaCapture capture;
	capture.name = name;
	capture.byReference = byReference;
	if (value->kind == ExpressionKind::Identifier) {
		capture.declared = declaredObjectType(*value);
		// A name an outer lambda captured has the type it had there: a pointer is told from a value by it.
		size_t block = _blocks.size();
		while (block > 0 && !_blocks[block - 1].names.count(value->name)) {
			--block;
		}
		for (const LambdaFrame* outer = frame.outer; outer && block > 0; outer = outer->outer) {
			for (const LambdaCapture& earlier: outer->info->captures) {
				if (outer->base == block - 1 && earlier.name == value->name) {
					capture.declared = earlier.declared;
				}
			}
		}
	}
	measure(*value);
	frame.values.push_back({ name, std::move(value) });
	frame.info->captures.push_back(std::move(capture));
}

ExpressionPtr Parser::useInLambda(const std::string& name) {
	LambdaFrame& frame = *_lambdaFrame;
	if (name == "this") {
		throw CompileError("a lambda that captures this is not lowered");
	}
	size_t found = _blocks.size();
	while (found > 0 && !_blocks[found - 1].names.count(name)) {
		--found;
	}
	if (found == 0) {
		if ((_lambdaMemberFields && _lambdaMemberFields->count(name)) || _lambdaMemberFunctions.count(name)) {
			throw CompileError("a lambda that captures this is not lowered (it uses the member \"" + name + "\")");
		}
		return nullptr;
	}
	--found;
	// Its own names and captures, or what a using declaration names (a local has an empty value).
	if (found >= frame.base || !_blocks[found].names.at(name).empty()) {
		return nullptr;
	}
	// A constant is used without capturing it ([expr.prim.lambda.capture]/8).
	if (const auto constant = _blocks[found].constants.find(name); constant != _blocks[found].constants.end()) {
		auto literal = std::make_unique<Expression>();
		literal->line = line();
		literal->kind = ExpressionKind::IntLiteral;
		const int64_t value = constant->second.value;
		if (constant->second.kind == ScalarKind::Bool) {
			literal->kind = ExpressionKind::BoolLiteral;
			literal->boolValue = value != 0;
			return literal;
		}
		literal->intKind = constant->second.kind;
		literal->intValue = static_cast<uint64_t>(value < 0 ? -value : value);
		if (value >= 0) {
			return literal;
		}
		auto negated = std::make_unique<Expression>();
		negated->kind = ExpressionKind::Unary;
		negated->line = literal->line;
		negated->unaryOperator = UnaryOperator::Negate;
		negated->left = std::move(literal);
		measure(*negated);
		return negated;
	}
	if (!frame.byDefault) {
		throw CompileError("a lambda uses \"" + name + "\" of the enclosing function without capturing it");
	}
	// A lambda around this one has to have the name first.
	if (frame.outer) {
		_lambdaFrame = frame.outer;
		useInLambda(name);
		_lambdaFrame = &frame;
	}
	addCapture(frame, name, frame.byDefault == '&', makeIdentifier(name, line()));
	_blocks[frame.base].names.emplace(name, "");
	return nullptr;
}

// A generic lambda's operator() is a member function template of its closure: one invented type parameter for
// each "auto" ([dcl.fct]/18), its body read per instance in the scope the lambda is written in. Here the body is
// only scanned, for what a capture default captures.
FunctionTemplate Parser::readGenericLambda(const LambdaFrame& frame, const std::string& closure) {
	FunctionTemplate declaration;
	declaration.name = closure + "::operator()";
	declaration.memberOf = closure;
	declaration.signature = "a generic lambda";
	declaration.hasBody = true;
	declaration.line = line();
	const auto spellings = std::make_shared<std::deque<std::string>>();
	declaration.spellings = spellings;
	const auto synthesize = [&](TokenKind kind, std::string_view text) {
		Token token = current();
		token.kind = kind;
		token.text = text;
		declaration.tokens.push_back(token);
	};
	synthesize(TokenKind::Identifier, "auto");
	synthesize(TokenKind::Identifier, "operator()");
	synthesize(TokenKind::LParen, "(");

	// The parameters, each "auto" replaced by its type parameter's name.
	std::set<std::string> parameterNames;
	std::string last;
	bool named = false;
	int angles = 0;
	bool isAuto = false;
	bool spaced = false;
	for (int depth = 0; !at(TokenKind::EndOfFile) && !(at(TokenKind::RParen) && depth == 0); advance()) {
		depth += at(TokenKind::LParen) ? 1 : at(TokenKind::RParen) ? -1 : 0;
		// Angles only say which commas separate parameters; a "<" in a default is no bracket, so they end nothing.
		angles += at(TokenKind::Less) ? 1 : at(TokenKind::Greater) ? -1 : at(TokenKind::ShiftRight) ? -2 : 0;
		declaration.tokens.push_back(current());
		spaced = spaced || atKeyword("thread") || atKeyword("device") || atKeyword("constant")
			|| atKeyword("threadgroup") || atKeyword("threadgroup_imageblock");
		if (isAuto && !spaced && !named && (at(TokenKind::Ampersand) || at(TokenKind::AndAnd))) {
			throw CompileError("reference type must have explicit address space qualifier");
		}
		if (atKeyword("auto")) {
			isAuto = true;
			TemplateParameter parameter;
			spellings->push_back("auto:" + std::to_string(declaration.parameters.size() + 1));
			parameter.name = spellings->back();
			declaration.tokens.back().text = spellings->back();
			declaration.parameters.push_back(std::move(parameter));
		}
		// The name is the last identifier before the ",", "=" or "[" that ends the declarator.
		if (depth == 0 && angles <= 0 && (at(TokenKind::Comma) || at(TokenKind::Assign) || at(TokenKind::LBracket))) {
			if (!named) {
				parameterNames.insert(last);
			}
			named = !at(TokenKind::Comma);
			if (at(TokenKind::Comma)) {
				isAuto = spaced = false;
			}
		} else if (kind() == TokenKind::Identifier) {
			last = std::string(current().text);
		}
	}
	if (!named) {
		parameterNames.insert(last);
	}
	declaration.tokens.push_back(current());
	expect(TokenKind::RParen, "to close a lambda's parameters");
	for (const LambdaCapture& capture: frame.info->captures) {
		if (parameterNames.count(capture.name)) {
			throw CompileError("\"" + capture.name + "\" is both a capture and a parameter of a lambda");
		}
	}

	if (atKeyword("mutable")) {
		advance();
		frame.info->isMutable = true;
	} else {
		synthesize(TokenKind::Identifier, "const");
	}
	if (atKeyword("constexpr") || atKeyword("noexcept")) {
		throw CompileError("a lambda declared " + std::string(current().text) + " is not lowered yet");
	}
	// A trailing return type, then the body to its closing brace.
	for (int parentheses = 0; !at(TokenKind::EndOfFile) && !(at(TokenKind::LBrace) && parentheses == 0); advance()) {
		parentheses += at(TokenKind::LParen) ? 1 : at(TokenKind::RParen) ? -1 : 0;
		declaration.tokens.push_back(current());
	}
	TokenKind before = TokenKind::EndOfFile;
	for (int braces = 0; !at(TokenKind::EndOfFile);) {
		braces += at(TokenKind::LBrace) ? 1 : at(TokenKind::RBrace) ? -1 : 0;
		declaration.tokens.push_back(current());
		const TokenKind here = kind();
		if (here == TokenKind::Identifier && before != TokenKind::Dot && before != TokenKind::Arrow
			&& before != TokenKind::ColonColon && lookahead().kind != TokenKind::ColonColon) {
			const std::string used(current().text);
			// Only what is captured: the instance's reader, which knows the body's own locals, refuses a member
			// and a local that is not captured.
			if (!parameterNames.count(used) && (used == "this" || (frame.byDefault && blockName(used)))) {
				useInLambda(used);
			}
		}
		before = here;
		advance();
		if (braces == 0) {
			break;
		}
	}
	synthesize(TokenKind::EndOfFile, "");
	if (_lambdaMemberFields) {
		declaration.memberFields = *_lambdaMemberFields;
		declaration.memberFunctions = _lambdaMemberFunctions;
	}
	return declaration;
}

// [expr.prim.lambda] as the struct C++ describes: an instance of a type of its own whose operator() is the body.
// The type's name has a space and parentheses, so no source can spell it and every diagnostic says "lambda".
ExpressionPtr Parser::parseLambda() {
	const size_t atLine = line();
	// A frozen parser that reads no instance reads a template's default argument, whose structs go nowhere.
	if (_frozenClasses && !_inInstance) {
		throw CompileError("a lambda in a template's default argument is not lowered");
	}
	// An instance hands its body's closures to the emitter, and no others.
	if (_inInstance && !_inInstanceBody) {
		throw CompileError("a lambda in a function template outside its body (a parameter's default argument or "
			"a constructor's initialiser list) is not lowered");
	}
	if (_blocks.empty()) {
		throw CompileError("a lambda outside a function body is not lowered");
	}
	if (_position >= 2 && _tokens[_position - 1].kind == TokenKind::Plus) {
		const Token& before = _tokens[_position - 2];
		if (before.kind == TokenKind::Assign || before.kind == TokenKind::LParen || before.kind == TokenKind::Comma
			|| before.text == "return") {
			throw CompileError("converting a lambda to a function pointer is not lowered");
		}
	}

	const auto info = std::make_shared<LambdaInfo>();
	LambdaFrame frame;
	frame.info = info.get();
	frame.outer = _lambdaFrame;

	// The captures are read where the lambda is written.
	expect(TokenKind::LBracket, "to open a lambda's captures");
	if ((at(TokenKind::Assign) || at(TokenKind::Ampersand))
		&& (lookahead().kind == TokenKind::Comma || lookahead().kind == TokenKind::RBracket)) {
		frame.byDefault = at(TokenKind::Assign) ? '=' : '&';
		advance();
		match(TokenKind::Comma);
	}
	while (!match(TokenKind::RBracket)) {
		if (at(TokenKind::Star) || atKeyword("this")) {
			throw CompileError("a lambda that captures this is not lowered");
		}
		const bool byReference = match(TokenKind::Ampersand);
		if (kind() != TokenKind::Identifier) {
			throw CompileError("expected a name to capture, found " + std::string(tokenKindName(kind())));
		}
		const std::string captured(advance().text);
		// [expr.prim.lambda.capture]/2: beside a capture-default only what differs from it is named.
		if (frame.byDefault && !at(TokenKind::Assign) && byReference == (frame.byDefault == '&')) {
			throw CompileError("a lambda captures \"" + captured + "\" as its capture default \""
				+ std::string(1, frame.byDefault) + "\" already does");
		}
		for (const LambdaCapture& earlier: info->captures) {
			if (earlier.name == captured) {
				throw CompileError("a lambda captures \"" + captured + "\" twice");
			}
		}
		if (match(TokenKind::Assign)) {
			if (byReference) {
				throw CompileError("a lambda's init-capture by reference (\"&" + captured + " = ...\") is not lowered");
			}
			addCapture(frame, captured, false, parseAssignment());
			info->captures.back().isInit = true;
		} else {
			if (!isLocal(captured)) {
				throw CompileError("a lambda captures \"" + captured + "\", which is not a local variable or "
					"parameter here");
			}
			ExpressionPtr value = _lambdaFrame ? useInLambda(captured) : nullptr;
			addCapture(frame, captured, byReference, value ? std::move(value) : makeIdentifier(captured, atLine));
		}
		if (!match(TokenKind::Comma)) {
			expect(TokenKind::RBracket, "to close a lambda's captures");
			break;
		}
	}

	const std::string name = "(lambda " + std::to_string(++_lambdaCount) + _lambdaTag + ")";
	const std::string quoted = "a lambda";

	FunctionDecl call;
	call.name = name + "::operator()";
	call.line = atLine;
	call.order = _bodyOrder;
	call.globalsBefore = _inInstance ? _instanceGlobals : _unit.globals.size();
	call.isLocal = true;
	call.returnType.isAuto = true;
	Parameter object;
	object.type.namedType = name;
	object.type.isConst = true;
	object.type.addressSpace = AddressSpace::Thread;
	object.name = "this";
	call.parameters.push_back(std::move(object));

	// The body has no enclosing switch, declaration or member function.
	const std::map<std::string, Type>* outerFields = _memberFields;
	const std::map<std::string, bool> outerFunctions = _memberFunctions;
	const std::map<std::string, Type>* outerLambdaFields = _lambdaMemberFields;
	const std::map<std::string, bool> outerLambdaFunctions = _lambdaMemberFunctions;
	const int outerSwitchDepth = _switchDepth;
	std::vector<StatementPtr> outerTail = std::move(_declaratorTail);
	_declaratorTail.clear();
	bool generic = false;
	FunctionTemplate genericCall;
	std::vector<BlockScope> enclosing;
	{
		const LocalScope captures(*this);
		frame.base = _blocks.size() - 1;
		for (const LambdaCapture& capture: info->captures) {
			_blocks.back().names.emplace(capture.name, "");
		}
		const LocalScope parameters(*this);
		_lambdaFrame = &frame;
		if (_memberFields) {
			_lambdaMemberFields = _memberFields;
			_lambdaMemberFunctions = _memberFunctions;
		}
		_memberFields = nullptr;
		_memberFunctions.clear();
		_switchDepth = 0;
		if (match(TokenKind::LParen)) {
			for (size_t i = 0, depth = 0; lookahead(i).kind != TokenKind::EndOfFile; ++i) {
				const TokenKind token = lookahead(i).kind;
				if (token == TokenKind::RParen && depth == 0) {
					break;
				}
				depth += token == TokenKind::LParen ? 1 : token == TokenKind::RParen ? -1 : 0;
				generic = generic || lookahead(i).text == "auto";
			}
			if (generic) {
				genericCall = readGenericLambda(frame, name);
				enclosing = _blocks;
				enclosing.pop_back();
			} else {
				parseHelperParameters(call, quoted);
			}
		}
		for (size_t i = 1; i < call.parameters.size(); ++i) {
			if (_blocks[frame.base].names.count(call.parameters[i].name)) {
				throw CompileError("\"" + call.parameters[i].name + "\" is both a capture and a parameter of a lambda");
			}
		}
		if (!generic && atKeyword("mutable")) {
			advance();
			info->isMutable = true;
			call.parameters[0].type.isConst = false;
			call.parameters[0].isReference = true;
		}
		if (atKeyword("constexpr") || atKeyword("noexcept")) {
			throw CompileError(quoted + " declared " + std::string(current().text) + " is not lowered yet");
		}
		if (!generic) {
			parseTrailingReturnType(call, quoted, false);
			std::string* const enclosing = std::exchange(_refusedBody, nullptr);
			call.body = parseCompoundStatement(true);
			_refusedBody = enclosing;
		}
	}
	// An exception skips this and ends the parse, except where a caller backtracks over a type, which
	// reads no lambda.
	_lambdaFrame = frame.outer;
	_memberFields = outerFields;
	_memberFunctions = outerFunctions;
	_lambdaMemberFields = outerLambdaFields;
	_lambdaMemberFunctions = outerLambdaFunctions;
	_switchDepth = outerSwitchDepth;
	_declaratorTail = std::move(outerTail);

	StructDecl closure;
	closure.name = name;
	closure.lambda = info;
	_unit.structs.push_back(std::move(closure));
	if (generic) {
		genericCall.line = atLine;
		genericCall.order = genericCall.bodyOrder = _bodyOrder;
		genericCall.globalsBefore = call.globalsBefore;
		genericCall.lambda = info;
		genericCall.lambdaBlocks = std::make_shared<const std::vector<BlockScope>>(std::move(enclosing));
		genericCall.names = captureNames();
		genericCall.members = _structMembers;
		// A class template instance its body asks for is made where this parser's own would be: a function
		// template's end, or else the first place its arguments are declared, ahead of the lambda.
		genericCall.endAt = _frozenAt;
		if (_definedNames) {
			genericCall.lambdaDefinedNames = std::make_shared<const std::set<std::string>>(*_definedNames);
		}
		_unit.templates.push_back(std::move(genericCall));
	} else {
		_unit.helpers.push_back(std::move(call));
	}

	auto value = std::make_unique<Expression>();
	value->kind = ExpressionKind::InitList;
	value->line = atLine;
	value->constructType = Type();
	value->constructType->namedType = name;
	value->namesConcreteStruct = true;
	value->elements = std::move(frame.values);
	measure(*value);
	return value;
}

} // namespace mslc
