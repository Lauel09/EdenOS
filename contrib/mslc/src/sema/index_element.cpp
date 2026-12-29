#include "sema/emitter.h"

namespace mslc {

std::string notAPointer(const std::string& name) {
	return "\"" + name + "\" is not a pointer, so unary '*' cannot dereference it";
}


const Binding* Emitter::arrayRootBinding(const Expression& expression, size_t& depth) const {
	depth = 0;
	const Expression* current = &expression;
	while (current->kind == ExpressionKind::Index && !current->isDereference) {
		++depth;
		current = current->left.get();
	}
	if (depth == 0 || current->kind != ExpressionKind::Identifier) {
		return nullptr;
	}
	const Binding* found = findBinding(*current);
	if (!found) {
		return nullptr;
	}
	const Binding& binding = *found;
	const bool ownStorage = isLocalStorage(binding.storageClass);
	return (ownStorage || binding.isBufferArrayReference()) && binding.isPointer && !binding.isBuffer && binding.bufferPointeeType == InvalidId
		&& binding.pointeeMsl.arrayRank() >= 2 && depth <= binding.pointeeMsl.arrayRank() ? &binding : nullptr;
}

// a[i][j] on a multi-dimensional array: one access chain with a step per index.
Id Emitter::emitLocalArrayIndex(const Expression& expression, bool asAddress) {
	size_t depth = 0;
	const Binding& binding = *arrayRootBinding(expression, depth);

	std::vector<const Expression*> indices(depth);
	const Expression* current = &expression;
	for (size_t level = depth; level-- > 0; current = current->left.get()) {
		if (current->arguments.size() != 1) {
			throw CompileError("expected exactly one index, found " + std::to_string(current->arguments.size()));
		}
		indices[level] = current->arguments[0].get();
	}

	const std::string& name = current->name;
	Type msl = binding.pointeeMsl;
	Id type = binding.pointeeType;
	std::vector<uint32_t> operands { binding.id };
	for (const Expression* index: indices) {
		if (const auto literal = literalIndex(*index); literal && *literal >= *msl.arrayLength) {
			throw CompileError("the index " + std::to_string(*literal) + " is outside the array \""
				+ name + "\" of " + std::to_string(*msl.arrayLength));
		}
		operands.push_back(stepIndex(*index, "array element", *msl.arrayLength));
		msl.dropOuterDimension();
		type = _types.arrayElement(type);
	}

	if (msl.arrayLength && !msl.isStdArray) {
		throw CompileError("\"" + name + "\" indexed this far is still an array, which is not a value: "
			"index it down to an element");
	}

	const Id address = _builder.emitTyped(spirv::OpAccessChain,
		_types.pointer(binding.storageClass, type), operands);
	if (asAddress) {
		return address;
	}
	return binding.storageClass == spirv::StorageClass::PhysicalStorageBuffer
		? loadFromBuffer(address, type) : loadFrom(address, type);
}

std::optional<Type> Emitter::arrayExpressionType(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::Identifier: {
			const auto& table = expression.fileScope ? _fileScopeBound : _bindings;
			const auto it = table.find(expression.name);
			return it != table.end() && !it->second.isBuffer && it->second.pointeeMsl.arrayLength
				? std::optional<Type>(it->second.pointeeMsl) : std::nullopt;
		}
		case ExpressionKind::Member:
			if (!arrayExpressionType(*expression.left) || expression.isArrow) {
				if (const StructDecl* decl = structOf(*expression.left)) {
					for (const StructField& f: decl->fields) {
						if (f.name == expression.memberName && f.type.arrayLength) return f.type;
					}
				}
			}
			return std::nullopt;
		case ExpressionKind::Index: {
			if (expression.left->kind == ExpressionKind::Identifier && !expression.left->fileScope) {
				const auto it = _bindings.find(expression.left->name);
				if (it != _bindings.end() && it->second.isBuffer) {
					return it->second.pointeeMsl.arrayLength ? std::optional<Type>(it->second.pointeeMsl) : std::nullopt;
				}
			}
			std::optional<Type> base = arrayExpressionType(*expression.left);
			if (base) base->dropOuterDimension();
			return base && base->arrayLength ? base : std::nullopt;
		}
		case ExpressionKind::InitList:
		case ExpressionKind::Construct:
			return expression.constructType && expression.constructType->arrayLength ? expression.constructType : std::nullopt;
		case ExpressionKind::Conditional: {
			const auto yes = arrayExpressionType(*expression.arguments[0]);
			return yes ? yes : arrayExpressionType(*expression.arguments[1]);
		}
		case ExpressionKind::Comma: return arrayExpressionType(*expression.right);
		case ExpressionKind::Call: {
			const Type* returned = nullptr;
			if (expression.left->kind == ExpressionKind::Identifier) {
				returned = returningType(expression, [](const Type& t) { return t.arrayLength && !t.isPointer ? typeName(t) : std::string(); });
			} else if (expression.left->kind == ExpressionKind::Member) {
				const StructDecl* owner = structOf(*expression.left->left);
				const auto found = owner ? _helpers.find(owner->name + "::" + expression.left->memberName) : _helpers.end();
				returned = found == _helpers.end() ? nullptr : &found->second.definition->returnType;
			}
			return returned && returned->arrayLength && !returned->isPointer ? std::optional<Type>(*returned) : std::nullopt;
		}
		default: return std::nullopt;
	}
}

const StructDecl* Emitter::indexOperatorOwner(const Expression& expression) {
	if (expression.kind != ExpressionKind::Index || expression.isDereference) return nullptr;
	if (expression.left->kind == ExpressionKind::Identifier && !expression.left->fileScope) {
		const auto it = _bindings.find(expression.left->name);
		if (it != _bindings.end() && (it->second.isBuffer || it->second.elementPointer)) return nullptr;
	}
	if (pointerForm(*expression.left)) return nullptr;
	return arrayExpressionType(*expression.left) ? nullptr : structOf(*expression.left);
}

std::optional<Type> Emitter::commonIndexOperatorReturnType(const StructDecl& owner) {
	std::optional<Type> common;
	for (const HelperFunction* op: helpersNamed(owner.name + "::operator[]")) {
		if (op->definition->parameters.size() != 2) {
			continue;
		}
		const Type& returned = returnTypeOf(*op->definition);
		if (returned.isAuto || returnsVoid(*op->definition)) {
			return std::nullopt;
		}
		if (!common) {
			common = returned;
			continue;
		}
		if (!sameValueType(*common, returned) || common->isPointer != returned.isPointer
			|| common->arrayLength != returned.arrayLength
			|| common->innerArrayLengths != returned.innerArrayLengths) {
			return std::nullopt;
		}
	}
	return common;
}

bool Emitter::validMemberReceiver(const FunctionDecl& definition, const Expression& receiver) {
	if (!isComputedValue(receiver)) {
		const Expression& root = storeRoot(receiver);
		if (root.kind == ExpressionKind::Comma) return validMemberReceiver(definition, *root.right);
		if (root.kind == ExpressionKind::Conditional)
			return validMemberReceiver(definition, *root.arguments[0]) && validMemberReceiver(definition, *root.arguments[1]);
	}
	const AddressSpace space = definition.parameters[0].type.addressSpace;
	if (space == AddressSpace::Constant) return inConstantSpace(receiver);
	if (space == AddressSpace::Device) return inDeviceSpace(receiver);
	if (space == AddressSpace::Threadgroup) return inThreadgroupSpace(receiver);
	if (space != AddressSpace::Thread) return true;
	const OverloadArgument object = classifyArgument(receiver);
	return !(object.kind == OverloadArgument::Kind::Variable && !object.inThread);
}

static bool hasIndexStep(const Expression& expression) {
	for (const Expression* node = &expression; node; node = node->left.get()) {
		if (node->kind == ExpressionKind::Index) {
			return true;
		}
		if (node->kind != ExpressionKind::Member) {
			return false;
		}
	}
	return false;
}

