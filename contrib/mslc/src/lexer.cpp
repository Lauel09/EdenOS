#include "lexer.h"
#include "translation_budget.h"

#include <cctype>
#include <cstdlib>
#include <unordered_map>

namespace mslc {

const char* tokenKindName(TokenKind kind) {
	switch (kind) {
		case TokenKind::EndOfFile: return "end of file";
		case TokenKind::Identifier: return "identifier";
		case TokenKind::IntegerLiteral: return "integer literal";
		case TokenKind::FloatLiteral: return "float literal";
		case TokenKind::StringLiteral: return "string literal";
		case TokenKind::LBrace: return "{";
		case TokenKind::RBrace: return "}";
		case TokenKind::LParen: return "(";
		case TokenKind::RParen: return ")";
		case TokenKind::LBracket: return "[";
		case TokenKind::RBracket: return "]";
		case TokenKind::Semicolon: return ";";
		case TokenKind::Comma: return ",";
		case TokenKind::Colon: return ":";
		case TokenKind::ColonColon: return "::";
		case TokenKind::Dot: return ".";
		case TokenKind::Arrow: return "->";
		case TokenKind::Plus: return "+";
		case TokenKind::Minus: return "-";
		case TokenKind::Star: return "*";
		case TokenKind::Slash: return "/";
		case TokenKind::Percent: return "%";
		case TokenKind::Assign: return "=";
		case TokenKind::PlusAssign: return "+=";
		case TokenKind::MinusAssign: return "-=";
		case TokenKind::StarAssign: return "*=";
		case TokenKind::SlashAssign: return "/=";
		case TokenKind::PercentAssign: return "%=";
		case TokenKind::AmpersandAssign: return "&=";
		case TokenKind::PipeAssign: return "|=";
		case TokenKind::CaretAssign: return "^=";
		case TokenKind::ShiftLeftAssign: return "<<=";
		case TokenKind::ShiftRightAssign: return ">>=";
		case TokenKind::Less: return "<";
		case TokenKind::LessEqual: return "<=";
		case TokenKind::Greater: return ">";
		case TokenKind::GreaterEqual: return ">=";
		case TokenKind::Equal: return "==";
		case TokenKind::NotEqual: return "!=";
		case TokenKind::Ampersand: return "&";
		case TokenKind::Pipe: return "|";
		case TokenKind::Caret: return "^";
		case TokenKind::Tilde: return "~";
		case TokenKind::Bang: return "!";
		case TokenKind::AndAnd: return "&&";
		case TokenKind::OrOr: return "||";
		case TokenKind::ShiftLeft: return "<<";
		case TokenKind::ShiftRight: return ">>";
		case TokenKind::Increment: return "++";
		case TokenKind::Decrement: return "--";
		case TokenKind::Hash: return "#";
		case TokenKind::HashHash: return "##";
		case TokenKind::Ellipsis: return "...";
		case TokenKind::Question: return "?";
		case TokenKind::Invalid: return "invalid token";
	}

	return "token";
}

namespace {

	bool isIdentifierStart(char c) {
		return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
	}

	bool isIdentifierContinue(char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
	}

	// Longest-match table for the multi-character operators. Without this the
	// "<=" would lex as "<" then "=", which is fine for a parser that is
	// already case-by-case, but keeping the lexer maximal means the parser
	// never has to backtrack.
	const std::unordered_map<std::string_view, TokenKind>& multiCharOperators() {
		static const std::unordered_map<std::string_view, TokenKind> table = {
			{ "<<=", TokenKind::ShiftLeftAssign },
			{ ">>=", TokenKind::ShiftRightAssign },
			{ "->", TokenKind::Arrow },
			{ "::", TokenKind::ColonColon },
			{ "++", TokenKind::Increment },
			{ "--", TokenKind::Decrement },
			{ "<=", TokenKind::LessEqual },
			{ ">=", TokenKind::GreaterEqual },
			{ "==", TokenKind::Equal },
			{ "!=", TokenKind::NotEqual },
			{ "&&", TokenKind::AndAnd },
			{ "||", TokenKind::OrOr },
			{ "<<", TokenKind::ShiftLeft },
			{ ">>", TokenKind::ShiftRight },
			{ "+=", TokenKind::PlusAssign },
			{ "-=", TokenKind::MinusAssign },
			{ "*=", TokenKind::StarAssign },
			{ "/=", TokenKind::SlashAssign },
			{ "%=", TokenKind::PercentAssign },
			{ "&=", TokenKind::AmpersandAssign },
			{ "|=", TokenKind::PipeAssign },
			{ "^=", TokenKind::CaretAssign },
		};

		return table;
	}

