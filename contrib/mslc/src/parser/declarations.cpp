#include "parser/internal.h"

namespace mslc {

// "__attribute__((...))" ahead of a helper's return type, as METAL_FUNC expands to. The ones that
// only steer inlining or diagnostics change no value and are dropped; any other is refused, since
// ignoring one that matters (noreturn, aligned) would compile a different program.
void Parser::skipFunctionAttribute() {
	advance();
	const size_t first = _position;
	skipBalanced(TokenKind::LParen, TokenKind::RParen);
	int depth = 0;
	for (size_t i = first; i < _position; ++i) {
		if (_tokens[i].kind == TokenKind::LParen) {
			++depth;
		} else if (_tokens[i].kind == TokenKind::RParen) {
			--depth;
		} else if (depth == 2 && (_tokens[i - 1].kind == TokenKind::LParen || _tokens[i - 1].kind == TokenKind::Comma)) {
			const std::string name(_tokens[i].text);
			if (name != "always_inline" && name != "__always_inline__" && name != "noinline" && name != "__noinline__"
				&& name != "unused" && name != "__unused__" && name != "used" && name != "__used__") {
				throw CompileError("the function attribute \"" + name + "\" is not lowered; only always_inline, "
					"noinline, unused and used are accepted and dropped");
			}
		}
	}
}

// "auto f(" ahead: a return type deduced from the function's return statements ([dcl.spec.auto]) or written after
// the parameters. Any other declaration that starts with auto (auto&, auto*) is refused.
bool Parser::deducedReturnAhead(const std::string& quoted) {
	if (!atKeyword("auto")) {
		return false;
	}
	if (lookahead().kind == TokenKind::Identifier && lookahead(2).kind == TokenKind::LParen) {
		return true;
	}
	const size_t list = lookahead().kind == TokenKind::Ampersand || lookahead().kind == TokenKind::AndAnd ? 2 : 1;
	if (lookahead(list).kind == TokenKind::LBracket) {
		throw CompileError("a structured binding at program scope is not lowered; declare it in a function");
	}
	throw CompileError("the return type of " + quoted + " starts with auto and is not a plain auto, which mslc "
		"reads only as \"auto f(...)\" (not auto& or auto*)");
}

// The placeholder a deduced return type has until sema reads the first return statement.
Type Parser::deducedReturnType() {
	advance();
	Type type;
	type.isAuto = true;
	return type;
}

bool Parser::skipStandardFunctionAttribute(bool forTemplateInstance) {
	const size_t start = _position;
	expect(TokenKind::LBracket, "to open an attribute list");
	expect(TokenKind::LBracket, "to open an attribute");

	// On a template instance, an unknown [[...]] restores _position so parseInstance reports its own diagnostic.
	if (!at(TokenKind::RBracket)) {
		if (atKeyword("using")) {
			if (forTemplateInstance) {
				_position = start;
				return false;
			}
			advance();
			const std::string scope = kind() == TokenKind::Identifier ? std::string(advance().text) : std::string();
			throw CompileError("an attribute namespace ("
				+ (scope.empty() ? std::string("using") : "using " + scope + ":")
				+ ") in [[...]] is not lowered");
		}
		for (;;) {
			if (kind() != TokenKind::Identifier || atKeyword("using")) {
				throw CompileError("expected an attribute name in [[...]]");
			}
			std::string name(advance().text);
			if (dropStandardAttribute(name, AttributeTarget::FunctionOrType)) {
				if (!match(TokenKind::Comma)) {
					break;
				}
				continue;
			}
			// It only holds back the optimiser: SPIRV-Cross marks its exact float operations with it.
			if (name == "clang" && at(TokenKind::ColonColon) && lookahead().text == "optnone") {
				advance();
				advance();
				if (!match(TokenKind::Comma)) {
					break;
				}
				continue;
			}
			if (at(TokenKind::ColonColon)) {
				if (forTemplateInstance) {
					_position = start;
					return false;
				}
				while (match(TokenKind::ColonColon)) {
					if (kind() != TokenKind::Identifier) {
						throw CompileError("expected an attribute name in [[...]]");
					}
					name += "::" + std::string(advance().text);
				}
				throw CompileError("the function attribute \"" + name + "\" is not lowered; only always_inline, "
					"noinline, unused, used, clang::optnone and the standard attributes are accepted and dropped");
			}
			if (name != "visible" && name != "stitchable") {
				if (forTemplateInstance) {
					_position = start;
					return false;
				}
				throw CompileError("the function attribute \"" + name + "\" is not lowered; only always_inline, "
					"noinline, unused, used, [[visible]], [[stitchable]] and the standard attributes are accepted and dropped");
			}
			if (at(TokenKind::LParen)) {
				throw CompileError("[[" + name + "]] takes no argument");
			}
			if (!match(TokenKind::Comma)) {
				break;
			}
		}
	}

	expect(TokenKind::RBracket, "to close an attribute");
	expect(TokenKind::RBracket, "to close an attribute list");
	return true;
}

bool Parser::tryParseAttributedEntryPoint() {
	const size_t start = _position;
	std::vector<Stage> stages;
	std::string unknown;
	std::string problem;
	bool early = false;
	std::optional<uint32_t> maxThreads;
	std::optional<uint32_t> maxThreadgroups;
	std::optional<std::string> hostName;
	std::optional<std::string> annotation;
	std::optional<std::array<uint32_t, 3>> requiredThreads;
	std::optional<PatchTopology> patchTopology;
	std::optional<uint32_t> patchControlPoints;
	const auto stageName = [](Stage stage) {
		return stage == Stage::Kernel ? "kernel" : stage == Stage::Vertex ? "vertex"
			: stage == Stage::Fragment ? "fragment" : stage == Stage::Object ? "object" : "mesh";
	};
	bool mine = false;
	int maxThreadsLists = 0;
	try {
		while (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
			// A list that names one of these is read here, so a bad argument keeps its own diagnostic instead
			// of falling back to the helper path's.
			for (size_t i = _position + 2; i + 1 < _tokens.size() && !(_tokens[i].kind == TokenKind::RBracket
				&& _tokens[i + 1].kind == TokenKind::RBracket); ++i) {
				const std::string_view text = _tokens[i].text;
				mine = mine || (_tokens[i].kind == TokenKind::Identifier && (text == "kernel" || text == "vertex"
					|| text == "fragment" || text == "object" || text == "mesh" || text == "early_fragment_tests"
					|| text == "max_total_threads_per_threadgroup" || text == "host_name"
					|| text == "max_total_threadgroups_per_mesh_grid"
					|| text == "user_annotation" || text == "required_threads_per_threadgroup" || text == "patch"));
			}
			std::set<std::string> seen;
			parseAttributeList(seen, [&](const std::string& name, std::optional<uint32_t> argument, const std::string& text) {
				const bool isStage = name == "kernel" || name == "vertex" || name == "fragment"
					|| name == "object" || name == "mesh";
				if ((isStage || name == "early_fragment_tests") && argument) {
					problem = "'" + name + "' attribute takes no arguments";
				}
				if (isStage) {
					stages.push_back(name == "kernel" ? Stage::Kernel : name == "vertex" ? Stage::Vertex
						: name == "fragment" ? Stage::Fragment : name == "object" ? Stage::Object : Stage::Mesh);
				} else if (name == "early_fragment_tests") {
					early = true;
				} else if (name == "max_total_threads_per_threadgroup") {
					if (++maxThreadsLists > 1) {
						problem = "attribute 'max_total_threads_per_threadgroup' cannot appear more than once on a declaration";
					} else if (!argument) {
						problem = "'max_total_threads_per_threadgroup' attribute requires an argument";
					} else if (*argument == 0) {
						problem = "invalid value for 'max_total_threads_per_threadgroup' attribute";
					}
					maxThreads = argument.value_or(1);
				} else if (name == "max_total_threadgroups_per_mesh_grid") {
					if (maxThreadgroups) {
						problem = "attribute 'max_total_threadgroups_per_mesh_grid' cannot appear more than once on a declaration";
					} else if (!argument || *argument == 0) {
						problem = "invalid value for 'max_total_threadgroups_per_mesh_grid' attribute";
					}
					maxThreadgroups = argument.value_or(1);
				} else if (name == "host_name") {
					if (hostName) {
						problem = "attribute \"host_name\" cannot appear more than once on a declaration";
					} else if (text.empty()) {
						problem = "[[host_name]] needs a string literal argument";
					}
					hostName = text;
				} else if (name == "user_annotation") {
					if (annotation) {
						problem = "attribute \"user_annotation\" cannot appear more than once on a declaration";
					} else if (text.empty()) {
						problem = "[[user_annotation]] needs a string literal argument";
					}
					annotation = text;
				} else if (name == "required_threads_per_threadgroup") {
					if (requiredThreads) {
						problem = "attribute 'required_threads_per_threadgroup' cannot appear more than once on a declaration";
					} else if (!argument) {
						problem = "'required_threads_per_threadgroup' attribute requires three arguments";
					} else if (std::count(_threadgroupSize.begin(), _threadgroupSize.end(), 0u) != 0) {
						problem = "invalid value for 'required_threads_per_threadgroup' attribute";
					}
					requiredThreads = _threadgroupSize;
				} else if (name == "patch") {
					if (patchTopology) {
						problem = "attribute 'patch' cannot appear more than once on a declaration";
					} else if (text == "triangle") {
						patchTopology = PatchTopology::Triangle;
					} else if (text == "quad") {
						patchTopology = PatchTopology::Quad;
					} else {
						problem = "attribute 'patch' needs triangle or quad as its first argument";
					}
					if (argument) {
						if (*argument < 1 || *argument > 32) {
							problem = "attribute 'patch' control-point count must be between 1 and 32";
						}
						patchControlPoints = argument;
					}
				} else if (unknown.empty()) {
					unknown = name;
				}
			}, AttributeTarget::FunctionOrType);
		}
	} catch (const CompileError&) {
		if (mine) {
			throw;
		}
		_position = start;
		return false;
	}

	for (const Stage keyword: { Stage::Kernel, Stage::Vertex, Stage::Fragment, Stage::Object, Stage::Mesh }) {
		if (atKeyword(stageName(keyword))) {
			stages.push_back(keyword);
		}
	}
	if (stages.empty()) {
		if (early || maxThreads || maxThreadgroups) {
			throw CompileError(std::string("the attribute \"") + (early ? "early_fragment_tests"
				: maxThreads ? "max_total_threads_per_threadgroup" : "max_total_threadgroups_per_mesh_grid")
				+ "\" only applies to " + (early ? "fragment" : "kernel") + " functions");
		}
		if (hostName || annotation) {
			throw CompileError(std::string("[[") + (hostName ? "host_name" : "user_annotation") + "]] is lowered only "
				"on a kernel, vertex or fragment function, object function or mesh function and on an explicit instantiation of one; a visible function "
				"gets no MTLFunction");
		}
		if (requiredThreads) {
			throw CompileError("the attribute \"required_threads_per_threadgroup\" only applies to kernel functions");
		}
		_position = start;
		return false;
	}
	for (const Stage stage: stages) {
		if (stage != stages.front()) {
			throw CompileError(std::string("'") + stageName(stage) + "' and '" + stageName(stages.front())
				+ "' attributes are not compatible");
		}
	}
	const Stage stage = stages.front();
	if (!problem.empty()) {
		throw CompileError(problem);
	}
	if (!unknown.empty()) {
		throw CompileError("the function attribute \"" + unknown + "\" is not lowered on an entry point; only [[kernel]], "
			"[[vertex]], [[fragment]], [[object]], [[mesh]], [[early_fragment_tests]], [[host_name]], [[user_annotation]], "
			"[[max_total_threads_per_threadgroup]], [[max_total_threadgroups_per_mesh_grid]] and [[required_threads_per_threadgroup]] are accepted");
	}
	if (early && stage != Stage::Fragment) {
		throw CompileError("the attribute \"early_fragment_tests\" only applies to fragment functions");
	}
	if (maxThreads && stage != Stage::Kernel && stage != Stage::Object && stage != Stage::Mesh) {
		throw CompileError("the attribute \"max_total_threads_per_threadgroup\" only applies to kernel functions, object functions or mesh functions");
	}
	if (maxThreadgroups && stage != Stage::Object) {
		throw CompileError("the attribute \"max_total_threadgroups_per_mesh_grid\" only applies to object functions");
	}
	if (requiredThreads && stage != Stage::Kernel) {
		throw CompileError("the attribute \"required_threads_per_threadgroup\" only applies to kernel functions");
	}
	if (patchTopology && stage != Stage::Vertex) {
		throw CompileError("the attribute \"patch\" only applies to vertex functions");
	}
	if (atKeyword(stageName(stage))) {
		advance();
	}
	_activePatchControlPoints = patchControlPoints;
	_unit.functions.push_back(parseFunctionDeclaration(stage));
	_activePatchControlPoints.reset();
	_unit.functions.back().earlyFragmentTests = early;
	_unit.functions.back().hostName = std::move(hostName);
	_unit.functions.back().userAnnotation = std::move(annotation);
	_unit.functions.back().requiredThreads = requiredThreads;
	_unit.functions.back().patchTopology = patchTopology;
	_unit.functions.back().patchControlPoints = patchControlPoints;
	_unit.functions.back().maxTotalThreadsPerThreadgroup = maxThreads.value_or(0);
	_unit.functions.back().maxTotalThreadgroupsPerMeshGrid = maxThreadgroups.value_or(0);
	return true;
}

// MSL 1.5.4, and Apple refuses a "non-qualified" function of this name also where nothing calls it. An entry point is
// left alone, which is not compared with Apple.
void Parser::refuseMain(const std::string& qualified) {
	if (qualified == "main") {
		throw CompileError("a function that is not an entry point cannot be called \"main\"");
	}
}

bool Parser::tryParseHelperFunction() {
	if (kind() != TokenKind::Identifier && !at(TokenKind::ColonColon)
		&& !(at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket)) {
		return false;
	}

	const size_t start = _position;
	FunctionDecl decl;
	decl.line = line();
	bool sawStandardAttribute = false;

	// inline, static, constexpr and attributes in any order, ahead of the return type. A refused
	// attribute throws here, outside the try below, so that it is not read as "not a function".
	for (;;) {
		if (atKeyword("__attribute__") && lookahead().kind == TokenKind::LParen) {
			skipFunctionAttribute();
		} else if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
			skipStandardFunctionAttribute(false);
			sawStandardAttribute = true;
		} else if (atKeyword("inline") || atKeyword("static") || atKeyword("constexpr")) {
			decl.isLocal = true;
			decl.isConstexpr = decl.isConstexpr || atKeyword("constexpr");
			advance();
		} else {
			break;
		}
	}

