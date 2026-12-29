#include "parser/internal.h"

#include <utility>

namespace mslc {

// The alignment the fields from "from" on need as they are written: each type's, raised by the alignas on a field,
// on an alternative or on the union.
static uint64_t naturalAlignment(const StructDecl& decl, size_t from, const TranslationUnit& unit) {
	uint64_t natural = 1;
	for (size_t i = from; i < decl.fields.size(); ++i) {
		const StructField& field = decl.fields[i];
		natural = std::max({ natural, uint64_t(fieldAlignment(decl, field, static_cast<uint32_t>(alignofType(field.type, unit)))),
			uint64_t(field.alternativeAlignment), uint64_t(field.unionAlignment) });
	}
	return natural;
}

// The "__attribute__((...))" lists at the current token. aligned is lowered; packed sets *packed where the caller can
// record it. Six names that Apple (metalfe-32023.864) accepts with no effect on a struct, a member, a variable, a
// typedef and an enum are dropped, each with the arguments Apple takes for it. Any other name is refused: Apple ignores
// one it does not know with a warning, but it knows a few hundred names, many of which it refuses or gives a meaning in
// one of these positions.
uint32_t Parser::parseGnuAlignedList(bool* packed) {
	uint32_t result = 0;
	while (atKeyword("__attribute__") && lookahead().kind == TokenKind::LParen) {
		advance();
		expect(TokenKind::LParen, "to open the attribute list");
		expect(TokenKind::LParen, "to open the attribute list");
		// An empty attribute between commas is accepted, as in Apple: "(( , aligned(4) ))".
		for (bool first = true; !at(TokenKind::RParen); first = false) {
			if (!first) {
				expect(TokenKind::Comma, "between attributes");
			}
			if (at(TokenKind::Comma) || at(TokenKind::RParen)) {
				continue;
			}
			if (kind() != TokenKind::Identifier) {
				throw CompileError("expected an attribute name, found " + std::string(tokenKindName(kind())));
			}
			std::string name(advance().text);
			if (name.size() > 4 && name.compare(0, 2, "__") == 0 && name.compare(name.size() - 2, 2, "__") == 0) {
				name = name.substr(2, name.size() - 4);
			}
			// The arguments, when there are any: the number of string literals, or SIZE_MAX for anything else.
			const bool parenthesised = at(TokenKind::LParen);
			size_t strings = 0;
			if (name == "aligned") {
				if (parenthesised && lookahead().kind == TokenKind::RParen) {
					advance();
					advance();
					result = std::max(result, 16u);
				} else {
					result = std::max(result, parenthesised ? parseAlignmentOperand("aligned") : 16u);
				}
				continue;
			}
			if (parenthesised) {
				const size_t from = _position + 1;
				skipBalanced(TokenKind::LParen, TokenKind::RParen);
				for (size_t i = from; i + 1 < _position && strings != SIZE_MAX; ++i) {
					const bool separator = (i - from) % 2 == 1;
					if (_tokens[i].kind != (separator ? TokenKind::Comma : TokenKind::StringLiteral)) {
						strings = SIZE_MAX;
					} else if (!separator) {
						++strings;
					}
				}
				if (strings != SIZE_MAX && _position - 1 - from != (strings ? 2 * strings - 1 : 0)) {
					strings = SIZE_MAX;
				}
			}
			if (name == "packed") {
				if (!packed) {
					throw CompileError("packed is lowered on the definition of a struct and on a field, after its name; "
						"here it is not");
				}
				if (parenthesised) {
					throw CompileError("'packed' attribute takes no arguments");
				}
				*packed = true;
			} else if (name == "unused" || name == "used" || name == "noreturn" || name == "const") {
				if (strings != 0) {
					throw CompileError("'" + name + "' attribute takes no arguments");
				}
			} else if (name == "deprecated") {
				if (strings == SIZE_MAX || strings > 2) {
					throw CompileError("'deprecated' attribute requires a string");
				}
			} else if (name == "visibility") {
				if (strings != 1) {
					throw CompileError(strings == SIZE_MAX ? "'visibility' attribute requires a string"
						: "'visibility' attribute takes one argument");
				}
			} else {
				throw CompileError("the attribute \"" + name + "\" is not lowered; aligned is, and unused, used, deprecated, "
					"visibility, noreturn and const are dropped");
			}
		}
		expect(TokenKind::RParen, "to close the attribute");
		expect(TokenKind::RParen, "to close the attribute list");
	}
	return result;
}

// What follows "struct" in a definition, ahead of its name: alignas and __attribute__((aligned)), in any order,
// or nothing.
Parser::StructHead Parser::parseAlignmentSpecifiers(AttributeTarget target, bool allowPacked) {
	StructHead head;
	for (;;) {
		skipStandardAttributes(target, true);
		if (atKeyword("alignas") && lookahead().kind == TokenKind::LParen) {
			head.requested = std::max(head.requested.value_or(0), *parseAlignasList());
		} else if (atKeyword("__attribute__") && lookahead().kind == TokenKind::LParen) {
			head.aligned = std::max(head.aligned, parseGnuAlignedList(allowPacked ? &head.packed : nullptr));
		} else {
			return head;
		}
	}
}

Parser::StructHead Parser::parseStructHeadAlignment(bool allowPacked) {
	const StructHead head = parseAlignmentSpecifiers(AttributeTarget::FunctionOrType, allowPacked);
	skipStandardAttributes(AttributeTarget::FunctionOrType);
	return head;
}

// Apple compares the alignment a declaration asks for (its alignas, raised by its aligned attribute) with what the
// earlier ones asked for (every alignas and aligned of the tag), but only once some declaration had an alignas.
// A class template declaration whose alignas or aligned depends on a parameter takes no part: clang merges nothing
// into it and nothing out of it (mergeAlignedAttrs returns at a dependent alignment), so the declarations after it
// start over. Only the rule that an alignas after the definition needs an alignment on the definition reads it.
uint32_t Parser::noteTagDeclaration(const std::string& tag, std::optional<uint32_t> requested, uint32_t aligned,
	bool isDefinition, bool dependent) {
	TagAlignment& state = _tagAlignments[tag];
	// A second definition is the redefinition error's to report.
	if (!(isDefinition && state.defined)) {
		const std::string onDefinition = "'alignas' must be specified on definition if it is specified on any "
			"declaration of \"" + tag + "\"";
		if (!isDefinition && requested && state.defined && !state.definitionAligned) {
			throw CompileError(onDefinition);
		}
		if (dependent) {
			state.given = false;
			state.effective = 0;
			state.attribute = 0;
		} else {
			if (isDefinition && !requested && state.given) {
				throw CompileError(onDefinition);
			}
			if (requested && state.given) {
				const uint32_t effective = std::max(*requested, aligned);
				// An ignored or zero alignas on a definition after a real one counts as 1, as in Apple.
				const bool differs = (isDefinition && effective == 0 && state.effective != 0)
					|| (effective != 0 && state.effective != 0 && effective != state.effective);
				if (differs) {
					throw CompileError("redeclaration of \"" + tag + "\" has different alignment requirement ("
						+ std::to_string(effective ? effective : 1) + " vs " + std::to_string(state.effective) + ")");
				}
			}
			state.effective = std::max({ state.effective, requested.value_or(0), aligned });
			state.given = state.given || requested.has_value();
		}
	}
	if (!dependent) {
		state.attribute = std::max(state.attribute, aligned);
	}
	if (isDefinition && !state.defined) {
		state.defined = true;
		state.definitionAligned = dependent || requested.has_value() || state.attribute != 0;
	}
	return state.attribute;
}

void Parser::noteTagKind(const std::string& tag, bool isUnion) {
	if (_tagIsUnion.emplace(tag, isUnion).first->second != isUnion) {
		throw CompileError("use of \"" + tag + "\" with tag type that does not match previous declaration");
	}
}

StructDecl Parser::parseStructDeclaration(bool isUnion) {
	StructDecl decl;
	decl.isUnion = isUnion;

	const StructHead head = parseStructHeadAlignment(true);
	decl.alignment = head.requested.value_or(0);
	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected a struct name, found " + std::string(tokenKindName(kind())));
	}

	decl.name = qualify(std::string(advance().text));
	noteTagKind(decl.name, isUnion);
	if ((head.requested || head.aligned) && !at(TokenKind::LBrace) && !at(TokenKind::Colon)) {
		throw CompileError("alignas on the declaration of \"" + decl.name + "\" without a body; it goes on the definition");
	}
	parseStructBody(decl, noteTagDeclaration(decl.name, head.requested, head.aligned, true), head.packed);
	match(TokenKind::Semicolon);

