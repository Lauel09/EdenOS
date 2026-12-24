#include "parser/internal.h"

namespace mslc {

std::string Parser::parseEnumDeclaration(bool& hadBody, const std::string& scope) {
	const auto declared = [&](const std::string& name) { return scope.empty() ? qualify(name) : scope + "::" + name; };
	const size_t keyword = _position;
	expectKeyword("enum", "to start an enum");

	const bool scoped = atKeyword("class") || atKeyword("struct");
	if (scoped) {
		advance();
	}
	skipStandardAttributes(AttributeTarget::FunctionOrType);
	if (atKeyword("alignas") && lookahead().kind == TokenKind::LParen) {
		throw CompileError("alignas cannot be applied to an enumeration");
	}
	// Unlike alignas, __attribute__((aligned(N))) is accepted, here and after the closing brace.
	uint32_t aligned = parseGnuAlignedList();

	std::string tag;
	if (kind() == TokenKind::Identifier) {
		tag = std::string(advance().text);
	}
	if (scoped && tag.empty()) {
		throw CompileError("a scoped enum needs a name");
	}

	// A scoped enum is an int unless it names an integer type; an unscoped one has a type of its own only when
	// it names one.
	ScalarKind fixedUnderlying = ScalarKind::Int;
	const bool fixed = scoped || at(TokenKind::Colon);
	if (at(TokenKind::Colon)) {
		// (Nothing tells one anonymous enum from another, or from one without a fixed type.)
		if (tag.empty()) {
			throw CompileError("an anonymous enum with a fixed underlying type is not supported");
		}
		advance();
		Type fixed;
		int64_t low = 0;
		int64_t high = 0;
		if (kind() != TokenKind::Identifier || !isTypeName(current().text, fixed) || !fixed.isScalar()
			|| fixed.isPointer || !integerRange(fixed.scalar, low, high)) {
			throw CompileError("the underlying type of an enum has to be an integer type");
		}
		advance();
		fixedUnderlying = fixed.scalar;
	}

	hadBody = at(TokenKind::LBrace);
	if (fixed && !hadBody) {
		throw CompileError(std::string(scoped ? "a scoped enum" : "an enum with a fixed underlying type")
			+ " without a body is not supported");
	}
	if (!tag.empty()) {
		QualifiedName spelled;
		spelled.parts = {tag};
		tag = hadBody ? declared(tag) : resolveName(spelled);
	}
	if (!hadBody) {
		if (aligned) {
			throw CompileError("aligned on an enum without enumerators is not lowered; write it on the definition");
		}
		return tag;
	}

	advance();
	if (!tag.empty()) {
		declareName(tag, "enum");
		_enumTypes[tag] = tag;
		_enumUnderlying[tag] = fixedUnderlying;
		if (scoped) {
			_unit.scopedEnums.insert(tag);
		} else if (fixed) {
			_unit.fixedEnums.insert(tag);
		}
	}

	// Each enumerator is the previous one plus one unless it says otherwise, and
	// the first is zero. They are kept as 64-bit values and held to what an int or
	// an unsigned int holds, so a value that wrapped could never be mistaken for a
	// small one. An unfixed enum is an int unless a value passes INT_MAX, and then
	// every enumerator of it is an unsigned int, the small ones too (Apple:
	// "kSmall - 4 > 0" is true beside a 0xffffffff).
	int64_t next = 0;
	// Until the closing brace an enumerator has the type of its initializer, or the previous enumerator's
	// when it has none ([dcl.enum]/5), so one given an unsigned value is unsigned in the initializers after it.
	ScalarKind nextKind = fixedUnderlying;
	int64_t lowest = 0;
	int64_t highest = 0;
	std::vector<std::string> names;
	const std::string owner = tag.empty() ? declared(kUnnamedEnum + std::to_string(keyword) + ">") : tag;
	while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile)) {
		if (kind() != TokenKind::Identifier) {
			throw CompileError("expected an enumerator name, found " + std::string(tokenKindName(kind())));
		}

		const std::string name = scoped ? tag + "::" + std::string(advance().text)
			: declared(std::string(advance().text));
		skipStandardAttributes(AttributeTarget::Declaration);
		int64_t value = next;
		ScalarKind kind = nextKind;
		if (match(TokenKind::Assign)) {
			const ExpressionPtr initializer = parseAssignment();
			value = evaluateConstant(*initializer, false);
			kind = fixed ? fixedUnderlying
				: containsUnsigned(*initializer) ? ScalarKind::UInt : ScalarKind::Int;
		}
		if (fixed) {
			int64_t low = 0;
			int64_t high = 0;
			integerRange(fixedUnderlying, low, high);
			if (value < low || value > high) {
				throw CompileError("the enumerator \"" + name + "\" has the value " + std::to_string(value)
					+ ", which cannot be narrowed to the underlying type " + scalarKindName(fixedUnderlying));
			}
		}
		if (value > UINT_MAX || value < INT_MIN) {
			throw CompileError("the enumerator \"" + name + "\" does not fit in an int or an unsigned int");
		}

		declareName(name, "enum constant");
		_enumConstants[name] = {value, kind, owner};
		names.push_back(name);
		lowest = std::min(lowest, value);
		highest = std::max(highest, value);
		next = value + 1;
		nextKind = kind;

		if (!match(TokenKind::Comma)) {
			break;
		}
	}

	expect(TokenKind::RBrace, "to close an enum body");

	ScalarKind underlying = fixedUnderlying;
	if (!fixed && highest > INT_MAX) {
		if (lowest < 0) {
			throw CompileError("an enum with a negative enumerator and one past INT_MAX needs a 64-bit type, "
				"which mslc has no enum for");
		}
		underlying = ScalarKind::UInt;
	}
	// After it, every enumerator has the enum's type, which promotes to its underlying one.
	for (const std::string& name : names) {
		_enumConstants[name].kind = underlying;
	}
	_lastEnumUnderlying = underlying;
	_lastEnumOwner = owner;
	if (!tag.empty()) {
		_enumUnderlying[tag] = underlying;
	}
	aligned = std::max(aligned, parseGnuAlignedList());
	if (aligned) {
		Type stored;
		stored.scalar = underlying;
		checkTypeAligned(aligned, stored, "the enum \"" + tag + "\"");
		if (!tag.empty()) {
			_enumAligned[tag] = aligned;
		}
	}
	_lastEnumAligned = aligned;
	return tag;
}

