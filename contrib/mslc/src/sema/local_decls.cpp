#include "sema/emitter.h"

#include "layout.h"

namespace mslc {

// alignas may raise a variable's alignment, never lower it below the type's own.
static void checkDeclarationAlignment(const VariableDeclaration& declaration, uint64_t natural) {
	if (declaration.alignment != 0 && declaration.alignment < natural) {
		throw CompileError("requested alignment " + std::to_string(declaration.alignment) + " of \""
			+ declaration.name + "\" is less than the minimum alignment " + std::to_string(natural));
	}
}

// The values a braced list holds, those of its nested lists included. A designator counts one more, since it
// leaves the elements ahead of it to be zeroed. An empty nested list stores zeros, so it counts as a value.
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

// Unlike callsFunction, keeps namespaces and file-scope "::" so metal::max or ::p do not match a local.
static bool callsUnqualified(const Expression& expression, const std::string& name) {
	if (expression.kind == ExpressionKind::Call && expression.left
		&& expression.left->kind == ExpressionKind::Identifier
		&& !expression.left->fileScope && expression.left->name == name) {
		return true;
	}
	for (const Expression* child: { expression.left.get(), expression.right.get() }) {
		if (child && callsUnqualified(*child, name)) return true;
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		if (callsUnqualified(*argument, name)) return true;
	}
	for (const InitializerElement& element: expression.elements) {
		if (callsUnqualified(*element.value, name)) return true;
	}
	return false;
}

static void checkSelfReadingList(const Expression& expression, const std::string& name) {
	if (expression.kind == ExpressionKind::InitList && listedValues(expression) >= 2) {
		std::set<std::string> names;
		collectIdentifiers(expression, names, false);
		// "p()" calls the object, and is no identifier to the walk above.
		if (names.count(name) || callsUnqualified(expression, name)) {
			throw CompileError("the braced list of \"" + name + "\" reads it while initialising it, which "
				"is not lowered; assign that element after the declaration");
		}
		return;
	}
	for (const Expression* child: { expression.left.get(), expression.right.get() }) {
		if (child) checkSelfReadingList(*child, name);
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		checkSelfReadingList(*argument, name);
	}
	for (const InitializerElement& element: expression.elements) {
		checkSelfReadingList(*element.value, name);
	}
}

// C++ initialises element by element, so a later one reads what an earlier one stored; here the variable is
// stored whole, after every element. C++17 (MSL 4+) elides the temporary of a typed "P{..}", so it is checked too.
static void rejectSelfReadingList(const VariableDeclaration& declaration) {
	if (!declaration.initializer) {
		return;
	}
	checkSelfReadingList(*declaration.initializer, declaration.name);
}

// True when the expression reads something only known when the shader runs: a
// parameter, a local that is not a constant, an element of a buffer, or a
// store. Used to refuse such an initialiser on a constexpr; a form that is
// not recognised as runtime is left to the lowering, which folds what it can.
bool Emitter::readsRuntimeValue(const Expression& expression) const {
	if (expression.constantValue) { return false; }
	switch (expression.kind) {
		case ExpressionKind::IntLiteral:
		case ExpressionKind::FloatLiteral:
		case ExpressionKind::BoolLiteral:
		case ExpressionKind::Sizeof:
			return false;
		case ExpressionKind::Assign:
			return true;
		case ExpressionKind::Unary:
			if (expression.unaryOperator == UnaryOperator::PreIncrement
				|| expression.unaryOperator == UnaryOperator::PreDecrement
				|| expression.unaryOperator == UnaryOperator::PostIncrement
				|| expression.unaryOperator == UnaryOperator::PostDecrement) {
				return true;
			}
			break;
		case ExpressionKind::Identifier: {
			const auto local = expression.fileScope ? _bindings.end() : _bindings.find(expression.name);
			if (local == _bindings.end()) {
				// A vector function constant and a computed one have no value until a function runs.
				const auto constant = _functionConstants.find(expression.name);
				const auto derived = _derivedFunctionConstants.find(expression.name);
				return (constant != _functionConstants.end() && constant->second.declaration->type.vectorWidth > 1)
					|| (derived != _derivedFunctionConstants.end() && derived->second.computed);
			}
			return _localFolded.count(local->second.id) == 0 && !local->second.pointeeMsl.isConstexpr
				&& !local->second.constantValue;
		}
		default:
			break;
	}

	if (expression.left && readsRuntimeValue(*expression.left)) {
		return true;
	}
	if (expression.right && readsRuntimeValue(*expression.right)) {
		return true;
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		if (readsRuntimeValue(*argument)) {
			return true;
		}
	}
	for (const InitializerElement& element: expression.elements) {
		if (readsRuntimeValue(*element.value)) {
			return true;
		}
	}
	return false;
}

// A constexpr struct or vector copied into another: its own initializer was
// validated where it was declared.
bool Emitter::namesConstexprAggregate(const Expression& expression) {
	if (expression.kind != ExpressionKind::Identifier) { return false; }
	const auto local = expression.fileScope ? _bindings.end() : _bindings.find(expression.name);
	if (local != _bindings.end()) {
		const Type& type = local->second.pointeeMsl;
		return type.isConstexpr && !type.isPointer && !type.arrayLength && !type.isMatrix()
			&& (type.isVector() || !type.namedType.empty());
	}
	for (const VariableDeclaration& global: _unit.globals) {
		if (global.name == expression.name) {
			return global.type.isConstexpr && !global.type.isPointer && !global.type.arrayLength
				&& !global.type.isMatrix() && (global.type.isVector() || !global.type.namedType.empty());
		}
	}
	return false;
}

// A constexpr brace initializer has to be made of constants. This is checked
// for a declaration that is never reached too, which is invalid all the same.
void Emitter::validateConstexprInitializer(const VariableDeclaration& declaration) {
	if (!declaration.type.isAuto) {
		validateConstexprInitializer(declaration, declaration.type);
	}
}

void Emitter::validateConstexprInitializer(const VariableDeclaration& declaration, const Type& type) {
	if (!type.isConstexpr || !declaration.initializer) {
		return;
	}

	// A matrix has no constexpr constructor in Apple's compiler, so a constexpr
	// matrix is an error whatever it is initialised with.
	if (type.isMatrix() && !type.isPointer && !type.arrayLength) {
		throw CompileError("constexpr variable \"" + declaration.name
			+ "\" must be initialized by a constant expression");
	}

	if (declaration.initializer->kind != ExpressionKind::InitList) {
		const std::string notConstant = "constexpr variable \"" + declaration.name
			+ "\" must be initialized by a constant expression";
		if (readsRuntimeValue(*declaration.initializer)) {
			throw CompileError(notConstant);
		}

		// What can be folded is checked for the operations no constant expression
		// holds, such as a signed overflow or a division by zero. What cannot be
		// folded is left to the lowering.
		if (type.isScalar() && type.namedType.empty()) {
			_foldDomainError = false;
			try {
				foldInitializer(type, *declaration.initializer);
			} catch (const CompileError&) {
				// not a form the folder knows
			}
			const bool outside = _foldDomainError;
			_foldDomainError = false;
			if (outside) {
				throw CompileError(notConstant);
			}
		}
		return;
	}

	const auto validate = [&](const auto& self, const Expression& expression) -> void {
		if (expression.kind == ExpressionKind::InitList) {
			for (const InitializerElement& element: expression.elements) { self(self, *element.value); }
		} else if (!canFoldExpression(expression, declaration.name) && !namesConstexprAggregate(expression)) {
			throw CompileError("a constexpr brace initializer requires a supported constant expression; this form is not lowered yet");
		}
	};
	validate(validate, *declaration.initializer);
}

// Which unscoped enum an expression has the type of. Apple converts neither an
// integer nor another enum to an enum, so a store has to be of the target's own.
// A name for "known not to be an enum" is the empty string; an expression whose
// type is not worked out here is unknown, and a caller then accepts it.
std::optional<std::string> Emitter::enumOf(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::IntLiteral: return expression.enumName;
		case ExpressionKind::FloatLiteral:
		case ExpressionKind::BoolLiteral:
		case ExpressionKind::Binary:
			// The standard library's operator| on two mem_flags.
			if (expression.binaryOperator == BinaryOperator::BitOr && enumOf(*expression.left) == kMemFlagsType
				&& enumOf(*expression.right) == kMemFlagsType) {
				return std::string(kMemFlagsType);
			}
			return std::string();
		case ExpressionKind::Sizeof:
			return std::string();
		case ExpressionKind::Assign:
			return enumOf(*expression.left);
		case ExpressionKind::Unary:
			// Arithmetic on an enum is an int. ++ and -- keep the operand's type but
			// are not allowed on an enum at all.
			if (isStep(expression.unaryOperator)) {
				return std::nullopt;
			}
			// The parser builds -1 for a negative enumerator and tags it; a minus written
			// in the source in front of an enumerator is arithmetic and is not.
			return std::optional<std::string>(expression.enumName);
		case ExpressionKind::Identifier: {
			const auto local = expression.fileScope ? _bindings.end() : _bindings.find(expression.name);
			if (local != _bindings.end()) {
				const Type& type = local->second.pointeeMsl;
				if (type.isPointer || type.arrayLength) {
					return std::nullopt;
				}
				return type.enumName;
			}
			for (const VariableDeclaration& global: _unit.globals) {
				if (global.name == expression.name) {
					return global.type.isPointer || global.type.arrayLength
						? std::nullopt : std::optional<std::string>(global.type.enumName);
				}
			}
			return std::nullopt;
		}
		case ExpressionKind::Member: {
			const StructDecl* decl = structOf(*expression.left);
			if (!decl) {
				return std::string();
			}
			std::string declName;
			const size_t field = fieldIndexOf(*decl, expression.memberName, declName);
			if (field == decl->fields.size()) {
				return std::nullopt;
			}
			const Type& type = decl->fields[field].type;
			return type.isPointer || type.arrayLength ? std::nullopt
				: std::optional<std::string>(type.enumName);
		}
		case ExpressionKind::Comma: return enumOf(*expression.right);
		case ExpressionKind::Construct:
			return expression.constructType ? std::optional<std::string>(expression.constructType->enumName)
				: std::nullopt;
		case ExpressionKind::Conditional: {
			// The arms are the value: the same enum in both is that enum, an arm that is
			// known not to be one makes the whole an integer, and two different
			// enums undergo the usual arithmetic conversions to int.
			const auto first = enumOf(*expression.arguments.at(0));
			const auto second = enumOf(*expression.arguments.at(1));
			if (first && second && *first == *second) {
				return first;
			}
			if ((first && first->empty()) || (second && second->empty()) || (first && second)) {
				return std::string();
			}
			return std::nullopt;
		}
		case ExpressionKind::Call: {
			const Type* returnedType = nullptr;
			if (const auto deduced = enumDeducedByCall(expression)) {
				return deduced;
			}
			if (expression.left->kind == ExpressionKind::Identifier) {
				returnedType = returningType(expression, [](const Type& type) {
					return type.isPointer || type.arrayLength ? std::string("*") : type.enumName;
				});
			} else if (expression.left->kind == ExpressionKind::Member) {
				const StructDecl* owner = structOf(*expression.left->left);
				const auto found = owner ? _helpers.find(owner->name + "::" + expression.left->memberName)
					: _helpers.end();
				returnedType = found == _helpers.end() ? nullptr : &found->second.definition->returnType;
				if (owner && found == _helpers.end()) {
					for (const FunctionTemplate* declaration:
						memberTemplatesOf(owner->name, expression.left->memberName)) {
						std::vector<TemplateArgument> arguments;
						const FunctionDecl* pattern = templatePattern(*declaration, expression.left->templateArguments, arguments);
						if (!pattern || !acceptsArgumentCount(pattern->parameters, expression.arguments.size() + 1)) {
							continue;
						}
						if (returnedType && returnedType->enumName != pattern->returnType.enumName) {
							return std::nullopt;
						}
						returnedType = &pattern->returnType;
					}
				}
			}
			if (!returnedType && expression.left->kind == ExpressionKind::Identifier) {
				if (const std::string vote = simdVoteTypeOf(builtinCalleeName(expression.left->name)); !vote.empty()) {
					return vote;
				}
			}
			if (!returnedType) {
				return std::nullopt;
			}
			const Type& returned = *returnedType;
			return returned.isPointer || returned.arrayLength ? std::nullopt
				: std::optional<std::string>(returned.enumName);
		}
		case ExpressionKind::Index: {
			if (const StructDecl* owner = indexOperatorOwner(expression)) {
				if (expression.arguments.size() != 1) {
					return std::nullopt;
				}
				std::optional<std::string> agreed;
				bool disagree = false;
				for (const HelperFunction* op: helpersNamed(owner->name + "::operator[]")) {
					if (op->definition->parameters.size() != 2) {
						continue;
					}
					const Type& returned = returnTypeOf(*op->definition);
					if (returned.isAuto || returned.isPointer || returned.arrayLength) {
						disagree = true;
						break;
					}
					if (agreed && *agreed != returned.enumName) {
						disagree = true;
						break;
					}
					agreed = returned.enumName;
				}
				if (!disagree) {
					return agreed;
				}
				std::vector<Id> prepared;
				const HelperFunction* chosen = resolveIndexOverload(expression, *owner, prepared, true);
				if (!chosen) {
					return std::nullopt;
				}
				const Type& returned = returnTypeOf(*chosen->definition);
				return returned.isAuto || returned.isPointer || returned.arrayLength
					? std::nullopt : std::optional<std::string>(returned.enumName);
			}
			if (const Type* pointer = pointerMemberType(*expression.left)) {
				return pointer->enumName;
			}
			if (expression.left->kind == ExpressionKind::Identifier) {
				const auto& table = expression.left->fileScope ? _fileScopeBound : _bindings;
				const auto local = table.find(expression.left->name);
				if (local != table.end() && local->second.pointeeMsl.innerArrayLengths.empty()
					&& (!local->second.isBuffer || !local->second.pointeeMsl.arrayLength)) {
					return local->second.pointeeMsl.enumName;
				}
			}
			if (const Binding* pointer = arrayPointerBinding(*expression.left);
				pointer && pointer->pointeeMsl.innerArrayLengths.empty()) {
				return pointer->pointeeMsl.enumName;
			}
			if (const std::optional<Type> resolved = placeType(expression);
				resolved && !resolved->isPointer && !resolved->arrayLength) {
				return resolved->enumName;
			}
			// *(p + 1) and ((device E*)p)[i].
			if (pointerForm(*expression.left)) {
				const Type& pointee = pointerRoot(*expression.left)->pointeeMsl;
				if (!pointee.arrayLength && pointee.innerArrayLengths.empty()) {
					return pointee.enumName;
				}
			}
			return std::nullopt;
		}
		default:
			return std::nullopt;
	}
}