	return decl;
}

// From the base list to the closing brace. A typedef reads the declarator after
// that brace, so the semicolon is the caller's.
void Parser::parseStructBody(StructDecl& decl, uint32_t headAligned, bool headPacked) {
	const StructDecl* const enclosing = _structBody;
	_structBody = &decl;
	struct Restore {
		const StructDecl*& slot;
		const StructDecl* value;
		~Restore() { slot = value; }
	} restore { _structBody, enclosing };
	decl.isPacked = headPacked;
	if (at(TokenKind::Colon)) {
		// Inheritance is not part of the subset; consume the base list so the
		// error names something useful rather than a stray colon.
		advance();
		if (!atKeyword("public") && !atKeyword("private") && !atKeyword("protected")) {
			throw CompileError("struct inheritance is not supported (in \"" + decl.name + "\")");
		}
		advance();
		advance();
	}

	expect(TokenKind::LBrace, "to open a struct body");

	// Holds the bare names of the member types, once there is one, so the fields after it can spell them.
	std::optional<LocalScope> memberScope;
	if (decl.isUnion) {
		parseUnionMembers(decl, memberScope);
	}
	while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile)) {
		parseStructItem(decl, memberScope);
	}

	expect(TokenKind::RBrace, "to close a struct body");
	if (atKeyword("alignas") && lookahead().kind == TokenKind::LParen) {
		throw CompileError("alignas after the closing brace of \"" + decl.name + "\"; write it after \"struct\"");
	}
	const uint32_t suffixAligned = parseGnuAlignedList(&decl.isPacked);
	if (decl.alignment) {
		checkMinimumAlignment(decl.alignment, naturalAlignment(decl, 0, _unit), "the struct \"" + decl.name + "\"");
	}
	decl.alignment = std::max({ decl.alignment, headAligned, suffixAligned });
	if (decl.isUnion && decl.isPacked) {
		throw CompileError("packed on the union \"" + decl.name + "\" is not lowered; write it on the struct around it");
	}
}

// One member declaration of a struct body: a member type, a function, an anonymous union, or fields.
// memberScope holds the bare names of the member types, once there is one, so the fields after it can spell them.
void Parser::parseStructItem(StructDecl& decl, std::optional<LocalScope>& memberScope, bool inUnion) {
	// "[[maybe_unused]] alignas(16) uint a;", "... typedef" and "... union {...};": ahead of a member that is no function.
	if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
		size_t lists = 0;
		while (const size_t list = attributeTokensAhead(lists)) {
			lists += list;
		}
		const std::string_view next = lookahead(lists).text;
		if (next == "alignas" || next == "typedef" || next == "union") {
			skipStandardAttributes(next == "union" ? AttributeTarget::FunctionOrType : AttributeTarget::Declaration);
		}
	}
	// A leading alignas applies to every declarator of a field declaration, and to nothing else.
	const std::optional<uint32_t> leading = parseAlignasList();
	const std::string misplaced = "alignas on something that is not a data member of \"" + decl.name + "\"";
	if (leading && (atAnonymousAggregate() || atStructMemberType() || atKeyword("template"))) {
		throw CompileError(misplaced);
	}
	if (atAnonymousAggregate()) {
		parseAnonymousAggregate(decl, memberScope, false);
		return;
	}
	if (atStructMemberType()) {
		if (!memberScope) {
			memberScope.emplace(*this);
		}
		parseStructMemberType(decl);
		return;
	}
	if (parseStructFunction(decl)) {
		if (leading) {
			throw CompileError(misplaced);
		}
		return;
	}

	skipStandardAttributes(AttributeTarget::Declaration);
	// "float x, y;" : each declarator after the first starts from the type
	// before the first one's stars, and has its own attributes.
	Type base;
	// A texture or sampler member is lowered as a thread pointer only: a struct of them is a set of names for
	// descriptors, resolved while compiling (see the emitter's resource structs).
	const Type shared = parseType(true, false, &base);
	if (shared.isStatic) {
		if (leading) {
			throw CompileError(misplaced);
		}
		if (inUnion) {
			throw CompileError("a static data member in an anonymous union of \"" + decl.name + "\" is not allowed");
		}
		parseStaticDataMembers(decl, memberScope, shared, base);
		return;
	}
	for (bool first = true;; first = false) {
		StructField field;
		field.type = shared;
		if (!first) {
			field.type = base;
			parseDeclaratorStars(field.type);
		}
		// "float(a);" declares a, as it does in a function.
		if (atParenthesizedDeclarator()) {
			field.name = parseDeclaratorName();
		} else {
			expectFieldName(field.name);
		}
		skipStandardAttributes(AttributeTarget::Declaration, true);
		if (field.name == "alignas" && at(TokenKind::LParen)) {
			throw CompileError("alignas between the type and the name of a member of \"" + decl.name
				+ "\"; write it before the type, or after the name and before any array length");
		}
		if (isStaticMember(decl.name + "::" + field.name)) {
			throw CompileError("duplicate member \"" + field.name + "\" in \"" + decl.name + "\"");
		}
		if (at(TokenKind::LParen)) {
			throw CompileError("a member function is not lowered yet (\"" + field.name + "\" in \"" + decl.name + "\")");
		}
		if (field.name == "operator") {
			throw CompileError("an operator overload is not lowered (in \"" + decl.name + "\")");
		}
		if (field.type.isPointer && (!first || at(TokenKind::Comma))) {
			throw CompileError("a pointer member (\"" + field.name + "\" in \"" + decl.name + "\") declared "
				"with several declarators is not lowered yet; declare each on its own line");
		}

		const std::optional<uint32_t> trailing = at(TokenKind::LParen) ? std::nullopt : parseAlignasList();
		field.alignment = std::max(leading.value_or(0), trailing.value_or(0));
		uint32_t gnuAligned = parseGnuAlignedList(&field.isPacked);

		// The brackets before the name, as in "float[2] a;", are not C++, and
		// would otherwise be joined or dropped by the suffix read below.
		if (field.type.arrayLength && !field.type.isStdArray && !base.arrayLength) {
			throw CompileError("the array member \"" + field.name + "\" of \"" + decl.name
				+ "\" puts its length before the name; write the length after it, as in float a[2]");
		}
		if (field.type.isStdArray && !field.type.isPointer && at(TokenKind::LBracket)
			&& lookahead().kind != TokenKind::LBracket) {
			throw CompileError("the member \"" + field.name + "\" of \"" + decl.name
				+ "\" is an array of array<T, N>, which is not lowered");
		}
		if (field.type.isStdArray && field.type.isPointer) {
			throw CompileError("the member \"" + field.name + "\" of \"" + decl.name
				+ "\" is a pointer to array<T, N>, which is not lowered");
		}
		if (field.type.isStdArray ? false : parseArrayDimensions(field.type)) {
			throw CompileError("the array member \"" + field.name + "\" of \"" + decl.name
				+ "\" needs a length: a member cannot be an array of unknown size");
		}

		// An attribute list and an array suffix both open with a bracket, but an
		// attribute list opens with two, which is what tells them apart.
		const bool arrayBeforeAttributes = field.type.arrayLength.has_value();
		if (arrayBeforeAttributes) {
			skipStandardAttributes(AttributeTarget::None, true);
		}
		if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
			field.attributes = parseFieldAttributes();
			const bool buffer = field.type.isPointer && field.type.resource == ResourceKind::None;
			if ((field.attributes.bufferIndex && !buffer)
				|| (field.attributes.textureIndex && (field.type.isPointer || !field.type.isTexture()))
				|| (field.attributes.samplerIndex && (field.type.isPointer
					|| field.type.resource != ResourceKind::Sampler))) {
				throw CompileError("the member \"" + field.name + "\" of \"" + decl.name + "\" is a "
					+ typeName(field.type) + ", which its [[buffer]], [[texture]] or [[sampler]] attribute is not "
					"valid for");
			}
			// Apple's grammar puts the length of a [[clip_distance]] array after the attribute and
			// refuses "float c[2] [[clip_distance]]" ("attribute cannot be applied to types").
			if (arrayBeforeAttributes && field.attributes.clipDistance) {
				throw CompileError("the array member \"" + field.name + "\" of \"" + decl.name
					+ "\" has [[clip_distance]] after its length; write the length after the attribute, "
					"as float " + field.name + " [[clip_distance]] [N]");
			}
			if (!arrayBeforeAttributes && parseArrayDimensions(field.type)) {
				throw CompileError("the array member \"" + field.name + "\" of \"" + decl.name
					+ "\" needs a length: a member cannot be an array of unknown size");
			}
		}
		gnuAligned = std::max(gnuAligned, parseGnuAlignedList(&field.isPacked));
		if (atKeyword("alignas") && lookahead().kind == TokenKind::LParen) {
			throw CompileError("alignas after the array length or the attributes of \"" + field.name + "\" in \""
				+ decl.name + "\"; write it before the type, or after the name and before any array length");
		}
		if (field.alignment) {
			checkMinimumAlignment(field.alignment, alignofType(field.type, _unit), "the member \"" + field.name + "\"");
		}
		field.alignment = std::max(field.alignment, gnuAligned);
		// A member of an aligned typedef or enum starts on that alignment, as one with its own aligned does.
		if (field.type.aligned && !field.type.isPointer) {
			Type plain = field.type;
			plain.aligned = 0;
			if (sizeofType(plain, _unit) != sizeofType(field.type, _unit)) {
				throw CompileError("the array member \"" + field.name + "\" of \"" + decl.name + "\" has elements of a "
					"type aligned to " + std::to_string(field.type.aligned) + " whose total size is not a multiple of "
					"it; Apple pads such an array, which is not lowered");
			}
			field.alignment = std::max(field.alignment, field.type.aligned);
		}
		(*_structMembers)[kMemberNameKey + decl.name + "::" + field.name];
		decl.fields.push_back(std::move(field));
		if (!match(TokenKind::Comma)) {
			break;
		}
	}

	match(TokenKind::Semicolon);
}