// The type two operands are brought to by the usual arithmetic conversions ([expr.arith.conv]), each being an
// int, uint, long or ulong: a long holds every uint, so it wins over one.
static ScalarKind commonKind(ScalarKind a, ScalarKind b) {
	const auto rank = [](ScalarKind kind) {
		return kind == ScalarKind::ULong ? 3 : kind == ScalarKind::Long ? 2 : kind == ScalarKind::UInt ? 1 : 0;
	};
	return rank(a) >= rank(b) ? a : b;
}

static bool isUnsignedKind(ScalarKind kind) {
	return kind == ScalarKind::UInt || kind == ScalarKind::ULong;
}

// Whether a constant expression has an unsigned type (a sizeof, a u literal, a named unsigned constant such as an
// unsigned template parameter, or an operation one of them makes unsigned). The evaluator works in signed
// arithmetic and refuses the operations whose unsigned result would differ.
bool Parser::containsUnsigned(const Expression& expression) const {
	if (mentionsCall(expression)) {
		return isUnsignedKind(callKind(expression));
	}
	return isUnsignedKind(constantKind(expression));
}

// The type an integer constant expression has after the integral promotions and the usual arithmetic conversions:
// int, uint, long or ulong. A shift has its left operand's type and a comparison is an int. What evaluateConstant
// refuses anyway answers int.
ScalarKind Parser::constantKind(const Expression& expression) const {
	const auto promoted = [](ScalarKind kind) {
		return kind == ScalarKind::UInt || kind == ScalarKind::Long || kind == ScalarKind::ULong ? kind : ScalarKind::Int;
	};
	switch (expression.kind) {
		case ExpressionKind::IntLiteral:
			return expression.isSizeof ? ScalarKind::ULong : promoted(expression.intKind);
		case ExpressionKind::Identifier: {
			const ConstantInt* found = findConstantInt(expression);
			return found ? promoted(found->kind) : ScalarKind::Int;
		}
		case ExpressionKind::Unary:
			return expression.unaryOperator == UnaryOperator::Not ? ScalarKind::Int : constantKind(*expression.left);
		case ExpressionKind::Binary:
			switch (expression.binaryOperator) {
				case BinaryOperator::ShiftLeft:
				case BinaryOperator::ShiftRight:
					return constantKind(*expression.left);
				case BinaryOperator::Add: case BinaryOperator::Subtract: case BinaryOperator::Multiply:
				case BinaryOperator::Divide: case BinaryOperator::Modulo: case BinaryOperator::BitAnd:
				case BinaryOperator::BitOr: case BinaryOperator::BitXor:
					return commonKind(constantKind(*expression.left), constantKind(*expression.right));
				default:
					return ScalarKind::Int;
			}
		case ExpressionKind::Conditional:
			return expression.arguments.size() == 2
				? commonKind(constantKind(*expression.arguments[0]), constantKind(*expression.arguments[1])) : ScalarKind::Int;
		case ExpressionKind::Construct:
			return expression.constructType && expression.constructType->isScalar() && !expression.constructType->isPointer
				? promoted(expression.constructType->scalar) : ScalarKind::Int;
		default:
			return ScalarKind::Int;
	}
}