// A template's pattern does not say which enum its instance returns for an enum argument (a returned T, a
// conditional_t of it), so the call is resolved, and what it emits dropped, to read the chosen function.
// Nothing for a call that names no template or passes no enum.
std::optional<std::string> Emitter::enumDeducedByCall(const Expression& call) {
	// A file-scope initialiser is in no function, so it has no caller to resolve a call from.
	const FunctionDecl* caller = _helper ? _helper : _entryPoint;
	if (!caller) {
		return std::nullopt;
	}
	if (call.enumResultIn == caller) {
		return call.enumResult;
	}
	const auto keep = [&](std::optional<std::string> tag) {
		call.enumResultIn = caller;
		call.enumResult = tag;
		return tag;
	};
	bool templated = false;
	if (call.left->kind == ExpressionKind::Identifier) {
		templated = !templatesCalled(call).empty();
	} else if (call.left->kind == ExpressionKind::Member) {
		const StructDecl* owner = structOf(*call.left->left);
		templated = owner && !memberTemplatesOf(owner->name, call.left->memberName).empty();
	}
	if (!templated || std::none_of(call.arguments.begin(), call.arguments.end(), [&](const ExpressionPtr& argument) {
			const auto tag = enumOf(*argument);
			return tag && !tag->empty();
		})) {
		return keep(std::nullopt);
	}
	const Id savedPending = std::exchange(_pendingObject, InvalidId);
	const Id savedAddress = std::exchange(_pendingAddress, InvalidId);
	const HelperFunction* chosen = nullptr;
	discardLifted([&] {
		const Expression* receiver = nullptr;
		std::vector<Id> prepared;
		chosen = findHelper(call, receiver, prepared);
	});
	_pendingObject = savedPending;
	_pendingAddress = savedAddress;
	if (!chosen) {
		return keep(std::nullopt);
	}
	const Type& returned = returnTypeOf(*chosen->definition);
	return keep(returned.isAuto || returned.isPointer || returned.arrayLength
		? std::nullopt : std::optional<std::string>(returned.enumName));
}