void Emitter::prepareIndexReceiver(const Expression& receiver) {
	if (isComputedValue(receiver)) {
		_pendingObject = emitNamed(receiver);
		return;
	}
	const Expression* place = &receiver;
	while (place->kind == ExpressionKind::Comma) {
		emitExpression(*place->left);
		place = place->right.get();
	}
	if (isComputedValue(*place)) {
		_pendingObject = emitNamed(*place);
		return;
	}
	const Expression& root = storeRoot(*place);
	if (root.kind != ExpressionKind::Identifier) {
		if (pointerMemberType(root) || root.kind == ExpressionKind::Conditional) {
			_pendingObject = emitNamed(*place);
		}
		return;
	}
	if (!hasIndexStep(*place)) {
		if (place != &receiver) {
			_pendingObject = emitNamed(*place);
		}
		return;
	}
	const OverloadArgument info = classifyArgument(*place);
	if (!info.inThread) {
		_pendingObject = emitExpression(*place);
		return;
	}
	_pendingAddress = emitPlaceAddress(*place);
	const Id valueType = valueTypeAt(_pendingAddress);
	if (valueType != InvalidId) {
		_pendingObject = loadFrom(_pendingAddress, valueType);
	}
}

Emitter::HelperFunction* Emitter::resolveIndexOverload(const Expression& expression, const StructDecl& owner,
	std::vector<Id>& prepared, bool discard) {
	if (expression.arguments.size() != 1) {
		return nullptr;
	}
	const std::vector<HelperFunction*> set = helpersNamed(owner.name + "::operator[]");
	if (set.empty()) {
		return nullptr;
	}
	const Id savedObject = std::exchange(_pendingObject, InvalidId);
	const Id savedAddress = std::exchange(_pendingAddress, InvalidId);
	HelperFunction* op = nullptr;
	const auto run = [&] {
		prepareIndexReceiver(*expression.left);
		op = resolveOverload(expression, set, {}, {}, prepared, expression.left.get());
	};
	if (discard) {
		discardLifted(run);
		_pendingObject = savedObject;
		_pendingAddress = savedAddress;
	} else {
		run();
	}
	return op;
}

static ExpressionPtr cloneWithConditionalArm(const Expression& indexExpr, const Expression& receiver,
	size_t condDepth, const Expression& arm) {
	ExpressionPtr copy = std::make_unique<Expression>();
	copy->kind = indexExpr.kind;
	copy->isDereference = indexExpr.isDereference;
	copy->line = indexExpr.line;
	copy->height = indexExpr.height;
	copy->left = cloneExpression(receiver);
	ExpressionPtr* slot = &copy->left;
	for (size_t i = 0; i < condDepth; ++i) {
		slot = &(*slot)->left;
	}
	*slot = cloneExpression(arm);
	for (const ExpressionPtr& argument: indexExpr.arguments) {
		copy->arguments.push_back(cloneExpression(*argument));
	}
	return copy;
}

Id Emitter::emitConditionalIndex(const Expression& expression, bool allowVoid) {
	const Expression* target = expression.left.get();
	while (target->kind == ExpressionKind::Comma) {
		emitExpression(*target->left);
		target = target->right.get();
	}
	const Expression& cond = storeRoot(*target);
	size_t condDepth = 0;
	for (const Expression* node = target; node != &cond; node = node->left.get()) {
		++condDepth;
	}
	checkConditionalOperands(*cond.left, *cond.arguments[0], *cond.arguments[1]);
	const Id condition = emitCondition(*cond.left);
	const ExpressionPtr trueExpr = cloneWithConditionalArm(expression, *target, condDepth, *cond.arguments[0]);
	const ExpressionPtr falseExpr = cloneWithConditionalArm(expression, *target, condDepth, *cond.arguments[1]);

	const Id trueLabel = _builder.nextId();
	const Id falseLabel = _builder.nextId();
	const Id mergeLabel = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { mergeLabel, kSelectionControlNone });
	terminate(spirv::OpBranchConditional, { condition, trueLabel, falseLabel });

	const size_t mark = _builder.functionsMark();
	beginBlock(trueLabel);
	Id trueValue = emitIndex(*trueExpr, false, allowVoid);
	const Id trueEnd = _currentBlock;
	std::vector<spirv::Instruction> trueBody = _builder.takeFunctionsFrom(mark);

	beginBlock(falseLabel);
	Id falseValue = emitIndex(*falseExpr, false, allowVoid);
	const Id falseEnd = _currentBlock;
	const bool hasValue = trueValue != InvalidId && falseValue != InvalidId
		&& _builder.typeOf(trueValue) != _voidType && _builder.typeOf(falseValue) != _voidType;
	const Id type = hasValue ? conditionalType(_builder.typeOf(trueValue), _builder.typeOf(falseValue)) : InvalidId;
	if (hasValue) {
		falseValue = toConditionalType(falseValue, type);
	}
	terminate(spirv::OpBranch, { mergeLabel });
	std::vector<spirv::Instruction> falseBody = _builder.takeFunctionsFrom(mark);

	_builder.appendFunctions(std::move(trueBody));
	_currentBlock = trueEnd;
	_terminated = false;
	if (hasValue) {
		trueValue = toConditionalType(trueValue, type);
	}
	terminate(spirv::OpBranch, { mergeLabel });
	_builder.appendFunctions(std::move(falseBody));
	copyReferred(expression, *trueExpr);
	copyReferred(expression, *falseExpr);

	beginBlock(mergeLabel);
	return hasValue
		? _builder.emitTyped(spirv::OpPhi, type, { trueValue, trueEnd, falseValue, falseEnd })
		: InvalidId;
}

// Whether a place chain goes through an overloaded operator[] call: what that returns decides whether the
// chain is a place, whatever the call's own receiver is.
bool Emitter::throughIndexOperator(const Expression& place) {
	for (const Expression* node = &place; node->kind == ExpressionKind::Member || node->kind == ExpressionKind::Index;
		node = node->left.get()) {
		if (indexOperatorOwner(*node)) {
			return true;
		}
	}
	return false;
}

static bool containsReturn(const Statement& s) {
	const auto any = [](const std::vector<StatementPtr>& list) {
		return std::any_of(list.begin(), list.end(), [](const StatementPtr& c) { return containsReturn(*c); });
	};
	const auto sub = [](const StatementPtr& c) { return c && containsReturn(*c); };
	return s.kind == StatementKind::Return || any(s.children) || sub(s.thenBranch) || sub(s.elseBranch)
		|| sub(s.forBody) || sub(s.whileBody) || any(s.switchPreamble)
		|| std::any_of(s.switchCases.begin(), s.switchCases.end(), [&](const SwitchCase& c) { return any(c.body); });
}

// Why a reference-returning operator[] cannot be inlined as a place; empty when it can.
static std::string indexOperatorUnlowered(const FunctionDecl& definition) {
	const Statement* body = definition.body.get();
	if (definition.parameters.size() != 2 || definition.parameters[1].isReference
		|| definition.parameters[1].type.isPointer || definition.parameters[1].type.resource != ResourceKind::None) {
		return "this index parameter is a reference, a pointer or a resource";
	}
	if (!body || body->kind != StatementKind::Compound || body->children.empty()
		|| body->children.back()->kind != StatementKind::Return || !body->children.back()->expression) {
		return "this body does not end in a return";
	}
	for (size_t i = 0; i + 1 < body->children.size(); ++i) {
		if (containsReturn(*body->children[i])) {
			return "this body returns before its last statement";
		}
	}
	const ExpressionKind returned = body->children.back()->expression->kind;
	if (returned != ExpressionKind::Identifier && returned != ExpressionKind::Member
		&& returned != ExpressionKind::Index) {
		return "this return is not a plain place (a conditional or a call)";
	}
	return {};
}