bool Parser::isStaticMember(const std::string& name) const {
	// A struct and a namespace cannot share a name, so a variable declared inside a struct's is its static member.
	const auto declared = _declared.find(name);
	return declared != _declared.end() && declared->second == "variable";
}

bool Parser::findDependentMember(const std::string& name) {
	const auto member = _structMembers->find(name);
	if (member != _structMembers->end() && (member->second.staticFunction || member->second.objectFunction)) {
		// Overloads that differ in taking an object could not be told apart once named without one.
		if (member->second.objectFunction) {
			return false;
		}
		if (member->second.functionTemplate) {
			_unit.functionTemplates.insert(name);
		}
		return true;
	}
	if (member != _structMembers->end() && !_declared.count(name)) {
		const StructMember& found = member->second;
		_declared[name] = found.alias ? "typedef" : found.enumerator ? "enum constant" : "variable";
		if (found.alias) {
			_typedefs[name] = *found.alias;
		}
		if (found.enumerator) {
			_enumConstants[name] = *found.enumerator;
		}
		if (found.value) {
			_constantInts[name] = *found.value;
		}
		if (found.array) {
			_constantIntArrays[name] = *found.array;
		}
	}
	const auto declared = _declared.find(name);
	return declared != _declared.end() && (declared->second == "variable" || declared->second == "typedef"
		|| declared->second == "enum constant");
}

void Parser::parseStaticDataMembers(const StructDecl& decl, std::optional<LocalScope>& memberScope, const Type& shared,
	const Type& base) {
	if (decl.name.empty()) {
		throw CompileError("a static data member of an unnamed struct is not lowered");
	}
	if (!memberScope) {
		memberScope.emplace(*this);
	}
	bool first = true;
	do {
		VariableDeclaration declaration;
		declaration.type = first ? shared : base;
		if (!first) {
			parseDeclaratorStars(declaration.type);
		}
		first = false;
		if (kind() != TokenKind::Identifier && !atParenthesizedDeclarator()) {
			throw CompileError("a static data member of \"" + decl.name + "\" that is not a plain constant (a reference, "
				"for one) is not lowered");
		}
		const std::string bare = parseDeclaratorName();
		const std::string quoted = "the static data member \"" + bare + "\" of \"" + decl.name + "\"";
		const Type& type = declaration.type;
		if (type.addressSpace != AddressSpace::Constant || type.isPointer || type.resource != ResourceKind::None) {
			throw CompileError(quoted + " is not a constant; only \"static constant\" and \"static constexpr constant\" "
				"values are lowered");
		}
		if (type.namedType == decl.name) {
			throw CompileError(quoted + " has the type of the struct it is in, which is not lowered");
		}
		for (const StructField& field: decl.fields) {
			if (field.name == bare) {
				throw CompileError("duplicate member \"" + bare + "\" in \"" + decl.name + "\"");
			}
		}
		const auto noInitialiser = [&] {
			return CompileError(quoted + " has no initialiser; a value given outside the class is not lowered");
		};
		if (!at(TokenKind::Assign) && !at(TokenKind::LBrace) && !at(TokenKind::LBracket)) {
			throw noInitialiser();
		}
		declaration.name = decl.name + "::" + bare;
		declaration.isStaticMember = true;
		declareName(declaration.name, "variable");
		_blocks.back().names[bare] = declaration.name;
		_memberTypeNames[decl.name].emplace_back(bare, declaration.name);
		const size_t initialiser = _position;
		_unit.globals.push_back(parseGlobalDeclarator(std::move(declaration)));
		// The member's name would otherwise find a file-scope one (Apple: invalid use of non-static data member).
		for (size_t i = initialiser; i < _position; ++i) {
			const TokenKind before = _tokens[i - 1].kind;
			if (_tokens[i].kind != TokenKind::Identifier || before == TokenKind::Dot || before == TokenKind::Arrow
				|| before == TokenKind::ColonColon || _tokens[i + 1].kind == TokenKind::ColonColon) {
				continue;
			}
			for (const StructField& field: decl.fields) {
				if (field.name == _tokens[i].text) {
					throw CompileError(quoted + " names the non-static data member \"" + field.name
						+ "\", which is not a constant");
				}
			}
		}
		// An attribute list in the initialiser's place reads as a function constant, which has none.
		if (!_unit.globals.back().initializer) {
			throw noInitialiser();
		}
		recordConstant(_unit.globals.back(), false);
		StructMember& member = (*_structMembers)[decl.name + "::" + bare];
		if (const Type& type = _unit.globals.back().type; !type.isAuto) {
			member.object = type;
		}
		if (const auto value = _constantInts.find(decl.name + "::" + bare); value != _constantInts.end()) {
			member.value = value->second;
		}
		if (const auto array = _constantIntArrays.find(decl.name + "::" + bare); array != _constantIntArrays.end()) {
			member.array = array->second;
		}
	} while (match(TokenKind::Comma));
	expect(TokenKind::Semicolon, "after a static data member");
}

// "[__extension__] union { ... };" or "struct { ... };" in a struct body, without a declarator.
bool Parser::atAnonymousAggregate() const {
	const size_t keyword = atKeyword("__extension__") ? 1 : 0;
	return (lookahead(keyword).kind == TokenKind::Identifier
		&& (lookahead(keyword).text == "union" || lookahead(keyword).text == "struct"))
		&& lookahead(keyword + 1 + alignasTokensAhead(keyword + 1)).kind == TokenKind::LBrace;
}

// An anonymous union's members become the struct's own fields, laid out over one another (see StructField). Each
// declaration, or each anonymous struct, in the union is one alternative. An anonymous struct outside a union, a
// union nested in a union, and a union with a declarator or a tag are not lowered.
void Parser::parseAnonymousAggregate(StructDecl& decl, std::optional<LocalScope>& memberScope, bool inUnion) {
	matchIdentifier("__extension__");
	const bool isUnion = current().text == "union";
	advance();
	const StructHead head = parseStructHeadAlignment();
	const size_t first = decl.fields.size();
	advance();
	if (!isUnion && !inUnion) {
		throw CompileError("an anonymous struct in the body of \"" + decl.name + "\" is not lowered; only an anonymous "
			"struct inside an anonymous union is");
	}
	if (isUnion) {
		parseUnionMembers(decl, memberScope);
	} else {
		while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile)) {
			if (atAnonymousAggregate()) {
				parseAnonymousAggregate(decl, memberScope, false);
			} else {
				parseStructItem(decl, memberScope, true);
			}
		}
	}
	expect(TokenKind::RBrace, "to close a union body");
	// An aligned before or after the body raises as an alignas does, and is not held to the natural alignment.
	const uint32_t aligned = std::max(head.aligned, parseGnuAlignedList());
	if (head.requested || aligned) {
		if (decl.fields.size() == first) {
			throw CompileError("alignas on an empty anonymous " + std::string(isUnion ? "union" : "struct") + " in \""
				+ decl.name + "\"");
		}
		if (head.requested) {
			checkMinimumAlignment(*head.requested, naturalAlignment(decl, first, _unit),
				isUnion ? "the anonymous union" : "the anonymous struct");
		}
		for (size_t i = first; i < decl.fields.size(); ++i) {
			(isUnion ? decl.fields[i].unionAlignment : decl.fields[i].alternativeAlignment)
				= std::max(head.requested.value_or(0), aligned);
		}
	}
	if (kind() == TokenKind::Identifier) {
		throw CompileError("a union member with a declarator (\"" + std::string(current().text) + "\" in \"" + decl.name
			+ "\") is not lowered; only an anonymous union is");
	}
	expect(TokenKind::Semicolon, "after a union in a struct body");
}