std::string Emitter::scopedEnumOf(const Expression& expression) {
	const auto tag = enumOf(expression);
	return tag && _unit.scopedEnums.count(*tag) ? *tag : std::string();
}

bool Emitter::isComponentValue(const Expression& expression) {
	const auto tag = enumOf(expression);
	return tag && *tag == "metal::component";
}

void Emitter::checkBinaryComponentOperands(BinaryOperator op, const Expression& left, const Expression& right) {
	const std::string leftScoped = scopedEnumOf(left);
	const std::string rightScoped = scopedEnumOf(right);
	if (leftScoped.empty() && rightScoped.empty()) {
		return;
	}
	const bool joinsFlags = op == BinaryOperator::BitOr && leftScoped == kMemFlagsType;
	if (!((isComparisonOperator(op) || joinsFlags) && leftScoped == rightScoped)) {
		// binaryOperatorSpelling only names the operators that have a compound form.
		const bool spelled = !isComparisonOperator(op) && op != BinaryOperator::LogicalAnd
			&& op != BinaryOperator::LogicalOr;
		throw CompileError((spelled ? std::string("operator ") + binaryOperatorSpelling(op) : std::string("this operator"))
			+ " does not accept a value of scoped enum " + (leftScoped.empty() ? rightScoped : leftScoped)
			+ withoutCast(leftScoped.empty() ? rightScoped : leftScoped));
	}
}

void Emitter::checkConditionalOperands(const Expression& condition, const Expression& whenTrue,
	const Expression& whenFalse) {
	requireEnumValue("", condition, "the condition of ?:");
	const std::string trueScoped = scopedEnumOf(whenTrue);
	const std::string falseScoped = scopedEnumOf(whenFalse);
	if (trueScoped != falseScoped) {
		throw CompileError("conditional operator '?:' cannot mix scoped enum "
			+ (trueScoped.empty() ? falseScoped : trueScoped) + " with another type");
	}
}

Id Emitter::emitNonComponent(const Expression& expression, const std::string& what) {
	requireEnumValue("", expression, what);
	return pixelValue(emitExpression(expression));
}