// The operator[] an index expression calls, when that returns a reference a store can go through.
const FunctionDecl* Emitter::indexOperatorPlace(const Expression& index) {
	const StructDecl* owner = indexOperatorOwner(index);
	std::vector<Id> prepared;
	const HelperFunction* op = owner ? resolveIndexOverload(index, *owner, prepared, true) : nullptr;
	// A threadgroup one is always inlined, so a const result is a place too.
	return op && op->definition->returnsReference && (!op->definition->returnType.isConst
		|| op->definition->parameters[0].type.addressSpace == AddressSpace::Threadgroup) ? op->definition : nullptr;
}

// The place a chain names once the operator[] call nearest its head is inlined: the address that call
// returns is bound to a hidden reference and the chain is rewritten to start at it (o[1].val becomes ref.val).
// Null when the chain has no such call, or has one that "which" leaves as a call. The rewritten chain lives as
// long as the emitter, like a pointer temporary: expressions are remembered by address.
const Expression* Emitter::bindIndexOperatorPlace(const Expression& place, IndexPlace which) {
	const Expression* call = &place;
	size_t depth = 0;
	while ((call->kind == ExpressionKind::Member || call->kind == ExpressionKind::Index) && !indexOperatorOwner(*call)) {
		call = call->left.get();
		++depth;
	}
	HelperFunction* function = which == IndexPlace::Required ? referenceFunction(*call) : nullptr;
	if (!function) {
		if (call->kind != ExpressionKind::Index || !indexOperatorOwner(*call)) {
			return nullptr;
		}
		if (which != IndexPlace::Required) {
			const FunctionDecl* op = indexOperatorPlace(*call);
			if (!op || (which == IndexPlace::Lowerable && !indexOperatorUnlowered(*op).empty())) {
				return nullptr;
			}
		}
	}
	Type referenced;
	const Id address = function ? emitReferenceCallAddress(*call, *function, referenced)
		: emitIndexOperatorAddress(*call, *indexOperatorOwner(*call), referenced);
	auto name = std::make_unique<Expression>();
	name->kind = ExpressionKind::Identifier;
	name->name = "%operator_index_result" + std::to_string(address);
	name->line = place.line;
	Binding binding;
	binding.id = address;
	binding.isPointer = true;
	binding.pointeeType = valueTypeAt(address);
	binding.storageClass = *_types.storageClassOf(_builder.typeOf(address));
	binding.pointeeMsl = referenced;
	binding.pointeeMsl.addressSpace = binding.storageClass == spirv::StorageClass::PhysicalStorageBuffer
		? AddressSpace::Device : binding.storageClass == spirv::StorageClass::Workgroup ? AddressSpace::Threadgroup
		: binding.pointeeMsl.addressSpace;
	binding.structType = referenced.namedType.empty() ? nullptr : _unit.findStruct(referenced.namedType);
	binding.isAddress = true;
	_bindings[name->name] = binding;
	if (depth == 0) {
		_pointerTemps.push_back(std::move(*name));
		return &_pointerTemps.back();
	}
	_pointerTemps.push_back(std::move(*cloneExpression(place)));
	Expression* parent = &_pointerTemps.back();
	for (size_t i = 1; i < depth; ++i) {
		parent = parent->left.get();
	}
	parent->left = std::move(name);
	return &_pointerTemps.back();
}

// A copy of an index, member or step expression with another expression as its object, kept like the above.
const Expression& Emitter::withObject(const Expression& expression, const Expression& object) {
	_pointerTemps.emplace_back();
	Expression& copy = _pointerTemps.back();
	copy.kind = expression.kind;
	copy.unaryOperator = expression.unaryOperator;
	copy.line = expression.line;
	copy.left = cloneExpression(object);
	for (const ExpressionPtr& argument: expression.arguments) {
		copy.arguments.push_back(cloneExpression(*argument));
	}
	return copy;
}

// The caller's scope while a callee is inlined into it, restored on the way out.
struct Emitter::InlineFrame {
	Emitter& e;
	std::map<std::string, Binding> bindings, fileScope;
	FileScopeView::Stack views;
	std::vector<JumpTarget> jumps;
	const FunctionDecl* helper;
	explicit InlineFrame(Emitter& emitter) : e(emitter), bindings(std::move(emitter._bindings)),
		fileScope(std::move(emitter._fileScopeBound)), views(std::move(emitter._fileScopeViews)),
		jumps(std::move(emitter._jumpTargets)), helper(emitter._helper) {
		e._bindings.clear();
		e._fileScopeBound.clear();
		e._fileScopeViews.clear();
		e._jumpTargets.clear();
	}
	~InlineFrame() {
		e._bindings = std::move(bindings);
		e._fileScopeBound = std::move(fileScope);
		e._fileScopeViews = std::move(views);
		e._jumpTargets = std::move(jumps);
		e._helper = helper;
		e._inlining.pop_back();
	}
};