// The members of a union, up to its closing brace: fields of decl laid out over one another, each declaration or
// anonymous struct being one alternative. The union is an anonymous one, or the whole body of "union U {...}".
void Parser::parseUnionMembers(StructDecl& decl, std::optional<LocalScope>& memberScope) {
	const uint32_t id = ++decl.unionCount;
	uint32_t alternatives = 0;
	while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile)) {
		const size_t before = decl.fields.size();
		const bool aggregate = atAnonymousAggregate();
		if (aggregate) {
			parseAnonymousAggregate(decl, memberScope, true);
		} else {
			parseStructItem(decl, memberScope, true);
		}
		for (size_t i = before; i < decl.fields.size(); ++i) {
			if (decl.fields[i].unionId != 0) {
				throw CompileError("a union nested in a union of \"" + decl.name + "\" is not lowered");
			}
			decl.fields[i].unionId = id;
			decl.fields[i].alternative = aggregate ? alternatives : alternatives + static_cast<uint32_t>(i - before);
		}
		alternatives += aggregate ? 1 : static_cast<uint32_t>(decl.fields.size() - before);
	}
}

// The number of tokens of the attribute that starts "offset" tokens ahead, "__attribute__((...))" or "[[...]]", or
// zero when none does.
size_t Parser::attributeTokensAhead(size_t offset) const {
	const bool gnu = lookahead(offset).kind == TokenKind::Identifier && lookahead(offset).text == "__attribute__"
		&& lookahead(offset + 1).kind == TokenKind::LParen;
	const bool standard = lookahead(offset).kind == TokenKind::LBracket && lookahead(offset + 1).kind == TokenKind::LBracket;
	if (!gnu && !standard) {
		return 0;
	}
	const TokenKind open = gnu ? TokenKind::LParen : TokenKind::LBracket;
	const TokenKind close = gnu ? TokenKind::RParen : TokenKind::RBracket;
	int depth = 0;
	for (size_t i = offset + (gnu ? 1 : 0); lookahead(i).kind != TokenKind::EndOfFile; ++i) {
		depth += lookahead(i).kind == open ? 1 : lookahead(i).kind == close ? -1 : 0;
		if (depth == 0) {
			return i + 1 - offset;
		}
	}
	return 0;
}

// "struct S s;" in a body: the keyword, the tag of a struct defined earlier, and a declarator. "struct S {" and
// "struct S;" define or declare a tag, and are not locals.
bool Parser::atElaboratedStructLocal() {
	if (!atTagKeyword() || (lookahead().kind != TokenKind::Identifier && lookahead().kind != TokenKind::ColonColon)) {
		return false;
	}
	const size_t saved = _position;
	advance();
	size_t tokens = 0;
	const std::string tag = peekResolved(tokens);
	const TokenKind after = lookahead(tokens).kind;
	_position = saved;
	return _unit.findStruct(tag) != nullptr
		&& (after == TokenKind::Identifier || after == TokenKind::Star || after == TokenKind::Ampersand);
}

bool Parser::atLocalTagDeclaration() const {
	if (!atTagKeyword()) {
		return false;
	}
	const size_t name = 1 + alignasTokensAhead(1);
	return lookahead(name).kind == TokenKind::LBrace || (lookahead(name).kind == TokenKind::Identifier
		&& (lookahead(name + 1).kind == TokenKind::LBrace || lookahead(name + 1).kind == TokenKind::Semicolon));
}

// A struct or union declared in a block. It is one of the unit's, under a key no source spells, and the block binds
// its name to the key as it does for an alias, so the name leaves scope with the block and hides an outer one.
// "struct F;" binds the name to a key no struct has: a new incomplete type. Returns the type when declarators
// follow the body, "struct L {...} a, b;".
std::optional<Type> Parser::parseLocalTag() {
	const bool isUnion = advance().text == "union";
	const StructHead head = parseStructHeadAlignment();
	const std::string spelled = kind() == TokenKind::Identifier ? std::string(advance().text) : std::string();
	const std::string key = "<local " + std::to_string(++_localTags) + ">::" + spelled;
	std::map<std::string, std::string>& names = _blocks.back().names;
	const auto bound = names.find(spelled);
	if (bound != names.end() && _typedefs.count(bound->second)) {
		throw CompileError("redefinition of \"" + spelled + "\": declared as typedef and again as struct");
	}
	if (bound != names.end() && !bound->second.empty()) {
		noteTagKind(bound->second, isUnion);
	}
	noteTagKind(key, isUnion);
	const size_t orderBefore = _functionOrder;
	if (match(TokenKind::Semicolon)) {
		if (head.requested || head.aligned) {
			throw CompileError("alignas on the declaration of \"" + spelled + "\" without a body; it goes on the definition");
		}
		names.emplace(spelled, key);
		return std::nullopt;
	}
	if (_inInstance || _frozenClasses) {
		throw CompileError("a struct defined in the body of a function template is not lowered; define \"" + spelled
			+ "\" at file scope");
	}
	if (bound != names.end() && (bound->second.empty() || _unit.findStruct(bound->second))) {
		throw CompileError("redefinition of \"" + spelled + "\" in the same scope");
	}

	StructDecl decl;
	decl.name = key;
	decl.isUnion = isUnion;
	decl.alignment = head.requested.value_or(0);
	if (!spelled.empty()) {
		names[spelled] = key;
	}
	// The block may be the body of a member function, whose own struct these describe.
	const std::string memberStruct = std::move(_memberStruct);
	const std::map<std::string, Type>* const memberFields = _memberFields;
	std::map<std::string, bool> memberFunctions = std::move(_memberFunctions);
	std::set<std::string> memberTemplateNames = std::move(_memberTemplateNames);
	_memberStruct.clear();
	_memberFields = nullptr;
	_memberFunctions.clear();
	_memberTemplateNames.clear();
	parseStructBody(decl, head.aligned);
	if (!_pendingMemberTemplates.empty()) {
		throw CompileError("templates cannot be declared inside of a local class (\"" + spelled + "\")");
	}
	if (spelled.empty() && at(TokenKind::Semicolon)) {
		throw CompileError("an unnamed struct in a block declares nothing; give it a name or a variable");
	}
	_unit.structs.push_back(std::move(decl));
	// Its member functions are declared where the enclosing function is (the last to take an order before this
	// struct): each calls what the other can. The orders its members took are given back.
	finishStructFunctions(_unit.structs.back(), orderBefore ? orderBefore - 1 : 0);
	_functionOrder = orderBefore;
	_memberStruct = std::move(memberStruct);
	_memberFields = memberFields;
	_memberFunctions = std::move(memberFunctions);
	_memberTemplateNames = std::move(memberTemplateNames);
	if (match(TokenKind::Semicolon)) {
		return std::nullopt;
	}
	Type type;
	type.namedType = key;
	return type;
}

bool Parser::atStructMemberType() const {
	if (atKeyword("typedef") || atKeyword("using")) {
		return true;
	}
	// "enum E x;" is a field of an enum type; only a body declares the enum.
	if (!atKeyword("enum")) {
		return false;
	}
	const size_t tag = 1 + alignasTokensAhead(1);
	return lookahead(tag).kind == TokenKind::LBrace
		|| (lookahead(tag).kind == TokenKind::Identifier && lookahead(tag + 1).kind == TokenKind::LBrace);
}