// The error for a store of something that is not the target's enum. An
// enumerator of an anonymous enum can not be told from the target's here, so it passes.
void Emitter::requireEnumValue(const std::string& target, const Expression& value,
	const std::string& what) {
	const auto given = enumOf(value);
	if (target.empty()) {
		if (given && _unit.scopedEnums.count(*given)) {
			throw CompileError(what + " does not accept a value of scoped enum " + *given + withoutCast(*given));
		}
		return;
	}
	if (!given || *given == target || isUnnamedEnum(*given)) {
		return;
	}
	throw CompileError(what + " has the enum type " + target + ", and "
		+ (given->empty() ? std::string("an integer") : "a value of the enum " + *given)
		+ " does not convert to it" + (target == kMemFlagsType ? "" : "; write a cast, as (" + target + ")value"));
}

// The SPIR-V type of an array type, one array per dimension, outermost first.
Id Emitter::arrayTypeOf(const Type& type) {
	Type base = type;
	base.arrayLength.reset();
	base.innerArrayLengths.clear();
	Id id = declaredTypeOf(base);
	for (auto inner = type.innerArrayLengths.rbegin(); inner != type.innerArrayLengths.rend(); ++inner) {
		id = _types.array(id, *inner);
	}
	return _types.array(id, *type.arrayLength);
}

// The value of an array from a (possibly nested) list. A row that is not in braces takes
// the following entries, as in C++ brace elision; a shorter list zero-fills the rest. The
// list is consumed from position, and a braced list that leaves entries over is an error.
Id Emitter::emitArrayInit(const Type& type, const std::vector<InitializerElement>& entries,
	size_t& position, bool braced, const ArrayLeaves& leaves) {
	// array<T, N> a = {{1, 2, 3}} or {array<T, N>{{1, 2, 3}}}: peel any matching array<T, N>{...}
	// copy-list-init wrapper first, then unwrap an untyped wrapper at most once per dimension.
	const std::vector<InitializerElement>* list = &entries;
	while (type.isStdArray && braced && list->size() == 1 && (*list)[0].fieldName.empty()
		&& (*list)[0].value->kind == ExpressionKind::InitList && (*list)[0].value->constructType
		&& sameArrayType(type, *(*list)[0].value->constructType)) {
		list = &(*list)[0].value->elements;
	}
	if (type.isStdArray && braced && list->size() == 1 && (*list)[0].fieldName.empty()
		&& (*list)[0].value->kind == ExpressionKind::InitList && !(*list)[0].value->constructType) {
		list = &(*list)[0].value->elements;
	}
	Type element = type;
	element.dropOuterDimension();
	const bool rows = element.arrayLength.has_value();
	const uint32_t length = *type.arrayLength;

	std::vector<uint32_t> parts;
	while (parts.size() < length && position < list->size()) {
		const InitializerElement& entry = (*list)[position];
		if (!entry.fieldName.empty()) {
			throw CompileError("a field designator requires a struct initializer");
		}
		const bool nonArrayTypedList = entry.value->kind == ExpressionKind::InitList
			&& entry.value->constructType && entry.value->constructType->arrayRank() < element.arrayRank();
		if (rows && (entry.value->kind != ExpressionKind::InitList || nonArrayTypedList)) {
			parts.push_back(emitArrayInit(element, *list, position, false, leaves));
			continue;
		}
		++position;
		if (rows) {
			requireArrayElementMatch(element, *entry.value);
			size_t inner = 0;
			parts.push_back(emitArrayInit(element, entry.value->elements, inner, true, leaves));
		} else {
			requireArrayElementMatch(element, *entry.value);
			parts.push_back(leaves.element(element, entry.value.get()));
		}
	}
	if (braced && position < list->size()) {
		throw CompileError("excess elements in array initializer");
	}
	while (parts.size() < length) {
		if (rows) {
			size_t none = 0;
			parts.push_back(emitArrayInit(element, {}, none, true, leaves));
		} else {
			parts.push_back(leaves.element(element, nullptr));
		}
	}
	return leaves.compose(arrayTypeOf(type), parts);
}

// The value of an array built from a braced list, in the function's own storage.
Id Emitter::emitArrayListValue(const Type& type, const Expression& list) {
	requireArrayElementMatch(type, list);
	return emitArrayElements(type, list.elements, 0, true, nullptr);
}

// The same from the elements at position on, which are not in braces of their own where braced is false. An element
// that was already evaluated is in values.
Id Emitter::emitArrayElements(const Type& type, const std::vector<InitializerElement>& elements, size_t position,
	bool braced, const std::vector<std::optional<Id>>* values) {
	size_t next = position;
	Expression none;
	none.kind = ExpressionKind::InitList;
	ArrayLeaves leaves;
	leaves.element = [&](const Type& leaf, const Expression* entry) {
		if (!entry) {
			return emitInitListValue(leaf, none);
		}
		const std::optional<Id> known = values ? (*values)[next++] : std::nullopt;
		if (entry->kind == ExpressionKind::InitList) {
			return emitInitListValue(leaf, *entry);
		}
		if (!leaf.isPointer && !leaf.arrayLength) {
			requireEnumValue(leaf.enumName, *entry, "an element of the initializer list");
		}
		const Id value = known ? *known : emitExpression(*entry);
		refuseUnrunCopy(*entry, leaf, value, "an array element");
		return leaf.namedType.empty() && leaf.isScalar()
			? convertListScalar(value, leaf, *entry)
			: convertImplicit(value, declaredTypeOf(leaf));
	};
	leaves.compose = [&](Id composite, const std::vector<uint32_t>& parts) {
		return composeStruct(composite, parts);
	};
	return emitArrayInit(type, elements, position, braced, leaves);
}