// A write through a non-const "thread T& operator[](I) thread" (cristim/mslc#470). A Function pointer cannot be
// returned from an OpFunction or merged by OpPhi, so the callee is inlined: "this" is bound to the caller's own
// object (no copy), the statements before its one terminal "return <place>;" are emitted here, and the address
// of that place is the result, which the caller then stores through. A receiver that is itself such a call is
// bound first; one that is a value (S{...}[1] = x) is a temporary the write lands in, as on Apple.
Id Emitter::emitIndexOperatorAddress(const Expression& expression, const StructDecl& owner, Type& referenced,
	bool reading) {
	if (const Expression* object = bindIndexOperatorPlace(*expression.left, IndexPlace::Lowerable)) {
		return emitIndexOperatorAddress(withObject(expression, *object), owner, referenced, reading);
	}
	const Id savedObject = std::exchange(_pendingObject, InvalidId);
	const Id savedAddress = std::exchange(_pendingAddress, InvalidId);
	std::vector<Id> prepared;
	HelperFunction* op = resolveIndexOverload(expression, owner, prepared, false);
	const FunctionDecl& definition = *op->definition;
	requireLowerableBody(definition);
	const AddressSpace objectSpace = definition.parameters[0].type.addressSpace;
	const bool elsewhere = objectSpace == AddressSpace::Device || objectSpace == AddressSpace::Threadgroup;
	if (!definition.returnsReference || (!reading && (definition.returnType.isConst
		|| (elsewhere ? definition.parameters[0].type.isConst : !definition.parameters[0].isMutableReference())))) {
		throw CompileError("expression is not assignable");
	}
	const std::string quoted = "\"" + owner.name + "::operator[]\"";
	const auto unsupported = [&](const std::string& why) {
		return CompileError("writing through " + quoted + " is lowered only when its body is statements then one "
			"final \"return <place>;\" and its index is taken by value; " + why + " (cristim/mslc#470)");
	};
	if (const std::string why = indexOperatorUnlowered(definition); !why.empty()) {
		throw unsupported(why);
	}
	const Parameter& index = definition.parameters[1];
	const Statement* body = definition.body.get();
	const Expression& returned = *body->children.back()->expression;
	referenced = returnTypeOf(definition);
	if (std::find(_inlining.begin(), _inlining.end(), &definition) != _inlining.end()) {
		throw CompileError("recursive call: " + quoted + " calls itself; SPIR-V for Vulkan forbids recursion");
	}
	const Expression& receiver = *expression.left;
	// With one candidate nothing ranked "this", so a const object is refused here, as Apple refuses it.
	std::optional<bool> constValue;
	const OverloadArgument called = classifyReceiver(receiver, constValue, false);
	if (called.kind == OverloadArgument::Kind::Variable ? called.inThread && !called.changeable
		: constValue.value_or(false)) {
		throw CompileError("no viable overloaded operator[]: " + quoted + " is not const, and the object it is "
			"called on is const");
	}
	if (!validMemberReceiver(definition, receiver)) {
		throw CompileError("the member function \"operator[]\" is called on an object in an address space it is not "
			"marked for, which Apple rejects");
	}
	const Id indexValue = convertImplicit(prepared.empty() ? emitExpression(*expression.arguments[0]) : prepared[0],
		declaredTypeOf(index.type));
	// "this" bound to an element or a member is an address inside a variable, which a call cannot be passed.
	const Binding* named = receiver.kind == ExpressionKind::Identifier ? findBinding(receiver) : nullptr;
	bool isElement = !named || named->isAddress || named->isElement;
	Id thisAddress = std::exchange(_pendingAddress, InvalidId);
	if (elsewhere) {
		// "this" points at the object where it lives.
		_pendingObject = InvalidId;
		if (objectSpace == AddressSpace::Device) {
			thisAddress = deviceReferenceArgument(receiver, definition.parameters[0], definition.name, 0, thisAddress);
		} else {
			thisAddress = thisAddress == InvalidId ? emitPlaceAddress(receiver) : thisAddress;
		}
	}
	const Id object = std::exchange(_pendingObject, InvalidId);
	if (thisAddress == InvalidId && isComputedValue(receiver) && object != InvalidId) {
		const Expression* tail = &receiver;
		while (tail->kind == ExpressionKind::Comma) {
			tail = tail->right.get();
		}
		if (_referenceCalls.count(operatorCall(*tail) ? operatorCall(*tail) : tail)) {
			throw unsupported("the object is what a call returns by reference, which mslc reads as a copy");
		}
		thisAddress = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, _builder.typeOf(object)),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { thisAddress, object });
		isElement = false;
	} else if (thisAddress == InvalidId) {
		thisAddress = emitPlaceAddress(receiver);
	}
	noteCall(definition);

	_inlining.push_back(&definition);
	const InlineFrame frame(*this);
	_helper = &definition;
	bindFileScopeArrays(definition.globalsBefore);
	if (elsewhere) {
		const Type& self = definition.parameters[0].type;
		Binding bound;
		bound.id = thisAddress;
		bound.isPointer = true;
		bound.pointeeType = valueTypeAt(thisAddress);
		bound.storageClass = *_types.storageClassOf(_builder.typeOf(thisAddress));
		bound.pointeeMsl = self;
		bound.pointeeMsl.isConst = false;
		bound.structType = &owner;
		bound.readOnly = self.isConst;
		bound.isAddress = true;
		_bindings[definition.parameters[0].name] = bound;
	} else {
		bindLocal(definition.parameters[0].name, thisAddress, declaredTypeOf(definition.parameters[0].type),
			definition.parameters[0].type);
		_bindings[definition.parameters[0].name].isElement = isElement;
	}
	if (!index.name.empty()) {
		const Id type = declaredTypeOf(index.type);
		const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, type), { static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { variable, indexValue });
		bindLocal(index.name, variable, type, index.type);
	}
	for (size_t i = 0; i + 1 < body->children.size(); ++i) {
		emitStatement(*body->children[i]);
	}
	std::vector<const Expression*> calls;
	checkReferenceReturned(returned, calls);
	const Id address = emitPlaceAddress(returned);
	const auto expected = objectSpace == AddressSpace::Device ? spirv::StorageClass::PhysicalStorageBuffer
		: objectSpace == AddressSpace::Threadgroup ? spirv::StorageClass::Workgroup : spirv::StorageClass::Function;
	if (_types.storageClassOf(_builder.typeOf(address)) != expected) {
		throw unsupported("this returns a place outside the object's own storage");
	}
	_pendingObject = savedObject;
	_pendingAddress = savedAddress;
	return address;
}

// An index into a copy taken through a returned reference reads the element after the index has run.
Id Emitter::emitIndex(const Expression& expression, bool asAddress, bool allowVoid) {
	const Id result = emitIndexValue(expression, asAddress, allowVoid);
	Referred referred;
	if (!asAddress && !indexOperatorOwner(expression) && referredRoots(*expression.left, referred)) {
		_referenceChecks.push_back({ result, std::move(referred),
			"the index on line " + std::to_string(expression.line) });
	}
	return result;
}