// "typedef T N;", "using N = T;" or "enum [E] { ... };" in a struct body. The names are the struct's own, declared
// as "Struct::N" (where "Struct::N" in an expression or a type finds them) and bound to "N" in the scope that is open.
void Parser::parseStructMemberType(StructDecl& decl) {
	if (decl.name.empty()) {
		throw CompileError("a typedef, using declaration or enum in the body of an unnamed struct is not lowered");
	}
	const std::string prefix = decl.name + "::";
	std::vector<std::pair<std::string, std::string>>& names = _memberTypeNames[decl.name];
	const auto bind = [&](const std::string& key) {
		const std::string bare = key.substr(prefix.size());
		_blocks.back().names[bare] = key;
		names.emplace_back(bare, key);
		(*_structMembers)[kMemberNameKey + key];
	};
	if (atKeyword("enum")) {
		bool hadBody = false;
		const std::string tag = parseEnumDeclaration(hadBody, decl.name);
		expect(TokenKind::Semicolon, ("after an enum in the body of \"" + decl.name
			+ "\"; a field declared with it is not supported").c_str());
		if (!tag.empty()) {
			bind(tag);
		}
		for (auto constant = _enumConstants.lower_bound(prefix);
			constant != _enumConstants.end() && constant->first.compare(0, prefix.size(), prefix) == 0; ++constant) {
			if (constant->first.find("::", prefix.size()) == std::string::npos && constant->first != tag) {
				bind(constant->first);
			}
			// A scoped enum's enumerators too, for "T::E::v".
			if (constant->first != tag) {
				(*_structMembers)[constant->first].enumerator = constant->second;
			}
		}
		return;
	}
	const bool alias = atKeyword("using");
	advance();
	std::string name;
	Type target;
	if (alias) {
		const bool named = kind() == TokenKind::Identifier;
		if (named) {
			name = std::string(advance().text);
			skipStandardAttributes(AttributeTarget::Declaration);
		}
		if (!named || !match(TokenKind::Assign)) {
			throw CompileError("expected \"name = type\" after \"using\" in the body of \"" + decl.name + "\"");
		}
		target = parseAliasTarget();
	} else {
		target = parseAliasTarget();
		if (target.isPointer) {
			throw CompileError("a typedef of a pointer type is not supported");
		}
		name = parseTypedefDeclarator(target);
		skipStandardAttributes(AttributeTarget::Declaration);
	}
	expect(TokenKind::Semicolon, "after a type alias in a struct body");
	registerTypedef(prefix + name, target);
	(*_structMembers)[prefix + name].alias = target;
	bind(prefix + name);
}

// The member types of a struct, by their bare names, in the innermost scope.
void Parser::bindMemberTypes(const std::string& structName) {
	if (const auto found = _memberTypeNames.find(structName); found != _memberTypeNames.end()) {
		for (const auto& [bare, key]: found->second) {
			_blocks.back().names[bare] = key;
		}
	}
}

// "template <...> R f(...) const {...}" in a struct body. Like a member function it is read once the struct
// is complete, but as a function template: its tokens are kept, and a call that selects it has it read with
// its arguments bound, the object being a first parameter called this (see parseInstance).
void Parser::parseMemberTemplate(StructDecl& decl) {
	const std::string quoted = "\"" + decl.name + "\"";
	if (unqualifiedName(decl.name).empty()) {
		throw CompileError("a member function template of an unnamed struct is not lowered");
	}
	advance();
	if (!at(TokenKind::Less)) {
		throw CompileError("an explicit instantiation of a member template is not lowered (in " + quoted + ")");
	}
	if (lookahead().kind == TokenKind::Greater) {
		throw CompileError("an explicit specialization of a member template is not lowered (in " + quoted + ")");
	}
	FunctionTemplate declaration;
	declaration.line = line();
	const size_t headerStart = _position;
	parseTemplateHeader(declaration);
	rejectPack(declaration.parameters, "a member template");
	if (atKeyword("template") || atKeyword("using") || atKeyword("struct") || atKeyword("class")
		|| atKeyword("union") || atKeyword("typedef") || atKeyword("enum")) {
		throw CompileError("a member template that is not a function is not lowered (in " + quoted + ")");
	}
	size_t ahead = 0;
	for (;;) {
		if (lookahead(ahead).kind == TokenKind::LBracket && lookahead(ahead + 1).kind == TokenKind::LBracket) {
			int depth = 0;
			while (lookahead(ahead).kind != TokenKind::EndOfFile) {
				if (lookahead(ahead).kind == TokenKind::LBracket) {
					++depth;
				} else if (lookahead(ahead).kind == TokenKind::RBracket && --depth == 0) {
					++ahead;
					break;
				}
				++ahead;
			}
			continue;
		}
		if (lookahead(ahead).kind == TokenKind::Identifier && lookahead(ahead).text == "__attribute__"
			&& lookahead(ahead + 1).kind == TokenKind::LParen) {
			++ahead;
			int depth = 0;
			while (lookahead(ahead).kind != TokenKind::EndOfFile) {
				if (lookahead(ahead).kind == TokenKind::LParen) {
					++depth;
				} else if (lookahead(ahead).kind == TokenKind::RParen && --depth == 0) {
					++ahead;
					break;
				}
				++ahead;
			}
			continue;
		}
		if (lookahead(ahead).kind != TokenKind::Identifier) {
			break;
		}
		const std::string_view word = lookahead(ahead).text;
		if (word == "static") {
			declaration.staticMember = true;
			++ahead;
			continue;
		}
		if (word == "explicit" || word == "virtual" || word == "friend") {
			throw CompileError("a member template declared " + std::string(word) + " is not lowered (in " + quoted + ")");
		}
		if (word == "inline" || word == "constexpr") {
			++ahead;
			continue;
		}
		break;
	}
	if (lookahead(ahead).kind == TokenKind::Identifier && lookahead(ahead).text == unqualifiedName(decl.name)
		&& lookahead(ahead + 1).kind == TokenKind::LParen) {
		if (declaration.staticMember) {
			throw CompileError("a constructor template cannot be static (in " + quoted + ")");
		}
		declaration.constructorMember = true;
		decl.hasConstructors = true;
	}
	const std::string name = readTemplateFunction(declaration, headerStart, true);
	if (declaration.constructorMember && !declaration.hasBody) {
		throw CompileError("constructor template \"" + decl.name + "::" + name + "\" is declared and never defined");
	}
	declaration.name = decl.name + "::" + name;
	if (!declaration.constructorMember) {
		StructMember& member = (*_structMembers)[declaration.name];
		(declaration.staticMember ? member.staticFunction : member.objectFunction) = true;
		member.functionTemplate = true;
	}
	declaration.memberOf = decl.name;
	declaration.order = declaration.bodyOrder = _functionOrder++;
	declaration.globalsBefore = _unit.globals.size();
	if (declaration.constructorMember) {
		ConstructorInfo& constructors = _constructors[decl.name];
		constructors.helper = declaration.name;
		constructors.hasTemplate = true;
		_unit.functionTemplates.insert(declaration.name);
		_pendingMemberTemplates.push_back(std::move(declaration));
		return;
	}
	if (const auto earlier = _memberFunctions.find(name);
		earlier != _memberFunctions.end() && earlier->second != declaration.staticMember) {
		throw CompileError("\"" + declaration.name + "\" is declared both static and not static, which Apple takes and mslc does not lower");
	}
	_memberFunctions[name] = declaration.staticMember;
	if (declaration.staticMember) {
		_unit.functionTemplates.insert(declaration.name);
	}
	_memberTemplateNames.insert(name);
	_pendingMemberTemplates.push_back(std::move(declaration));
}