	bool isHelper = false;
	bool isOperator = false;
	bool referenceReturn = false;
	const bool deducedReturn = deducedReturnAhead("a helper function");
	try {
		if (!(sawStandardAttribute && (atKeyword("kernel") || atKeyword("vertex") || atKeyword("fragment")))) {
			if (deducedReturn) {
				decl.returnType = deducedReturnType();
			} else {
				// A texture or sampler is a return type only as a pointer or a reference to one: "sampler s(...)"
				// at file scope is a sampler, not a function.
				decl.returnType = parseType(true);
			}
			const bool resourceValue = decl.returnType.resource != ResourceKind::None && !decl.returnType.isPointer
				&& !at(TokenKind::Ampersand);
			referenceReturn = match(TokenKind::Ampersand);
			if (!resourceValue && atKeyword("operator")) {
				decl.name = parseOperatorName("a free function", false);
				isOperator = true;
				isHelper = at(TokenKind::LParen);
			} else if (!resourceValue && kind() == TokenKind::Identifier && !atKeyword("__attribute__")) {
				// "constant float __attribute__((aligned(16))) g = 1;" is a variable, not a function of that name.
				decl.name = std::string(advance().text);
				isHelper = at(TokenKind::LParen);
			}
		}
	} catch (const ClassTemplateError&) {
		throw;
	} catch (const CompileError& error) {
		if (std::string_view(error.what()).find("operator=") != std::string_view::npos) {
			throw;
		}
	}
	// "uint f [[maybe_unused]] (uint x)".
	size_t lists = 0;
	while (const size_t list = attributeTokensAhead(lists)) {
		lists += list;
	}
	if (!decl.name.empty() && !isHelper && at(TokenKind::LBracket) && lists != 0 && lookahead(lists).kind == TokenKind::LParen) {
		skipStandardAttributes(AttributeTarget::FunctionOrType);
		isHelper = true;
	}
	if (!isHelper) {
		_position = start;
		if (!sawStandardAttribute) {
			return false;
		}
		skipStandardAttributes(AttributeTarget::Declaration);
		if (matchIdentifier("typedef")) {
			parseTypedef();
			return true;
		}
		const StructHead leading = parseAlignmentSpecifiers();
		if (atFileScopeConstant()) {
			parseGlobalDeclaration(leading.requested, leading.aligned);
		} else {
			throw CompileError("an attribute at file or namespace scope goes ahead of a function, a constant or a "
				"typedef; a struct or an enum takes it after its keyword");
		}
		return true;
	}