Id Emitter::emitIndexValue(const Expression& expression, bool asAddress, bool allowVoid) {
	if (!asAddress) {
		rejectAtomicMemberUse(expression);
	}
	if (const StructDecl* owner = indexOperatorOwner(expression)) {
		if (expression.arguments.size() != 1)
			throw CompileError("expected exactly one index, found " + std::to_string(expression.arguments.size()));
		const std::vector<HelperFunction*> set = helpersNamed(owner->name + "::operator[]");
		if (set.empty()) throw CompileError("struct \"" + owner->name + "\" has no operator[]");
		if (asAddress) return emitPlaceAddress(expression);
		if (std::any_of(set.begin(), set.end(), [](const HelperFunction* op) {
				return op->definition->parameters.size() == 2
					&& op->definition->parameters[0].type.addressSpace == AddressSpace::Threadgroup;
			})) {
			std::vector<Id> probePrepared;
			const HelperFunction* chosen = resolveIndexOverload(expression, *owner, probePrepared, true);
			if (chosen && chosen->definition->parameters[0].type.addressSpace == AddressSpace::Threadgroup) {
				Type referenced;
				const Id address = emitIndexOperatorAddress(expression, *owner, referenced, true);
				return loadFrom(address, valueTypeAt(address));
			}
		}
		// m[1][0]: the receiver is the object the first call refers to, not a copy of it.
		if (const Expression* object = bindIndexOperatorPlace(*expression.left, IndexPlace::Lowerable)) {
			const Expression& call = withObject(expression, *object);
			const Id value = emitIndex(call, false, allowVoid);
			copyReferred(expression, call);
			if (_referenceCalls.count(&call)) {
				_referenceCalls.insert(&expression);
			}
			return value;
		}
		const Expression* target = expression.left.get();
		while (target->kind == ExpressionKind::Comma) {
			target = target->right.get();
		}
		if (!isComputedValue(*target) && storeRoot(*target).kind == ExpressionKind::Conditional
			&& std::any_of(set.begin(), set.end(), [](const HelperFunction* op) {
				return op->definition->parameters.size() == 2 && op->definition->parameters[0].isMutableReference();
			})) {
			std::vector<Id> probePrepared;
			HelperFunction* chosen = resolveIndexOverload(expression, *owner, probePrepared, true);
			if (chosen && chosen->definition->parameters[0].isMutableReference()) {
				return emitConditionalIndex(expression, allowVoid);
			}
		}
		const Id savedObject = std::exchange(_pendingObject, InvalidId);
		const Id savedAddress = std::exchange(_pendingAddress, InvalidId);
		std::vector<Id> prepared;
		HelperFunction* op = resolveIndexOverload(expression, *owner, prepared, false);
		if (op->definition == _helper)
			throw CompileError("recursive call: \"" + op->definition->name
				+ "\" calls itself; SPIR-V for Vulkan forbids recursion (Apple's compiler accepts it)");
		if (!allowVoid && returnsVoid(*op->definition))
			throw CompileError("a call to \"" + op->definition->name + "\" returns void and has no value");
		const Id result = emitHelperCall(expression, *op, expression.left.get(), prepared);
		_pendingObject = savedObject;
		_pendingAddress = savedAddress;
		return result;
	}

	// A helper's device or constant pointer parameter points at one element of
	// its buffer: an index steps it by the element's Metal size, in bytes.
	{
		const Binding* pointed = nullptr;
		if (expression.left->kind == ExpressionKind::Identifier) {
			pointed = findBinding(*expression.left);
		} else if (const Expression* tail = isBufferPointerMember(*expression.left)
				? nullptr : pointerTailRoot(*expression.left)) {
			// (p - 1)[i], *(p + n) and *p++: the pointer is a value, bound for this access. s.p[i] is left to the
			// member's binding below, an access chain into the buffer it points into.
			pointed = findBinding(*tail);
		}
		if (pointed && pointed->elementPointer) {
			if (pointed->pointeeMsl.isAtomic) {
				throw CompileError("a pointer to atomics is read and written only by the atomic_*_explicit "
					"functions");
			}
			if (expression.arguments.size() != 1) {
				throw CompileError("expected exactly one index, found "
					+ std::to_string(expression.arguments.size()));
			}
			const bool packed = pointed->pointeeMsl.isPacked;
			const bool bytes = _types.hasStorageForm(pointed->pointeeType);
			const Id stepped = elementStep(pointerValueOf(*pointed), *expression.arguments[0],
				packed ? _types.packedStorage(pointed->pointeeMsl.scalar, pointed->pointeeMsl.vectorWidth)
					: bytes ? _types.boolStorage(pointed->pointeeType)
					: pointed->pointeeType,
				_types.blockStride(pointed->pointeeType, packed));
			const Id address = packed ? packedVectorAddress(stepped, pointed->pointeeType)
				: bytes ? boolAddress(stepped, pointed->pointeeType) : stepped;
			return asAddress ? address : loadFromBuffer(address, pointed->pointeeType);
		}
	}

	size_t depth = 0;
	if (arrayRootBinding(expression, depth)) {
		return emitLocalArrayIndex(expression, asAddress);
	}

	if (const auto element = emitArrayMemberElement(expression, asAddress)) {
		return *element;
	}

	const std::optional<Binding> member = pointerMemberBinding(*expression.left);
	if (!member && isElementAccess(expression)) {
		return emitElementAccess(expression, asAddress);
	}

	if (!member && expression.left->kind != ExpressionKind::Identifier) {
		throw CompileError(expression.isDereference ? kDereferenceOperand
			: "indexing an expression is not supported yet; index a parameter or local directly");
	}

	const std::string& name = member ? expression.left->memberName : expression.left->name;
	const Binding* found = member ? &*member : findBinding(*expression.left);
	if (!found || !found->isPointer) {
		throw CompileError("\"" + name + "\" is not a pointer, so it cannot "
			"be indexed");
	}

	const Binding& binding = *found;

	if (expression.isDereference && !binding.isBuffer && !binding.pointeeMsl.arrayLength) {
		throw CompileError(notAPointer(name));
	}
	if (binding.pointeeMsl.isAtomic) {
		throw CompileError("\"" + name + "\" points at atomics, which are read and written "
			"only by the atomic_*_explicit functions");
	}

	if (expression.arguments.size() != 1) {
		throw CompileError("expected exactly one index, found " +
			std::to_string(expression.arguments.size()));
	}

	const Id index = stepIndex(*expression.arguments[0],
		binding.bufferPointeeType != InvalidId ? "buffer element" : "matrix column",
		binding.bufferPointeeType == InvalidId ? binding.pointeeMsl.arrayLength.value_or(0) : 0);

	// A buffer is reached through its address rather than a descriptor, so
	// the access chain starts from the loaded pointer. The result is a
	// pointer in the buffer's own storage class, because the result class of
	// an access chain has to match its base.
	if (binding.bufferPointeeType != InvalidId) {
		const Id base = bufferBase(binding);

		// A matrix reference holds the address of the matrix itself, so an index
		// names one of its columns.
		if (!binding.isBuffer) {
			if (const auto* matrix = _types.matrixInfo(binding.pointeeType)) {
				const Id column = _builder.emitTyped(spirv::OpAccessChain,
					_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, matrix->column),
					{ base, index });
				return asAddress ? column : loadFromBuffer(column, matrix->column);
			}
		}

		const bool packed = binding.pointeeMsl.isPacked;
		const bool bytes = _types.hasStorageForm(binding.pointeeType);
		const Id resultType = _types.pointer(spirv::StorageClass::PhysicalStorageBuffer,
			packed ? _types.packedStorage(binding.pointeeMsl.scalar, binding.pointeeMsl.vectorWidth)
				: bytes ? _types.boolStorage(binding.pointeeType)
				: binding.pointeeType);

		// A buffer's pointee is { T runtime_array[] }, so an element is member
		// 0 and then the index. A struct pointee is indexed directly.
		Id address = binding.isBuffer
			? _builder.emitTyped(spirv::OpAccessChain, resultType,
				{ base, constantU32(0), index })
			: _builder.emitTyped(spirv::OpAccessChain, resultType, { base, index });

		if (packed) {
			address = packedVectorAddress(address, binding.pointeeType);
		} else if (bytes) {
			address = boolAddress(address, binding.pointeeType);
		}

		return asAddress ? address : loadFromBuffer(address, binding.pointeeType);
	}

	// Indexing a matrix names one of its columns, not another matrix, and an array
	// names one of its elements.
	const auto* matrix = _types.matrixInfo(binding.pointeeType);
	const Id arrayElement = _types.arrayElement(binding.pointeeType);
	if (arrayElement != InvalidId) {
		const Expression& at = *expression.arguments[0];
		if (const auto literal = literalIndex(at); literal && *literal >= *binding.pointeeMsl.arrayLength) {
			throw CompileError("the index " + std::to_string(*literal) + " is outside the array \""
				+ expression.left->name + "\" of " + std::to_string(*binding.pointeeMsl.arrayLength));
		}
	}
	const Id elementType = arrayElement != InvalidId ? arrayElement : matrix ? matrix->column : binding.pointeeType;
	const Id address = _builder.emitTyped(spirv::OpAccessChain,
		_types.pointer(binding.storageClass, elementType),
		{ binding.id, index });

	// A reference local bound to a place in a buffer holds that place's address,
	// so a load through it carries the buffer's Aligned operand.
	if (binding.storageClass == spirv::StorageClass::PhysicalStorageBuffer) {
		return asAddress ? address : loadFromBuffer(address, elementType);
	}

	return asAddress ? address : loadFrom(address, elementType);
}

// An index whose left side is a vector, as opposed to a buffer or a matrix. A
// buffer pointer and a matrix are the names whose index is one access
// chain step; anything else that is indexed is a value, and the element access
// finds out whether it is a vector.
bool Emitter::isElementAccess(const Expression& expression) const {
	if (expression.isDereference) {
		return false;
	}

	if (expression.left->kind != ExpressionKind::Identifier) {
		return true;
	}

	const Binding* found = findBinding(*expression.left);
	if (!found) {
		return _constants.count(expression.left->name) > 0 || functionConstantNamed(expression.left->name)
			|| _derivedFunctionConstants.count(expression.left->name) > 0;
	}
	return !found->isBuffer && !_types.matrixInfo(found->pointeeType)
		&& _types.arrayElement(found->pointeeType) == InvalidId;
}

// The index of a literal, with a sign. Anything else is not known here and is
// emitted and indexed at run time.
std::optional<int64_t> literalIndex(const Expression& expression) {
	constexpr uint64_t kBeyondAnyWidth = uint64_t(1) << 40;
	switch (expression.kind) {
		case ExpressionKind::BoolLiteral: return expression.boolValue ? 1 : 0;
		case ExpressionKind::IntLiteral:
			if (expression.enumName == "metal::component") {
				return std::nullopt;
			}
			return expression.isNarrowSigned() ? static_cast<int64_t>(expression.intValue)
				: static_cast<int64_t>(std::min(expression.intValue, kBeyondAnyWidth));
		case ExpressionKind::Unary: {
			const auto operand = literalIndex(*expression.left);
			if (!operand) {
				return std::nullopt;
			}
			if (expression.unaryOperator == UnaryOperator::Plus) {
				return operand;
			}
			return expression.unaryOperator == UnaryOperator::Negate
				? std::optional<int64_t>(-*operand) : std::nullopt;
		}
		default: return std::nullopt;
	}
}