// A member that is not a field: a constructor, a member function or a member
// that cannot be lowered. False, with nothing consumed, when the member is a
// field. A function is skipped here and parsed once the struct is complete, since
// its body may name fields declared after it and the struct's own type.
bool Parser::parseStructFunction(StructDecl& decl) {
	const std::string quoted = "\"" + decl.name + "\"";
	if (atKeyword("template")) {
		parseMemberTemplate(decl);
		return true;
	}
	if (at(TokenKind::Tilde)) {
		throw CompileError("a destructor is not supported (in " + quoted + ")");
	}

	const size_t start = _position;
	size_t ahead = 0;
	for (;;) {
		if (const size_t attribute = attributeTokensAhead(ahead)) {
			ahead += attribute;
		} else if (lookahead(ahead).kind == TokenKind::Identifier
			&& (lookahead(ahead).text == "explicit" || lookahead(ahead).text == "inline"
				|| lookahead(ahead).text == "constexpr" || lookahead(ahead).text == "static")) {
			++ahead;
		} else {
			break;
		}
	}

	const std::string unqualified = unqualifiedName(decl.name);
	bool isFunction = !unqualified.empty() && lookahead(ahead).kind == TokenKind::Identifier
		&& lookahead(ahead).text == unqualified && lookahead(ahead + 1).kind == TokenKind::LParen;
	decl.hasConstructors = decl.hasConstructors || isFunction;
	bool isStatic = false;
	for (size_t i = 0; i < ahead; ++i) {
		isStatic = isStatic || lookahead(i).text == "static";
	}
	std::string functionName;
	if (!isFunction) {
		try {
			_position = start + ahead;
			// "auto f(...) -> T": parseStructMember reads the type after the parameters.
			if (atKeyword("auto") && lookahead().kind == TokenKind::Identifier) {
				advance();
			} else {
				parseType();
			}
			if (at(TokenKind::Ampersand) && lookahead().kind == TokenKind::Identifier) {
				advance();
			}
			if (atKeyword("operator")) {
				if (isStatic) {
					throw CompileError("a static operator overload is not lowered (in " + quoted + ")");
				}
				if (lookahead(1).kind == TokenKind::LBracket && lookahead(2).kind == TokenKind::RBracket
					&& lookahead(3).kind == TokenKind::LParen) {
					_position += 3; functionName = "operator[]"; isFunction = true;
				} else {
					functionName = parseOperatorName(quoted, true);
					isFunction = at(TokenKind::LParen);
				}
			} else if (kind() == TokenKind::Identifier) {
				functionName = std::string(advance().text);
				isFunction = at(TokenKind::LParen);
			}
		} catch (const ClassTemplateError&) {
			throw;
		} catch (const CompileError& error) {
			if (std::string_view(error.what()).find("operator overload") != std::string_view::npos) {
				throw;
			}
		}
		_position = start;
	}
	if (!isFunction) {
		return false;
	}
	if (unqualified.empty()) {
		throw CompileError("a member function or constructor of an unnamed struct is not lowered");
	}

	size_t depth = 0;
	bool initialisers = false;
	while (!at(TokenKind::EndOfFile)) {
		initialisers = initialisers || (depth == 0 && at(TokenKind::Colon));
		const TokenKind before = _tokens[_position - 1].kind;
		if (initialisers && depth == 0 && at(TokenKind::LBrace)
				&& (before == TokenKind::Identifier || before == TokenKind::Greater)) {
			// "member{value}" in the initialiser list; the body follows a ")" or a "}".
			skipBalanced(TokenKind::LBrace, TokenKind::RBrace);
			continue;
		}
		if (at(TokenKind::LParen)) {
			++depth;
		} else if (at(TokenKind::RParen) && depth > 0) {
			--depth;
		} else if (depth == 0 && at(TokenKind::Semicolon)) {
			advance();
			break;
		} else if (depth == 0 && at(TokenKind::LBrace)) {
			for (size_t open = 0; !at(TokenKind::EndOfFile); advance()) {
				open += at(TokenKind::LBrace);
				open -= at(TokenKind::RBrace);
				if (open == 0) {
					advance();
					break;
				}
			}
			break;
		}
		advance();
	}

	_pendingMembers.push_back(start);
	if (!functionName.empty()) {
		_memberFunctions[functionName] = isStatic;
		// Known from here, for a template that a member above this one instantiates.
		StructMember& member = (*_structMembers)[decl.name + "::" + functionName];
		(isStatic ? member.staticFunction : member.objectFunction) = true;
	}
	return true;
}

std::string Parser::unqualifiedName(const std::string& name) {
	const size_t tail = name.rfind("::");
	return tail == std::string::npos ? name : name.substr(tail + 2);
}

void Parser::finishStructFunctions(StructDecl& decl, std::optional<size_t> order) {
	const std::vector<size_t> starts = std::move(_pendingMembers);
	_pendingMembers.clear();
	std::vector<FunctionTemplate> templates = std::move(_pendingMemberTemplates);
	_pendingMemberTemplates.clear();
	if (starts.empty() && templates.empty()) {
		return;
	}

	_memberStruct = decl.name;
	std::map<std::string, Type> fields;
	std::vector<std::string> fieldOrder;
	for (const StructField& field: decl.fields) {
		fields.emplace(field.name, field.type);
		fieldOrder.push_back(field.name);
	}

	const size_t resume = _position;
	const size_t helpersBefore = _unit.helpers.size();
	const size_t templatesBefore = _unit.templates.size();
	_memberFields = &fields;
	std::optional<LocalScope> memberScope;
	if (_memberTypeNames.count(decl.name)) {
		memberScope.emplace(*this);
		bindMemberTypes(decl.name);
	}
	for (const size_t start: starts) {
		noteConstructor(decl, start);
	}
	const size_t constructorsFrom = _unit.helpers.size();
	for (const size_t start: starts) {
		parseStructMember(decl, start);
	}
	_memberFields = nullptr;
	// A copy of a struct does not yet run its copy constructor everywhere (#559), so one is lowered only
	// where it is the only constructor, as before overloading.
	size_t built = 0;
	const FunctionDecl* copy = nullptr;
	for (size_t i = constructorsFrom; i < _unit.helpers.size(); ++i) {
		const FunctionDecl& member = _unit.helpers[i];
		if (member.isConstructor && member.returnType.namedType == decl.name) {
			++built;
			copy = isCopyConstructor(member) ? &member : copy;
		}
	}
	if (copy && (built > 1 || copy->isDeleted)) {
		throw CompileError(std::string(copy->isDeleted ? "a deleted copy constructor"
			: "a copy constructor beside another constructor") + " is not lowered yet (in \"" + decl.name + "\")");
	}
	const size_t structOrder = order ? *order : _functionOrder++;
	for (size_t i = helpersBefore; i < _unit.helpers.size(); ++i) {
		if (!_instanceHelpers.count(i)) {
			FunctionDecl& member = _unit.helpers[i];
			member.order = structOrder;
			for (Parameter& parameter: member.parameters) {
				if (parameter.hasDefault) {
					parameter.defaultOrder = structOrder;
				}
			}
		}
	}
	// So is a generic lambda of a member function, whose operator() is a template.
	for (size_t i = templatesBefore; i < _unit.templates.size(); ++i) {
		FunctionTemplate& call = _unit.templates[i];
		if (call.lambda && !call.instanceStamped) {
			call.order = call.bodyOrder = structOrder;
		}
	}
	// A member template is read where the struct ends, with every member it can name in hand.
	if (!templates.empty()) {
		const std::shared_ptr<const void> names = captureNames();
		for (FunctionTemplate& member: templates) {
			member.order = member.bodyOrder = structOrder;
			member.names = names;
			member.memberFieldOrder = fieldOrder;
			member.memberFields = fields;
			member.memberFunctions = _memberFunctions;
			member.spellings = _spellings;
			_unit.templates.push_back(std::move(member));
		}
	}
	_memberFunctions.clear();
	_position = resume;
	const auto made = _constructors.find(decl.name);
	decl.trivialDefault = made != _constructors.end() && made->second.hasDefault && !made->second.acceptsZero;
	decl.ambiguousDefault = made != _constructors.end() && made->second.hasDefault && made->second.acceptsZero;
}


bool Parser::skipMemberSpecifiers(bool& isStatic, bool* isConstexpr) {
	bool isExplicit = false;
	// The attributes that steer inlining are dropped, as ahead of a helper function; any other is refused.
	for (;;) {
		if (atKeyword("__attribute__") && lookahead().kind == TokenKind::LParen) {
			skipFunctionAttribute();
		} else if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
			skipStandardFunctionAttribute(false);
		} else if (atKeyword("explicit") || atKeyword("inline") || atKeyword("constexpr") || atKeyword("static")) {
			isStatic = isStatic || atKeyword("static");
			isExplicit = isExplicit || atKeyword("explicit");
			if (isConstexpr && atKeyword("constexpr")) {
				*isConstexpr = true;
			}
			advance();
		} else {
			return isExplicit;
		}
	}
}

// What a call has to know of a constructor before any body is read.
void Parser::noteConstructor(const StructDecl& decl, size_t start) {
	_position = start;
	bool isStatic = false;
	skipMemberSpecifiers(isStatic);
	const std::string tag = unqualifiedName(decl.name);
	if (!atKeyword(tag.c_str()) || lookahead().kind != TokenKind::LParen) {
		return;
	}
	advance();
	advance();
	if (atKeyword("void") && lookahead().kind == TokenKind::RParen) {
		advance();
	}
	ConstructorInfo& info = _constructors[decl.name];
	info.helper = decl.name + "::" + tag;
	if (at(TokenKind::RParen)) {
		advance();
		const bool trivial = at(TokenKind::Semicolon)
			|| (at(TokenKind::Assign) && lookahead().kind == TokenKind::Identifier && lookahead().text == "default")
			|| (at(TokenKind::LBrace) && lookahead().kind == TokenKind::RBrace);
		info.hasDefault = info.hasDefault || trivial;
		info.acceptsZero = info.acceptsZero || !trivial;
		info.hasNonTemplate = info.hasNonTemplate || !trivial;
		return;
	}
	info.hasNonTemplate = true;
	// Defaults are contiguous, so every parameter has one if the first does.
	int depth = 0;
	int angles = 0;
	for (; !at(TokenKind::EndOfFile); advance()) {
		if (depth == 0 && angles == 0) {
			if (at(TokenKind::Assign)) {
				info.acceptsZero = true;
				return;
			}
			if (at(TokenKind::Comma) || at(TokenKind::RParen)) {
				return;
			}
		}
		depth += at(TokenKind::LParen) || at(TokenKind::LBracket) || at(TokenKind::LBrace);
		depth -= at(TokenKind::RParen) || at(TokenKind::RBracket) || at(TokenKind::RBrace);
		angles += at(TokenKind::Less);
		angles -= at(TokenKind::Greater) ? 1 : at(TokenKind::ShiftRight) ? 2 : 0;
	}
}