// A fixed-length array in the function's own storage: float a[4], float a[2][3],
// const float3 d[3] = {...} and a[] = {...}. A shorter list zero-fills the rest, as in
// C++, and a longer one is an error. An index is not checked at run time, and a
// constant one past the end is refused.
void Emitter::emitLocalArray(const VariableDeclaration& declaration, const Type& type, bool storageOnly) {
	// A threadgroup array is shared by every invocation of the workgroup, so it
	// lives in Workgroup storage rather than the function's own. Nothing else
	// changes: the type, the initialiser and the index paths are the same, which
	// is why every path that walks a local array has to accept this storage
	// class too (see isLocalStorage).
	//
	// No explicit layout is emitted on the array type. Workgroup storage has
	// an implicit one, and VUID-StandaloneSpirv-None-10684 rejects an explicit
	// one on it, naming the decoration it found: "the Workgroup storage class
	// has an explicit layout from the ArrayStride decoration". The rule is
	// about explicit layout generally, not ArrayStride alone; the same VUID
	// rejects Offset on a struct reached from a Workgroup array. mslc emits
	// neither here, so ArrayStride is the only one it could have got wrong.
	//
	// A separate rule, VUID-StandaloneSpirv-None-04645, limits Workgroup
	// storage to the compute execution model, which is why a threadgroup
	// variable is a kernel-only declaration (see checkThreadgroupLocal).
	//
	// An element is reached with OpAccessChain whose result type is a pointer
	// to the element, not to the array.
	const bool threadgroup = type.addressSpace == AddressSpace::Threadgroup;
	if (threadgroup) {
		// The same two rules a threadgroup scalar obeys: a kernel, and no
		// initialiser. An array that skipped these used to reach the SPIR-V
		// writer and come out as a Workgroup variable in a fragment or vertex
		// entry point, which spirv-val rejects, so mslc exited 0 and wrote a
		// module it had just made invalid.
		checkThreadgroupLocal(declaration);
	} else if (type.resource != ResourceKind::None || type.addressSpace != AddressSpace::None) {
		// Thread was dropped by emitValueDeclaration; device and constant are not a local's.
		throw CompileError("an array of " + typeName(type) + " is not lowered yet; mslc lowers an array "
			"of scalars, vectors, matrices and structs in the function's own storage or in "
			"threadgroup storage");
	}
	const spirv::StorageClassValue storage =
		threadgroup ? spirv::StorageClass::Workgroup : spirv::StorageClass::Function;

	Type element = type;
	element.arrayLength.reset();
	element.innerArrayLengths.clear();
	const Id arrayType = arrayTypeOf(type);

	// A constructor is not run in threadgroup storage, and an element whose default constructor is deleted
	// by a const member cannot be left to it: zero-filling either would read a different value.
	const bool constructs = _unit.runsConstructor(element);
	if (!element.namedType.empty()) {
		const StructDecl* decl = _unit.findStruct(element.namedType);
		if (decl && (threadgroup ? decl->hasConstructors || constructs
				: decl->hasConstructors && !constructs && !_unit.defaultConstructsTrivially(*decl))) {
			size_t elements = 1;
			for (const uint32_t length: type.innerArrayLengths) { elements *= length; }
			elements *= *type.arrayLength;
			const size_t given = declaration.initializer ? declaration.initializer->elements.size() : 0;
			if (given < elements || type.arrayRank() > 1) {
				throw CompileError("an array of " + element.namedType + ", which has a constructor, needs a "
					"value for every element; the constructor is not run for the rest yet");
			}
		}
	}

	// A threadgroup array gets no initialising store: Metal leaves threadgroup memory
	// uninitialised and every invocation reaches this declaration, so a store would
	// erase what the others had already written.
	Id initial = InvalidId;
	if (!storageOnly && !threadgroup) {
		if (!declaration.initializer) {
			initial = constructs ? emitDefaultValue(type) : _types.zero(arrayType);
		} else if (declaration.initializer->kind != ExpressionKind::InitList && type.isStdArray) {
			const Id value = emitExpression(*declaration.initializer);
			refuseUnrunCopy(*declaration.initializer, type, value, "the array \"" + declaration.name + "\"");
			initial = convertImplicit(value, arrayType);
		} else if (declaration.initializer->kind != ExpressionKind::InitList) {
			throw CompileError("array initializer must be an initializer list");
		} else {
			initial = emitArrayListValue(type, *declaration.initializer);
		}
	}

	// A threadgroup array was already declared, and added to the entry point's
	// interface, by the reserveThreadgroupLocal pre-pass that runs before
	// OpEntryPoint is emitted. Re-declaring it here would put a second
	// Workgroup variable in the module that no entry point lists.
	Id variable = InvalidId;
	if (threadgroup) {
		const auto reserved = _threadgroupLocals.find(&declaration);
		if (reserved == _threadgroupLocals.end()) {
			throw CompileError("the threadgroup array \"" + declaration.name
				+ "\" was not reserved before the entry point was emitted");
		}
		variable = reserved->second;
	} else {
		variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(storage, arrayType),
			{ static_cast<uint32_t>(storage) });
	}
	if (!storageOnly && !threadgroup) {
		_builder.emit(spirv::OpStore, { variable, initial });
	}
	bindLocal(declaration.name, variable, arrayType, type, storage);
}

void Emitter::emitVariableDeclaration(const VariableDeclaration& declaration, bool storageOnly) {
	if (!declaration.bindings.empty()) {
		emitBindingDeclaration(declaration, storageOnly);
		return;
	}
	if (declaration.type.isAuto) {
		if (storageOnly) {
			throw CompileError("the auto variable \"" + declaration.name + "\" is declared where its "
				"initialiser is not evaluated, so its type cannot be deduced; this is not lowered yet");
		}
		if (declaration.isReference) {
			emitReferenceDeclaration(declaration);
		} else {
			emitAutoDeclaration(declaration);
		}
		return;
	}

	if (declaration.deferredLengths.empty()) {
		emitValueDeclaration(declaration, declaration.type, InvalidId, storageOnly);
		return;
	}
	// Array lengths written with the size of an expression, which the parser left for here.
	Type type = declaration.type;
	for (size_t i = 0; i < declaration.deferredLengths.size(); ++i) {
		if (!declaration.deferredLengths[i]) {
			continue;
		}
		// A length of a floating type is no array length, whatever it folds to ("true ? sizeof(x) : 2.5f").
		const std::optional<Type> written = sizeofExpressionType(*declaration.deferredLengths[i]);
		if (!written || !written->isScalar() || written->isPointer || written->arrayLength || !written->namedType.empty()
			|| (written->scalar != ScalarKind::Bool && !isIntegerKind(written->scalar))) {
			throw CompileError("the length of the array \"" + declaration.name + "\" is not an expression of an integer "
				"type that mslc reads from the declarations");
		}
		const FoldedConstant folded = foldExpression(*declaration.deferredLengths[i]);
		// A negative length is sign-extended, so it is over the limit too.
		const uint64_t length = folded.scalar == ScalarKind::Bool ? (folded.boolean ? 1 : 0) : folded.integer;
		if (folded.isComposite || (folded.scalar != ScalarKind::Bool && !isIntegerKind(folded.scalar))
			|| length > UINT32_MAX) {
			throw CompileError("the length of the array \"" + declaration.name + "\" needs a constant integer between "
				"1 and 4294967295");
		}
		if (length == 0) {
			throw CompileError("zero-length arrays are not permitted in C++");
		}
		(i == 0 ? *type.arrayLength : type.innerArrayLengths[i - 1]) = static_cast<uint32_t>(length);
	}
	emitValueDeclaration(declaration, type, InvalidId, storageOnly);
}