	advance();
	decl.order = _functionOrder++;
	decl.globalsBefore = _unit.globals.size();
	decl.isConstexpr = decl.isConstexpr || decl.returnType.isConstexpr;

	const std::string quoted = "helper function \"" + decl.name + "\"";
	if (referenceReturn) {
		takeReferenceReturn(decl, quoted);
	}
	if (!(decl.returnsReference && decl.returnType.resource != ResourceKind::None)) {
		rejectUnloweredReturn(decl.returnType, quoted, true);
	}

	Type builtin;
	if (isTypeName(decl.name, builtin) || isSimdVectorName(decl.name, builtin)) {
		throw CompileError(quoted + " has the name of a builtin type");
	}
	decl.name = qualify(decl.name);
	refuseMain(decl.name);
	declareName(decl.name, "function");
	_helperNames.insert(decl.name);
	const LocalScope parameters(*this);
	parseHelperParameters(decl, quoted, false);
	parseTrailingReturnType(decl, quoted, true);
	if (isOperator) {
		requireOperatorSignature(decl, quoted, false);
	}
	rejectUsingConflict(decl.name, "function", &decl);

	// [namespace.udecl]: a using declaration names the overloads declared above it; one declared
	// later is not found through it. That is not modelled, so such an overload is refused.
	const bool redeclaration = std::any_of(_unit.helpers.begin(), _unit.helpers.end(), [&](const FunctionDecl& other) {
		return other.name == decl.name && sameParameterTypes(other, decl);
	});
	// Declarations of one function share their defaults ([dcl.fct.default]): this one takes the defaults an earlier
	// one gave, an earlier one takes the defaults this one adds, and giving one again is an error. Each default
	// keeps the order of the declaration that wrote it so calls above it do not see it.
	std::vector<bool> written;
	for (const Parameter& parameter: decl.parameters) {
		written.push_back(parameter.hasDefault);
	}
	for (FunctionDecl& other: _unit.helpers) {
		if (other.name != decl.name || !sameParameterTypes(other, decl)) {
			continue;
		}
		for (size_t i = 0; i < decl.parameters.size(); ++i) {
			Parameter& parameter = decl.parameters[i];
			if (!other.parameters[i].hasDefault) {
				if (written[i]) {
					other.parameters[i].hasDefault = true;
					other.parameters[i].defaultValue = parameter.defaultValue;
					other.parameters[i].defaultOrder = decl.order;
					other.parameters[i].defaultParameters = parameter.defaultParameters;
				}
				continue;
			}
			if (written[i]) {
				throw CompileError("redefinition of the default argument of parameter " + std::to_string(i + 1) + " of "
					+ quoted);
			}
			parameter.hasDefault = true;
			parameter.defaultValue = other.parameters[i].defaultValue;
			parameter.defaultOrder = other.parameters[i].defaultOrder;
			parameter.defaultParameters = other.parameters[i].defaultParameters;
		}
	}
	requireDefaultsContiguous(decl, quoted);
	// A redeclaration returns a reference where the first declaration does ([over.load]): a prototype that returns
	// a reference and a definition that returns a value differ only there. A differing type is reported by sema.
	for (const FunctionDecl& other: _unit.helpers) {
		if (other.name == decl.name && sameParameterTypes(other, decl) && (other.returnsReference != decl.returnsReference
				|| other.referenceSpace != decl.referenceSpace)) {
			throw CompileError(quoted + " is declared again with another return type; functions that differ only in "
				"their return type cannot be overloaded");
		}
	}
	if (!redeclaration) {
		for (const auto& scope: _scopes) {
			for (const auto& brought: scope.second.declarations) {
				if (brought.second.count(decl.name)) {
					throw CompileError(quoted + " is a new overload declared after a using declaration of its "
						"name; Apple does not find it through that declaration, which mslc does not model");
				}
			}
		}
	}