	bool isIntegerSuffixChar(char c) {
		return c == 'u' || c == 'U' || c == 'l' || c == 'L';
	}

	// An integer suffix is a u in either case, before or after one l or two
	// written the same way: u, l, ll, ul, lu, ull and llu, and the capitals. lL
	// and uu are not suffixes.
	bool parseIntegerSuffix(std::string_view suffix, bool& isUnsigned, size_t& longCount) {
		if (!suffix.empty() && (suffix.front() == 'u' || suffix.front() == 'U')) {
			isUnsigned = true;
			suffix.remove_prefix(1);
		} else if (!suffix.empty() && (suffix.back() == 'u' || suffix.back() == 'U')) {
			isUnsigned = true;
			suffix.remove_suffix(1);
		}

		if (suffix.empty()) {
			return true;
		}

		longCount = suffix.size();
		return suffix == "l" || suffix == "L" || suffix == "ll" || suffix == "LL";
	}

	// The value and base of an integer literal's digits. A suffix, which is not
	// a digit in any base, ends them.
	void readInteger(Token& token) {
		const std::string_view text = token.text;
		unsigned base = 10;
		size_t i = 0;
		if (text.size() > 1 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
			base = 16;
			i = 2;
		} else if (text.size() > 1 && text[0] == '0' && (text[1] == 'b' || text[1] == 'B')) {
			base = 2;
			i = 2;
		} else if (text.size() > 1 && text[0] == '0') {
			base = 8;
			i = 1;
		}

		token.integerIsDecimal = base == 10;
		const size_t first = i;
		uint64_t value = 0;
		for (; i < text.size(); ++i) {
			const char c = text[i];
			if (c == '\'') {
				continue;
			}
			unsigned digit = 0;
			if (c >= '0' && c <= '9') {
				digit = static_cast<unsigned>(c - '0');
			} else if (base == 16 && std::isxdigit(static_cast<unsigned char>(c))) {
				digit = static_cast<unsigned>(std::tolower(c) - 'a') + 10;
			} else {
				break;
			}

			if (digit >= base) {
				token.integerDigitsInvalid = true;
				break;
			}

			if (value > (UINT64_MAX - digit) / base) {
				token.integerOverflows = true;
			}
			value = value * base + digit;
		}

		token.integerDigitsInvalid = token.integerDigitsInvalid || ((base == 16 || base == 2) && i == first);
		token.integerValue = value;
	}

}

std::string describeInvalidToken(const Token& token) {
	const std::string where = " at offset " + std::to_string(token.offset);

	switch (token.invalidReason) {
		case InvalidReason::UnexpectedCharacter:
			return "unexpected character '" + std::string(token.text) + "'" + where;
		case InvalidReason::NewlineInString:
			return "newline in a string literal" + where;
		case InvalidReason::UnterminatedString:
			return "unterminated string literal" + where;
		case InvalidReason::MalformedNumber:
			return "invalid numeric literal \"" + std::string(token.text) + "\"";
		case InvalidReason::None:
			break;
	}

	return "invalid token" + where;
}

std::vector<Token> tokenize(std::string_view source, bool lenient) {
	std::vector<Token> tokens;

	size_t i = 0;
	const size_t size = source.size();

	// Incremented wherever a newline is consumed, so a token can say which line
	// it started on.
	size_t line = 1;

	// A newline outside a comment starts a new logical line; whitespace and
	// comments separate the tokens either side of them.
	bool atLineStart = true;
	bool spaceBefore = false;

	auto place = [&](Token& token) {
		token.startOfLine = atLineStart;
		token.spaceBefore = spaceBefore;
		atLineStart = false;
		spaceBefore = false;
	};

	auto makeToken = [&](TokenKind kind, size_t start) {
		Token token;
		token.kind = kind;
		token.offset = start;
		token.line = line;
		token.text = source.substr(start, i - start);
		place(token);
		tokens.push_back(token);
	};

	// reported is the offset the diagnostic names, which is not always where
	// the bad text starts.
	auto invalid = [&](InvalidReason reason, size_t start, size_t reported) {
		Token token;
		token.kind = TokenKind::Invalid;
		token.invalidReason = reason;
		token.offset = reported;
		token.line = line;
		token.text = source.substr(start, i - start);
		if (!lenient) {
			throw CompileError(describeInvalidToken(token));
		}
		place(token);
		tokens.push_back(token);
	};

	while (i < size) {
		TranslationBudget::currentStep("lexer");
		const char c = source[i];

		// A NUL character is skipped like whitespace: the compilers this one stands in for (clang-based) ignore it
		// with a warning, and an application can hand over a buffer whose length counts a terminating NUL.
		// Observed with the macOS 26.7.3 Metal compiler front end, which compiles a source that has a NUL after
		// the last token or between two tokens.
		// Test: library_api (a NUL after the last token, and between tokens)
		if (c == '\0') {
			spaceBefore = true;
			++i;
			continue;
		}

		// whitespace
		if (std::isspace(static_cast<unsigned char>(c))) {
			if (c == '\n') {
				++line;
				atLineStart = true;
			}
			spaceBefore = true;
			++i;
			continue;
		}

		// line comment
		if (c == '/' && i + 1 < size && source[i + 1] == '/') {
			while (i < size && source[i] != '\n') {
				++i;
			}
			spaceBefore = true;
			continue;
		}

		// block comment
		if (c == '/' && i + 1 < size && source[i + 1] == '*') {
			const size_t start = i;
			i += 2;

			bool closed = false;
			while (i + 1 < size) {
				if (source[i] == '*' && source[i + 1] == '/') {
					i += 2;
					closed = true;
					break;
				}
				if (source[i] == '\n') {
					++line;
				}
				++i;
			}

			if (!closed) {
				i = size;
				throw LexError("unterminated block comment starting at offset " + std::to_string(start), start);
			}
			spaceBefore = true;
			continue;
		}

		// A string literal, kept as one token so its contents are not lexed as
		// code. mslc lowers none, so the parser rejects wherever one appears.
		if (c == '"') {
			const size_t start = i;
			++i;

			bool closed = false;
			bool newlineEnded = false;
			while (i < size) {
				if (source[i] == '\\' && i + 1 < size) {
					// A backslash-newline splices two physical lines into one
					// logical line, so the logical line does not advance here.
					// That is the whole point of a splice, and it is what lets a
					// directive that owns a spliced string still end at the end
					// of that logical line.
					i += 2;
					continue;
				}
				if (source[i] == '\n') {
					// A raw newline is not legal in a string, and Apple's compiler
					// rejects it. Reporting it keeps the line count meaningful
					// rather than guessing where the token was meant to end.
					invalid(InvalidReason::NewlineInString, start, i);
					newlineEnded = true;
					break;
				}
				if (source[i] == '"') {
					++i;
					closed = true;
					break;
				}
				++i;
			}

			if (newlineEnded) {
				continue;
			}

			if (!closed) {
				invalid(InvalidReason::UnterminatedString, start, start);
				continue;
			}

			makeToken(TokenKind::StringLiteral, start);
			continue;
		}

		// A character literal is an int holding the character's code: 'a', '\n', '\x41', '\0'.
		// One character or one escape only; a code above 127 or a multi-character literal is
		// left as the stray ' it was, so the error stays loud.
		if (c == '\'') {
			const size_t start = i;
			size_t j = i + 1;
			uint64_t value = 0;
			bool good = false;
			if (j + 1 < size && source[j] == '\\') {
				const char e = source[j + 1];
				j += 2;
				good = true;
				switch (e) {
					case 'n': value = '\n'; break;
					case 't': value = '\t'; break;
					case 'r': value = '\r'; break;
					case 'a': value = '\a'; break;
					case 'b': value = '\b'; break;
					case 'f': value = '\f'; break;
					case 'v': value = '\v'; break;
					case '\\': case '\'': case '"': case '?': value = static_cast<unsigned char>(e); break;
					case 'x': {
						size_t digits = 0;
						for (; j < size && std::isxdigit(static_cast<unsigned char>(source[j])); ++j, ++digits) {
							const char h = source[j];
							value = value * 16 + (std::isdigit(static_cast<unsigned char>(h)) ? static_cast<unsigned>(h - '0')
								: static_cast<unsigned>(std::tolower(h) - 'a') + 10);
							good = good && value <= 127;
						}
						good = good && digits > 0;
						break;
					}
					default:
						good = e >= '0' && e <= '7';
						if (good) {
							value = static_cast<unsigned>(e - '0');
							for (size_t digits = 1; digits < 3 && j < size && source[j] >= '0' && source[j] <= '7'; ++digits, ++j) {
								value = value * 8 + static_cast<unsigned>(source[j] - '0');
							}
							good = value <= 127;
						}
						break;
				}
			} else if (j < size && source[j] != '\'' && source[j] != '\n' && static_cast<unsigned char>(source[j]) < 128) {
				value = static_cast<unsigned char>(source[j]);
				++j;
				good = true;
			}

			if (good && j < size && source[j] == '\'') {
				i = j + 1;
				Token token;
				token.kind = TokenKind::IntegerLiteral;
				token.offset = start;
				token.line = line;
				token.text = source.substr(start, i - start);
				token.integerValue = value;
				token.integerIsCharacter = true;
				place(token);
				tokens.push_back(token);
				continue;
			}
		}

		// numeric literal
		if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && i + 1 < size && std::isdigit(static_cast<unsigned char>(source[i + 1])))) {
			const size_t start = i;
			bool isFloat = false;

			// A digit separator is a ' between two digits of the same run, as in 1'000.
			auto scanDigits = [&](auto isDigit) {
				while (i < size) {
					if (isDigit(source[i])) {
						++i;
					} else if (source[i] == '\'' && i > start && isDigit(source[i - 1]) && i + 1 < size && isDigit(source[i + 1])) {
						++i;
					} else {
						break;
					}
				}
			};
			const auto isDecimalDigit = [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) != 0; };
			const auto isHexDigit = [](char ch) { return std::isxdigit(static_cast<unsigned char>(ch)) != 0; };