// The integer constant a name denotes, looked up as namedConstantValue looks it up, or nothing.
const ConstantInt* Parser::findConstantInt(const Expression& identifier) const {
	if (!identifier.fileScope) {
		for (auto scope = _blocks.rbegin(); scope != _blocks.rend(); ++scope) {
			if (scope->names.count(identifier.name)) {
				const auto constant = scope->constants.find(identifier.name);
				return constant == scope->constants.end() ? nullptr : &constant->second;
			}
		}
	}
	const auto constant = _constantInts.find(identifier.name);
	return constant == _constantInts.end() ? nullptr : &constant->second;
}

// Whether a sizeof is anywhere under an expression, through casts of any type.
static bool mentionsSizeof(const Expression& expression) {
	if (expression.kind == ExpressionKind::IntLiteral) {
		return expression.isSizeof;
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		if (mentionsSizeof(*argument)) {
			return true;
		}
	}
	return (expression.left && mentionsSizeof(*expression.left))
		|| (expression.right && mentionsSizeof(*expression.right));
}

// The range an integer type holds, for a cast of a constant to it. Nothing for a type that is not
// an integer one.
bool integerRange(ScalarKind kind, int64_t& low, int64_t& high) {
	low = 0;
	switch (kind) {
		case ScalarKind::Char: low = INT8_MIN; high = INT8_MAX; return true;
		case ScalarKind::UChar: high = UINT8_MAX; return true;
		case ScalarKind::Short: low = INT16_MIN; high = INT16_MAX; return true;
		case ScalarKind::UShort: high = UINT16_MAX; return true;
		case ScalarKind::Int: low = INT_MIN; high = INT_MAX; return true;
		case ScalarKind::UInt: high = UINT32_MAX; return true;
		case ScalarKind::Long: low = INT64_MIN; high = INT64_MAX; return true;
		case ScalarKind::ULong: high = INT64_MAX; return true;
		default: return false;
	}
}