// The type an auto takes from the value it is initialised with, keeping what the
// declaration wrote around the auto: const, constexpr and the address space.
Type Emitter::deduceAutoType(const Type& written, Id valueType, const std::string& name) {
	Type deduced;
	deduced.isConst = written.isConst;
	deduced.isConstexpr = written.isConstexpr;
	deduced.isStatic = written.isStatic;
	deduced.addressSpace = written.addressSpace;

	const std::string quoted = "\"" + name + "\"";
	if (valueType == InvalidId) {
		throw CompileError("variable " + quoted + " has incomplete type 'void'");
	}
	if (const auto scalar = _types.scalarKindOf(valueType)) {
		deduced.scalar = *scalar;
		return deduced;
	}
	if (const TypeTable::MatrixInfo* matrix = _types.matrixInfo(valueType)) {
		deduced.scalar = matrix->scalar;
		deduced.matrixColumns = matrix->columns;
		deduced.vectorWidth = matrix->rows;
		return deduced;
	}
	if (const Id component = _types.componentOf(valueType); component != InvalidId) {
		deduced.scalar = *_types.scalarKindOf(component);
		deduced.vectorWidth = _types.vectorWidth(valueType);
		return deduced;
	}
	TypeTable::StructForm form;
	if (_types.structForm(valueType, form)) {
		deduced.namedType = form.name;
		return deduced;
	}
	throw CompileError("the type of " + quoted + " cannot be deduced from its initialiser: it is an array, "
		"a pointer, a texture or another type that is not lowered as a local value yet");
}

// The value of a packed vector is the unpacked one, so an auto deduced from it takes its packing from the initialiser
// as written. True when that is not known: the initialiser may be packed and its spelling does not say.
bool Emitter::readWrittenPacking(Type& deduced, const Expression& initializer) {
	if (!deduced.isVector() || deduced.isMatrix()) {
		return false;
	}
	const std::optional<Type> written = loweredExpressionType(initializer);
	if (written || !mayBePacked(initializer)) {
		deduced.isPacked = written && written->isPacked;
		return false;
	}
	const std::optional<bool> packing = writtenPacking(initializer);
	deduced.isPacked = packing.value_or(false);
	return !packing;
}

// An auto local: the initialiser is evaluated first, and the variable takes the
// type of the value it produced. The name may not appear in the initialiser.
void Emitter::emitAutoDeclaration(const VariableDeclaration& declaration) {
	const Expression& initializer = *declaration.initializer;
	if (initializer.kind == ExpressionKind::InitList && !initializer.constructType) {
		throw CompileError("the auto variable \"" + declaration.name + "\" initialised from a braced "
			"list is not lowered yet");
	}
	const std::optional<std::string> given = enumOf(initializer);
	if (given && isUnnamedEnum(*given)) {
		throw CompileError("the auto variable \"" + declaration.name + "\" would have the enum type "
			"of an unnamed enum, which is not lowered yet; write the enum type");
	}

	std::set<std::string> names;
	collectIdentifiers(initializer, names, false);
	if (names.count(declaration.name)) {
		throw CompileError("variable \"" + declaration.name + "\" declared with deduced type 'auto' "
			"cannot appear in its own initializer");
	}

	if (initializer.kind == ExpressionKind::Identifier) {
		const Binding* named = findResourceBinding(initializer.name, initializer.fileScope);
		if (named && named->pointeeMsl.resource != ResourceKind::None) {
			checkDeclarationAlignment(declaration, 8);
			bindResourceAlias(declaration, nullptr);
			return;
		}
	}

	// "device auto* p = e;": e has to be a pointer, and what is written around the auto holds for p too.
	const bool written = declaration.type.isPointer;
	if (!written && arrayPointerValue(initializer, true)) {
		Type pointer = declaration.type;
		pointer.isPointer = true;
		pointer.isPointerConst = declaration.type.isConst;
		pointer.isConst = false;
		checkDeclarationAlignment(declaration, 8);
		declareArrayPointerLocal(declaration, pointer);
		return;
	}
	if (const Expression& address = decayed(initializer); pointerForm(address)) {
		// auto p = in + i: a pointer local of the pointer's own type.
		const Binding* root = pointerRoot(address);
		Type pointer = root->pointeeMsl;
		pointer.isPointer = true;
		pointer.isConst = root->pointeeMsl.isConst || root->readOnly;
		pointer.isPointerConst = declaration.type.isConst;
		if (written) {
			if (declaration.type.addressSpace != pointer.addressSpace) {
				throw CompileError("the pointer \"" + declaration.name + "\" is declared in the "
					+ addressSpaceName(declaration.type.addressSpace) + " address space and given a pointer to "
					+ addressSpaceName(pointer.addressSpace) + " memory");
			}
			pointer.isConst = pointer.isConst || declaration.type.isConst;
			pointer.isPointerConst = declaration.type.isPointerConst;
		}
		// A conditional of a plain and a coherent pointer is a coherent one.
		const std::function<bool(const Expression&)> coherent = [&](const Expression& arm) {
			if (arm.kind == ExpressionKind::Conditional) {
				return coherent(*arm.arguments[0]) || coherent(*arm.arguments[1]);
			}
			const Binding* from = pointerRoot(arm);
			return from && from->pointeeMsl.coherent;
		};
		pointer.coherent = declaration.type.coherent || coherent(initializer);
		checkDeclarationAlignment(declaration, 8);
		declarePointerLocal(declaration, pointer);
		return;
	}
	if (written) {
		throw CompileError("the pointer \"" + declaration.name + "\" declared with auto is only lowered for a pointer "
			"into a device or constant buffer");
	}
	// Only a unit with a copy constructor needs the class before the value.
	const StructDecl* source = std::any_of(_unit.helpers.begin(), _unit.helpers.end(), isCopyConstructor)
		? classOf(initializer) : nullptr;
	Type copied;
	if (source && declaresCopy(source->name)) {
		// An array of the class gives the same class, and is no object of it to copy construct.
		Id trial = InvalidId;
		discardLifted([&] { trial = emitExpression(initializer); });
		const std::string* name = trial == InvalidId ? nullptr : _types.structNameOf(_builder.typeOf(trial), nullptr);
		if (name && *name == source->name) {
			copied.namedType = source->name;
		}
	}
	const Id value = emitExpression(copyInitialiser(copied, initializer));
	Type type = deduceAutoType(declaration.type, _builder.typeOf(value), declaration.name);
	if (type.arrayLength) {
		refuseUnrunCopy(initializer, type, value, "the array \"" + declaration.name + "\"");
	}
	// An enum or a vote is a tag over an integer, so an auto takes both: the value's type and the tag.
	if (given) {
		type.enumName = *given;
	}
	const bool packedUnknown = readWrittenPacking(type, initializer);
	emitValueDeclaration(declaration, type, value, false);
	if (const auto binding = _bindings.find(declaration.name); packedUnknown && binding != _bindings.end()) {
		binding->second.packedUnknown = true;
	}
}