			bool isHexFloat = false;
			if (c == '0' && i + 1 < size && (source[i + 1] == 'x' || source[i + 1] == 'X')) {
				i += 2;
				const size_t significandStart = i;
				scanDigits(isHexDigit);

				// 0x1.8p1 and 0x1p3: a hex float needs its binary exponent, and a
				// fraction without one is no literal.
				if (i < size && (source[i] == '.' || source[i] == 'p' || source[i] == 'P')) {
					isFloat = true;
					isHexFloat = true;
					if (source[i] == '.') {
						++i;
						scanDigits(isHexDigit);
					}
					bool hasSignificand = false;
					for (size_t k = significandStart; k < i; ++k) {
						hasSignificand = hasSignificand || isHexDigit(source[k]);
					}
					const bool hasExponent = i < size && (source[i] == 'p' || source[i] == 'P');
					if (hasExponent) {
						++i;
						if (i < size && (source[i] == '+' || source[i] == '-')) {
							++i;
						}
					}
					const size_t exponentDigits = i;
					scanDigits(isDecimalDigit);
					if (!hasSignificand || !hasExponent || i == exponentDigits) {
						invalid(InvalidReason::MalformedNumber, start, start);
						continue;
					}
				}
			} else if (c == '0' && i + 1 < size && (source[i + 1] == 'b' || source[i + 1] == 'B')) {
				i += 2;
				scanDigits(isDecimalDigit);
			} else {
				scanDigits(isDecimalDigit);

				if (i < size && source[i] == '.') {
					isFloat = true;
					++i;
					scanDigits(isDecimalDigit);
				}

				if (i < size && (source[i] == 'e' || source[i] == 'E')) {
					isFloat = true;
					++i;
					if (i < size && (source[i] == '+' || source[i] == '-')) {
						++i;
					}
					scanDigits(isDecimalDigit);
				}
			}