// Folds the integer constant expressions an enumerator, an attribute index or an
// array length may be. Every step is held to what its type holds (constantKind): an
// int, a uint up to UINT_MAX, a long, a ulong up to INT64_MAX. A signed result outside
// its type is no constant in Apple's compiler either. An unsigned one that would wrap
// is refused too, which is narrower than Apple's, as is mixing an unsigned operand
// with a negative one: unsigned wrapping is not modelled.
int64_t Parser::evaluateConstant(const Expression& expression, bool nested, bool attribute) const {
	if (mentionsCall(expression)) {
		return evaluateCall(expression, attribute);
	}
	const auto overflow = [] {
		return CompileError("an integer constant expression overflows an int");
	};
	const auto fit = [&](int64_t value, ScalarKind kind = ScalarKind::Int) {
		const int64_t low = kind == ScalarKind::Int ? INT_MIN : kind == ScalarKind::Long ? INT64_MIN : 0;
		const int64_t high = kind == ScalarKind::Int ? INT_MAX : kind == ScalarKind::UInt ? UINT_MAX : INT64_MAX;
		if (value > high || value < low) {
			throw kind == ScalarKind::Int ? overflow() : CompileError("an integer constant expression overflows its "
				"type, or wraps as an unsigned one, which is not supported");
		}
		return value;
	};
	// The 64-bit result of + - * on two values, which a long can overflow.
	const auto wide = [&](BinaryOperator op, int64_t a, int64_t b) {
		const uint64_t bits = op == BinaryOperator::Add ? uint64_t(a) + uint64_t(b)
			: op == BinaryOperator::Subtract ? uint64_t(a) - uint64_t(b) : uint64_t(a) * uint64_t(b);
		const int64_t result = static_cast<int64_t>(bits);
		const bool lost = op == BinaryOperator::Add ? (b >= 0) != (result >= a)
			: op == BinaryOperator::Subtract ? (b >= 0) != (result <= a)
			: a != 0 && ((a == -1 && b == INT64_MIN) || (b == -1 && a == INT64_MIN) || result / a != b);
		if (lost) {
			throw CompileError("an integer constant expression overflows its type, or wraps as an unsigned one, "
				"which is not supported");
		}
		return result;
	};

	switch (expression.kind) {
		case ExpressionKind::IntLiteral:
			if (_unit.scopedEnums.count(expression.enumName)) {
				throw CompileError("a value of scoped enum " + expression.enumName + " is not an integer constant expression");
			}
			// A sizeof is a ulong, which unsigned arithmetic would wrap but this does not, so
			// the operators below refuse the one case where a signed result differs.
			if (expression.isSizeof || expression.isNarrowSigned()) {
				return fit(static_cast<int64_t>(expression.intValue));
			}
			if (nested && expression.intValue > INT_MAX && constantKind(expression) == ScalarKind::Int) {
				throw CompileError("an integer above INT_MAX inside a constant expression is not supported");
			}
			if (expression.intValue > INT64_MAX) {
				throw CompileError("an integer constant is too large");
			}
			return static_cast<int64_t>(expression.intValue);
		case ExpressionKind::BoolLiteral:
			// Apple takes a bool literal where an array length or an enumerator is, and refuses one inside an
			// attribute index (a named bool constant is accepted there).
			if (attribute) {
				throw CompileError("a bool is not an index; use an int or a uint");
			}
			return expression.boolValue ? 1 : 0;
		case ExpressionKind::Identifier:
			return namedConstantValue(expression, nested, attribute);
		case ExpressionKind::Index:
			return constantArrayElement(expression, nested, attribute);
		case ExpressionKind::Unary: {
			// An enumerator or a template argument that is INT_MIN is written back as the negation of 2147483648
			// held as an int, which no literal of the source is.
			if (expression.unaryOperator == UnaryOperator::Negate && expression.left->kind == ExpressionKind::IntLiteral
				&& expression.left->intKind == ScalarKind::Int && !expression.left->isSizeof
				&& expression.left->intValue == uint64_t(1) << 31) {
				return INT_MIN;
			}
			const int64_t operand = evaluateConstant(*expression.left, true, attribute);
			if ((expression.unaryOperator == UnaryOperator::Negate || expression.unaryOperator == UnaryOperator::BitNot)
				&& containsUnsigned(*expression.left)) {
				throw CompileError("an unsigned operand (a sizeof, a u literal or an unsigned constant), negated or "
					"complemented, wraps, and a constant expression that does so is not supported");
			}
			switch (expression.unaryOperator) {
				case UnaryOperator::Negate:
					if (operand == INT64_MIN) {
						throw overflow();
					}
					return fit(-operand, constantKind(*expression.left));
				case UnaryOperator::Plus: return operand;
				case UnaryOperator::Not: return operand == 0 ? 1 : 0;
				case UnaryOperator::BitNot: return ~operand;
				default: break;
			}
			break;
		}
		case ExpressionKind::Binary: {
			const int64_t left = evaluateConstant(*expression.left, true, attribute);

			// The right operand is evaluated only when the left does not decide
			// the result, so `0 && 1 / 0` is a constant and not a division by zero.
			if (expression.binaryOperator == BinaryOperator::LogicalAnd && left == 0) {
				return 0;
			}
			if (expression.binaryOperator == BinaryOperator::LogicalOr && left != 0) {
				return 1;
			}

			const int64_t right = evaluateConstant(*expression.right, true, attribute);
			// Operands brought to an unsigned type make the operation unsigned, so a negative operand converts to
			// a huge one and a negative result wraps; neither is modelled, and neither is guessed at. Otherwise
			// the signed result of every operator here is the unsigned one. A shift converts neither operand.
			const bool isShift = expression.binaryOperator == BinaryOperator::ShiftLeft
				|| expression.binaryOperator == BinaryOperator::ShiftRight;
			if (!isShift && isUnsignedKind(commonKind(constantKind(*expression.left), constantKind(*expression.right)))
				&& (left < 0 || right < 0 || (expression.binaryOperator == BinaryOperator::Subtract && left < right))) {
				throw CompileError("a constant expression that mixes an unsigned operand with a negative value or "
					"subtracts below zero would wrap as an unsigned one, which is not supported");
			}
			const ScalarKind kind = constantKind(expression);
			switch (expression.binaryOperator) {
				case BinaryOperator::Add:
				case BinaryOperator::Subtract:
				case BinaryOperator::Multiply:
					return fit(wide(expression.binaryOperator, left, right), kind);
				case BinaryOperator::Divide:
				case BinaryOperator::Modulo:
					if (right == 0) {
						throw CompileError("division by zero in a constant expression");
					}
					// The smallest value over -1 overflows, and its remainder is as undefined, so neither is a
					// constant; the host would trap on both.
					if (right == -1) {
						fit(wide(BinaryOperator::Subtract, 0, left), kind);
						return expression.binaryOperator == BinaryOperator::Divide ? -left : 0;
					}
					return expression.binaryOperator == BinaryOperator::Divide ? left / right : left % right;
				case BinaryOperator::ShiftLeft:
				case BinaryOperator::ShiftRight: {
					// A negative value shifted right is an arithmetic shift, as Apple folds it; shifted left it is
					// undefined, so no constant.
					const int width = kind == ScalarKind::Long || kind == ScalarKind::ULong ? 64 : 32;
					if (right < 0 || right >= width || (left < 0 && expression.binaryOperator == BinaryOperator::ShiftLeft)) {
						throw CompileError("a shift in a constant expression has a negative operand or a "
							"count outside 0 to " + std::to_string(width - 1));
					}
					if (expression.binaryOperator == BinaryOperator::ShiftRight) {
						return left >> right;
					}
					// C++14 [expr.shift]: a signed result the unsigned type of its width holds is converted to the
					// signed one, so 1 << 31 is INT_MIN and 1L << 63 is the smallest long, as Apple folds them.
					// One that needs more bits is no constant. An unsigned one keeps its value.
					if (static_cast<uint64_t>(left) > (UINT64_MAX >> right)) {
						throw overflow();
					}
					const uint64_t shifted = static_cast<uint64_t>(left) << right;
					if (kind == ScalarKind::Int && shifted <= UINT32_MAX) {
						return static_cast<int32_t>(static_cast<uint32_t>(shifted));
					}
					return fit(static_cast<int64_t>(shifted), kind);
				}
				case BinaryOperator::BitAnd: return left & right;
				case BinaryOperator::BitOr: return left | right;
				case BinaryOperator::BitXor: return left ^ right;
				case BinaryOperator::Less: return left < right;
				case BinaryOperator::LessEqual: return left <= right;
				case BinaryOperator::Greater: return left > right;
				case BinaryOperator::GreaterEqual: return left >= right;
				case BinaryOperator::Equal: return left == right;
				case BinaryOperator::NotEqual: return left != right;
				case BinaryOperator::LogicalAnd: return left != 0 && right != 0;
				case BinaryOperator::LogicalOr: return left != 0 || right != 0;
			}
			break;
		}
		case ExpressionKind::Conditional: {
			// Only the value the condition chooses is evaluated ([expr.cond]), so the other may be one no constant
			// expression holds, such as a division by zero.
			if (expression.arguments.size() != 2) {
				break;
			}
			// The condition is a bool, not the index, so a bool literal is fine there in an attribute index.
			const int64_t condition = evaluateConstant(*expression.left, true, false);
			const int64_t value = evaluateConstant(*expression.arguments[condition != 0 ? 0 : 1], nested, attribute);
			// An unsigned value on either side makes the conditional unsigned, so a negative one chosen converts
			// to a huge one, which is not modelled.
			if (value < 0 && containsUnsigned(expression)) {
				throw CompileError("a constant expression that mixes an unsigned operand with a negative value or "
					"subtracts below zero would wrap as an unsigned one, which is not supported");
			}
			return value;
		}
		case ExpressionKind::Sizeof:
			throw CompileError("the size of an expression is worked out after parsing, so it is not an "
				"array length or an attribute index; write sizeof(<type>)");
		case ExpressionKind::Construct: {
			// A cast is only taken of a sizeof, which is the one ulong an attribute index or an array
			// length is written from; (uint)sizeof(S) and int(sizeof(S)) hold the same value.
			int64_t low = 0;
			int64_t high = 0;
			if (expression.arguments.size() != 1 || !mentionsSizeof(*expression.arguments.front())
				|| !expression.constructType || expression.constructType->isPointer
				|| expression.constructType->arrayLength || !expression.constructType->isScalar()
				|| !expression.constructType->namedType.empty() || !expression.constructType->enumName.empty()
				|| !integerRange(expression.constructType->scalar, low, high)) {
				break;
			}
			const int64_t operand = evaluateConstant(*expression.arguments.front(), nested, attribute);
			if (operand < low || operand > high) {
				throw CompileError("a cast of a constant to a type that cannot hold it wraps, which is "
					"not supported");
			}
			return operand;
		}
		default:
			break;
	}

	throw CompileError("not an integer constant expression");
}