	if (at(TokenKind::LBracket)) {
		throw CompileError("attributes on " + quoted + " are not lowered yet");
	}

	if (match(TokenKind::Semicolon)) {
		_unit.helpers.push_back(std::move(decl));
		return true;
	}

	_bodyOrder = decl.order;
	_refusedBody = &decl.refusedBody;
	decl.body = parseCompoundStatement(true);
	_refusedBody = nullptr;
	_unit.helpers.push_back(std::move(decl));
	return true;
}

void Parser::parseGlobalDeclaration(std::optional<uint32_t> leadingAlignment, uint32_t leadingAligned) {
	VariableDeclaration declaration;

	Type base;
	declaration.type = parseType(true, false, &base);
	rejectBracketsBeforeName(declaration.type);
	leadingAligned = std::max(leadingAligned, parseGnuAlignedList());

	// A sampler is the one resource lowered at file scope, as an embedded sampler.
	// Apple takes it with or without constexpr, in the constant address space or
	// none, and "thread" is accepted too, as for a local.
	if (declaration.type.resource != ResourceKind::None) {
		if (declaration.type.resource != ResourceKind::Sampler) {
			throw CompileError("a file-scope " + typeName(declaration.type) + " is not lowered; a texture is "
				"an entry point parameter");
		}
		if (declaration.type.addressSpace == AddressSpace::Device
			|| declaration.type.addressSpace == AddressSpace::Threadgroup) {
			throw CompileError("only a constant can be declared at file scope, and a "
				+ std::string(addressSpaceName(declaration.type.addressSpace)) + " sampler is not one");
		}
		if (kind() != TokenKind::Identifier && !atParenthesizedDeclarator()) {
			throw CompileError("expected a variable name, found " + std::string(tokenKindName(kind())));
		}
		declaration.name = qualify(parseDeclaratorName());
		declareName(declaration.name, "variable");
		parseVariableAlignment(declaration, leadingAlignment, leadingAligned);
		parseSamplerLocal(declaration);
		if (!declaration.sampler) {
			throw CompileError("the file-scope sampler \"" + declaration.name + "\" is initialised from "
				"\"sampler(options)\" or a brace list only; a copy of another sampler is not lowered at file scope");
		}
		recordGlobalAlignment(declaration);
		_unit.globals.push_back(std::move(declaration));
		return;
	}

	if (declaration.type.addressSpace != AddressSpace::Constant) {
		throw CompileError("only a constant can be declared at file scope, and a "
			+ std::string(addressSpaceName(declaration.type.addressSpace))
			+ (declaration.type.isPointer ? " pointer" : " value") + " is not one");
	}

	if (kind() != TokenKind::Identifier && !atParenthesizedDeclarator()) {
		throw CompileError("expected a variable name, found " + std::string(tokenKindName(kind())));
	}

	if (kind() == TokenKind::Identifier && lookahead().kind == TokenKind::ColonColon) {
		throw CompileError("a qualified name (\"" + std::string(current().text) + "::\") in a declaration, such as the "
			"definition of a static data member outside its class, is not lowered; give the value in the class");
	}
	declaration.name = qualify(parseDeclaratorName());
	declareName(declaration.name, "variable");
	parseVariableAlignment(declaration, leadingAlignment, leadingAligned);

	_unit.globals.push_back(parseGlobalDeclarator(std::move(declaration)));
	recordConstant(_unit.globals.back(), false);
	recordConstantIndex(_unit.globals.back());
	recordGlobalAlignment(_unit.globals.back());

	// "constant float a = 1, b = a;" : the stars and brackets of the first name
	// stay with it, and each further name starts from the shared type.
	while (match(TokenKind::Comma)) {
		VariableDeclaration another;
		another.type = base;
		const uint32_t ownAligned = std::max(leadingAligned, parseGnuAlignedList());
		parseDeclaratorStars(another.type);
		if (kind() != TokenKind::Identifier && !atParenthesizedDeclarator()) {
			throw CompileError("expected a variable name, found " + std::string(tokenKindName(kind())));
		}
		another.name = qualify(parseDeclaratorName());
		declareName(another.name, "variable");
		parseVariableAlignment(another, leadingAlignment, ownAligned);
		_unit.globals.push_back(parseGlobalDeclarator(std::move(another)));
		recordConstant(_unit.globals.back(), false);
		recordConstantIndex(_unit.globals.back());
		recordGlobalAlignment(_unit.globals.back());
	}

	expect(TokenKind::Semicolon, "after a file-scope declaration");
}