			// MSL numeric suffixes
			bool isUnsigned = false;
			bool isHalf = false;
			bool isBFloat = false;
			size_t longCount = 0;
			bool suffixValid = true;
			if (i < size && !isFloat && isIntegerSuffixChar(source[i])) {
				const size_t suffixStart = i;
				while (i < size && isIntegerSuffixChar(source[i])) {
					++i;
				}
				suffixValid = parseIntegerSuffix(source.substr(suffixStart, i - suffixStart), isUnsigned, longCount);
			} else if (i < size) {
				const char suffix = source[i];
				const bool isHex = c == '0' && start + 1 < size && (source[start + 1] == 'x' || source[start + 1] == 'X');
				// A float takes no u, and a hex literal has no f or h suffix: the
				// f is one of its digits and an h makes no literal.
				const bool isMisplaced = ((suffix == 'u' || suffix == 'U') && isFloat)
					|| (isHex && !isHexFloat && (suffix == 'h' || suffix == 'H'));
				if (isMisplaced) {
					++i;
					invalid(InvalidReason::MalformedNumber, start, start);
					continue;
				}

				if (suffix == 'u' || suffix == 'U') {
					isUnsigned = true;
					isFloat = false;
					++i;
				} else if (suffix == 'f' || suffix == 'F' || suffix == 'h' || suffix == 'H') {
					isFloat = true;
					isHalf = suffix == 'h' || suffix == 'H';
					++i;
				} else if ((suffix == 'b' || suffix == 'B') && i + 1 < size && (source[i + 1] == 'f' || source[i + 1] == 'F')) {
					// MSL 2.1's bf, and C++23's bf16 that __BFLT16_MAX__ is spelled with.
					isFloat = true;
					isBFloat = true;
					i += source.substr(i + 2, 2) == "16" ? 4 : 2;
				}
			}