// A name in a constant expression: an enumerator the parser already replaced with its value, or an
// integer declared const or constexpr with an initialiser that folded. The innermost block that
// declares the name decides, so a local that hides a constant is not one. Only an int-sized type
// takes part in arithmetic: an unsigned or wider one would need unsigned arithmetic, which
// evaluateConstant does not model, so it is accepted as the whole expression and nothing else.
int64_t Parser::namedConstantValue(const Expression& identifier, bool nested, bool attribute) const {
	const std::string& name = identifier.name;
	const ConstantInt* found = nullptr;
	std::string global = name;
	// Inside a struct body a member declared above hides a file-scope constant of its name, and a
	// non-static member is not a constant (Apple: invalid use of non-static data member).
	if (_structBody && !identifier.fileScope) {
		for (const StructField& field: _structBody->fields) {
			if (field.name == name) {
				throw CompileError("\"" + name + "\" is a non-static data member, not a constant");
			}
		}
	}
	if (!identifier.fileScope) {
		for (auto scope = _blocks.rbegin(); scope != _blocks.rend(); ++scope) {
			const auto entry = scope->names.find(name);
			if (entry == scope->names.end()) {
				continue;
			}
			const auto constant = scope->constants.find(name);
			if (constant == scope->constants.end()) {
				throw CompileError("\"" + name + "\" is a variable, not a constant: only a const or constexpr "
					"integer with a constant initialiser is");
			}
			found = &constant->second;
			break;
		}
	}
	if (!found) {
		const auto constant = _constantInts.find(global);
		if (constant == _constantInts.end()) {
			throw CompileError("\"" + name + "\" is not an integer constant this source declares before this "
				"one (a const or constexpr integer with a constant initialiser is)");
		}
		found = &constant->second;
	}

	if (attribute && (found->kind == ScalarKind::Long || found->kind == ScalarKind::ULong)) {
		throw CompileError("a long is not an index; use an int or a uint");
	}
	return found->value;
}