// A file-scope variable's alignas, checked against its type and kept for alignof of its name.
void Parser::recordGlobalAlignment(const VariableDeclaration& declaration) {
	checkVariableAlignment(declaration);
	if (declaration.declaredAlignment()) {
		_globalAlignments[declaration.name] = declaration.declaredAlignment();
	}
}

// The array suffix and the required initialiser of one file-scope constant.
VariableDeclaration Parser::parseGlobalDeclarator(VariableDeclaration declaration) {
	bool deduceLength = false;
	if (at(TokenKind::LBracket) && lookahead().kind != TokenKind::LBracket) {
		if (declaration.type.isPointer || declaration.type.isStdArray) {
			throw CompileError("an array of pointers is not lowered yet");
		}
		deduceLength = parseArrayDimensions(declaration.type);
		declaration.gnuAligned = std::max(declaration.gnuAligned, parseGnuAlignedList());
		skipStandardAttributes(AttributeTarget::None, true);
	}

	// What is left is a function constant's list.
	skipStandardAttributes(AttributeTarget::Declaration, true);
	if (at(TokenKind::LBracket) && lookahead().kind == TokenKind::LBracket) {
		const std::string what = "the function constant \"" + declaration.name + "\"";
		std::set<std::string> seen;
		parseAttributeList(seen, [&](const std::string& name, std::optional<uint32_t> argument, const std::string&) {
			if (name != "function_constant") {
				throw CompileError("attribute \"" + name + "\" does not apply to a file-scope constant");
			}
			if (!argument || *argument > kMaxFunctionConstantIndex) {
				throw CompileError(what + " needs an index from 0 to " + std::to_string(kMaxFunctionConstantIndex));
			}
			declaration.functionConstantIndex = *argument;
		});
		skipStandardAttributes(AttributeTarget::Declaration);
		const StructHead trailing = parseAlignmentSpecifiers();
		declaration.alignment = std::max(declaration.alignment, trailing.requested.value_or(0));
		declaration.gnuAligned = std::max(declaration.gnuAligned, trailing.aligned);
		const Type& type = declaration.type;
		if (type.arrayLength || deduceLength) {
			throw CompileError(what + " is an array, and mslc lowers scalar and vector function constants only");
		}
		if (type.scalar == ScalarKind::BFloat) {
			throw CompileError("a function constant of bfloat is not lowered");
		}
		if (type.isPointer || type.isPacked || type.isMatrix() || !type.namedType.empty()
			|| !type.enumName.empty() || type.resource != ResourceKind::None || type.isAtomic
			|| type.scalar == ScalarKind::Void || type.scalar == ScalarKind::Double) {
			throw CompileError(what + " has the type " + typeName(type) + ", and mslc lowers scalar and vector "
				"function constants only, none of them packed");
		}
		if (at(TokenKind::Assign) || at(TokenKind::LBrace)) {
			throw CompileError(what + " has an initialiser, but its value is given when a function is made");
		}
		return declaration;
	}

	// Apple takes the brace list in place of "=", so "constant int k{5}" and
	// "constant int k = {5}" are the same declaration.
	if (!match(TokenKind::Assign) && !at(TokenKind::LBrace)) {
		throw CompileError("a constant declared at file scope needs an initialiser, found "
			+ std::string(tokenKindName(kind())));
	}

	declaration.initializer = parseInitializer();
	if (deduceLength) {
		deduceArrayLength(declaration);
	}

	return declaration;
}