// "const thread" and the like after a member function's parameters: how it takes "this". Without const the
// object is a reference, so that writes through it reach the caller's variable.
void Parser::parseObjectQualifiers(Parameter& object, const std::string& quoted) {
	bool sawConst = false;
	AddressSpace space = AddressSpace::None;
	for (; kind() == TokenKind::Identifier; advance()) {
		const std::string_view word = current().text;
		if (word == "const") {
			if (sawConst) { throw CompileError("duplicate 'const' qualifier on " + quoted); }
			sawConst = true;
		} else if (word == "volatile") {
			throw CompileError("a volatile member function is not lowered (" + quoted + ")");
		} else if (const auto found = addressSpaceFor(word)) {
			if (space != AddressSpace::None) { throw CompileError("duplicate address-space qualifier on " + quoted); }
			if (*found != AddressSpace::Thread && *found != AddressSpace::Constant && *found != AddressSpace::Device
				&& *found != AddressSpace::Threadgroup) {
				throw CompileError(quoted + " is qualified " + std::string(word)
					+ "; only thread, constant, device and threadgroup member functions are lowered");
			}
			space = *found;
		} else { break; }
	}
	object.type.isConst = sawConst;
	object.type.addressSpace = space == AddressSpace::None ? AddressSpace::Thread : space;
	object.isReference = (space != AddressSpace::None && space != AddressSpace::Thread) || !sawConst;
}

// One member function or constructor, lowered to a helper function named
// "Struct::member" in the helper list. A member function takes its object by
// value as a first parameter called this; a constructor takes its own parameters,
// declares a local this, assigns its initialiser list in field order, runs its
// body and returns the object.
void Parser::parseStructMember(const StructDecl& decl, size_t start) {
	_position = start;
	const std::string tag = unqualifiedName(decl.name);
	bool isStatic = false;
	FunctionDecl fn;
	const bool isExplicit = skipMemberSpecifiers(isStatic, &fn.isConstexpr);

	fn.line = line();
	Type self;
	self.namedType = decl.name;
	const bool isConstructor = atKeyword(tag.c_str()) && lookahead().kind == TokenKind::LParen;
	std::string memberName = tag;
	bool referenceReturn = false;
	const bool autoReturn = !isConstructor && atKeyword("auto");
	if (isConstructor) {
		fn.returnType = self;
		fn.isConstructor = true;
		fn.isExplicit = isExplicit;
		advance();
	} else {
		fn.returnType = autoReturn ? deducedReturnType() : parseType();
		referenceReturn = at(TokenKind::Ampersand) && lookahead().kind == TokenKind::Identifier;
		if (referenceReturn) {
			advance();
		}
		if (atKeyword("operator") && lookahead().kind == TokenKind::LBracket) {
			advance();
			expect(TokenKind::LBracket, "after 'operator'");
			expect(TokenKind::RBracket, "after '['");
			memberName = "operator[]";
		} else if (atKeyword("operator")) {
			memberName = parseOperatorName("\"" + decl.name + "\"", true);
		} else {
			memberName = std::string(advance().text);
		}
	}
	advance();

	fn.name = decl.name + "::" + memberName;
	const std::string quoted = std::string(isConstructor ? "constructor \"" : "member function \"") + fn.name + "\"";
	if (referenceReturn) {
		takeReferenceReturn(fn, quoted);
	}
	rejectUnloweredReturn(fn.returnType, quoted);
	fn.order = _functionOrder++;
	fn.globalsBefore = _unit.globals.size();
	declareName(fn.name, "function");
	if (!isConstructor) {
		StructMember& member = (*_structMembers)[fn.name];
		(isStatic ? member.staticFunction : member.objectFunction) = true;
	}

	const LocalScope parameters(*this);
	if (!isStatic) {
		declareLocal("this");
	}
	if (!isStatic && !isConstructor) {
		Parameter object;
		object.type = self;
		object.name = "this";
		fn.parameters.push_back(std::move(object));
	}
	parseHelperParameters(fn, quoted);
	if (memberName == "operator[]" && fn.parameters.size() != 2) {
		throw CompileError(quoted + " must take exactly one parameter");
	}
	if (memberName.compare(0, 8, "operator") == 0 && memberName != "operator[]" && memberName != "operator()") {
		requireOperatorSignature(fn, quoted, true);
	}

	std::vector<std::pair<std::string, ExpressionPtr>> initialisers;
	// ": S(...)", which builds the whole object by another constructor.
	ExpressionPtr delegated;
	bool delegates = false;
	if (isConstructor && match(TokenKind::Colon)) {
		do {
			if (kind() != TokenKind::Identifier) {
				throw CompileError("expected a member name in the initialiser list of " + quoted);
			}
			const std::string field(advance().text);
			const bool delegation = field == tag && !_memberFields->count(field);
			if (delegates || (delegation && !initialisers.empty())) {
				throw CompileError("a delegating initialiser must be the only one in " + quoted);
			}
			if (delegation) {
				delegates = true;
				if (at(TokenKind::LBrace)) {
					delegated = constructFromList(self, parseInitializerList(), false);
					continue;
				}
				expect(TokenKind::LParen, "after the class name in an initialiser list");
				const size_t atLine = line();
				std::vector<ExpressionPtr> arguments = parseArgumentList("to close a delegating initialiser");
				delegated = constructWithConstructor(self, arguments, atLine);
				continue;
			}
			if (!_memberFields->count(field)) {
				throw CompileError("\"" + field + "\" in the initialiser list of " + quoted + " is not a member");
			}
			for (const auto& done: initialisers) {
				if (done.first == field) {
					throw CompileError("the member \"" + field + "\" is initialised twice in " + quoted);
				}
			}
			ExpressionPtr value = parseMemberInitialiser(field, quoted);
			initialisers.emplace_back(field, std::move(value));
		} while (match(TokenKind::Comma));
	}

	if (!isConstructor && !isStatic) {
		parseObjectQualifiers(fn.parameters[0], quoted);
		// A call cannot be passed a pointer into threadgroup memory, so such a member is inlined: at the call, or
		// where the subscript's reference is used.
		if (fn.parameters[0].type.addressSpace == AddressSpace::Threadgroup && memberName != "operator[]"
			&& fn.returnsReference) {
			throw CompileError(quoted + " is qualified threadgroup and returns a reference; only an operator[] does "
				"that there");
		}
	}

	if (autoReturn) {
		if (!at(TokenKind::Arrow)) {
			throw CompileError(quoted + " is declared auto with no trailing return type; mslc does not deduce a "
				"member function's return type");
		}
		parseTrailingReturnType(fn, quoted, false);
	}
	if (match(TokenKind::Assign)) {
		if (isConstructor && matchIdentifier("delete")) {
			expect(TokenKind::Semicolon, "after \"= delete\"");
			fn.isDeleted = true;
			fn.body = std::make_unique<Statement>();
			fn.body->kind = StatementKind::Compound;
			fn.body->line = fn.line;
		} else {
			if (!isConstructor || !matchIdentifier("default") || fn.parameters.size() != 0) {
				throw CompileError("only a default constructor may be \"= default\" (" + quoted + ")");
			}
			expect(TokenKind::Semicolon, "after \"= default\"");
			return;
		}
	}

	if (!fn.isDeleted && match(TokenKind::Semicolon)) {
		if (isConstructor) {
			if (!fn.parameters.empty()) {
				throw CompileError(quoted + " is declared and never defined");
			}
			return;
		}
		fn.isLocal = true;
		_unit.helpers.push_back(std::move(fn));
		return;
	}

	// The same test noteConstructor made: "{}" with no parameters and no initialiser.
	const bool emptyBody = at(TokenKind::LBrace) && lookahead().kind == TokenKind::RBrace;
	StatementPtr body;
	if (fn.isDeleted) {
		body = std::make_unique<Statement>();
		body->kind = StatementKind::Compound;
		body->line = fn.line;
	} else {
		// Put back: a class template instance is read in the middle of the body that first names it.
		const size_t outerBodyOrder = std::exchange(_bodyOrder, fn.order);
		std::string* const outerRefusedBody = std::exchange(_refusedBody, nullptr);
		body = parseCompoundStatement(true);
		_bodyOrder = outerBodyOrder;
		_refusedBody = outerRefusedBody;
	}
	fn.isLocal = true;
	if (!isConstructor) {
		fn.body = std::move(body);
		_unit.helpers.push_back(std::move(fn));
		return;
	}

	if (fn.parameters.empty() && initialisers.empty() && !delegates && emptyBody) {
		return;
	}

	const auto rewriteReturn = [&](const auto& self, Statement& s) -> void {
		if (s.kind == StatementKind::Return) {
			if (s.expression) {
				throw CompileError(quoted + " is a constructor and cannot return a value");
			}
			s.expression = makeIdentifier("this", s.line);
		}
		for (StatementPtr& child: s.children) { self(self, *child); }
		if (s.thenBranch) { self(self, *s.thenBranch); }
		if (s.elseBranch) { self(self, *s.elseBranch); }
		if (s.forBody) { self(self, *s.forBody); }
		if (s.whileBody) { self(self, *s.whileBody); }
		for (SwitchCase& sc: s.switchCases) {
			for (StatementPtr& child: sc.body) { self(self, *child); }
		}
		for (StatementPtr& child: s.switchPreamble) { self(self, *child); }
	};
	rewriteReturn(rewriteReturn, *body);

	auto wrapper = std::make_unique<Statement>();
	wrapper->kind = StatementKind::Compound;
	wrapper->line = fn.line;
	auto object = std::make_unique<Statement>();
	object->kind = StatementKind::DeclarationStatement;
	object->line = fn.line;
	object->declaration = VariableDeclaration();
	object->declaration->type = self;
	object->declaration->name = "this";
	object->declaration->initializer = std::move(delegated);
	object->declaration->listedMembers.emplace();
	for (const auto& initialiser: initialisers) {
		object->declaration->listedMembers->insert(initialiser.first);
	}
	wrapper->children.push_back(std::move(object));
	for (const StructField& field: decl.fields) {
		for (auto& [name, value]: initialisers) {
			if (name != field.name) {
				continue;
			}
			auto assign = std::make_unique<Expression>();
			assign->kind = ExpressionKind::Assign;
			assign->initialises = true;
			assign->line = fn.line;
			assign->left = makeThisMember(name, fn.line);
			assign->right = std::move(value);
			measure(*assign);
			auto statement = std::make_unique<Statement>();
			statement->kind = StatementKind::ExpressionStatement;
			statement->line = fn.line;
			statement->expression = std::move(assign);
			wrapper->children.push_back(std::move(statement));
		}
	}
	wrapper->children.push_back(std::move(body));
	auto result = std::make_unique<Statement>();
	result->kind = StatementKind::Return;
	result->line = fn.line;
	result->expression = makeIdentifier("this", fn.line);
	wrapper->children.push_back(std::move(result));
	fn.body = std::move(wrapper);
	_unit.helpers.push_back(std::move(fn));
}