// Apple takes any integer, or a bool, as the index of a vector and leaves an
// out-of-range one undefined. A literal that is out of range cannot be
// lowered to a valid module, so it is rejected; a run-time one is not checked,
// which is the same undefined behaviour. The index is made 32 bits wide here
// and its own type is checked here, so the lowering does not depend on what
// the generic index path relabels it as.
Emitter::ElementIndex Emitter::elementIndex(const Expression& expression, uint32_t width) {
	requireEnumValue("", expression, "a vector index");
	if (const auto literal = literalIndex(expression)) {
		if (*literal < 0 || *literal >= static_cast<int64_t>(width)) {
			throw CompileError("the index " + std::to_string(*literal) + " is outside a vector of "
				+ std::to_string(width) + " components");
		}
		return { static_cast<uint32_t>(*literal), InvalidId };
	}

	return { std::nullopt, wordIndex(emitExpression(expression), "vector") };
}

// An index operand as a 32-bit integer id. Apple takes any integer, or a bool,
// and nothing else: a float, a vector, a struct or a pointer is not an index.
Id Emitter::wordIndex(Id index, const char* what) {
	const Id type = _builder.typeOf(index);
	if (type == _boolType) {
		return convert(index, type, _uintType);
	}

	if (_types.vectorWidth(type) != 1 || _types.bitWidth(type) == 0 || _types.isFloat(type)) {
		throw CompileError(std::string("the index of a ") + what + " has to be an integer or a bool");
	}

	return _types.bitWidth(type) == 32 ? index : convert(index, type, _uintType);
}

// An access chain takes a signed or an unsigned index, so the value keeps its type: its id may be a constant
// the rest of the module reads too.
Id Emitter::stepIndex(const Expression& expression, const char* what, uint32_t length) {
	Id index = wordIndex(emitNonComponent(expression, std::string("the ") + what + " index"), what);
	// A computed constant is evaluated whether or not a condition of the source guards its index, so one outside
	// the file-scope array or matrix it indexes, a negative one included, becomes the last element's.
	if (_computingConstant && length > 0) {
		const Id type = _builder.typeOf(index);
		const Id inside = _builder.emitTyped(spirv::OpULessThan, _boolType, { index, constantU32(length) });
		index = _builder.emitTyped(spirv::OpSelect, type,
			{ inside, index, _builder.emitDeclTyped(spirv::OpConstant, type, { length - 1 }) });
	}
	return index;
}

// v[i] where v is a vector: one component of it. As a value it is taken out of
// the loaded vector. As a place it is an access chain into the vector's own
// storage, so a store changes that lane and no other.
// m[i] where m is a matrix value, such as a constant: column i. A composite has no
// run-time extract, so a variable index goes through a copy in a Function variable.
Id Emitter::emitMatrixValueColumn(Id matrixValue, const TypeTable::MatrixInfo& matrix, const Expression& index) {
	if (const auto literal = literalIndex(index)) {
		if (*literal < 0 || *literal >= static_cast<int64_t>(matrix.columns)) {
			throw CompileError("the index " + std::to_string(*literal) + " is outside a matrix of "
				+ std::to_string(matrix.columns) + " columns");
		}
		return _builder.emitTyped(spirv::OpCompositeExtract, matrix.column,
			{ matrixValue, static_cast<uint32_t>(*literal) });
	}

	const Id at = stepIndex(index, "matrix column", matrix.columns);
	const Id matrixType = _builder.typeOf(matrixValue);
	const Id copy = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Function, matrixType),
		{ static_cast<uint32_t>(spirv::StorageClass::Function) });
	_builder.emit(spirv::OpStore, { copy, matrixValue });
	const Id address = _builder.emitTyped(spirv::OpAccessChain,
		_types.pointer(spirv::StorageClass::Function, matrix.column), { copy, at });
	return loadFrom(address, matrix.column);
}

Id Emitter::emitElementAccess(const Expression& expression, bool asAddress) {
	const Expression& base = *expression.left;
	const std::string notAVector = "only an element of a vector is lowered here; a matrix element "
		"of a buffer or a struct member is not lowered yet";

	if (!asAddress) {
		const Id vector = emitExpression(base);
		const Id type = _builder.typeOf(vector);
		if (const Id element = _types.arrayElement(type); element != InvalidId) {
			// An element of an array value (a call's result): a constant index is read out of the
			// value, any other one through a temporary the value is stored in.
			const Expression& at = *expression.arguments[0];
			if (const auto literal = literalIndex(at); literal && (*literal < 0 || *literal >= _types.arrayLength(type))) {
				throw CompileError("the index " + std::to_string(*literal) + " is outside an array of "
					+ std::to_string(_types.arrayLength(type)));
			} else if (literal) {
				return _builder.emitTyped(spirv::OpCompositeExtract, element, { vector, static_cast<uint32_t>(*literal) });
			}
			const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
				_types.pointer(spirv::StorageClass::Function, type),
				{ static_cast<uint32_t>(spirv::StorageClass::Function) });
			_builder.emit(spirv::OpStore, { variable, vector });
			const Id address = _builder.emitTyped(spirv::OpAccessChain,
				_types.pointer(spirv::StorageClass::Function, element), { variable, stepIndex(at, "array element", _types.arrayLength(type)) });
			return loadFrom(address, element);
		}
		if (const auto* matrix = _types.matrixInfo(type)) {
			return emitMatrixValueColumn(vector, *matrix, *expression.arguments[0]);
		}
		const Id component = _types.componentOf(type);
		if (component == InvalidId) {
			throw CompileError(notAVector);
		}

		const ElementIndex index = elementIndex(*expression.arguments[0], _types.vectorWidth(type));
		if (index.constant) {
			return _builder.emitTyped(spirv::OpCompositeExtract, component, { vector, *index.constant });
		}
		if (_types.isBFloatVector(type)) {
			// An array has no run-time extract, so it goes through a variable.
			const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
				_types.pointer(spirv::StorageClass::Function, type),
				{ static_cast<uint32_t>(spirv::StorageClass::Function) });
			_builder.emit(spirv::OpStore, { variable, vector });
			return loadFrom(_builder.emitTyped(spirv::OpAccessChain,
				_types.pointer(spirv::StorageClass::Function, component), { variable, index.id }), component);
		}
		return _builder.emitTyped(spirv::OpVectorExtractDynamic, component, { vector, index.id });
	}

	if (base.kind == ExpressionKind::Member && !structOf(*base.left)) {
		throw CompileError("assigning to an element of a swizzle is not lowered yet");
	}

	const Id address = emitPlaceAddress(base);
	const Id vectorType = valueTypeAt(address);
	const auto storageClass = _types.storageClassOf(_builder.typeOf(address));
	if (vectorType == InvalidId || !storageClass) {
		throw CompileError("assigning to an element of a value that is not a local, a struct "
			"member or a buffer element");
	}

	// m[c] as a place, where m is a matrix in a buffer, a struct member or threadgroup memory:
	// the column's own address, which a store, a swizzle store or a further [r] then uses.
	if (const auto* matrix = _types.matrixInfo(vectorType)) {
		Id column = InvalidId;
		if (const auto literal = literalIndex(*expression.arguments[0])) {
			if (*literal < 0 || *literal >= static_cast<int64_t>(matrix->columns)) {
				throw CompileError("the index " + std::to_string(*literal) + " is outside a matrix of "
					+ std::to_string(matrix->columns) + " columns");
			}
			column = constantU32(static_cast<uint32_t>(*literal));
		} else {
			column = stepIndex(*expression.arguments[0], "matrix column");
		}
		return _builder.emitTyped(spirv::OpAccessChain, _types.pointer(*storageClass, matrix->column),
			{ address, column });
	}

	const Id component = _types.componentOf(vectorType);
	if (component == InvalidId) {
		throw CompileError(notAVector);
	}

	const ElementIndex index = elementIndex(*expression.arguments[0], _types.vectorWidth(vectorType));

	// The lanes of a bool or bfloat vector in a buffer are bytes or ushorts of an array, so the lane is
	// that element's address, and a load or store through it still converts.
	if (_byteAddresses.count(address) > 0) {
		// An unaligned vector is an array of the bytes of each component.
		const Id slot = _types.arrayElement(_types.pointeeOf(_builder.typeOf(address)));
		return boolAddress(_builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(*storageClass, slot != InvalidId ? slot
				: _types.scalar(_types.isBFloatVector(vectorType) ? ScalarKind::UShort : ScalarKind::UChar)),
			{ address, index.constant ? constantU32(*index.constant) : index.id }), component);
	}

	return _builder.emitTyped(spirv::OpAccessChain, _types.pointer(*storageClass, component),
		{ address, index.constant ? constantU32(*index.constant) : index.id });
}