// An initialiser, which is an expression or a braced list. A list is only
// spelled in an initialiser, so it is not a primary expression.
ExpressionPtr Parser::parseInitializer() {
	if (at(TokenKind::LBrace)) {
		return parseInitializerList();
	}

	return parseAssignment();
}

ExpressionPtr Parser::parseInitializerList() {
	const NestingScope scope(*this);
	auto list = std::make_unique<Expression>();
	list->kind = ExpressionKind::InitList;
	list->line = line();

	expect(TokenKind::LBrace, "to open a braced initialiser");

	while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile)) {
		InitializerElement element;

		// A struct's fields are written by name, ".direction = { ... }". A vector's
		// components are not: they are positional, like any other initialiser.
		if (at(TokenKind::Dot)) {
			advance();
			expectFieldName(element.fieldName);
			expect(TokenKind::Assign, "after a field name in a braced initialiser");
		}

		element.value = parseInitializer();
		list->elements.push_back(std::move(element));

		if (!match(TokenKind::Comma)) {
			break;
		}
	}

	expect(TokenKind::RBrace, "to close a braced initialiser");
	measure(*list);
	return list;
}


// "typedef", already consumed, then a type and the one name it is given. What can
// follow the type is deliberately narrow: a typedef of a pointer, an array or a
// function pointer is reported, because each would need a type the AST has no
// place for, and a typedef that declares several names is reported rather than
// read as the first.
void Parser::parseTypedef() {
	if (at(TokenKind::Identifier) && current().text == "decltype") {
		parseFunctionTypeTypedef();
		return;
	}
	Type target;
	std::string enumTag;
	bool isEnum = false;
	bool anonymousStruct = false;
	std::optional<StructDecl> definedStruct;
	// "typedef float __attribute__((aligned(16))) f16;": before the type, after it, or after the name.
	uint32_t aligned = parseGnuAlignedList();

	if (atTagKeyword()) {
		const bool isUnion = advance().text == "union";
		const StructHead head = parseStructHeadAlignment(true);
		std::string tag;
		if (kind() == TokenKind::Identifier) {
			tag = std::string(advance().text);
		}
		const std::string declaredTag = tag.empty() ? tag : qualify(tag);

		if (!tag.empty()) {
			QualifiedName spelled;
			spelled.parts = {tag};
			tag = at(TokenKind::LBrace) ? qualify(tag) : resolveName(spelled);
		}

		if (at(TokenKind::LBrace)) {
			StructDecl decl;
			decl.name = tag;
			decl.isUnion = isUnion;
			if (!tag.empty()) {
				noteTagKind(tag, isUnion);
			}
			decl.alignment = head.requested.value_or(0);
			const uint32_t inherited = tag.empty() ? head.aligned : noteTagDeclaration(tag, head.requested, head.aligned, true);
			parseStructBody(decl, inherited, head.packed);
			anonymousStruct = tag.empty();
			if (!anonymousStruct) {
				declareName(tag, "struct");
			}
			definedStruct = std::move(decl);
		} else if (head.requested || head.aligned || head.packed) {
			throw CompileError("alignas on a typedef of the struct \"" + tag + "\" without a body; an attribute list "
				"cannot appear there, so write it on the definition");
		} else if (_enumTypes.count(tag) || (_unit.findStruct(tag) && _unit.findStruct(tag)->isUnion != isUnion)) {
			throw CompileError("use of \"" + tag + "\" with tag type that does not match previous declaration");
		} else if (!tag.empty() && !_unit.findStruct(tag) && lookahead().kind == TokenKind::Semicolon
			&& current().kind == TokenKind::Identifier) {
			// "typedef struct Tag Name;" before Tag is defined: both names stay incomplete, so a use is rejected as an unknown type.
			noteTagKind(declaredTag, isUnion);
			declareForwardStruct(declaredTag);
			_pendingTypedefs[qualify(std::string(advance().text))] = declaredTag;
			advance();
			return;
		} else if (tag.empty() || !_unit.findStruct(tag)) {
			throw CompileError("typedef of the struct \"" + tag + "\", which is not declared");
		} else if (_declared[tag] == kAnonymousStructTypedef) {
			throw CompileError("the typedef \"" + tag + "\" cannot be referenced with a struct specifier");
		}

		target.namedType = tag;
	} else if (atKeyword("enum")) {
		bool hadBody = false;
		enumTag = parseEnumDeclaration(hadBody);
		if (!hadBody && !_enumTypes.count(enumTag)) {
			throw CompileError("typedef of the enum \"" + enumTag + "\", which is not declared");
		}
		isEnum = true;
		resolveTypeName(hadBody && enumTag.empty() ? "int" : enumTag, target);
		target.aligned = hadBody ? _lastEnumAligned : target.aligned;
	} else if (const auto waiting = kind() == TokenKind::Identifier && lookahead().kind == TokenKind::Identifier
			&& lookahead(2).kind == TokenKind::Semicolon ? _pendingTypedefs.find(qualify(std::string(current().text)))
			: _pendingTypedefs.end(); waiting != _pendingTypedefs.end()) {
		// "typedef Alias Name;" where Alias waits for its struct: Name waits for the same one.
		advance();
		_pendingTypedefs[qualify(std::string(advance().text))] = waiting->second;
		advance();
		return;
	} else {
		target = parseType();
		if (target.isPointer) {
			throw CompileError("a typedef of a pointer type is not supported");
		}
		if (target.addressSpace != AddressSpace::None) {
			throw CompileError("a typedef of a type with an address space is not supported");
		}
		if (!target.namedType.empty() && !_unit.findStruct(target.namedType)) {
			throw CompileError("typedef of the type \"" + target.namedType + "\", which is not declared");
		}
	}

	aligned = std::max(aligned, parseGnuAlignedList());
	if (kind() != TokenKind::Identifier) {
		if (at(TokenKind::LParen)) {
			throw CompileError("a typedef of a function pointer is not supported");
		}
		if (at(TokenKind::Star)) {
			throw CompileError("a typedef of a pointer type is not supported");
		}
		throw CompileError("expected a typedef name, found " + std::string(tokenKindName(kind())));
	}

	if (lookahead().kind == TokenKind::LBracket && isEnum && !enumTag.empty()) {
		// "typedef enum E {...} EA[2];" is the typedef of an array of E.
		resolveTypeName(enumTag, target);
		isEnum = false;
	}
	if ((isEnum || anonymousStruct) && lookahead().kind == TokenKind::LBracket) {
		throw CompileError("a typedef of an array of an unnamed enum or struct is not supported (\""
			+ std::string(current().text) + "\")");
	}
	const std::string name = qualify(parseTypedefDeclarator(target));
	skipStandardAttributes(AttributeTarget::Declaration);
	aligned = std::max(aligned, parseGnuAlignedList());
	if (aligned) {
		if (definedStruct) {
			throw CompileError("aligned on the typedef \"" + name + "\" of a struct it defines is not lowered; write it "
				"after the closing brace of the struct");
		}
		checkTypeAligned(aligned, target, "the typedef \"" + name + "\"");
		target.aligned = aligned;
	}

	if (at(TokenKind::Comma)) {
		throw CompileError("a typedef that declares several names is not supported; split \"" + name
			+ "\" and the names after it into separate typedefs");
	}
	expect(TokenKind::Semicolon, "after a typedef");

	if (isEnum && enumTag.empty()) {
		declareName(name, "typedef");
		_enumTypes[name] = name;
		_enumUnderlying[name] = _lastEnumUnderlying;
		_enumAligned[name] = target.aligned;
		if (_unit.fixedEnums.count(_lastEnumOwner)) {
			_unit.fixedEnums.insert(name);
		}
		// [dcl.typedef]/9: the first typedef name of an unnamed enum is its name, so its enumerators have it too.
		for (auto& [enumerator, constant]: _enumConstants) {
			if (constant.owner == _lastEnumOwner) {
				constant.owner = name;
			}
		}
		return;
	}

	if (isEnum) {
		const std::string tag = enumTag;
		const auto known = _enumTypes.find(name);
		if (known != _enumTypes.end()) {
			if (known->second != tag) {
				throw CompileError("typedef redefinition with different types ('" + known->second + "' vs '"
					+ tag + "')");
			}
			return;
		}

		if (name != enumTag) {
			declareName(name, "typedef");
		} else {
			_declared[name] = "typedef";
		}
		_enumTypes[name] = tag;
		_enumAligned[name] = target.aligned;
		return;
	}

	if (definedStruct) {
		if (anonymousStruct) {
			// The typedef name is the struct's own, as it is for a linkage name.
			declareName(name, kAnonymousStructTypedef);
			definedStruct->name = name;
		}
		_unit.structs.push_back(std::move(*definedStruct));
		finishStructFunctions(_unit.structs.back());
		resolvePendingTypedefs(_unit.structs.back().name);
		if (anonymousStruct) {
			return;
		}
	}

	registerTypedef(name, target);
}