// A construction of a struct that has a constructor with something to do: the
// call of the helper that stands for it. Null for a struct with none, and for a
// default construction that has nothing to do.
ExpressionPtr Parser::constructWithConstructor(const Type& type, std::vector<ExpressionPtr>& arguments,
	size_t atLine) {

	if (type.namedType.empty() || type.isPointer || type.arrayLength) {
		return nullptr;
	}
	const auto found = _constructors.find(type.namedType);
	if (found == _constructors.end()) {
		return nullptr;
	}

	const ConstructorInfo& info = found->second;
	if (arguments.empty() && info.hasDefault) {
		if (info.acceptsZero) {
			throw CompileError("the default constructor of \"" + type.namedType + "\" is ambiguous: two take no "
				"arguments");
		}
		return nullptr;
	}
	// One argument may be the implicit copy constructor, which only its type tells.
	const bool constructs = arguments.empty() ? info.acceptsZero || info.hasTemplate
		: info.hasNonTemplate || info.hasTemplate || arguments.size() == 1;
	if (!constructs) {
		throw CompileError("no constructor of \"" + type.namedType + "\" takes " + std::to_string(arguments.size())
			+ " arguments");
	}

	auto call = std::make_unique<Expression>();
	call->kind = ExpressionKind::Call;
	call->line = atLine;
	call->left = makeIdentifier(info.helper, atLine);
	call->arguments = std::move(arguments);
	call->constructorCall = true;
	call->constructType = type;
	measure(*call);
	return call;
}

// The values a braced list holds, those of its nested lists included. An empty nested list counts as one, as it
// may run a constructor, and a designator as one more, for the members before it.
static size_t listedValues(const Expression& value) {
	if (value.kind != ExpressionKind::InitList || value.elements.empty()) {
		return 1;
	}
	size_t count = 0;
	for (const InitializerElement& element: value.elements) {
		count += listedValues(*element.value) + (element.fieldName.empty() ? 0 : 1);
	}
	return count;
}

// Whether an expression reads the member "field" of this, or uses the object as a whole: a member
// function called on it may read any member.
static bool reachesMember(const Expression& e, const std::string& field, const std::map<std::string, Type>& fields) {
	if (e.kind == ExpressionKind::Identifier) {
		return e.name == "this";
	}
	if (e.kind == ExpressionKind::Member && e.left->kind == ExpressionKind::Identifier && e.left->name == "this") {
		return e.memberName == field || !fields.count(e.memberName);
	}
	const auto reaches = [&](const ExpressionPtr& child) { return child && reachesMember(*child, field, fields); };
	return reaches(e.left) || reaches(e.right) || std::any_of(e.arguments.begin(), e.arguments.end(), reaches)
		|| std::any_of(e.elements.begin(), e.elements.end(),
			[&](const InitializerElement& element) { return reaches(element.value); });
}

// Braces initialise a member as they initialise a variable of its type, and parentheses construct it.
ExpressionPtr Parser::parseMemberInitialiser(const std::string& field, const std::string& quoted) {
	const Type& type = _memberFields->at(field);
	if (at(TokenKind::LBrace)) {
		ExpressionPtr list = parseInitializerList();
		// C++ initialises element by element, so a later one reads what an earlier one stored; here the
		// member is stored whole, after every element.
		if (listedValues(*list) > 1 && reachesMember(*list, field, *_memberFields)) {
			throw CompileError("the braced list of the member \"" + field + "\" in " + quoted
				+ " reads it, or uses the whole object, while initialising it, which is not lowered; "
				"assign that element in the constructor's body");
		}
		ExpressionPtr value = constructFromList(type, std::move(list), false);
		// A C array has no typed list, "T[2]{...}".
		if (value->kind == ExpressionKind::InitList && (!type.arrayLength || type.isStdArray)) {
			value->constructType = type;
		}
		return value;
	}
	if (!match(TokenKind::LParen)) {
		throw CompileError("expected '(' or '{' after a member name in the initialiser list of " + quoted);
	}
	// A member of a struct with constructors is direct-initialised by one of them.
	if (!type.isPointer && !type.arrayLength && _constructors.count(type.namedType)) {
		const size_t atLine = line();
		std::vector<ExpressionPtr> arguments = parseArgumentList("to close a member initialiser");
		ExpressionPtr value = constructWithConstructor(type, arguments, atLine);
		if (!value) {
			value = std::make_unique<Expression>();
			value->kind = ExpressionKind::InitList;
			value->line = atLine;
			value->constructType = type;
		}
		return value;
	}
	ExpressionPtr value = parseAssignment();
	expect(TokenKind::RParen, "to close a member initialiser");
	return value;
}

ExpressionPtr Parser::constructFromList(const Type& type, ExpressionPtr list, bool copyList) {
	if (type.isPointer || type.arrayLength) {
		return list;
	}
	const auto found = _constructors.find(type.namedType);
	if (found == _constructors.end() || (!found->second.hasNonTemplate && !found->second.hasTemplate)) {
		return list;
	}
	// A designator or a nested bare list is left to the braced-list lowering, which refuses it here.
	for (const InitializerElement& element: list->elements) {
		if (!element.fieldName.empty()
			|| (element.value->kind == ExpressionKind::InitList && !element.value->constructType)) {
			return list;
		}
	}
	if (list->elements.empty() && found->second.hasDefault && !found->second.acceptsZero) {
		return list;
	}
	std::vector<ExpressionPtr> arguments;
	for (InitializerElement& element: list->elements) {
		arguments.push_back(std::move(element.value));
	}
	ExpressionPtr call = constructWithConstructor(type, arguments, list->line);
	call->listInit = true;
	call->copyListInit = copyList;
	return call;
}

} // namespace mslc