// An element of a constant integer array, `table[2]`: the array is a const or constexpr one-dimensional
// array of integers with a brace initialiser that folded (recordConstantArray), and the index is itself
// a constant expression inside the array's bounds. The name is looked up the way namedConstantValue
// looks up an integer constant, so a local or a member that hides the array is not one.
int64_t Parser::constantArrayElement(const Expression& element, bool nested, bool attribute) const {
	if (element.isDereference || !element.left || element.left->kind != ExpressionKind::Identifier
		|| element.arguments.size() != 1) {
		throw CompileError("not an integer constant expression");
	}
	const Expression& identifier = *element.left;
	const std::string& name = identifier.name;
	const ConstantIntArray* found = nullptr;
	if (_structBody && !identifier.fileScope) {
		for (const StructField& field: _structBody->fields) {
			if (field.name == name) {
				throw CompileError("\"" + name + "\" is a non-static data member, not a constant");
			}
		}
	}
	if (!identifier.fileScope) {
		for (auto scope = _blocks.rbegin(); scope != _blocks.rend(); ++scope) {
			if (!scope->names.count(name)) {
				continue;
			}
			const auto array = scope->constantArrays.find(name);
			if (array == scope->constantArrays.end()) {
				throw CompileError("\"" + name + "\" is not a constant integer array: only a const or constexpr "
					"array of integers with a constant brace initialiser is");
			}
			found = &array->second;
			break;
		}
	}
	if (!found) {
		const auto array = _constantIntArrays.find(name);
		if (array == _constantIntArrays.end()) {
			throw CompileError("\"" + name + "\" is not a constant integer array this source declares before "
				"this one (a const or constexpr array of integers with a constant brace initialiser is)");
		}
		found = &array->second;
	}

	const int64_t index = evaluateConstant(*element.arguments.front(), true, false);
	if (index < 0 || static_cast<uint64_t>(index) >= found->values.size()) {
		throw CompileError("the index " + std::to_string(index) + " is outside the array \"" + name
			+ "\" of " + std::to_string(found->values.size()) + " elements");
	}
	if (attribute && (found->kind == ScalarKind::Long || found->kind == ScalarKind::ULong)) {
		throw CompileError("a long is not an index; use an int or a uint");
	}
	// An element's unsignedness is not tracked (containsUnsigned does not look into arrays), so an unsigned or
	// wider array is still taken only as the whole expression.
	const bool intSized = found->kind != ScalarKind::UInt && found->kind != ScalarKind::Long
		&& found->kind != ScalarKind::ULong;
	if (nested && !intSized) {
		throw CompileError("an element of an unsigned or wider array inside a constant expression is not supported");
	}
	return found->values[static_cast<size_t>(index)];
}

// A const or constexpr array of integers, one dimension, initialised by a brace list whose elements all
// fold: the elements are kept so a constant expression can index the array. Elements the list leaves out
// are zero, as C++ says. Anything else (a designator, a nested list, a value its type cannot hold, a list
// longer than the array) leaves the array unrecorded, so indexing it in a constant expression is refused.
void Parser::recordConstantArray(const VariableDeclaration& declaration, bool local) {
	const Type& type = declaration.type;
	if (!(type.isConst || type.isConstexpr || !local) || type.isPointer || type.arrayRank() != 1
		|| type.vectorWidth != 0 || !declaration.initializer
		|| declaration.initializer->kind != ExpressionKind::InitList) {
		return;
	}
	int64_t low = 0;
	int64_t high = 0;
	if (!integerRange(type.scalar, low, high)) {
		return;
	}
	const std::vector<InitializerElement>& elements = declaration.initializer->elements;
	if (elements.size() > *type.arrayLength) {
		return;
	}
	// A const local array is not evaluated ahead of a use, so one with calls gives no constants.
	const auto calls = [&](const InitializerElement& element) { return element.value && mentionsCall(*element.value); };
	if (local && !type.isConstexpr && std::any_of(elements.begin(), elements.end(), calls)) {
		return;
	}
	ConstantIntArray array;
	array.kind = type.scalar;
	array.values.assign(*type.arrayLength, 0);
	for (size_t i = 0; i < elements.size(); ++i) {
		if (!elements[i].fieldName.empty() || !elements[i].value) {
			return;
		}
		int64_t value = 0;
		try {
			value = evaluateConstant(*elements[i].value, false);
		} catch (const CompileError&) {
			return;
		}
		if (value < low || value > high) {
			return;
		}
		array.values[i] = value;
	}
	if (local) {
		_blocks.back().constantArrays[declaration.name] = std::move(array);
	} else {
		_constantIntArrays[declaration.name] = std::move(array);
	}
}