void Parser::resolvePendingTypedefs(const std::string& tag) {
	for (auto waiting = _pendingTypedefs.begin(); waiting != _pendingTypedefs.end();) {
		if (waiting->second != tag) {
			++waiting;
			continue;
		}
		Type target;
		target.namedType = tag;
		registerTypedef(waiting->first, target);
		waiting = _pendingTypedefs.erase(waiting);
	}
}

// "float[2] a": the type just read ends in written brackets, which C++ puts after the declared name. An array alias
// ends in its name.
void Parser::rejectBracketsBeforeName(const Type& type) const {
	if (type.arrayLength && !type.isStdArray && _tokens[_position - 1].kind == TokenKind::RBracket) {
		throw CompileError("brackets are not allowed here; write the array length after the name, as float v[N]");
	}
}

// The name a typedef declares, and the array lengths after it, which join the target: "typedef float V[2];".
std::string Parser::parseTypedefDeclarator(Type& target) {
	rejectBracketsBeforeName(target);
	if (kind() != TokenKind::Identifier) {
		throw CompileError("expected a typedef name, found " + std::string(tokenKindName(kind())));
	}
	const std::string name(advance().text);
	if (parseArrayDimensions(target)) {
		throw CompileError("the typedef \"" + name + "\" of an array without a length is not supported");
	}
	return name;
}