// A local of value type. deduced is the already evaluated initialiser of an
// auto, or InvalidId when the declaration's own initialiser is evaluated here.
void Emitter::emitValueDeclaration(const VariableDeclaration& declaration, const Type& type, Id deduced,
	bool storageOnly) {
	// Whatever way the local is bound below, its alignas is kept on the binding for alignof of its name.
	struct KeepAlignment {
		Emitter& emitter;
		const VariableDeclaration& declaration;
		~KeepAlignment() {
			const auto binding = emitter._bindings.find(declaration.name);
			if (declaration.declaredAlignment() != 0 && binding != emitter._bindings.end() && std::uncaught_exceptions() == 0) {
				binding->second.alignment = declaration.declaredAlignment();
			}
		}
	} keepAlignment { *this, declaration };
	rejectSelfReadingList(declaration);
	if (declaration.alignment != 0) {
		checkDeclarationAlignment(declaration, alignofType(type, _unit));
	}
	if (const StructDecl* resources = resourceStructOf(type)) {
		declareResourceStruct(declaration, *resources);
		return;
	}
	if (!declaration.initializer && !type.isPointer && _unit.holdsInterpolant(type.namedType)) {
		throw CompileError("the local \"" + declaration.name + "\" is or holds an interpolant, which has to be "
			"initialised as a copy of a [[stage_in]] one");
	}
	if (type.resource != ResourceKind::None) {
		if (declaration.initializer) {
			bindResourceAlias(declaration, &type);
		} else {
			declareLocalSampler(declaration);
		}
		return;
	}

	// "thread float3 v", "thread S s = {..}" and "thread float a[4]" are the function's own
	// storage, which is what an unqualified local is, so the qualifier is dropped here once
	// for every value local. A pointer or a reference keeps it: the address space is part of
	// what it points at.
	if (type.addressSpace == AddressSpace::Thread && !type.isPointer && !declaration.isReference) {
		Type plain = type;
		plain.addressSpace = AddressSpace::None;
		emitValueDeclaration(declaration, plain, deduced, storageOnly);
		return;
	}

	if (type.isAtomic && !type.isPointer && !declaration.isReference
		&& (type.addressSpace != AddressSpace::Threadgroup || !type.innerArrayLengths.empty())) {
		throw CompileError("a local atomic \"" + declaration.name + "\" is not allowed: an atomic lives in a "
			"device buffer, and a function takes a pointer to it");
	}

	if (declaration.isReference) {
		emitReferenceDeclaration(declaration);
		return;
	}
	if (type.addressSpace != AddressSpace::Threadgroup) {
		rejectAtomicStructCopy(type, "the local \"" + declaration.name + "\"");
	}

	// A local has to be a value: the declaration stores an initialiser into a
	// Function-storage variable, and declaredTypeOf answers a pointer type with
	// its pointee, so a local of pointer or array type would be declared as that
	// base and have the initialiser converted to it. "float *p = 0;" stored a
	// float 0.0 into a pointer and "float[2] v;" declared one float, both of
	// which validate. The type is quoted as the source spelled it, so the
	// message names "float *" rather than "float".
	if (type.isPointer && !declaration.isReference && (type.addressSpace == AddressSpace::Device
		|| type.addressSpace == AddressSpace::Constant)) {
		if (type.addressSpace == AddressSpace::Constant && pointsIntoConstantArray(declaration.initializer.get())) {
			declareArrayPointerLocal(declaration, type);
			return;
		}
		declarePointerLocal(declaration, type);
		return;
	}
	if (type.isPointer && (type.addressSpace == AddressSpace::Thread || type.addressSpace == AddressSpace::Threadgroup)) {
		declareArrayPointerLocal(declaration, type);
		return;
	}
	if (type.isPointer) {
		throw CompileError("a local of type " + typeName(type)
			+ " is not lowered yet, since a pointer is not a value mslc can declare "
				"in a function's own storage");
	}

	if (type.arrayLength) {
		emitLocalArray(declaration, type, storageOnly);
		return;
	}

	const Id typeId = declaredTypeOf(type);

	if (type.addressSpace == AddressSpace::Threadgroup) {
		declareThreadgroupLocal(declaration, type, typeId);
		return;
	}

	if (!storageOnly) {
		validateConstexprInitializer(declaration, type);
	}
	if (!storageOnly && declaration.initializer
		&& declaration.initializer->kind != ExpressionKind::InitList
		&& (!type.enumName.empty() || (!type.isPointer && !type.arrayLength))) {
		requireEnumValue(type.enumName, *declaration.initializer,
			"the variable \"" + declaration.name + "\"");
	}

	// The name is in scope in its own initializer, so the binding is installed
	// before the initializer is looked up rather than after. "int value = value;"
	// resolves the int being declared, whose slot is still uninitialized, which
	// is what Apple accepts with only an uninitialized warning. Binding after
	// the initializer resolved the outer name instead: a file-scope float4 named
	// value made the initializer a scalar and the conversion was rejected with
	// "a scalar cannot be converted to a vector".
	const Id pointerType = _types.pointer(spirv::StorageClass::Function, typeId);
	const Id id = _builder.emitDeclTyped(spirv::OpVariable, pointerType,
		{ static_cast<uint32_t>(spirv::StorageClass::Function) });
	bindLocal(declaration.name, id, typeId, type);

	Id initial = InvalidId;
	if (deduced != InvalidId) {
		initial = convertImplicit(deduced, typeId);
	} else if (!storageOnly && declaration.initializer) {
		// bool b = p; nullptr_t converts to bool by direct-initialisation only ([conv.bool]).
		const std::optional<Id> truth = typeId == _boolType && !isNullptr(*declaration.initializer)
			? emitPointerTruth(*declaration.initializer) : std::nullopt;
		const Id initializer = truth ? *truth : declaration.initializer->kind == ExpressionKind::InitList
			? emitInitListValue(type, *declaration.initializer)
			: emitExpression(copyInitialiser(type, *declaration.initializer));
		initial = convertImplicit(initializer, typeId);
	} else if (!storageOnly && declaration.listedMembers) {
		// A constructor's own object: its constructor is the one running, so only its members are.
		const StructDecl& decl = *_unit.findStruct(type.namedType);
		const bool constructs = std::any_of(decl.fields.begin(), decl.fields.end(), [&](const StructField& field) {
			return !declaration.listedMembers->count(field.name) && _unit.runsConstructor(field.type);
		});
		initial = constructs ? convertImplicit(emitDefaultMembers(decl, type, *declaration.listedMembers), typeId)
			: _types.zero(typeId);
	} else if (!storageOnly) {
		initial = _unit.runsConstructor(type) ? convertImplicit(emitDefaultValue(type), typeId) : _types.zero(typeId);
	}

	if (!storageOnly) {
		_builder.emit(spirv::OpStore, { id, initial });
	}

	if (!storageOnly && declaration.initializer && (type.isConst || type.isConstexpr)) {
		recordIntVector(id, type, *declaration.initializer);
	}

	const Type& declared = type;
	if (declaration.initializer && declared.isConst && !declared.isConstexpr && !declared.isPointer
		&& !declared.isVector() && !declared.isMatrix() && declared.namedType.empty()
		&& !declared.arrayLength && !isFloatKind(declared.scalar)
		&& !readsRuntimeValue(*declaration.initializer)) {
		_bindings[declaration.name].constantValue = true;
	}
	if (!storageOnly && declaration.initializer && !_types.isAggregate(typeId)
		&& (type.isConstexpr || (type.isConst && !isFloatKind(type.scalar)))) {
		const Expression* expression = declaration.initializer.get();
		while (expression->kind == ExpressionKind::InitList && !expression->constructType
			&& expression->elements.size() == 1 && expression->elements.front().fieldName.empty()) {
			expression = expression->elements.front().value.get();
		}
		FoldedConstant folded;
		folded.scalar = type.scalar;
		const bool empty = expression->kind == ExpressionKind::InitList && !expression->constructType
			&& expression->elements.empty();
		if (empty || canFoldExpression(*expression, declaration.name)) {
			if (!empty) { folded = foldExpression(*expression); }
			const ScalarKind to = type.scalar;
			if (to == ScalarKind::Bool) {
				folded.boolean = folded.scalar == ScalarKind::Bool ? folded.boolean
					: isFloatKind(folded.scalar) ? folded.number != 0 : folded.integer != 0;
				folded.scalar = to;
			} else if (folded.scalar == ScalarKind::Bool) {
				folded.integer = folded.boolean ? 1 : 0;
				folded.scalar = ScalarKind::Int;
			}
			if (!isFloatKind(folded.scalar) || isFloatKind(to)) {
				const FoldedConstant converted = convertConstant(folded, to);
				if (!isFloatKind(to) || std::isfinite(converted.number)) { _localFolded[id] = converted; }
			}
		}
	}
	if (!storageOnly && type.isConst && declaration.initializer
		&& type.namedType.empty() && type.isScalar()
		&& !isFloatKind(type.scalar)) {
		try {
			_bindings[declaration.name].folded = foldInitializer(type, *declaration.initializer);
		} catch (const CompileError&) {
			// A const local may have a runtime initializer without being a constant expression.
		}
	}
}