// An integer declared const or constexpr (or at file scope) with a constant initialiser may be
// named by a later array length; a value its own type cannot hold is left out.
void Parser::recordConstant(const VariableDeclaration& declaration, bool local) {
	noteConstexprValue(declaration, local);
	const Type& type = declaration.type;
	if (type.arrayLength) {
		recordConstantArray(declaration, local);
		return;
	}
	if (!(type.isConst || type.isConstexpr || !local) || type.isPointer || (!local && type.isAtomic)
		|| !type.isScalar() || !type.namedType.empty() || _unit.scopedEnums.count(type.enumName)
		|| !declaration.initializer) {
		return;
	}
	int64_t low = 0;
	int64_t high = 0;
	switch (type.scalar) {
		case ScalarKind::Bool: low = 0; high = 1; break;
		case ScalarKind::Char: low = INT8_MIN; high = INT8_MAX; break;
		case ScalarKind::UChar: high = UINT8_MAX; break;
		case ScalarKind::Short: low = INT16_MIN; high = INT16_MAX; break;
		case ScalarKind::UShort: high = UINT16_MAX; break;
		case ScalarKind::Int: low = INT32_MIN; high = INT32_MAX; break;
		case ScalarKind::UInt: high = UINT32_MAX; break;
		case ScalarKind::Long: low = INT64_MIN; high = INT64_MAX; break;
		case ScalarKind::ULong: high = INT64_MAX; break;
		default: return;
	}

	// A const local's calls are evaluated only when a constant expression reads it.
	if (local && !type.isConstexpr && mentionsCall(*declaration.initializer)) {
		return;
	}
	const Expression* initializer = declaration.initializer.get();
	while (initializer->kind == ExpressionKind::InitList && !initializer->constructType
		&& initializer->elements.size() == 1 && initializer->elements.front().fieldName.empty()) {
		initializer = initializer->elements.front().value.get();
	}
	if (initializer->kind == ExpressionKind::Construct && initializer->arguments.size() == 1
		&& initializer->constructType && initializer->constructType->scalar == type.scalar
		&& initializer->constructType->isScalar() && !initializer->constructType->isPointer) {
		initializer = initializer->arguments.front().get();
	}
	int64_t value = 0;
	if (!(initializer->kind == ExpressionKind::InitList && !initializer->constructType
		&& initializer->elements.empty())) {
		try {
			value = evaluateConstant(*initializer, false);
		} catch (const CompileError&) {
			return;
		}
	}
	if (type.scalar == ScalarKind::Bool && value != 0) {
		value = 1;
	}
	// A negative int converts to a uint by its bits: "const uint a = 1 << 31;" is 2147483648.
	if (type.scalar == ScalarKind::UInt && value < 0 && value >= INT_MIN) {
		value += int64_t(1) << 32;
	}
	if (value < low || value > high) {
		return;
	}

	if (local) {
		_blocks.back().constants[declaration.name] = {value, type.scalar};
	} else {
		_constantInts[declaration.name] = {value, type.scalar};
	}
}

// A local or a parameter keeps its type for sizeof once the declarator is complete. An auto, a
// resource or an array with no length yet is left out, so a sizeof of it is not folded here. An
// array<T, N> of textures or samplers is kept: size() and its sizeof need the length.
void Parser::recordObjectType(const std::string& name, const Type& type, uint32_t alignment) {
	const bool loneResource = type.resource != ResourceKind::None && !(type.isStdArray && type.arrayLength);
	if (name.empty() || type.isAuto || loneResource || _blocks.empty()) {
		return;
	}
	_blocks.back().objectTypes[name] = type;
	if (alignment) {
		_blocks.back().objectAlignments[name] = alignment;
	}
}

// What alignas gave the object a name declares: the innermost declaration of the name decides, so a local
// without one hides an aligned file-scope variable of its spelling.
uint32_t Parser::declaredObjectAlignment(const Expression& operand) const {
	if (operand.kind != ExpressionKind::Identifier || operand.templateDependent) {
		return 0;
	}
	if (_structBody) {
		for (const StructField& field: _structBody->fields) {
			if (field.name == operand.name) {
				return 0;
			}
		}
	}
	if (!operand.fileScope) {
		for (auto scope = _blocks.rbegin(); scope != _blocks.rend(); ++scope) {
			if (scope->names.count(operand.name)) {
				const auto alignment = scope->objectAlignments.find(operand.name);
				return alignment == scope->objectAlignments.end() ? 0 : alignment->second;
			}
		}
	}
	const auto global = _globalAlignments.find(operand.name);
	return global == _globalAlignments.end() ? 0 : global->second;
}