// A member function of a threadgroup object. A call cannot be passed a pointer into threadgroup memory, so
// the body is emitted here, with "this" bound to the object where it lives, as the subscript above is. It has
// to be statements then one final return, taking its parameters by value.
Id Emitter::emitThreadgroupMemberCall(const Expression& call, const FunctionDecl& definition,
	const Expression& receiver, const std::vector<Id>& prepared) {
	requireLowerableBody(definition);
	const std::string quoted = "\"" + definition.name + "\"";
	const auto unsupported = [&](const std::string& why) {
		return CompileError(quoted + " is marked threadgroup, which is lowered only when its body is statements "
			"then one final return and its parameters are taken by value; " + why);
	};
	const Statement* body = definition.body.get();
	const bool nothing = returnsVoid(definition);
	const bool returnsLast = body && !body->children.empty()
		&& body->children.back()->kind == StatementKind::Return;
	const size_t statements = body ? body->children.size() - (returnsLast ? 1 : 0) : 0;
	if (!body || (!nothing && !returnsLast)) {
		throw unsupported("this one does not end in a return");
	}
	for (size_t i = 0; i < statements; ++i) {
		if (containsReturn(*body->children[i])) {
			throw unsupported("this one returns early");
		}
	}
	if (definition.returnsReference) {
		throw unsupported("this one returns a reference");
	}
	for (size_t i = 1; i < definition.parameters.size(); ++i) {
		const Parameter& parameter = definition.parameters[i];
		if (parameter.isReference || parameter.type.isPointer || parameter.type.resource != ResourceKind::None
			|| parameter.type.isStdArray || parameter.type.arrayLength) {
			throw unsupported("parameter \"" + parameter.name + "\" is not a value");
		}
	}
	if (std::find(_inlining.begin(), _inlining.end(), &definition) != _inlining.end()) {
		throw CompileError("recursive call: " + quoted + " calls itself; SPIR-V for Vulkan forbids recursion");
	}
	if (!validMemberReceiver(definition, receiver)) {
		throw CompileError("the member function " + quoted + " is marked threadgroup, and the object is not in "
			"that address space");
	}
	const Type& self = definition.parameters[0].type;
	const Expression* place = &receiver;
	while (place->kind == ExpressionKind::Comma) {
		if (_pendingObject == InvalidId) {
			emitExpression(*place->left);
		}
		place = place->right.get();
	}
	Id thisAddress = std::exchange(_pendingAddress, InvalidId);
	_pendingObject = InvalidId;
	if (thisAddress == InvalidId) {
		thisAddress = emitPlaceAddress(*place);
	}
	if (_types.storageClassOf(_builder.typeOf(thisAddress)) != spirv::StorageClass::Workgroup) {
		throw unsupported("the object is not a threadgroup variable or an element of one");
	}
	if (!self.isConst && readOnlyRoot(storeRoot(*place))) {
		throw CompileError("the member function " + quoted + " is not const, and the object it is called on is "
			"const");
	}
	std::vector<Id> values;
	for (size_t i = 1; i < definition.parameters.size(); ++i) {
		const size_t a = i - 1;
		const Id value = !prepared.empty() && prepared[a] != InvalidId ? prepared[a]
			: emitExpression(*call.arguments[a]);
		values.push_back(convertImplicit(value, declaredTypeOf(definition.parameters[i].type)));
	}
	noteCall(definition);

	_inlining.push_back(&definition);
	const InlineFrame frame(*this);
	_helper = &definition;
	bindFileScopeArrays(definition.globalsBefore);
	Binding bound;
	bound.id = thisAddress;
	bound.isPointer = true;
	bound.pointeeType = valueTypeAt(thisAddress);
	bound.storageClass = spirv::StorageClass::Workgroup;
	bound.pointeeMsl = self;
	bound.pointeeMsl.isConst = false;
	bound.structType = self.namedType.empty() ? nullptr : _unit.findStruct(self.namedType);
	bound.readOnly = self.isConst;
	bound.isAddress = true;
	_bindings[definition.parameters[0].name] = bound;
	for (size_t i = 1; i < definition.parameters.size(); ++i) {
		const Parameter& parameter = definition.parameters[i];
		if (parameter.name.empty()) {
			continue;
		}
		const Id type = declaredTypeOf(parameter.type);
		const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, type),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { variable, values[i - 1] });
		bindLocal(parameter.name, variable, type, parameter.type);
	}
	for (size_t i = 0; i < statements; ++i) {
		emitStatement(*body->children[i]);
	}
	if (nothing) {
		return InvalidId;
	}
	const Statement& last = *body->children.back();
	if (!last.expression) {
		throw unsupported("its return has no value");
	}
	return convertImplicit(emitExpression(*last.expression), declaredTypeOf(returnTypeOf(definition)));
}

// The one function a call names that returns a reference a store can go through: not overloaded, not a
// template, and not an operator. Null for every other call. Nothing is emitted.
Emitter::HelperFunction* Emitter::referenceFunction(const Expression& call) {
	if (call.kind != ExpressionKind::Call) {
		return nullptr;
	}
	std::string name;
	if (call.left->kind == ExpressionKind::Identifier && !findBinding(*call.left) && !call.left->hasTemplateArguments) {
		name = call.left->name;
	} else if (call.left->kind == ExpressionKind::Member && !call.left->isArrow
		&& call.left->templateArguments.empty()) {
		const StructDecl* owner = structOf(*call.left->left);
		if (!owner) {
			return nullptr;
		}
		name = owner->name + "::" + call.left->memberName;
	}
	if (name.empty() || name.find("operator") != std::string::npos || _overloads.count(name)) {
		return nullptr;
	}
	// A template of the same name may be the one Apple calls.
	if (call.left->kind == ExpressionKind::Identifier ? _unit.functionTemplates.count(name) > 0
			: !memberTemplatesOf(structOf(*call.left->left)->name, call.left->memberName).empty()) {
		return nullptr;
	}
	const auto found = _helpers.find(name);
	if (found == _helpers.end()) {
		return nullptr;
	}
	const FunctionDecl& definition = *found->second.definition;
	return definition.returnsReference && !definition.returnType.isConst && definition.body
		&& found->second.firstOrder <= callerOrder() ? &found->second : nullptr;
}

bool Emitter::throughReferenceCall(const Expression& place) {
	const Expression* node = &place;
	while (node->kind == ExpressionKind::Member || node->kind == ExpressionKind::Index) {
		node = node->left.get();
	}
	return referenceFunction(*node) != nullptr;
}