void Emitter::declareThreadgroupLocal(const VariableDeclaration& declaration, const Type& type, Id typeId) {
	checkThreadgroupLocal(declaration);
	if (_unit.runsConstructor(type)) {
		throw CompileError("the threadgroup local \"" + declaration.name + "\" needs a constructor run, which is "
			"not lowered in threadgroup storage");
	}
	const auto reserved = _threadgroupLocals.find(&declaration);
	if (reserved == _threadgroupLocals.end()) {
		throw CompileError("the threadgroup local \"" + declaration.name + "\" is not lowered yet");
	}
	bindLocal(declaration.name, reserved->second, typeId, type);
	_bindings[declaration.name].storageClass = spirv::StorageClass::Workgroup;
}

// pointeeMsl is what a member access on the local resolves its fields against.
void Emitter::bindLocal(const std::string& name, Id variable, Id type, const Type& msl,
	spirv::StorageClassValue storage) {
	Binding binding;
	binding.id = variable;
	binding.isPointer = true;
	binding.pointeeType = type;
	binding.storageClass = storage;
	binding.pointeeMsl = msl;
	binding.readOnly = msl.isConst;
	_bindings[name] = binding;
}

bool Emitter::isLocalStorage(spirv::StorageClassValue storage) const {
	return storage == spirv::StorageClass::Function
		|| storage == spirv::StorageClass::Private
		|| storage == spirv::StorageClass::Workgroup;
}

// A threadgroup variable is one Workgroup variable at module scope, shared by every
// invocation of the group. Apple takes it only in a kernel. mslc refuses an
// initialiser: Apple initialises it, but how many invocations run the
// initialiser and in what order is not something the source states.
void Emitter::checkThreadgroupLocal(const VariableDeclaration& declaration) {
	if (_helper || (_entryPoint->stage != Stage::Kernel && _entryPoint->stage != Stage::Object
		&& _entryPoint->stage != Stage::Mesh)) {
		throw CompileError("variables in the threadgroup address space can only be declared in a kernel function, object function or mesh function");
	}
	if (declaration.initializer) {
		throw CompileError("a threadgroup local \"" + declaration.name + "\" with an initialiser is not lowered "
			"yet; declare it without one and assign it after a threadgroup_barrier");
	}
}

} // namespace mslc