			Token token;
			token.offset = start;
			token.line = line;
			token.text = source.substr(start, i - start);
			token.integerIsUnsigned = isUnsigned;
			token.integerLongCount = longCount;
			token.integerSuffixInvalid = !suffixValid;
			token.floatIsHalf = isHalf;
			token.floatIsBFloat = isBFloat;
			place(token);

			if (isFloat) {
				token.kind = TokenKind::FloatLiteral;
				std::string digits;
				for (const char ch: token.text) {
					if (ch != '\'') {
						digits += ch;
					}
				}
				token.floatValue = std::strtod(digits.c_str(), nullptr);
			} else {
				token.kind = TokenKind::IntegerLiteral;
				readInteger(token);
			}

			tokens.push_back(token);
			continue;
		}

		// identifier or keyword
		if (isIdentifierStart(c)) {
			const size_t start = i;
			while (i < size && isIdentifierContinue(source[i])) {
				++i;
			}

			makeToken(TokenKind::Identifier, start);
			continue;
		}

		// operator, longest match first
		{
			const auto& table = multiCharOperators();
			bool matched = false;

			for (size_t length = 4; length >= 2 && !matched; --length) {
				if (i + length > size) {
					continue;
				}

				auto it = table.find(source.substr(i, length));
				if (it != table.end()) {
					i += length;
					makeToken(it->second, i - length);
					matched = true;
				}
			}

			if (matched) {
				continue;
			}
		}

		{
			const size_t start = i;
			++i;

			switch (c) {
				case '{': makeToken(TokenKind::LBrace, start); continue;
				case '}': makeToken(TokenKind::RBrace, start); continue;
				case '(': makeToken(TokenKind::LParen, start); continue;
				case ')': makeToken(TokenKind::RParen, start); continue;
				case '[': makeToken(TokenKind::LBracket, start); continue;
				case ']': makeToken(TokenKind::RBracket, start); continue;
				case ';': makeToken(TokenKind::Semicolon, start); continue;
				case ',': makeToken(TokenKind::Comma, start); continue;
				case ':': makeToken(TokenKind::Colon, start); continue;
				case '.':
					if (source.substr(start, 3) == "...") {
						i = start + 3;
						makeToken(TokenKind::Ellipsis, start);
					} else {
						makeToken(TokenKind::Dot, start);
					}
					continue;
				case '+': makeToken(TokenKind::Plus, start); continue;
				case '-': makeToken(TokenKind::Minus, start); continue;
				case '*': makeToken(TokenKind::Star, start); continue;
				case '/': makeToken(TokenKind::Slash, start); continue;
				case '%': makeToken(TokenKind::Percent, start); continue;
				case '=': makeToken(TokenKind::Assign, start); continue;
				case '<': makeToken(TokenKind::Less, start); continue;
				case '>': makeToken(TokenKind::Greater, start); continue;
				case '&': makeToken(TokenKind::Ampersand, start); continue;
				case '|': makeToken(TokenKind::Pipe, start); continue;
				case '^': makeToken(TokenKind::Caret, start); continue;
				case '~': makeToken(TokenKind::Tilde, start); continue;
				case '!': makeToken(TokenKind::Bang, start); continue;
				case '#':
					if (source.substr(start, 2) == "##") {
						i = start + 2;
						makeToken(TokenKind::HashHash, start);
					} else {
						makeToken(TokenKind::Hash, start);
					}
					continue;
				case '?': makeToken(TokenKind::Question, start); continue;
				default: break;
			}
		}

		invalid(InvalidReason::UnexpectedCharacter, i - 1, i - 1);
	}

	Token end;
	end.kind = TokenKind::EndOfFile;
	end.offset = size;
	end.line = line;
	end.text = source.substr(size);
	tokens.push_back(end);
	TranslationBudget::currentBytes(tokens.size() * sizeof(Token), "lexer tokens");

	return tokens;
}

}