// The place a call that returns a reference names. A thread place cannot be returned by an OpFunction, so the
// callee is inlined, as a written operator[] is: statements then one final "return <place>;". Its parameters
// are values, device or constant pointers, and device or thread references.
Id Emitter::emitReferenceCallAddress(const Expression& call, HelperFunction& helper, Type& referenced) {
	const FunctionDecl& definition = *helper.definition;
	requireLowerableBody(definition);
	const std::string quoted = "\"" + definition.name + "\"";
	const auto unsupported = [&](const std::string& why) {
		return CompileError("writing through the reference " + quoted + " returns is lowered only when its body is "
			"statements then one final \"return <place>;\"; " + why);
	};
	const Statement& body = *definition.body;
	if (body.children.empty() || body.children.back()->kind != StatementKind::Return
		|| !body.children.back()->expression) {
		throw unsupported("this one does not end in a return of a place");
	}
	for (size_t i = 0; i + 1 < body.children.size(); ++i) {
		if (containsReturn(*body.children[i])) {
			throw unsupported("this one returns early");
		}
	}
	if (std::find(_inlining.begin(), _inlining.end(), &definition) != _inlining.end()) {
		throw CompileError("recursive call: " + quoted + " calls itself; SPIR-V for Vulkan forbids recursion");
	}
	const bool member = call.left->kind == ExpressionKind::Member;
	const size_t first = member ? 1 : 0;
	if (call.arguments.size() + first != definition.parameters.size()) {
		throw unsupported("an argument is left to its default");
	}

	// The object and the arguments, evaluated in the caller.
	Id thisAddress = InvalidId;
	bool elementReceiver = false;
	const AddressSpace objectSpace = member ? definition.parameters[0].type.addressSpace : AddressSpace::None;
	if (member) {
		const Expression& receiver = *call.left->left;
		if (!validMemberReceiver(definition, receiver)) {
			throw CompileError("the member function " + quoted + " is called on an object in an address space it "
				"is not marked for, which Apple rejects");
		}
		if (objectSpace == AddressSpace::Constant) {
			throw unsupported("its object is in the constant address space");
		}
		if (!definition.parameters[0].type.isConst && readOnlyRoot(storeRoot(receiver))) {
			throw CompileError("the member function " + quoted + " is not const, and the object it is called on "
				"is const");
		}
		thisAddress = objectSpace == AddressSpace::Device
			? deviceReferenceArgument(receiver, definition.parameters[0], definition.name, 0, InvalidId)
			: emitPlaceAddress(receiver);
		const Binding* named = receiver.kind == ExpressionKind::Identifier ? findBinding(receiver) : nullptr;
		elementReceiver = !named || named->isAddress || named->isElement;
	}
	std::vector<Id> values(definition.parameters.size(), InvalidId);
	for (size_t i = first; i < definition.parameters.size(); ++i) {
		const Parameter& parameter = definition.parameters[i];
		const Expression& argument = *call.arguments[i - first];
		if (parameter.type.resource != ResourceKind::None || parameter.type.isStdArray || parameter.type.arrayLength
			|| !parameter.type.innerArrayLengths.empty()
			|| (parameter.isReference && parameter.type.addressSpace != AddressSpace::Device
				&& parameter.type.addressSpace != AddressSpace::Thread && parameter.type.addressSpace != AddressSpace::None)
			|| (parameter.type.isPointer && parameter.type.addressSpace != AddressSpace::Device
				&& parameter.type.addressSpace != AddressSpace::Constant)) {
			throw unsupported("parameter \"" + parameter.name + "\" is not a value, a device or constant pointer or "
				"a device or thread reference");
		}
		if (parameter.type.isPointer) {
			values[i] = bufferPointerArgument(argument, parameter, "argument " + std::to_string(i + 1 - first)
				+ " of the call to " + quoted);
		} else if (parameter.isDeviceReference()) {
			values[i] = deviceReferenceArgument(argument, parameter, definition.name, i + 1 - first, InvalidId);
		} else if (parameter.isReference && !parameter.type.isConst) {
			if (argument.kind != ExpressionKind::Identifier && argument.kind != ExpressionKind::Member
				&& argument.kind != ExpressionKind::Index) {
				throw unsupported("argument " + std::to_string(i + 1 - first) + " is not a place");
			}
			if (readOnlyRoot(storeRoot(argument))) {
				throw CompileError("argument " + std::to_string(i + 1 - first) + " of the call to " + quoted
					+ " is const, and the parameter is a reference that can change it");
			}
			values[i] = emitPlaceAddress(argument);
			if (_types.storageClassOf(_builder.typeOf(values[i])) != spirv::StorageClass::Function
				|| valueTypeAt(values[i]) != declaredTypeOf(parameter.type)) {
				throw unsupported("argument " + std::to_string(i + 1 - first) + " is not a thread variable of its type");
			}
		} else {
			values[i] = convertImplicit(emitExpression(argument), declaredTypeOf(parameter.type));
		}
	}
	noteCall(definition);

	_inlining.push_back(&definition);
	const InlineFrame frame(*this);
	_helper = &definition;
	bindFileScopeArrays(definition.globalsBefore);
	const auto bindPlace = [&](const Parameter& parameter, Id address) {
		Binding bound;
		bound.id = address;
		bound.isPointer = true;
		bound.pointeeType = valueTypeAt(address);
		bound.storageClass = *_types.storageClassOf(_builder.typeOf(address));
		bound.pointeeMsl = parameter.type;
		bound.pointeeMsl.isConst = false;
		bound.structType = parameter.type.namedType.empty() ? nullptr : _unit.findStruct(parameter.type.namedType);
		bound.readOnly = parameter.type.isConst;
		bound.isAddress = true;
		_bindings[parameter.name] = bound;
	};
	const auto bindValue = [&](const Parameter& parameter, Id type, Id value) {
		const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, type),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { variable, value });
		bindLocal(parameter.name, variable, type, parameter.type);
	};
	if (member) {
		if (objectSpace == AddressSpace::Thread) {
			bindLocal(definition.parameters[0].name, thisAddress, declaredTypeOf(definition.parameters[0].type),
				definition.parameters[0].type);
			_bindings[definition.parameters[0].name].isElement = elementReceiver;
		} else {
			bindPlace(definition.parameters[0], thisAddress);
		}
	}
	for (size_t i = first; i < definition.parameters.size(); ++i) {
		const Parameter& parameter = definition.parameters[i];
		if (parameter.name.empty()) {
			continue;
		}
		if (parameter.type.isPointer) {
			// A pointer local holding the caller's pointer.
			VariableDeclaration local;
			local.name = parameter.name;
			local.type = parameter.type;
			declarePointerLocal(local, parameter.type);
			_builder.emit(spirv::OpStore, { _bindings[parameter.name].id, values[i] });
		} else if (parameter.isDeviceReference()) {
			bindPlace(parameter, values[i]);
		} else if (parameter.isReference && !parameter.type.isConst) {
			bindLocal(parameter.name, values[i], declaredTypeOf(parameter.type), parameter.type);
		} else {
			bindValue(parameter, declaredTypeOf(parameter.type), values[i]);
		}
	}
	for (size_t i = 0; i + 1 < body.children.size(); ++i) {
		emitStatement(*body.children[i]);
	}
	const Expression& returned = *body.children.back()->expression;
	referenced = returnTypeOf(definition);
	std::vector<const Expression*> calls;
	checkReferenceReturned(returned, calls);
	const Id address = emitPlaceAddress(returned);
	const AddressSpace space = definition.referenceSpace;
	const auto expected = space == AddressSpace::Device ? spirv::StorageClass::PhysicalStorageBuffer
		: space == AddressSpace::Threadgroup ? spirv::StorageClass::Workgroup : spirv::StorageClass::Function;
	if (_types.storageClassOf(_builder.typeOf(address)) != expected) {
		throw unsupported("this returns a place outside the address space the reference names");
	}
	return address;
}

} // namespace mslc