// The name is a typedef of target. A typedef under the name of the struct it names is the same
// type, but the name is then a typedef as well, which is what another declaration collides with.
void Parser::registerTypedef(const std::string& name, const Type& target) {
	if (name == target.namedType) {
		_declared[name] = "typedef";
		return;
	}

	Type existing;
	if (resolveTypeName(name, existing)) {
		if (!sameType(existing, target)) {
			const auto spelled = [](Type type) {
				if (!type.enumName.empty()) {
					type.namedType = type.enumName;
				}
				return typeName(type);
			};
			throw CompileError("typedef redefinition with different types ('" + spelled(target) + "' vs '"
				+ spelled(existing) + "')");
		}
		return;
	}

	declareName(name, "typedef");
	_typedefs[name] = target;
}

void Parser::seedStdlibEnums() {
	const auto factorStruct = [&](const std::string& name, uint32_t edges, uint32_t inside) {
		StructDecl decl;
		decl.name = name;
		StructField edge;
		edge.name = "edgeTessellationFactor";
		edge.type.scalar = ScalarKind::Half;
		edge.type.arrayLength = edges;
		decl.fields.push_back(edge);
		StructField inner;
		inner.name = "insideTessellationFactor";
		inner.type.scalar = ScalarKind::Half;
		if (inside > 1) {
			inner.type.arrayLength = inside;
		}
		decl.fields.push_back(inner);
		_declared[name] = "struct";
		_unit.structs.push_back(std::move(decl));
	};
	factorStruct("metal::MTLTriangleTessellationFactorsHalf", 3, 1);
	factorStruct("metal::MTLQuadTessellationFactorsHalf", 4, 2);

	_unit.scopedEnums.insert("metal::component");
	_enumTypes["metal::component"] = "metal::component";
	_enumUnderlying["metal::component"] = ScalarKind::Int;
	_enumConstants["metal::component::x"] = { 0, ScalarKind::Int, "metal::component" };
	_enumConstants["metal::component::y"] = { 1, ScalarKind::Int, "metal::component" };
	_enumConstants["metal::component::z"] = { 2, ScalarKind::Int, "metal::component" };
	_enumConstants["metal::component::w"] = { 3, ScalarKind::Int, "metal::component" };
	// simd_vote and quad_vote: a value of one converts to nothing without a cast, like a scoped
	// enum, and wraps the ulong or ushort mask its vote_t names. They have no enumerators.
	_unit.scopedEnums.insert("metal::simd_vote");
	_enumTypes["metal::simd_vote"] = "metal::simd_vote";
	_enumUnderlying["metal::simd_vote"] = ScalarKind::ULong;
	_unit.scopedEnums.insert("metal::quad_vote");
	_enumTypes["metal::quad_vote"] = "metal::quad_vote";
	_enumUnderlying["metal::quad_vote"] = ScalarKind::UShort;
	Type voteType;
	voteType.scalar = ScalarKind::ULong;
	_typedefs["metal::simd_vote::vote_t"] = voteType;
	voteType.scalar = ScalarKind::UShort;
	_typedefs["metal::quad_vote::vote_t"] = voteType;
	// mem_flags (MSL Table 6.13), one bit per kind of memory so that | joins them. The specification gives no values;
	// these are mslc's own, and emitConstruct refuses the casts that would show them.
	_unit.scopedEnums.insert("metal::mem_flags");
	_enumTypes["metal::mem_flags"] = "metal::mem_flags";
	_enumUnderlying["metal::mem_flags"] = ScalarKind::UInt;
	const std::pair<const char*, int64_t> flags[] = { { "mem_none", 0 }, { "mem_device", kMemDevice },
		{ "mem_threadgroup", kMemThreadgroup }, { "mem_device_and_threadgroup", kMemDevice | kMemThreadgroup },
		{ "mem_texture", kMemTexture }, { "mem_threadgroup_imageblock", kMemThreadgroupImageblock }, { "mem_object_data", 16 } };
	for (const auto& [name, value]: flags) {
		_enumConstants[std::string("metal::mem_flags::") + name] = { value, ScalarKind::UInt, "metal::mem_flags" };
	}
	_unit.scopedEnums.insert("metal::imageblock_data_rate");
	_enumTypes["metal::imageblock_data_rate"] = "metal::imageblock_data_rate";
	_enumUnderlying["metal::imageblock_data_rate"] = ScalarKind::UInt;
	_enumConstants["metal::imageblock_data_rate::color"] = { 0, ScalarKind::UInt, "metal::imageblock_data_rate" };
	_enumConstants["metal::imageblock_data_rate::sample"] = { 1, ScalarKind::UInt, "metal::imageblock_data_rate" };
}

} // namespace mslc