// The declared type of a name or of an element of one, as the innermost declaration that the name
// finds says. Nothing else is typed here (a member, a call, a vector component), and a name whose
// innermost declaration has no recorded type is not looked up further out, which would size a
// variable that hides it wrongly.
std::optional<Type> Parser::declaredObjectType(const Expression& operand, bool instanced) const {
	if (operand.kind == ExpressionKind::Index) {
		std::optional<Type> base = declaredObjectType(*operand.left, instanced);
		if (!base || (base->isPointer && base->arrayLength)) {
			return std::nullopt;
		}
		if (base->arrayLength) {
			base->dropOuterDimension();
		} else if (base->isPointer) {
			// A decayed "float m[2][3]" points at arrays of 3, whose lengths stay in the type.
			base->isPointer = false;
			base->dropOuterDimension();
		} else {
			return std::nullopt;
		}
		return base;
	}
	if (operand.kind != ExpressionKind::Identifier) {
		return std::nullopt;
	}
	if (_structBody) {
		for (const StructField& field: _structBody->fields) {
			if (field.name == operand.name) {
				return std::nullopt;
			}
		}
	}
	if (!operand.fileScope) {
		for (auto scope = _blocks.rbegin(); scope != _blocks.rend(); ++scope) {
			if (!scope->names.count(operand.name)) {
				continue;
			}
			// A dependent name is sized by sema, except a reference to an array, which sema sees as a pointer.
			if (operand.templateDependent && !instanced && !scope->arrayReferences.count(operand.name)) {
				return std::nullopt;
			}
			const auto type = scope->objectTypes.find(operand.name);
			return type == scope->objectTypes.end() ? std::nullopt : std::optional<Type>(type->second);
		}
	}
	if (operand.templateDependent && !instanced) {
		return std::nullopt;
	}
	for (const VariableDeclaration& global: _unit.globals) {
		if (global.name == operand.name) {
			const Type& type = global.type;
			if (type.isAuto || type.resource != ResourceKind::None) {
				return std::nullopt;
			}
			return type;
		}
	}
	// A template's signature is read without the file's globals, and names "S::b" all the same.
	const auto member = _structMembers->find(operand.name);
	if (member != _structMembers->end() && member->second.object) {
		return member->second.object;
	}
	return std::nullopt;
}

// Whether a constant expression has a long or ulong in it, which makes its
// type one. A shift has the type of its left operand alone.
static bool isSixtyFourBit(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::IntLiteral:
			if (expression.enumName == "metal::component") {
				throw CompileError("a value of scoped enum metal::component is not an integer constant expression");
			}
			return expression.intKind == ScalarKind::Long || expression.intKind == ScalarKind::ULong;
		case ExpressionKind::Unary:
			return isSixtyFourBit(*expression.left);
		case ExpressionKind::Construct:
			if (expression.constructType && expression.constructType->isScalar() && !expression.constructType->isPointer) {
				return expression.constructType->scalar == ScalarKind::Long
					|| expression.constructType->scalar == ScalarKind::ULong;
			}
			return false;
		case ExpressionKind::Binary: {
			const bool isShift = expression.binaryOperator == BinaryOperator::ShiftLeft
				|| expression.binaryOperator == BinaryOperator::ShiftRight;
			return isSixtyFourBit(*expression.left) || (!isShift && isSixtyFourBit(*expression.right));
		}
		default:
			return false;
	}
}

// The index an attribute or an array length takes: a constant that is not
// negative and fits the 32 bits it is stored in. Apple takes an int or a uint
// for an attribute and rejects a long, though an array length may be one.
int64_t Parser::parseConstantIndex(const std::string& context, bool isAttribute, ExpressionPtr* waiting) {
	int64_t value = 0;
	ExpressionPtr expression;
	try {
		expression = parseAssignment();
		if (isAttribute && isSixtyFourBit(*expression)) {
			throw CompileError("a long is not an index; use an int or a uint");
		}
		value = evaluateConstant(*expression, false, isAttribute);
	} catch (const CompileError& error) {
		// The size of an expression is known only to lowering, which folds the length then (as a static_assert's condition).
		if (waiting && expression && std::string(error.what()).rfind("the size of an expression", 0) == 0) {
			*waiting = std::move(expression);
			return 1;
		}
		throw CompileError(context + " needs a constant integer argument (" + error.what() + ")");
	}

	if (value < 0 || value > UINT32_MAX) {
		throw CompileError(context + " needs a constant integer argument between 0 and 4294967295, found "
			+ std::to_string(value));
	}

	return value;
}

} // namespace mslc
