#include "sema/emitter.h"

namespace mslc {

// A name, a field of a struct, or an element of an array of scalars or structs that is a local or such a field:
// what a reference binds without question.
bool Emitter::isWholeVariable(const Expression& expression) {
	// A field of a struct is an object of its own, which a swizzle is not.
	if (expression.kind == ExpressionKind::Member) {
		return structOf(*expression.left) && isWholeVariable(*expression.left);
	}
	const Expression* root = &expression;
	while (root->kind == ExpressionKind::Index) {
		root = root->left.get();
	}
	if (root == &expression) {
		return root->kind == ExpressionKind::Identifier;
	}
	const Type* array = nullptr;
	if (root->kind == ExpressionKind::Identifier) {
		const Binding* binding = findBinding(*root);
		array = binding ? &binding->pointeeMsl : nullptr;
	} else if (root->kind == ExpressionKind::Member && isWholeVariable(*root)) {
		const StructDecl& parent = *structOf(*root->left);
		std::string declared;
		const size_t field = fieldIndexOf(parent, root->memberName, declared);
		array = field < parent.fields.size() ? &parent.fields[field].type : nullptr;
	}
	return array && array->arrayLength && array->vectorWidth <= 1 && array->matrixColumns == 0;
}

// A name, an element or a member of one, with nothing in it that evaluating twice would repeat.
bool Emitter::isPlainVariable(const Expression& expression) const {
	switch (expression.kind) {
		case ExpressionKind::Identifier: return true;
		case ExpressionKind::Member: return isPlainVariable(*expression.left);
		case ExpressionKind::Index:
			return isPlainVariable(*expression.left) && expression.arguments.size() == 1
				&& (expression.arguments[0]->kind == ExpressionKind::IntLiteral
					|| expression.arguments[0]->kind == ExpressionKind::Identifier);
		default: return false;
	}
}

Emitter::OverloadArgument Emitter::classifyArgument(const Expression& expression) {
	OverloadArgument argument;
	argument.expression = &expression;
	if (isNullptr(expression)) {
		argument.kind = OverloadArgument::Kind::Value;
		argument.pointerLike = true;
		argument.nullPointer = true;
		return argument;
	}
	const bool place = (expression.kind == ExpressionKind::Identifier
		|| expression.kind == ExpressionKind::Index || expression.kind == ExpressionKind::Member)
		&& !isComputedValue(expression);
	argument.kind = place ? OverloadArgument::Kind::Variable : OverloadArgument::Kind::Value;
	if (expression.kind == ExpressionKind::Identifier) {
		if (const Binding* binding = findResourceBinding(expression.name, expression.fileScope)) {
			const bool array = binding->isPointer && binding->pointeeMsl.arrayLength
				&& (binding->storageClass == spirv::StorageClass::Function
					|| binding->storageClass == spirv::StorageClass::Workgroup)
				&& !binding->isAddress;
			if (binding->pointeeMsl.resource != ResourceKind::None) {
				argument.kind = OverloadArgument::Kind::Resource;
			} else if (array) {
				argument.kind = OverloadArgument::Kind::Array;
			}
			argument.binding = binding;
			argument.pointerLike = argument.kind == OverloadArgument::Kind::Variable
				&& (binding->pointeeMsl.isPointer || binding->pointeeMsl.arrayLength || binding->isBuffer
					|| binding->elementPointer);
		}
	} else if (const Binding* array = expression.kind == ExpressionKind::Index && expression.left
		&& expression.left->kind == ExpressionKind::Identifier
		? findResourceBinding(expression.left->name, expression.left->fileScope) : nullptr;
		array && array->resourceArrayLength) {
		argument.kind = OverloadArgument::Kind::Resource;
		argument.binding = array;
		argument.arrayElement = true;
	} else if (expression.kind == ExpressionKind::Unary && expression.unaryOperator == UnaryOperator::AddressOf) {
		argument.pointerLike = true;
		argument.binding = pointerForm(expression) ? pointerRoot(expression) : nullptr;
		argument.offsetPointer = argument.binding != nullptr;
	} else if (&decayed(expression) != &expression && pointerForm(decayed(expression))) {
		argument.pointerLike = true;
		argument.binding = pointerRoot(decayed(expression));
		argument.offsetPointer = true;
	} else if (expression.kind == ExpressionKind::Member && pointerForm(expression)) {
		argument.pointerLike = true;
		argument.binding = pointerRoot(expression);
	} else if (expression.kind == ExpressionKind::Binary && pointerForm(expression)) {
		// a + n and a - n point into what a points at: the same pointer type chooses the overload.
		// (c ? a : b) + n has the arms' common type, which one root does not give: it stays unranked.
		const Expression* base = &expression;
		while (base->kind == ExpressionKind::Binary) {
			base = pointerForm(decayed(*base->left)) ? base->left.get() : base->right.get();
		}
		argument.pointerLike = true;
		argument.binding = base->kind == ExpressionKind::Conditional ? nullptr : pointerRoot(expression);
		argument.offsetPointer = argument.binding != nullptr;
	} else if (expression.kind == ExpressionKind::Index && expression.isDereference && expression.left
		&& expression.left->kind == ExpressionKind::Member && !expression.left->isArrow
		&& expression.left->left) {
		// "*env.texture": the descriptor that member of a struct of texture and sampler pointers was assigned,
		// a resource like a texture name, not an element or a vector component.
		if (const Binding* aggregate = resourceAggregate(*expression.left->left)) {
			const auto field = aggregate->resourceFields->find(expression.left->memberName);
			if (field != aggregate->resourceFields->end() && field->second.pointeeMsl.resource != ResourceKind::None) {
				argument.kind = OverloadArgument::Kind::Resource;
				argument.binding = &field->second;
			}
		}
	}
	if (const Binding* aggregate = resourceAggregate(expression)) {
		argument.resourceStruct = aggregate->resourceStruct;
		return argument;
	}
	// A pointer local, &a[i], a + n or &x of this function ranks as the array or variable it points into.
	if (const auto value = arrayPointerValue(expression, false)) {
		argument.kind = OverloadArgument::Kind::Array;
		argument.binding = &_bindings.at(value->base);
		argument.pointerLike = false;
		argument.offsetPointer = false;
		return argument;
	}
	if (argument.kind == OverloadArgument::Kind::Variable) {
		const Expression& root = storeRoot(expression);
		const Binding* local = root.kind == ExpressionKind::Identifier && !root.fileScope
			? findResourceBinding(root.name) : nullptr;
		argument.inConstant = inConstantSpace(expression);
		argument.inDevice = inDeviceSpace(expression);
		argument.inThread = local && !local->isBuffer && local->bufferPointeeType == InvalidId
			&& local->storageClass == spirv::StorageClass::Function && !argument.inConstant;
		argument.changeable = argument.inThread && !local->readOnly && !hasConstMember(expression);
		argument.inThreadgroup = inThreadgroupSpace(expression);
		argument.writable = (argument.inDevice || argument.inThreadgroup) && !readOnlyRoot(root)
			&& !hasConstMember(expression);
	}
	return argument;
}

bool Emitter::hasConstMember(const Expression& expression) {
	for (const Expression* node = &expression; node; node = node->left.get()) {
		if (node->kind == ExpressionKind::Member) {
			if (const StructDecl* parent = structOf(*node->left)) {
				std::string name;
				const size_t field = fieldIndexOf(*parent, node->memberName, name);
				if (field < parent->fields.size() && parent->fields[field].type.isConst) {
					return true;
				}
			}
			continue;
		}
		if (node->kind == ExpressionKind::Index && !indexOperatorOwner(*node)) {
			continue;
		}
		break;
	}
	return false;
}

bool Emitter::hasPackedMember(const Expression& expression) {
	for (const Expression* node = &expression; node; node = node->left.get()) {
		if (node->kind == ExpressionKind::Member) {
			if (const StructDecl* parent = structOf(*node->left)) {
				if (parent->isPacked) {
					return true;
				}
				std::string name;
				const size_t field = fieldIndexOf(*parent, node->memberName, name);
				if (field < parent->fields.size() && parent->fields[field].isPacked) {
					return true;
				}
			}
			continue;
		}
		if (node->kind == ExpressionKind::Index && !indexOperatorOwner(*node)) {
			continue;
		}
		break;
	}
	return false;
}

std::optional<bool> Emitter::prvalueConstness(const Expression& expression, bool allowEmit) {
	switch (expression.kind) {
		case ExpressionKind::Comma: return prvalueConstness(*expression.right, allowEmit);
		case ExpressionKind::Conditional: {
			const std::optional<bool> a = prvalueConstness(*expression.arguments[0], allowEmit);
			const std::optional<bool> b = prvalueConstness(*expression.arguments[1], allowEmit);
			return !a || !b ? std::nullopt : std::optional<bool>(*a || *b);
		}
		case ExpressionKind::Binary:
		case ExpressionKind::Unary:
		case ExpressionKind::Assign:
			if (const Expression* op = operatorCall(expression)) {
				return prvalueConstness(*op, allowEmit);
			}
			return false;
		case ExpressionKind::Call: {
			if (const Expression* op = operatorCall(expression)) {
				return prvalueConstness(*op, allowEmit);
			}
			std::optional<bool> agreed;
			bool exact = false;
			if (!expression.left->hasTemplateArguments && expression.left->kind == ExpressionKind::Identifier) {
				std::set<std::string> adl;
				const std::vector<std::string> names = namesOfCall(expression, &adl);
				if (visibleTemplates(names, adl, expression).empty()) {
					exact = true;
					for (const std::string& name: names) {
						for (const HelperFunction* entry: helpersNamed(name)) {
							if (entry->firstOrder > callerOrder()
								|| !acceptsArgumentCount(entry->definition->parameters, expression.arguments.size())) {
								continue;
							}
							const Type& ret = returnTypeOf(*entry->definition);
							if (ret.isAuto || (agreed && *agreed != ret.isConst)) {
								exact = false;
								break;
							}
							agreed = ret.isConst;
						}
						if (!exact) break;
					}
				}
			} else if (!expression.left->hasTemplateArguments && expression.left->kind == ExpressionKind::Member) {
				if (const StructDecl* owner = structOf(*expression.left->left);
					owner && memberTemplatesOf(owner->name, expression.left->memberName).empty()) {
					std::optional<bool> baseConst;
					const OverloadArgument base = classifyReceiver(*expression.left->left, baseConst, allowEmit);
					if (baseConst) {
						exact = true;
						for (const HelperFunction* entry: helpersNamed(owner->name + "::" + expression.left->memberName)) {
							if (entry->firstOrder > callerOrder()
								|| !acceptsArgumentCount(entry->definition->parameters, expression.arguments.size() + 1)
								|| receiverCost(base, *baseConst, entry->definition->parameters[0]).rank == kNoConversion) {
								continue;
							}
							const Type& ret = returnTypeOf(*entry->definition);
							if (ret.isAuto || (agreed && *agreed != ret.isConst)) {
								exact = false;
								break;
							}
							agreed = ret.isConst;
						}
					}
				}
			}
			if (exact && agreed) {
				return *agreed;
			}
			if (!allowEmit) {
				return std::nullopt;
			}
			const Id savedPending = std::exchange(_pendingObject, InvalidId);
			const Id savedAddress = std::exchange(_pendingAddress, InvalidId);
			const HelperFunction* chosen = nullptr;
			discardLifted([&] {
				const Expression* recv = nullptr;
				std::vector<Id> prep;
				chosen = impliedCopy(expression) ? nullptr : findHelper(expression, recv, prep);
			});
			_pendingObject = savedPending;
			_pendingAddress = savedAddress;
			if (!chosen) {
				return false;
			}
			const Type& ret = returnTypeOf(*chosen->definition);
			return !ret.isAuto && ret.isConst;
		}
		case ExpressionKind::Index:
			if (const StructDecl* owner = indexOperatorOwner(expression)) {
				std::optional<bool> baseConst;
				const OverloadArgument base = classifyReceiver(*expression.left, baseConst, allowEmit);
				if (!baseConst) {
					return std::nullopt;
				}
				std::optional<bool> agreed;
				bool exact = true;
				for (const HelperFunction* entry: helpersNamed(owner->name + "::operator[]")) {
					if (entry->definition->parameters.size() != 2
						|| receiverCost(base, *baseConst, entry->definition->parameters[0]).rank == kNoConversion) {
						continue;
					}
					const Type& ret = returnTypeOf(*entry->definition);
					if (ret.isAuto || (agreed && *agreed != ret.isConst)) {
						exact = false;
						break;
					}
					agreed = ret.isConst;
				}
				if (exact && agreed) {
					return *agreed;
				}
				if (!allowEmit) {
					return std::nullopt;
				}
				std::vector<Id> prep;
				const HelperFunction* chosen = resolveIndexOverload(expression, *owner, prep, true);
				if (!chosen) {
					return false;
				}
				const Type& ret = returnTypeOf(*chosen->definition);
				return !ret.isAuto && ret.isConst;
			}
			return isComputedValue(expression) ? prvalueConstness(*expression.left, allowEmit) : std::optional<bool>(false);
		case ExpressionKind::Member:
			if (!isComputedValue(expression)) {
				return false;
			}
			return hasConstMember(expression) ? std::optional<bool>(true) : prvalueConstness(*expression.left, allowEmit);
		default: return false;
	}
}

Emitter::OverloadArgument Emitter::classifyReceiver(const Expression& receiver, std::optional<bool>& constValue,
	bool allowEmit) {
	constValue = false;
	if (receiver.kind == ExpressionKind::Comma) {
		return classifyReceiver(*receiver.right, constValue, allowEmit);
	}
	if (receiver.kind == ExpressionKind::Conditional) {
		std::optional<bool> aConst;
		std::optional<bool> bConst;
		const OverloadArgument a = classifyReceiver(*receiver.arguments[0], aConst, allowEmit);
		const OverloadArgument b = classifyReceiver(*receiver.arguments[1], bConst, allowEmit);
		if (!isComputedValue(receiver) && a.kind == OverloadArgument::Kind::Variable
			&& b.kind == OverloadArgument::Kind::Variable) {
			OverloadArgument combined;
			combined.expression = &receiver;
			combined.kind = OverloadArgument::Kind::Variable;
			if (a.inConstant && b.inConstant) {
				combined.inConstant = true;
			} else if (a.inDevice && b.inDevice) {
				combined.inDevice = true;
				combined.writable = a.writable && b.writable;
			} else if (a.inThread && b.inThread) {
				combined.inThread = true;
				combined.changeable = a.changeable && b.changeable;
			}
			return combined;
		}
		if (!aConst || !bConst) {
			constValue.reset();
		} else {
			constValue = *aConst || *bConst
				|| (a.kind == OverloadArgument::Kind::Variable && !a.changeable)
				|| (b.kind == OverloadArgument::Kind::Variable && !b.changeable);
		}
		OverloadArgument value;
		value.expression = &receiver;
		value.kind = OverloadArgument::Kind::Value;
		return value;
	}
	if (!isComputedValue(receiver)) {
		const Expression& root = storeRoot(receiver);
		if (root.kind == ExpressionKind::Comma || root.kind == ExpressionKind::Conditional) {
			return classifyReceiver(root, constValue, allowEmit);
		}
	}
	OverloadArgument argument = classifyArgument(receiver);
	if (argument.kind == OverloadArgument::Kind::Value) {
		constValue = prvalueConstness(receiver, allowEmit);
	}
	return argument;
}

Emitter::ConversionCost Emitter::receiverCost(const OverloadArgument& object, bool constValue,
	const Parameter& parameter) {
	const ConversionCost none;
	const AddressSpace space = parameter.type.addressSpace;
	if (space == AddressSpace::Constant) {
		return object.kind == OverloadArgument::Kind::Variable && object.inConstant
			? ConversionCost { kExact, parameter.type.isConst ? 1 : 0 } : none;
	}
	if (space == AddressSpace::Device || space == AddressSpace::Threadgroup) {
		const bool there = space == AddressSpace::Device ? object.inDevice : object.inThreadgroup;
		return object.kind == OverloadArgument::Kind::Variable && there && (parameter.type.isConst || object.writable)
			? ConversionCost { kExact, parameter.type.isConst ? 1 : 0 } : none;
	}
	if (space != AddressSpace::Thread && space != AddressSpace::None) {
		return none;
	}
	if (object.kind == OverloadArgument::Kind::Variable) {
		if (!object.inThread) {
			return none;
		}
		if (parameter.isMutableReference()) {
			return object.changeable ? ConversionCost { kExact, 0 } : none;
		}
		return ConversionCost { kExact, 1 };
	}
	if (parameter.isMutableReference()) {
		return constValue ? none : ConversionCost { kExact, 0 };
	}
	return ConversionCost { kExact, 1 };
}

// An atomic lvalue: an atomic reference, a threadgroup atomic variable, or an atomic element or member.
bool Emitter::isAtomicPlace(const OverloadArgument& argument) {
	const Expression& place = *argument.expression;
	if (place.kind == ExpressionKind::Identifier) {
		const Binding* named = findBinding(place);
		if (named && named->atomicReference) {
			return true;
		}
		if (!named || named->isBuffer || named->elementPointer || !named->pointerBase.empty()) {
			return false;
		}
	}
	if (argument.kind != OverloadArgument::Kind::Variable) {
		return false;
	}
	// An element behind a pointer member, s.n[i], has no binding at its root; its place type says what it is.
	if (place.kind == ExpressionKind::Index && !isBufferPointerMember(storeRoot(place))) {
		const Binding* root = findBinding(storeRoot(place));
		return root && root->pointeeMsl.isAtomic;
	}
	const std::optional<Type> type = placeType(place);
	return type && type->isAtomic && !type->isPointer && !type->arrayLength;
}

// How an argument of one type reaches a parameter, per the ranks above. A vector, a matrix or a
// struct converts to nothing else; no type converts to an enum, which takes its own only.
Emitter::ConversionCost Emitter::conversionCost(const OverloadArgument& argument, const Parameter& parameter) {
	const Type& type = parameter.type;
	const auto exact = [](int qualification) { return ConversionCost { kExact, qualification }; };
	const ConversionCost none;
	if (type.isUnloweredVector()) {
		return none;
	}
	// nullptr_t converts to every pointer type and, implicitly, to nothing else here ([conv.ptr]).
	if (argument.nullPointer) {
		if (type.isPointer && type.resource != ResourceKind::None) {
			throw CompileError("nullptr chooses among overloads one of which takes a pointer to a texture or "
				"sampler, which is not lowered");
		}
		return type.isPointer || type.arrayLength ? ConversionCost { kConversion, -1 } : none;
	}
	// A reference to an atomic takes the place's address, so it ranks as the pointer it is.
	if (parameter.atomicReference) {
		if (!argument.atomicPlace) {
			return none;
		}
		Parameter pointer = parameter;
		pointer.atomicReference = false;
		return conversionCost(classifyArgument(atomicPointerTo(*argument.expression)), pointer);
	}
	if (argument.atomicPlace) {
		return none;
	}

	// A struct of texture and sampler pointers binds a reference to (or a copy of) the same struct only.
	if (argument.resourceStruct || resourceStructOf(type)) {
		const bool same = argument.resourceStruct && !type.isPointer && !type.arrayLength
			&& argument.resourceStruct == _unit.findStruct(type.namedType)
			&& (!parameter.isReference || parameter.type.addressSpace == AddressSpace::Thread);
		return same ? exact(type.isConst ? 1 : 0) : none;
	}
	if (type.resource != ResourceKind::None) {
		const Binding* binding = argument.kind == OverloadArgument::Kind::Resource ? argument.binding : nullptr;
		return binding && (argument.arrayElement ? 0 : binding->resourceArrayLength) == type.arrayLength.value_or(0)
			&& sameResourceType(binding->pointeeMsl, type) ? exact(-1) : none;
	}
	// A constant or device reference to an array<T, N> takes a place of that array in its space.
	if (parameter.isReference && type.isStdArray && type.arrayLength && !type.isPointer
		&& (type.addressSpace == AddressSpace::Constant || type.addressSpace == AddressSpace::Device)
		&& argument.kind == OverloadArgument::Kind::Variable) {
		const std::optional<Type> written = placeType(*argument.expression);
		const bool constant = type.addressSpace == AddressSpace::Constant;
		const Expression& root = storeRoot(*argument.expression);
		const bool readOnly = !constant && (readOnlyRoot(root)
			|| hasConstMember(*argument.expression) || (written && written->isConst));
		const Binding* rootBinding = root.kind == ExpressionKind::Identifier ? findBinding(root)
			: pointerForm(root) ? pointerRoot(root) : nullptr;
		const bool coherentMismatch = !constant && !type.coherent && rootBinding && rootBinding->pointeeMsl.coherent;
		if (!written || !sameArrayType(type, *written) || (constant ? !argument.inConstant : !argument.inDevice)
			|| (!constant && !type.isConst && readOnly) || coherentMismatch) {
			return none;
		}
		return exact(!constant && type.isConst && !readOnly ? 1 : 0);
	}
	if (parameter.isDeviceReference()) {
		// It binds a device place of exactly its type; a non-const one cannot bind a const place.
		if (argument.kind != OverloadArgument::Kind::Variable || !argument.inDevice
			|| isVectorComponent(*argument.expression)) {
			return none;
		}
		const Id to = declaredTypeOf(type);
		const Id from = _builder.typeOf(argument.value);
		const std::string* named = !type.namedType.empty() ? _types.structNameOf(from, nullptr) : nullptr;
		if (!type.isConst && readOnlyRoot(storeRoot(*argument.expression))) {
			return none;
		}
		return (from == to || (named && *named == type.namedType))
			&& type.enumName == (argument.tag ? *argument.tag : std::string())
			? exact(type.isConst ? 1 : 0) : none;
	}
	if (parameter.isReference && type.addressSpace == AddressSpace::ObjectData) {
		if (argument.kind != OverloadArgument::Kind::Variable) { return none; }
		const Expression& root = storeRoot(*argument.expression);
		const Binding* binding = root.kind == ExpressionKind::Identifier ? findBinding(root) : nullptr;
		const std::string* named = _types.structNameOf(_builder.typeOf(argument.value), nullptr);
		return binding && binding->storageClass == spirv::StorageClass::TaskPayloadWorkgroupEXT
			&& named && *named == type.namedType && (type.isConst || !binding->readOnly)
			? exact(type.isConst ? 1 : 0) : none;
	}
	if (type.isPointer || type.arrayLength) {
		if (parameter.referencedLength && argument.arrayElements() != parameter.referencedLength) {
			return none;
		}
		if (argument.kind == OverloadArgument::Kind::Array && argument.binding->pointeeMsl.isStdArray) {
			// array<T, N> is a class: it binds a parameter of its own type and decays to no pointer.
			const bool inThread = argument.binding->storageClass != spirv::StorageClass::Workgroup;
			const bool readOnly = argument.binding->readOnly;
			if (type.isPointer || !sameArrayType(type, argument.binding->pointeeMsl)
				|| (parameter.isReference && type.addressSpace != (inThread ? AddressSpace::Thread
					: AddressSpace::Threadgroup))
				|| (parameter.isReference && !type.isConst && readOnly)) {
				return none;
			}
			return exact(!parameter.isReference ? -1 : type.isConst && !readOnly ? 1 : 0);
		}
		const bool buffer = argument.buffer();
		if (buffer) {
			if (!type.isPointer || type.arrayLength || !type.innerArrayLengths.empty()
				|| argument.binding->pointeeMsl.addressSpace != type.addressSpace) {
				return none;
			}
			const Type& given = argument.binding->pointeeMsl;
			const bool canWrite = type.addressSpace == AddressSpace::Device && !type.isConst;
			return given.isAtomic != type.isAtomic || (type.isAtomic && given.scalar != type.scalar)
				|| given.enumName != type.enumName || given.isPacked != type.isPacked
				|| (argument.binding->elementPointer
					? argument.binding->pointeeType != bufferParamTypes(type).first
					: argument.binding->bufferPointeeType != bufferParamTypes(type).second)
				|| (argument.binding->readOnly && canWrite) || (given.coherent && !type.coherent)
				? none : exact((type.isConst && !argument.binding->readOnly ? 1 : 0)
					+ (type.coherent && !given.coherent ? 1 : 0));
		}
		if (argument.kind != OverloadArgument::Kind::Array) {
			if (argument.expression->kind == ExpressionKind::IntLiteral && argument.expression->intValue == 0) {
				throw CompileError("a literal 0 chooses among overloads one of which takes a pointer; the "
					"null pointer conversion is not lowered yet");
			}
			if (argument.pointerLike) {
				throw CompileError("a pointer argument other than a local array, a whole buffer or an offset "
					"into one (&s.member, &s[i].member) chooses among overloads, which is not lowered yet");
			}
			return none;
		}
		// A local array reaches a pointer in its own address space: thread, or threadgroup for one in
		// Workgroup storage, and no other.
		const bool threadgroupArray = argument.binding->storageClass == spirv::StorageClass::Workgroup;
		if ((type.addressSpace == AddressSpace::Threadgroup) != threadgroupArray
			|| type.addressSpace == AddressSpace::Device || type.addressSpace == AddressSpace::Constant) {
			return none;
		}
		return !pointerFit(*argument.binding, type).matches
			|| (argument.binding->readOnly && !type.isConst)
			? none : exact(type.isConst && !argument.binding->readOnly ? 1 : 0);
	}
	if (argument.kind == OverloadArgument::Kind::Array || argument.kind == OverloadArgument::Kind::Resource
		|| argument.pointerLike) {
		if (declaredTypeOf(type) == _boolType) {
			throw CompileError("a pointer or array argument chooses among overloads one of which takes a bool; "
				"the pointer to bool conversion is not lowered yet");
		}
		return none;
	}

	const Id to = declaredTypeOf(type);
	const Id from = _builder.typeOf(argument.value);
	const bool enumArgument = argument.tag && !argument.tag->empty();
	if (parameter.isReference && type.addressSpace == AddressSpace::Constant) {
		// It binds a constant-space place of exactly its type, and nothing else (no conversion
		// makes a temporary in another address space).
		if (argument.kind == OverloadArgument::Kind::Variable && argument.inConstant
			&& isVectorComponent(*argument.expression)) {
			// Apple finds the candidate viable and then errors if it wins; dropping it here could
			// silently pick another overload.
			throw CompileError("an argument that is a component of a constant vector chooses among overloads "
				"one of which takes a constant reference; Apple binds it and errors, which is not modelled");
		}
		// A struct read from a buffer has the buffer's layout, a type of its own: same-named is the same struct.
		const std::string* named = !type.namedType.empty() && !type.isPointer && !type.arrayLength
			? _types.structNameOf(from, nullptr) : nullptr;
		const bool sameType = from == to || (named && *named == type.namedType);
		return argument.kind == OverloadArgument::Kind::Variable && argument.inConstant && sameType
			&& type.enumName == (argument.tag ? *argument.tag : std::string()) ? exact(1) : none;
	}
	if (parameter.isMutableReference()) {
		// A reference names its argument as it is: same type, a non-const local of this function.
		return argument.changeable && from == to
			&& type.enumName == (argument.tag ? *argument.tag : std::string()) ? exact(0) : none;
	}
	const int qualification = parameter.isReference ? 1 : -1;
	if (const StructDecl* pixel = pixelOf(from); pixel && type.namedType.empty() && type.enumName.empty()
			&& !parameter.isMutableReference()) {
		const Id alu = pixelAluType(*pixel);
		if (to == alu) {
			return { kPixelExact, qualification };
		}
		return _types.vectorWidth(alu) == 1 && _types.vectorWidth(to) == 1 && _types.scalarKindOf(to)
			? ConversionCost { kPixelConversion, -1 } : none;
	}
	// A reference to thread memory cannot bind a variable of another address space.
	if (parameter.isReference && argument.kind == OverloadArgument::Kind::Variable && !argument.inThread
		&& from == to && type.enumName == (argument.tag ? *argument.tag : std::string())) {
		return none;
	}
	if (!type.enumName.empty()) {
		return enumArgument && *argument.tag == type.enumName ? exact(qualification) : none;
	}
	if (!enumArgument && from == to) {
		// A packed vector and the vector are one SPIR-V type and two C++ types: the other one is a conversion.
		const bool converted = argument.packed && type.isVector() && !type.isMatrix() && type.isPacked != *argument.packed;
		return ConversionCost { converted ? kConversion : kExact, qualification };
	}
	// A struct read from a buffer has the buffer's layout, a type of its own: same-named is the same struct.
	if (!type.namedType.empty()) {
		const std::string* named = _types.structNameOf(from, nullptr);
		return named && *named == type.namedType
			&& !(parameter.isReference && argument.kind == OverloadArgument::Kind::Variable && !argument.inThread)
			? exact(qualification) : none;
	}
	if (_types.isBFloatVector(from)) {
		return none;
	}
	const std::optional<ScalarKind> fromKind = _types.scalarKindOf(from);
	if (!fromKind) {
		return none;
	}
	// A scoped enum converts to nothing else, whatever its underlying type.
	const std::string tag = argument.tag.value_or(std::string());
	if (_unit.scopedEnums.count(tag)) {
		return none;
	}
	if (_types.vectorWidth(to) > 1) {
		const std::optional<ScalarKind> lane = _types.scalarKindOf(_types.componentOf(to));
		return lane && !isRefusedBFloatConversion(*fromKind, *lane) ? ConversionCost { kSplat, -1 } : none;
	}
	const std::optional<ScalarKind> toKind = _types.scalarKindOf(to);
	if (!toKind) {
		return none;
	}
	return scalarConversionCost(*fromKind, *toKind, tag);
}

Emitter::ConversionCost Emitter::scalarConversionCost(ScalarKind fromKind, ScalarKind toKind,
	const std::string& enumTag) const {
	if (isRefusedBFloatConversion(fromKind, toKind)) {
		return {};
	}
	// [conv.prom] 3, [over.ics.rank] 4.2: a fixed underlying type, then what that type promotes to.
	if (_unit.fixedEnums.count(enumTag)) {
		const ScalarKind promoted = fromKind == ScalarKind::Bool ? ScalarKind::Int : promotedKind(fromKind);
		return { toKind == fromKind ? kPromotion : toKind == promoted ? kWiderPromotion : kConversion, -1 };
	}
	if (!enumTag.empty() && fromKind != ScalarKind::Int) {
		throw CompileError("an enum whose underlying type is not int chooses among overloads, which is not "
			"lowered yet (it promotes to its own type)");
	}
	const bool promotes = !enumTag.empty() || fromKind == ScalarKind::Bool || fromKind == ScalarKind::Char
		|| fromKind == ScalarKind::UChar || fromKind == ScalarKind::Short || fromKind == ScalarKind::UShort;
	return { promotes && toKind == ScalarKind::Int ? kPromotion : kConversion, -1 };
}

// An array parameter's own length is not part of its type (it decays), but the
// lengths inside it are: float m[2][3] takes an array of rows of three.
Emitter::PointerFit Emitter::pointerFit(const Binding& array, const Type& parameter) {
	PointerFit fit;
	fit.element = array.pointeeMsl;
	fit.element.dropOuterDimension();
	fit.shape = fit.element.innerArrayLengths;
	if (fit.element.arrayLength) {
		fit.shape.insert(fit.shape.begin(), *fit.element.arrayLength);
	}
	fit.element.arrayLength.reset();
	fit.element.innerArrayLengths.clear();
	fit.wanted = parameter;
	fit.wanted.isPointer = false;
	fit.wantedShape = fit.wanted.innerArrayLengths;
	fit.wanted.innerArrayLengths.clear();
	fit.matches = declaredTypeOf(fit.element) == declaredTypeOf(fit.wanted)
		&& fit.element.isPacked == fit.wanted.isPacked && fit.element.isAtomic == fit.wanted.isAtomic
		// atomic_bool and atomic_uint share a storage type and are still different types.
		&& (!fit.wanted.isAtomic || fit.element.scalar == fit.wanted.scalar)
		&& fit.element.namedType == fit.wanted.namedType && fit.shape == fit.wantedShape;
	return fit;
}

// A call is an edge of the call graph. validateHelpers sees the edges whose callee a name
// identifies; the others are checked here, against the edges emitted so far.
void Emitter::noteCall(const FunctionDecl& callee) {
	_functionCallees[_helper ? _helper : _entryPoint].insert(&callee);
	if (!_helper) {
		return;
	}
	std::vector<const FunctionDecl*> pending { &callee };
	std::set<const FunctionDecl*> seen;
	while (!pending.empty()) {
		const FunctionDecl* at = pending.back();
		pending.pop_back();
		if (at == _helper) {
			throw CompileError("recursive call: \"" + _helper->name + "(" + parameterSignature(*_helper)
				+ ")\" reaches itself through \"" + callee.name + "(" + parameterSignature(callee)
				+ ")\"; SPIR-V for Vulkan forbids recursion (Apple's compiler accepts it)");
		}
		if (seen.insert(at).second) {
			const auto edges = _callEdges.find(at);
			if (edges != _callEdges.end()) {
				pending.insert(pending.end(), edges->second.begin(), edges->second.end());
			}
		}
	}
	_callEdges[_helper].insert(&callee);
}

bool Emitter::returnsVoid(const FunctionDecl& function) const {
	const Type& returned = returnTypeOf(function);
	return !returned.isAuto && returned.scalar == ScalarKind::Void && returned.namedType.empty();
}

// What a function returns: as declared, or for "auto f(...)" as its first return deduced it. A function
// whose return type is not deduced yet answers the auto placeholder.
const Type& Emitter::returnTypeOf(const FunctionDecl& function) const {
	if (function.returnType.isAuto) {
		if (const auto found = _deducedReturns.find(&function); found != _deducedReturns.end()) {
			return found->second;
		}
	}
	return function.returnType;
}

// "auto f(...)" returns the type of the value its first return gives, decayed ([dcl.spec.auto]): the body is
// emitted at the first call, inside the caller's, to learn it, and put after the caller's body. The caller's
// state of emission is set aside meanwhile and put back.
void Emitter::deduceReturnType(HelperFunction& helper) {
	const FunctionDecl& definition = *helper.definition;
	if (!_deducing.insert(&definition).second) {
		throw CompileError("\"" + definition.name + "\" is called in its own body before its return type is "
			"deduced");
	}

	struct Saved {
		std::map<std::string, Binding> bindings;
		std::map<std::string, Binding> fileScopeBound;
		FileScopeView::Stack views;
		std::vector<JumpTarget> jumps;
		bool terminated;
		Id block;
		uint32_t depth;
		const FunctionDecl* helper;
		std::optional<size_t> callerOrderOverride;
		Id pending;
		Id pendingAddress;
		Id functionId;
		spirv::Section section;
		Id builderFunction;
		// Its body's statements clear this, and the caller's expression still holds pointers bound in it.
		std::map<const Expression*, const Expression*> pointerTempOf;
	};
	Saved saved { std::move(_bindings), std::move(_fileScopeBound), std::move(_fileScopeViews),
		std::move(_jumpTargets), _terminated, _currentBlock, _controlDepth, _helper, _callerOrderOverride,
		_pendingObject, _pendingAddress, _functionId, _builder.section(), _builder.currentFunction(), _pointerTempOf };
	_bindings.clear();
	_fileScopeBound.clear();
	_fileScopeViews.clear();
	_jumpTargets.clear();
	_callerOrderOverride.reset();
	_pendingObject = InvalidId;
	_pendingAddress = InvalidId;
	const auto restore = [&] {
		_bindings = std::move(saved.bindings);
		_fileScopeBound = std::move(saved.fileScopeBound);
		_fileScopeViews = std::move(saved.views);
		_jumpTargets = std::move(saved.jumps);
		_terminated = saved.terminated;
		_currentBlock = saved.block;
		_controlDepth = saved.depth;
		_helper = saved.helper;
		_callerOrderOverride = saved.callerOrderOverride;
		_pendingObject = saved.pending;
		_pendingAddress = saved.pendingAddress;
		_functionId = saved.functionId;
		_pointerTempOf = std::move(saved.pointerTempOf);
		_builder.setSection(saved.section);
		_builder.setCurrentFunction(saved.builderFunction);
		--_nestedHelpers;
		_deducing.erase(&definition);
	};

	const size_t mark = _builder.functionsMark();
	++_nestedHelpers;
	try {
		emitHelper(helper);
	} catch (...) {
		restore();
		throw;
	}
	std::vector<spirv::Instruction> body = _builder.takeFunctionsFrom(mark);
	restore();

	// The function was emitted returning void; its header takes the deduced type now.
	helper.returnType = returnsVoid(definition) ? _voidType : declaredTypeOf(returnTypeOf(definition));
	helper.type = helperFunctionType(helper);
	if (body.empty() || body.front().opcode != spirv::OpFunction) {
		throw CompileError("internal: the function emitted to deduce the return type of \"" + definition.name
			+ "\" does not start with its header");
	}
	body.front().words[0] = helper.returnType;
	body.front().words[3] = helper.type;
	_builder.setType(body.front().words[1], helper.returnType);
	_deferredFunctions.insert(_deferredFunctions.end(), std::make_move_iterator(body.begin()),
		std::make_move_iterator(body.end()));
}

// The functions emitted while another's body was open, once no body is.
void Emitter::flushDeferredFunctions() {
	if (_nestedHelpers == 0 && !_deferredFunctions.empty()) {
		_builder.appendFunctions(std::move(_deferredFunctions));
		_deferredFunctions.clear();
	}
}

// The type an auto return type deduces from the value a return gives: a scalar, a vector, a matrix or a
// struct, decayed as C++ decays it. A packed vector stays packed (sizeof is Apple's 12 for a
// packed_float3); an enum, an array, a pointer or a resource is refused rather than deduced as something
// close to it.
Type Emitter::deducedTypeOf(const Expression& returned, Id value, const std::string& quoted) {
	Type deduced = deducedShapeOf(returned, value, quoted);
	if (const std::optional<Type> written = loweredExpressionType(returned); written && written->isPacked) {
		deduced.isPacked = true;
	}
	return deduced;
}

// The same without the packing, which only the expression as written tells.
Type Emitter::deducedShapeOf(const Expression& returned, Id value, const std::string& quoted) {
	const Id type = _builder.typeOf(value);
	const std::string refused = quoted + " is declared auto, and mslc does not deduce its return type from ";
	if (const auto tag = enumOf(returned); tag && !tag->empty()) {
		throw CompileError(refused + "an enum value");
	}
	Type deduced;
	if (const auto kind = _types.scalarKindOf(type)) {
		deduced.scalar = *kind;
	} else if (const Id component = _types.componentOf(type); component != InvalidId && _types.scalarKindOf(component)) {
		deduced.scalar = *_types.scalarKindOf(component);
		deduced.vectorWidth = _types.vectorWidth(type);
	} else if (const TypeTable::MatrixInfo* matrix = _types.matrixInfo(type)) {
		deduced.scalar = matrix->scalar;
		deduced.matrixColumns = matrix->columns;
		deduced.vectorWidth = matrix->rows;
	} else if (bool laidOut = false; const std::string* name = _types.structNameOf(type, &laidOut)) {
		deduced.namedType = *name;
	} else {
		throw CompileError(refused + "a value of this type (an array, a pointer or a resource)");
	}
	return deduced;
}

// A texture or sampler parameter is a pointer to the UniformConstant variable
// the caller's own parameter or sampler is, because Vulkan SPIR-V passes an
// opaque object by reference. Any other parameter is the value it names.
// A struct with an atomic member (directly or through a nested struct) cannot be copied: Apple deletes its
// default and copy constructors, and a copy here would read the atomics as plain values.
bool Emitter::structHoldsAtomic(const std::string& name, int depth) const {
	const StructDecl* decl = _unit.findStruct(name);
	if (!decl || depth > 32) {
		return false;
	}
	return std::any_of(decl->fields.begin(), decl->fields.end(), [&](const StructField& field) {
		return !field.type.isPointer && (field.type.isAtomic
			|| (!field.type.namedType.empty() && structHoldsAtomic(field.type.namedType, depth + 1)));
	});
}

void Emitter::rejectAtomicStructCopy(const Type& type, const std::string& what) const {
	if (!type.isPointer && !type.namedType.empty() && structHoldsAtomic(type.namedType)) {
		throw CompileError(what + " is the struct \"" + type.namedType + "\", which holds an atomic and cannot be "
			"copied (Apple deletes its copy constructor); take a pointer or a non-const reference to it");
	}
}

// The first atomic_bool member of a struct, through nested structs ("inner.b"), or empty.
std::string Emitter::atomicBoolMember(const std::string& name, int depth) const {
	const StructDecl* decl = _unit.findStruct(name);
	if (!decl || depth > 32) {
		return std::string();
	}
	for (const StructField& field: decl->fields) {
		if (field.type.isPointer) {
			continue;
		}
		if (field.type.isAtomic && field.type.scalar == ScalarKind::Bool) {
			return field.name;
		}
		if (const std::string nested = atomicBoolMember(field.type.namedType, depth + 1); !nested.empty()) {
			return field.name + "." + nested;
		}
	}
	return std::string();
}

// Atomics are not copyable (MSL 2.6), so no atomic_bool value, and no value of a struct that holds one, is
// constructed or assigned.
void Emitter::rejectAtomicBoolValue(const Type& type) const {
	if (type.isPointer) {
		return;
	}
	if (type.isAtomic && type.scalar == ScalarKind::Bool) {
		throw CompileError("a value of atomic_bool cannot be constructed: atomics are not copyable (MSL 2.6)");
	}
	if (const std::string member = atomicBoolMember(type.namedType); !member.empty()) {
		throw CompileError("a value of the struct \"" + type.namedType + "\", which holds the atomic_bool member \""
			+ member + "\", cannot be constructed or assigned: atomics are not copyable (MSL 2.6)");
	}
}

// An atomic member is read and written only by the atomic functions; Apple rejects "p->n", "p->n = 1" and
// "p->n += 1" (no viable operator, or no conversion from the atomic type).
void Emitter::rejectAtomicMemberUse(const Expression& place) {
	if (place.kind != ExpressionKind::Member && !(place.kind == ExpressionKind::Index && !place.isDereference
			&& place.left->kind != ExpressionKind::Identifier)) {
		return;
	}
	if (const std::optional<Type> type = placeType(place); type && type->isAtomic && !type->isPointer) {
		throw CompileError("the atomic member \"" + (place.kind == ExpressionKind::Member ? place.memberName
			: std::string("element")) + "\" cannot be used as an ordinary value or place; use the atomic functions");
	}
}

Id Emitter::helperParameterType(const Type& type) {
	if (type.resource == ResourceKind::None) {
		return declaredTypeOf(type);
	}

	const Id element = resourcePointee(type);
	return _types.pointer(spirv::StorageClass::UniformConstant,
		type.arrayLength ? _types.array(element, *type.arrayLength) : element);
}

Id Emitter::resourcePointee(const Type& type, bool atomic) {
	if (type.isStorageTexture()) {
		return _types.storageImage(type.resource, type.textureAccess, textureSampledKind(type.scalar), atomic);
	}
	return type.isTexture() ? _types.image(type.isFetchedCube() ? ResourceKind::Texture2DArray : type.resource,
		textureSampledKind(type.scalar), type.isDepth, type.isMultisampled) : _types.samplerType();
}

// The variable behind a texture or sampler argument: it has to be a name for a
// texture or sampler of the same kind as the parameter, since there is no
// other way to hold one, and Apple finds no function for any other call.
Id Emitter::resourceArgument(const Expression& argument, const Parameter& parameter,
	const std::string& function, Binding& named) {
	const std::string what = "the argument for parameter \"" + parameter.name + "\" of \"" + function + "\"";
	// An array of textures or samplers is passed whole: its variable, or the caller's parameter.
	if (parameter.type.arrayLength) {
		const Binding* array = argument.kind == ExpressionKind::Identifier
			? findResourceBinding(argument.name, argument.fileScope) : nullptr;
		if (!array || array->resourceArrayLength != *parameter.type.arrayLength
			|| !sameResourceType(array->pointeeMsl, parameter.type)) {
			throw CompileError(what + " has to name an array of " + std::to_string(*parameter.type.arrayLength)
				+ " textures or samplers of the parameter's type");
		}
		named = *array;
		return array->id;
	}
	const std::optional<ResolvedResource> resolved = resourceOf(argument);
	if (!resolved) {
		throw CompileError(what + " has to name a texture or sampler parameter, a sampler declared "
			"in the shader, or a texture or sampler parameter of the calling helper (or its address, for a "
			"pointer parameter)");
	}
	const Binding* binding = &resolved->binding;
	const Type& wanted = parameter.type;
	const std::string spelled = argument.kind == ExpressionKind::Identifier ? "\"" + argument.name + "\""
		: std::string("that argument");
	if (binding->embeddedSampler && (wanted.isPointer || parameter.isReference) && !wanted.isConst) {
		throw CompileError(what + " is a constexpr sampler, which is const, and parameter \"" + parameter.name
			+ "\" is a pointer or reference that is not to const");
	}
	if (!sameResourceType(binding->pointeeMsl, wanted) || resolved->pointer != wanted.isPointer) {
		throw CompileError(what + " is " + spelled + ", which is not a " + typeName(wanted)
			+ (resolved->pointer != wanted.isPointer ? (wanted.isPointer ? " pointer" : "") : ""));
	}

	// The helper samples with an implicit lod, which Vulkan refuses through an
	// unnormalized sampler, and the helper is one function whatever it is given.
	if (binding->unnormalizedSampler) {
		throw CompileError(what + " is a coord::pixel sampler, which a helper function does not take: "
			"Vulkan forbids an implicit-lod lookup through it");
	}
	// The helper is one function whatever sampler it is given, and the bias is added where it samples.
	if (binding->samplerBias != 0.0f) {
		throw CompileError(what + " is a sampler with a bias, which a helper function does not take; a helper "
			"that is not a template can name a file-scope sampler instead");
	}

	named = *binding;
	return binding->id;
}

// The array a pointer parameter is bound to inside the helper: the caller's array of
// the given length, of elements the parameter points at.
Type boundArray(const Type& parameter, uint32_t length) {
	Type array = parameter;
	array.isPointer = false;
	array.addressSpace = AddressSpace::None;
	array.arrayLength = length;
	return array;
}

// The OpTypeFunction of a helper: its return type, the parameters it has, an int per offset, and a uint per Metal index.
Id Emitter::helperFunctionType(const HelperFunction& helper) {
	std::vector<Id> signature { helper.returnType };
	for (const Id parameter: helper.parameterTypes) {
		if (parameter != InvalidId) {
			signature.push_back(parameter);
		}
	}
	for (const bool offset: helper.offsetParameters) {
		if (offset) {
			signature.push_back(_types.scalar(ScalarKind::Int));
		}
	}
	if (!isExported(*helper.definition)) {
		signature.insert(signature.end(), helper.flagParameters.size(), _uintType);
	}

	// One OpTypeFunction per distinct signature: a duplicate fails validation.
	const auto slot = _functionTypes.emplace(signature, InvalidId);
	if (slot.second) {
		slot.first->second = _builder.emitDecl(spirv::OpTypeFunction, signature);
	}
	return slot.first->second;
}

// A "const thread T &" parameter, or the object of a const member function, is a copy unless another parameter
// can write a thread T, which may then be the same object (cristim/mslc#574). Only the declaration decides, so
// every caller and library agrees.
bool Emitter::isConstReferenceByPointer(const FunctionDecl& function, size_t index) {
	const auto inThread = [](const Type& type) {
		return type.addressSpace == AddressSpace::Thread || type.addressSpace == AddressSpace::None;
	};
	const auto idOf = [&](const Type& type) { return type.arrayLength ? arrayTypeOf(type) : declaredTypeOf(type); };
	const Parameter& parameter = function.parameters[index];
	if ((!parameter.isReference && parameter.name != "this") || !parameter.type.isConst || parameter.type.isPointer
		|| parameter.type.resource != ResourceKind::None || !inThread(parameter.type)) {
		return false;
	}
	for (const Parameter& other: function.parameters) {
		const bool pointer = other.type.isPointer && !other.type.isConst && other.type.addressSpace == AddressSpace::Thread;
		if (!pointer && !(other.isMutableReference() && inThread(other.type))) {
			continue;
		}
		Type written = other.type;
		written.isPointer = false;
		// A pointer may write the elements of an array.
		for (Type part = parameter.type;; part.dropOuterDimension()) {
			if (idOf(part) == idOf(written)) {
				return true;
			}
			if (!pointer || !part.arrayLength) {
				break;
			}
		}
	}
	return false;
}

// The type a "device T &" parameter's address points at: T as a buffer holds it.
Id Emitter::deviceReferentType(const Type& type) {
	Type pointer = type;
	pointer.isPointer = true;
	const Id element = bufferParamTypes(pointer).first;
	// A bool or bfloat in memory is its stored representation; neither value type has a buffer layout.
	return _types.hasStorageForm(element) ? _types.boolStorage(element) : element;
}

// The address a "device T &" parameter takes: the argument has to be a place in device memory of exactly T.
Id Emitter::deviceReferenceArgument(const Expression& argument, const Parameter& parameter,
	const std::string& callee, size_t position, Id preAddress) {
	const std::string what = "argument " + std::to_string(position) + " of the call to \"" + callee + "\"";
	// f(pick(p, i)): the place the returned reference names.
	if (preAddress == InvalidId && throughReferenceCall(argument)) {
		if (const Expression* bound = bindIndexOperatorPlace(argument, IndexPlace::Required)) {
			return deviceReferenceArgument(*bound, parameter, callee, position, InvalidId);
		}
	}
	if ((argument.kind != ExpressionKind::Identifier && argument.kind != ExpressionKind::Index
		&& argument.kind != ExpressionKind::Member) || !inDeviceSpace(argument) || isVectorComponent(argument)) {
		throw CompileError(what + " has to be a variable, an element or a member in device memory, which "
			"parameter \"" + parameter.name + "\" is a reference to");
	}
	rejectPlaceThroughConditional(argument, "binding a reference to");
	if (!parameter.type.isConst && (readOnlyRoot(storeRoot(argument)) || hasConstMember(argument))) {
		throw CompileError(what + " is const, and parameter \"" + parameter.name
			+ "\" is a reference that can change it");
	}
	if (const Expression& root = storeRoot(argument); !parameter.type.coherent) {
		const Binding* from = root.kind == ExpressionKind::Identifier ? findBinding(root)
			: pointerForm(root) ? pointerRoot(root) : nullptr;
		if (from && from->pointeeMsl.coherent) {
			throw CompileError(what + " is in coherent memory, and parameter \"" + parameter.name
				+ "\" is not coherent-qualified; only a cast drops coherent");
		}
	}
	// A packed vector and an unpacked one differ in size and alignment, and Apple binds neither to the other.
	if (const std::optional<Type> place = placeType(argument);
		place && !place->isPointer && place->namedType.empty() && place->isPacked != parameter.type.isPacked) {
		throw CompileError(what + " is not the type of parameter \"" + parameter.name + "\", "
			+ typeName(parameter.type) + "; a conversion would make a temporary");
	}
	Id address = preAddress;
	if (parameter.type.isAtomic) {
		// An atomic is only named through the atomic functions, so its address is the one they take for "&place".
		Expression addressOf;
		addressOf.kind = ExpressionKind::Unary;
		addressOf.unaryOperator = UnaryOperator::AddressOf;
		addressOf.line = argument.line;
		addressOf.left = cloneExpression(argument);
		ScalarKind held = ScalarKind::UInt;
		address = atomicAddress(addressOf, parameter.type.isConst ? "atomic_load_explicit" : callee, held);
		if (parameter.type.scalar != held) {
			throw CompileError(what + " is not the atomic type of parameter \"" + parameter.name + "\"");
		}
	} else if (address == InvalidId) {
		address = emitPlaceAddress(argument);
	}
	const auto storage = _types.storageClassOf(_builder.typeOf(address));
	Type pointer = parameter.type;
	pointer.isPointer = true;
	// A buffer bound by reference is the Block form of its struct, laid out like the element form.
	const Id referred = storage ? valueTypeAt(address) : InvalidId;
	const std::string* named = referred != InvalidId && !parameter.type.namedType.empty()
		? _types.structNameOf(referred, nullptr) : nullptr;
	if (!storage || *storage != spirv::StorageClass::PhysicalStorageBuffer
		|| (referred != bufferParamTypes(pointer).first && !(named && *named == parameter.type.namedType))) {
		throw CompileError(what + " is not the type of parameter \"" + parameter.name + "\", "
			+ typeName(parameter.type) + "; a conversion would make a temporary");
	}
	if (_types.isAllBytesStruct(referred) || _unalignedBools.count(address) > 0
		|| (_byteAddresses.count(address) > 0 && !_types.hasStorageForm(referred))) {
		throw CompileError(what + " is a packed or unaligned member; passing it as a device reference "
			"is not lowered yet");
	}
	// A buffer's own address has a pointer type without the parameter's decorations.
	const Id wanted = _types.pointer(spirv::StorageClass::PhysicalStorageBuffer, deviceReferentType(parameter.type));
	return _builder.typeOf(address) == wanted ? address : _builder.emitTyped(spirv::OpBitcast, wanted, { address });
}

// The variable of this function that an argument names whole, which is passed itself; otherwise InvalidId.
Id Emitter::wholeVariable(const Expression& argument, Id type) {
	const Binding* binding = argument.kind == ExpressionKind::Identifier ? findBinding(argument) : nullptr;
	if (!binding || !binding->isPointer || binding->isAddress || binding->isElement
		|| binding->storageClass != spirv::StorageClass::Function || valueTypeAt(binding->id) != type) {
		return InvalidId;
	}
	return binding->id;
}

// The id the function is called by in the scope being emitted, with its type
// declared and its body queued the first time. A function this unit only
// declares is one id for the whole module, so it is declared once.
Id Emitter::helperFunctionId(HelperFunction& helper) {
	const FunctionDecl& definition = *helper.definition;
	// "auto f(...)": emitted here, at its first call, to learn what it returns.
	const bool deduce = returnTypeOf(definition).isAuto;
	if (deduce && !definition.body) {
		throw CompileError("\"" + definition.name + "\" is declared auto with no body here, so there is no "
			"return to deduce its type from");
	}
	if (deduce && _deducing.count(&definition)) {
		throw CompileError("\"" + definition.name + "\" is called in its own body before its return type is "
			"deduced");
	}
	if (helper.type == InvalidId) {
		if (!deduce && !returnsVoid(definition)) {
			rejectAtomicStructCopy(returnTypeOf(definition), "the return type of \"" + definition.name + "\"");
		}
		helper.returnType = deduce || returnsVoid(definition) ? _voidType : declaredTypeOf(returnTypeOf(definition));
		for (size_t i = 0; i < definition.parameters.size(); ++i) {
			const Parameter& parameter = definition.parameters[i];
			if ((i < helper.threadgroupVariables.size() && helper.threadgroupVariables[i] != InvalidId)
				|| (i < helper.resourceStructs.size() && helper.resourceStructs[i])) {
				helper.parameterTypes.push_back(InvalidId);
				continue;
			}
			if (i < helper.argumentReferences.size() && helper.argumentReferences[i]) {
				helper.parameterTypes.push_back(helper.argumentReferences[i]->pointerType);
				continue;
			}
			if (resourceStructOf(parameter.type)) {
				throw CompileError("parameter \"" + parameter.name + "\" of \"" + definition.name + "\" is a struct of "
					"texture and sampler pointers, which a function takes only from a call that names one (it is "
					"emitted once per set of descriptors), so \"" + definition.name + "\" is not lowered here");
			}
			if (i < helper.atomicImages.size() && helper.atomicImages[i]) {
				helper.parameterTypes.push_back(_types.pointer(spirv::StorageClass::UniformConstant,
					resourcePointee(parameter.type, true)));
			} else if (parameter.type.resource != ResourceKind::None) {
				helper.parameterTypes.push_back(helperParameterType(parameter.type));
			} else if (parameter.isMemoryArrayReference()) {
				// A threadgroup one is the variable it was specialised on, and has no parameter.
				helper.parameterTypes.push_back(_types.pointer(spirv::StorageClass::PhysicalStorageBuffer,
					laidOutArrayType(parameter.type)));
			} else if (parameter.type.isPointer
				&& (parameter.type.addressSpace == AddressSpace::Device
					|| parameter.type.addressSpace == AddressSpace::Constant)) {
				// The parameter is a pointer to one element, so p[i] is a byte step
				// from the argument's element 0 or n. A bool or bfloat element is its stored form, as
				// the argument's pointer is (pointerValueOf maps them back).
				const Id element = bufferParamTypes(parameter.type).first;
				helper.parameterTypes.push_back(_types.pointer(spirv::StorageClass::PhysicalStorageBuffer,
					_types.hasStorageForm(element) ? _types.boolStorage(element) : element));
			} else if (parameter.isReference && parameter.type.addressSpace == AddressSpace::ObjectData) {
				// SPIR-V passes no pointer into the task payload to a function, so a helper takes a variable of its
				// own, which the caller fills and, for a reference that can write, copies back.
				helper.parameterTypes.push_back(_types.pointer(spirv::StorageClass::Function,
					declaredTypeOf(parameter.type)));
			} else if (parameter.isDeviceReference()) {
				helper.parameterTypes.push_back(_types.pointer(spirv::StorageClass::PhysicalStorageBuffer,
					deviceReferentType(parameter.type)));
			} else {
				helper.parameterTypes.push_back(parameter.type.isPointer
					? _types.pointer(spirv::StorageClass::Function, helper.arrayLengths[i]
						? arrayTypeOf(boundArray(parameter.type, helper.arrayLengths[i])) : declaredTypeOf(parameter.type))
					: parameter.isMutableReference()
					? _types.pointer(spirv::StorageClass::Function, declaredTypeOf(parameter.type))
					: (rejectAtomicStructCopy(parameter.type, "parameter \"" + parameter.name + "\" of \""
						+ definition.name + "\""), helperParameterType(parameter.type)));
				if (isConstReferenceByPointer(definition, i)) {
					helper.parameterTypes.back() = _types.pointer(spirv::StorageClass::Function, helper.parameterTypes.back());
				}
			}
		}
		for (size_t i = 0; definition.body && i < definition.parameters.size(); ++i) {
			if (definition.parameters[i].type.isTexture()
				&& _textureFlagNeeds.count(textureParameterKey(definition, i))) {
				helper.flagParameters.push_back(i);
			}
		}
		helper.type = helperFunctionType(helper);
	}

	const auto slot = helper.ids.emplace(helperScope(helper), InvalidId);
	if (slot.second) {
		slot.first->second = _builder.nextId();
		if (deduce) {
			const Id id = slot.first->second;
			deduceReturnType(helper);
			return id;
		}
		_helperQueue.push_back(&helper);
	}

	return slot.first->second;
}

// A helper with a body is emitted once per stage that reaches it, or once per entry point
// when it names a file-scope sampler or declares a constexpr one, which is that entry point's own variable, reads
// a texture parameter's flags from that entry point's push constants, or when the entry point has interpolant
// inputs, which the helper's methods name. One the unit
// only declares, and one a library exports, belong to no stage.
std::pair<Stage, const FunctionDecl*> Emitter::helperScope(const HelperFunction& helper) const {
	if (!helper.definition->body) {
		return { Stage::None, nullptr };
	}
	const bool interpolants = std::any_of(_stageInputs.begin(), _stageInputs.end(),
		[](const StageVariable& input) { return input.interpolantType != InvalidId; });
	return { _entryPoint->stage,
		interpolants || _samplerDependent.count(helper.definition) || !helper.flagParameters.empty() ? _entryPoint : nullptr };
}

// A default names file-scope entities only, so its identifiers (not a callee's) are looked up there: a local of the
// caller's with the same name must not be found.
static void bindToFileScope(Expression& expression) {
	if (expression.kind == ExpressionKind::Identifier) {
		expression.fileScope = true;
	}
	if (expression.left) {
		if (!(expression.kind == ExpressionKind::Call && expression.left->kind == ExpressionKind::Identifier)) {
			bindToFileScope(*expression.left);
		}
	}
	if (expression.right) {
		bindToFileScope(*expression.right);
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		bindToFileScope(*argument);
	}
	for (const InitializerElement& element: expression.elements) {
		bindToFileScope(*element.value);
	}
}

namespace {

struct CallerOrderGuard {
	std::optional<size_t>& slot;
	std::optional<size_t> saved;
	CallerOrderGuard(std::optional<size_t>& slot, size_t order) : slot(slot), saved(slot) { slot = order; }
	~CallerOrderGuard() { slot = saved; }
	CallerOrderGuard(const CallerOrderGuard&) = delete;
	CallerOrderGuard& operator=(const CallerOrderGuard&) = delete;
};

} // namespace

// An unevaluated sizeof inside a default argument may name parameters up to and including the parameter
// itself at the declaration that wrote the default, which may differ from the definition's names and are
// not in the caller's scope when the call supplies the default.
void Emitter::foldDefaultSizeof(Expression& expression, const Parameter& target, const FunctionDecl& definition,
	size_t parameterIndex) {
	if (expression.kind == ExpressionKind::Sizeof && expression.left) {
		struct ScopeGuard {
			std::map<std::string, Binding>& bindings;
			const FunctionDecl*& helper;
			std::map<std::string, Binding> savedBindings;
			const FunctionDecl* savedHelper;
			~ScopeGuard() {
				bindings = std::move(savedBindings);
				helper = savedHelper;
			}
		} guard{ _bindings, _helper, std::move(_bindings), _helper };
		_bindings.clear();
		FunctionDecl scopeDecl;
		scopeDecl.order = target.defaultOrder;
		if (target.defaultParameters) {
			for (const auto& [name, type]: *target.defaultParameters) {
				Parameter parameter;
				parameter.name = name;
				parameter.type = type;
				scopeDecl.parameters.push_back(std::move(parameter));
			}
		} else {
			for (size_t i = 0; i <= parameterIndex && i < definition.parameters.size(); ++i) {
				scopeDecl.parameters.push_back(definition.parameters[i]);
			}
		}
		_helper = &scopeDecl;
		for (const Parameter& parameter: scopeDecl.parameters) {
			if (parameter.name.empty()) {
				continue;
			}
			Binding bound;
			bound.pointeeMsl = parameter.type;
			_bindings[parameter.name] = std::move(bound);
		}
		const uint64_t bytes = measuredOperand(expression);
		expression.kind = ExpressionKind::IntLiteral;
		expression.intKind = ScalarKind::ULong;
		expression.isSizeof = true;
		expression.intValue = bytes;
		expression.left.reset();
		return;
	}
	if (expression.left) {
		foldDefaultSizeof(*expression.left, target, definition, parameterIndex);
	}
	if (expression.right) {
		foldDefaultSizeof(*expression.right, target, definition, parameterIndex);
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		foldDefaultSizeof(*argument, target, definition, parameterIndex);
	}
	for (const InitializerElement& element: expression.elements) {
		foldDefaultSizeof(*element.value, target, definition, parameterIndex);
	}
}

ExpressionPtr Emitter::takeDefaultArguments(const Expression& call, const FunctionDecl& definition, size_t objects,
	std::vector<Id>& prepared) {
	if (call.arguments.size() + objects >= definition.parameters.size()) {
		return nullptr;
	}
	// The call tree is shared by every emission of it, so the completed call is a copy of this emission's.
	ExpressionPtr completed = cloneExpression(call);
	while (completed->arguments.size() + objects < definition.parameters.size()) {
		const size_t parameterIndex = completed->arguments.size() + objects;
		const Parameter& missing = definition.parameters[parameterIndex];
		if (!missing.defaultValue) {
			throw CompileError("call to \"" + definition.name + "\" leaves out the parameter \"" + missing.name
				+ "\", whose default argument is not known here");
		}
		if (isRefusedDefault(missing.defaultValue->name)) {
			throw CompileError(missing.defaultValue->name.substr(2));
		}
		const CallerOrderGuard orderGuard(_callerOrderOverride, missing.defaultOrder);
		completed->arguments.push_back(cloneExpression(*missing.defaultValue));
		foldDefaultSizeof(*completed->arguments.back(), missing, definition, parameterIndex);
		bindToFileScope(*completed->arguments.back());
		if (!prepared.empty()) {
			prepared.push_back(emitExpression(*completed->arguments.back()));
		}
	}
	return completed;
}

// Arguments are evaluated left to right and converted to the parameter types.
// Resource arguments retain their caller's identity, including writes.
Id Emitter::emitHelperCall(const Expression& written, HelperFunction& generic, const Expression* receiver,
	const std::vector<Id>& chosenPrepared) {
	checkOperatorCallee(written, generic);
	const FunctionDecl& definition = *generic.definition;
	std::vector<Id> prepared = chosenPrepared;
	const ExpressionPtr completed = takeDefaultArguments(written, definition, receiver ? 1 : 0, prepared);
	const Expression& call = completed ? *completed : written;
	if (receiver && definition.parameters[0].type.addressSpace == AddressSpace::Threadgroup) {
		return emitThreadgroupMemberCall(call, definition, *receiver, prepared);
	}
	noteCall(definition);
	if (definition.returnsReference) {
		_referenceCalls.insert(&written);
	}
	// The scan before emission does not follow argument-dependent lookup or template instances, so a
	// caller it did not mark would share one body between entry points and call the first one's sampler. With
	// one entry point there is no other to share it with.
	if (_helper && _entryPoints.size() > 1 && _samplerDependent.count(&definition)
		&& !_samplerDependent.count(_helper)) {
		throw CompileError("\"" + _helper->name + "\" reaches \"" + definition.name + "\", which names a "
			"file-scope sampler or declares a constexpr one, only through argument-dependent lookup or a template instance; pass the sampler "
			"as a parameter or call it by a qualified name");
	}
	std::vector<Id> arrays(definition.parameters.size(), InvalidId);
	std::vector<Id> offsets;
	std::vector<std::pair<Id, Id>> copyOuts;
	HelperFunction& helper = pointerSpecialisation(call, generic, receiver ? 1 : 0, arrays, offsets, copyOuts);

	std::vector<uint32_t> operands { helperFunctionId(helper) };
	std::vector<std::optional<StdlibOperand>> argumentOperands(call.arguments.size());
	const auto stdlibArgumentOperand = [&](Id type) -> std::optional<StdlibOperand> {
		const uint32_t width = _types.vectorWidth(type);
		if (const auto scalar = _types.scalarKindOf(width > 1 ? _types.componentOf(type) : type)) {
			return StdlibOperand{*scalar, width};
		}
		return std::nullopt;
	};
	const size_t first = receiver ? 1 : 0;
	std::vector<Id> textureIndices(definition.parameters.size(), InvalidId);
	rejectAliasedReferenceArguments(call, definition, first, receiver);
	const bool isAssignOp = isAssignmentOperatorCall(written);
	std::vector<size_t> memberAddresses;
	std::map<uint32_t, ReadPlace> late; // operands to load again right before the call
	std::vector<Referred> copied; // operands that stay as a returned reference was copied
	const auto evaluateArgument = [&](size_t i) -> std::optional<Id> {
		const Parameter& parameter = definition.parameters[first + i];
		std::optional<CallerOrderGuard> orderGuard;
		if (i >= written.arguments.size()) {
			orderGuard.emplace(_callerOrderOverride, parameter.defaultOrder);
		}
		if (first + i < helper.resourceStructs.size() && helper.resourceStructs[first + i]) {
			return std::nullopt;
		}
		if (first + i < helper.argumentReferences.size() && helper.argumentReferences[first + i]) {
			return helper.parameterTypes[first + i] != InvalidId
				? std::optional<Id>(arrays[first + i]) : std::nullopt;
		}
		if (parameter.type.resource != ResourceKind::None) {
			Binding named;
			const Id variable = resourceArgument(*call.arguments[i], parameter, definition.name, named);
			const bool atomicCopy = first + i < helper.atomicImages.size() && helper.atomicImages[first + i];
			// An imported helper's signature is fixed, so it is given an image of no other format.
			if (!parameter.type.arrayLength && named.atomicImage != atomicCopy) {
				throw CompileError("the argument for parameter \"" + parameter.name + "\" of \"" + definition.name
					+ "\" is a texture an atomic is run on, whose image has a format that parameter's has not");
			}
			if (!parameter.type.arrayLength && parameter.type.isTexture() && !named.atomicImage
				&& needsAtomicImage(imageFormatKey(definition, first + i))) {
				if (named.formatKey.empty()) {
					throw CompileError("\"" + definition.name + "\" runs an atomic on parameter \"" + parameter.name
						+ "\", and a texture reached through an argument buffer, an array element or an exported "
						"helper's parameter cannot have the format that needs");
				}
				noteAtomicImageNeed(named.formatKey);
			}
			if (std::count(helper.flagParameters.begin(), helper.flagParameters.end(), first + i)) {
				const bool testsNull = _textureFlagNeeds.at(textureParameterKey(definition, first + i));
				noteTextureFlagNeed(named, testsNull);
				if (!isExported(definition)) {
					textureIndices[first + i] = textureIndexArgument(named, testsNull);
				}
			}
			return variable;
		}
		if (isThreadMemberAddress(parameter, *call.arguments[i])) {
			memberAddresses.push_back(i);
			return InvalidId;  // A placeholder, replaced below.
		}
		if (parameter.type.isPointer) {
			return helper.parameterTypes[first + i] != InvalidId
				? std::optional<Id>(arrays[first + i]) : std::nullopt;
		}
		if (parameter.isMemoryArrayReference()) {
			return helper.parameterTypes[first + i] != InvalidId
				? std::optional<Id>(deviceArrayArgument(*call.arguments[i], parameter, definition.name, i + 1))
				: std::nullopt;
		}
		if (parameter.isReference && parameter.type.addressSpace == AddressSpace::Constant) {
			const Id value = constantReferenceArgument(*call.arguments[i], parameter, definition.name, i + 1,
				prepared.empty() ? InvalidId : prepared[i]);
			if (parameter.type.enumName.empty()) {
				argumentOperands[i] = stdlibArgumentOperand(_builder.typeOf(value));
			}
			return convertImplicit(value, helper.parameterTypes[first + i]);
		}
		if (parameter.isDeviceReference()) {
			const Id address = deviceReferenceArgument(*call.arguments[i], parameter, definition.name, i + 1);
			if (parameter.type.enumName.empty()) {
				argumentOperands[i] = stdlibArgumentOperand(valueTypeAt(address));
			}
			return address;
		}
		if (parameter.isReference && parameter.type.addressSpace == AddressSpace::ObjectData) {
			Id address = InvalidId;
			if (parameter.type.isConst) {
				// Nothing to copy back, and a mesh function may not write its payload.
				const Id type = declaredTypeOf(parameter.type);
				const Id place = emitPlaceAddress(*call.arguments[i]);
				address = _builder.emitDeclTyped(spirv::OpVariable, _types.pointer(spirv::StorageClass::Function, type),
					{ static_cast<uint32_t>(spirv::StorageClass::Function) });
				_builder.emit(spirv::OpStore, { address, loadFrom(place, valueTypeAt(place)) });
			} else {
				address = referenceArgument(*call.arguments[i], parameter, definition.name, i + 1, copyOuts);
			}
			if (parameter.type.enumName.empty()) {
				argumentOperands[i] = stdlibArgumentOperand(valueTypeAt(address));
			}
			return address;
		}
		if (parameter.isMutableReference()) {
			const Id ref = referenceArgument(*call.arguments[i], parameter, definition.name, i + 1, copyOuts);
			// An enum-typed parameter is an exact match for an enum argument, which beats the
			// int promotion a library signature would need; leaving no operand reads as no
			// match, same as any other type the library's signatures do not model.
			if (parameter.type.enumName.empty()) {
				argumentOperands[i] = stdlibArgumentOperand(valueTypeAt(ref));
			}
			return ref;
		}
		requireEnumValue(parameter.type.enumName, *call.arguments[i],
			"argument " + std::to_string(i + 1) + " of the call to \"" + definition.name + "\"");
		const bool named = parameter.isReference && parameter.type.isConst;
		const bool byPointer = isConstReferenceByPointer(definition, first + i);
		const Id valueType = byPointer ? declaredTypeOf(parameter.type) : helper.parameterTypes[first + i];
		if (const Id variable = byPointer ? wholeVariable(*call.arguments[i], valueType) : InvalidId;
			variable != InvalidId) {
			argumentOperands[i] = stdlibArgumentOperand(valueType);
			return variable;
		}
		// Overload resolution reads an array for a parameter by value only: a reference sees what the other arguments did.
		const bool evaluated = !prepared.empty() && prepared[i] != InvalidId
			&& !(parameter.isReference && parameter.type.isStdArray);
		const Id value = evaluated ? prepared[i]
			: named ? emitNamed(*call.arguments[i]) : emitExpression(*call.arguments[i]);
		// A reference binds the object, and C++ makes no copy for it.
		if (!parameter.isReference) {
			refuseUnrunCopy(*call.arguments[i], parameter.type, value, "passing argument " + std::to_string(i + 1)
				+ " of \"" + definition.name + "\" by value");
		}
		if (parameter.type.enumName.empty()) {
			argumentOperands[i] = stdlibArgumentOperand(_builder.typeOf(value));
		}
		if (named) {
			rejectUnreadablePlace(*call.arguments[i], value, call, definition.name);
		}
		try {
			// Braces forbid a narrowing conversion of a scalar argument.
			const Id converted = written.listInit && i < written.arguments.size() && parameter.type.namedType.empty()
					&& parameter.type.enumName.empty() && parameter.type.isScalar()
				? convertListScalar(value, parameter.type, *call.arguments[i])
				: convertImplicit(value, valueType);
			if (const auto place = _readPlaces.find(value); named && place != _readPlaces.end()) {
				late[converted] = place->second;
			}
			// A conversion makes a temporary in C++ too.
			if (const auto copy = _referenceCopies.find(value);
				named && converted == value && copy != _referenceCopies.end()) {
				copied.push_back(copy->second);
			}
			return converted;
		} catch (const CompileError& error) {
			throw CompileError("argument " + std::to_string(i + 1) + " of the call to \""
				+ definition.name + "\" cannot be converted to the parameter type "
				+ typeName(definition.parameters[first + i].type) + ": " + error.what());
		}
	};
	if (first && !validMemberReceiver(definition, *receiver)) {
		const AddressSpace space = definition.parameters[0].type.addressSpace;
		throw CompileError(space == AddressSpace::Constant
			? "the member function \"" + definition.name + "\" is marked constant, and the object is not in the constant address space"
			: space != AddressSpace::Thread
			? "the member function \"" + definition.name + "\" is marked " + addressSpaceName(space)
				+ ", and the object is not in that address space"
			: "the member function \"" + definition.name + "\" is called on an object in device, constant or threadgroup memory, "
				"which Apple rejects (mark it for that address space, or copy the object to a local first)");
	}
	// C++17 sequences the RHS of = and op= before the LHS (receiver or first parameter), for every receiver kind.
	std::optional<Id> assignRhs;
	if (isAssignOp && first == 1 && call.arguments.size() == 1) {
		assignRhs = evaluateArgument(0);
	}
	if (first) {
		if (definition.parameters[0].isDeviceReference()) {
			// "this" is the address of the object in device memory.
			const Expression* place = receiver;
			while (place->kind == ExpressionKind::Comma) {
				if (_pendingObject == InvalidId) {
					emitExpression(*place->left);
				}
				place = place->right.get();
			}
			const Id preAddress = std::exchange(_pendingAddress, InvalidId);
			_pendingObject = InvalidId;
			operands.push_back(deviceReferenceArgument(*place, definition.parameters[0], definition.name, 0,
				preAddress));
		} else if (definition.parameters[0].isMutableReference()) {
			// A non-const member function writes the object it is called on, so "this" is a reference
			// parameter: the receiver goes the way a non-const reference argument does (the variable's own
			// pointer, or a temporary copied back after the call).
			const auto pure = [](const auto& self, const Expression& e) -> bool {
				switch (e.kind) {
					case ExpressionKind::Identifier: case ExpressionKind::IntLiteral: case ExpressionKind::BoolLiteral:
					case ExpressionKind::FloatLiteral: return true;
					case ExpressionKind::Member: return self(self, *e.left);
					case ExpressionKind::Index:
						return self(self, *e.left) && std::all_of(e.arguments.begin(), e.arguments.end(),
							[&](const ExpressionPtr& a) { return self(self, *a); });
					case ExpressionKind::Binary: return self(self, *e.left) && self(self, *e.right);
					case ExpressionKind::Unary:
						return (e.unaryOperator == UnaryOperator::Negate || e.unaryOperator == UnaryOperator::Plus
							|| e.unaryOperator == UnaryOperator::Not || e.unaryOperator == UnaryOperator::BitNot)
							&& self(self, *e.left);
					default: return false;
				}
			};
			// A call that returns a struct by value is a prvalue, which a non-const member function may be called
			// on: it works on a temporary that nothing reads again. One that returns a reference names the object
			// it refers to, which is not lowered (the call returns a copy of it).
			// o[0] = x through a user operator=, which did not evaluate its receiver to find the struct: the
			// object is what the overloaded operator[] refers to.
			if (const Expression* referred = _pendingObject == InvalidId && _pendingAddress == InvalidId
					? bindIndexOperatorPlace(*receiver, IndexPlace::Lowerable) : nullptr) {
				receiver = referred;
			}
			if (receiverIsStructCall(*receiver)) {
				std::optional<bool> constReceiver;
				classifyReceiver(*receiver, constReceiver);
				if (constReceiver && *constReceiver) {
					throw CompileError("the member function \"" + definition.name
						+ "\" is not const, and the object it is called on is const");
				}
				const Id object = _pendingObject != InvalidId ? _pendingObject : emitExpression(*receiver);
				_pendingObject = InvalidId;
				_pendingAddress = InvalidId;
				const Expression* tail = receiver;
				while (tail->kind == ExpressionKind::Comma) {
					tail = tail->right.get();
				}
				const Expression* node = operatorCall(*tail) ? operatorCall(*tail) : tail;
				if (_referenceCalls.count(node)) {
					throw CompileError("the member function \"" + definition.name + "\" is not const, and the object it "
						"is called on is the result of a call that returns a reference, which is not lowered (the call "
						"returns a copy); name the object with a variable first");
				}
				const Id type = declaredTypeOf(definition.parameters[0].type);
				const Id temporary = _builder.emitDeclTyped(spirv::OpVariable,
					_types.pointer(spirv::StorageClass::Function, type),
					{ static_cast<uint32_t>(spirv::StorageClass::Function) });
				_builder.emit(spirv::OpStore, { temporary, convertImplicit(object, type) });
				operands.push_back(temporary);
			} else {
				const Expression* place = receiver;
				while (place->kind == ExpressionKind::Comma) {
					if (_pendingObject == InvalidId) {
						emitExpression(*place->left);
					}
					place = place->right.get();
				}
				if (place->kind == ExpressionKind::Conditional) {
					throw CompileError("calling non-const member function \"" + definition.name
						+ "\" on a conditional expression is not lowered yet");
				}
				if ((place->kind != ExpressionKind::Identifier && place->kind != ExpressionKind::Index
						&& place->kind != ExpressionKind::Member) || bindsTemporary(*place)) {
					throw CompileError("the member function \"" + definition.name + "\" is not const, and the object it is "
						"called on is a temporary, which cannot bind its \"this\" as a reference");
				}
				// When findHelper already loaded the receiver to find its struct, naming it again as a place
				// would run a side-effecting index twice.
				const Id preAddress = std::exchange(_pendingAddress, InvalidId);
				if (_pendingObject != InvalidId && preAddress == InvalidId && !pure(pure, *place)) {
					throw CompileError("the object \"" + definition.name + "\" writes is named by an expression with a "
						"side effect, which is not lowered; name it with a variable first");
				}
				_pendingObject = InvalidId;
				operands.push_back(referenceArgument(*place, definition.parameters[0], definition.name, 0, copyOuts,
					preAddress));
			}
		} else {
			Id object = std::exchange(_pendingObject, InvalidId);
			const Id preAddress = std::exchange(_pendingAddress, InvalidId);
			const bool byPointer = isConstReferenceByPointer(definition, 0);
			const Id valueType = byPointer ? declaredTypeOf(definition.parameters[0].type) : helper.parameterTypes[0];
			if (const Id variable = byPointer ? wholeVariable(*receiver, valueType) : InvalidId; variable != InvalidId) {
				operands.push_back(variable);
			} else {
				if (object == InvalidId && preAddress == InvalidId) {
					object = emitNamed(*receiver);
				}
				if (preAddress == InvalidId) {
					rejectUnreadablePlace(*receiver, object, call, definition.name);
				}
				std::optional<ReadPlace> place;
				if (preAddress != InvalidId) {
					place = ReadPlace { valueTypeAt(preAddress), preAddress, InvalidId, {} };
					if (object == InvalidId) {
						object = loadPlace(*place);
					}
				} else if (const auto found = _readPlaces.find(object); found != _readPlaces.end()) {
					place = found->second;
				}
				if (const auto copy = _referenceCopies.find(object); !place && copy != _referenceCopies.end()) {
					copied.push_back(copy->second);
				}
				operands.push_back(convertImplicit(object, valueType));
				if (place) {
					late[operands.back()] = *place;
				}
			}
		}
	}
	if (isAssignOp && first == 1 && call.arguments.size() == 1) {
		if (assignRhs) {
			operands.push_back(*assignRhs);
		}
	} else if (isAssignOp && first == 0 && call.arguments.size() == 2) {
		const std::optional<Id> rhs = evaluateArgument(1);
		if (const std::optional<Id> lhs = evaluateArgument(0)) {
			operands.push_back(*lhs);
		}
		if (rhs) {
			operands.push_back(*rhs);
		}
	} else {
		for (size_t i = 0; i < call.arguments.size(); ++i) {
			if (const std::optional<Id> arg = evaluateArgument(i)) {
				operands.push_back(*arg);
			}
		}
	}

	// &s.m is a temporary: copied in only now, after the arguments that may write s.
	auto deferred = memberAddresses.begin();
	for (uint32_t& operand: operands) {
		if (operand == InvalidId) {
			const size_t i = *deferred++;
			operand = referenceArgument(*call.arguments[i]->left, definition.parameters[first + i], definition.name,
				i + 1, copyOuts);
		}
	}

	// The standard library's overloads compete with this function where its names are
	// visible beside it. Where its parameters are one of theirs, Apple never calls it
	// alone (ambiguous, or another library overload wins); where the arguments are exactly
	// one of theirs, that one wins or ties.
	std::set<std::string> stdlibBeside = call.left->stdlibBeside;
	if (!receiver && definition.name.compare(0, stdlibPrefix.size(), stdlibPrefix) == 0 && !isMemberName(definition.name)) {
		stdlibBeside.insert(definition.name.substr(stdlibPrefix.size()));
	}
	if (!stdlibBeside.empty()) {
		std::vector<std::optional<StdlibOperand>> parameterOperands;
		for (const Parameter& parameter: definition.parameters) {
			parameterOperands.push_back(stdlibOperand(parameter));
		}
		for (const std::string& stdlibName: stdlibBeside) {
			if (isStdlibSignature(stdlibName, parameterOperands) || isStdlibSignature(stdlibName, argumentOperands)) {
				throw CompileError("the call to \"" + definition.name + "\" also matches the standard library's \""
					+ stdlibName + "\", which is visible beside it; Apple resolves the two by overload, which mslc "
					"does not model");
			}
		}
	}

	for (const auto& [place, temporary]: copyOuts) {
		_builder.emit(spirv::OpStore, { temporary, loadFrom(place, valueTypeAt(place)) });
	}
	// With one operand there is no other argument that could have written it.
	for (size_t i = 1; operands.size() > 2 && i < operands.size(); ++i) {
		if (const auto place = late.find(operands[i]); place != late.end()) {
			operands[i] = convertImplicit(loadPlace(place->second), _builder.typeOf(operands[i]));
		}
	}
	// What is not a whole variable goes to such a parameter in a temporary, which takes its value last.
	for (size_t i = 0, slot = 1; i < helper.parameterTypes.size(); ++i) {
		if (helper.parameterTypes[i] == InvalidId) {
			continue;
		}
		Id& operand = operands[slot++];
		if (isConstReferenceByPointer(definition, i) && _builder.typeOf(operand) != helper.parameterTypes[i]) {
			const Id temporary = _builder.emitDeclTyped(spirv::OpVariable, helper.parameterTypes[i],
				{ static_cast<uint32_t>(spirv::StorageClass::Function) });
			_builder.emit(spirv::OpStore, { temporary, operand });
			operand = temporary;
		}
	}
	for (const Id offset: offsets) {
		if (offset != InvalidId) {
			operands.push_back(offset);
		}
	}
	// The Metal indices go after the offsets, in parameter order.
	for (const Id index: textureIndices) {
		if (index != InvalidId) {
			operands.push_back(index);
		}
	}
	const Id result = _builder.emitTyped(spirv::OpFunctionCall, helper.returnType, operands);
	// Here, since an auto result is deduced only once the callee has been emitted.
	written.calledType = returnTypeOf(definition);
	for (const auto& [place, temporary]: copyOuts) {
		const Id type = valueTypeAt(place);
		_builder.emit(spirv::OpStore, { place, loadFrom(temporary, type) });
	}
	for (const Referred& referred: copied) {
		_referenceChecks.push_back({ result, referred,
			"the call to \"" + definition.name + "\" on line " + std::to_string(written.line) });
	}
	if (definition.returnsReference) {
		Referred referred;
		for (size_t i = 0; i < definition.parameters.size(); ++i) {
			const Parameter& parameter = definition.parameters[i];
			if (i < first || parameter.isReference || parameter.type.isPointer) {
				referredRoots(i < first ? *receiver : *call.arguments[i - first], referred);
			}
		}
		referred.calls.push_back(result);
		_referenceRoots[&written] = std::move(referred);
	}
	return result;
}

bool Emitter::isBufferPointerMember(const Expression& expression) {
	const Type* type = pointerMemberType(expression);
	return type && type->resource == ResourceKind::None
		&& (type->addressSpace == AddressSpace::Device || type->addressSpace == AddressSpace::Constant);
}

// Whether an expression is a device or constant pointer into a buffer that
// bufferPointerArgument lowers: a buffer, a pointer parameter or local, &b[i], a
// step p + n or p - n, or a conditional of two of those.
bool Emitter::pointerForm(const Expression& expression) {
	if (expression.kind == ExpressionKind::Member) {
		return isBufferPointerMember(expression);
	}
	if (const Expression& bare = withoutReference(expression); &bare != &expression) {
		return pointerForm(bare);  // &r of an atomic reference is what r holds.
	}
	if (expression.kind == ExpressionKind::Identifier) {
		if (expression.fileScope) {
			return false;
		}
		const auto binding = _bindings.find(expression.name);
		return binding != _bindings.end()
			&& (binding->second.elementPointer
				|| (binding->second.isPointer && binding->second.isBuffer
					&& binding->second.bufferPointeeType != InvalidId));
	}
	if (expression.kind == ExpressionKind::Construct && expression.isPointerCast) {
		// A cast to an atomic pointer is only an atomic function's argument.
		return expression.arguments.size() == 1 && !expression.constructType->isAtomic;
	}
	if (expression.kind == ExpressionKind::Unary
		&& expression.unaryOperator == UnaryOperator::AddressOf) {
		return isBufferElement(*expression.left) || placeAddressRoot(expression);
	}
	if (expression.kind == ExpressionKind::Unary && isStep(expression.unaryOperator)) {
		// p++, ++p, p-- and --p on a pointer local: the value is the pointer before or after the step.
		const Expression& operand = *expression.left;
		if (operand.kind != ExpressionKind::Identifier || operand.fileScope) {
			return false;
		}
		const auto binding = _bindings.find(operand.name);
		return binding != _bindings.end() && binding->second.pointerVariable;
	}
	if (expression.kind == ExpressionKind::Binary
		&& (expression.binaryOperator == BinaryOperator::Add
			|| expression.binaryOperator == BinaryOperator::Subtract)) {
		const bool left = pointerForm(decayed(*expression.left));
		const bool right = pointerForm(decayed(*expression.right));
		return (left && !right) || (expression.binaryOperator == BinaryOperator::Add && right && !left);
	}
	if (expression.kind == ExpressionKind::Conditional) {
		// c ? p : nullptr is p's pointer type.
		const Expression& yes = *expression.arguments[0];
		const Expression& no = *expression.arguments[1];
		return pointerForm(yes) ? pointerForm(no) || isNullPointerConstant(no)
			: isNullPointerConstant(yes) && pointerForm(no);
	}
	return false;
}

bool Emitter::isNullPointerConstant(const Expression& expression) {
	// A character literal is no null pointer constant, and neither is a named constant that happens to be 0.
	return isNullptr(expression) || (expression.kind == ExpressionKind::IntLiteral && expression.isWritten
		&& expression.intValue == 0 && promotedKind(expression.intKind) == expression.intKind);
}

bool Emitter::isBoolConversion(const Expression& expression) {
	if (expression.kind != ExpressionKind::Construct || !expression.constructType || expression.arguments.size() != 1) {
		return false;
	}
	const Type& type = *expression.constructType;
	return type.scalar == ScalarKind::Bool && type.vectorWidth <= 1 && !type.isMatrix() && !type.isPointer
		&& !type.arrayLength && type.namedType.empty();
}

Id Emitter::pointerAddress(const Expression& pointer, const Binding& root, const std::string& what) {
	Parameter parameter;
	parameter.type = root.pointeeMsl;
	parameter.type.isPointer = true;
	parameter.type.isConst = true;
	parameter.type.coherent = true;  // a coherent pointer compares with a plain one
	const Id value = bufferPointerArgument(pointer, parameter, what);
	return _builder.emitTyped(spirv::OpConvertPtrToU, _types.scalar(ScalarKind::ULong), { value });
}

// Address 0 as a pointer to the storage form of what a pointer of this type points at.
Id Emitter::nullPointer(const Type& type) {
	const Id pointee = bufferParamTypes(type).first;
	const Id storage = _types.hasStorageForm(pointee) ? _types.boolStorage(pointee) : pointee;
	return _builder.emitTyped(spirv::OpConvertUToPtr,
		_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, storage), { constantU64(0) });
}

// Anything that is none of these is left to the caller, which lowers it as a value or refuses it.
std::optional<Id> Emitter::emitPointerTruth(const Expression& expression) {
	if (isNullptr(expression)) {
		return _builder.emitDeclTyped(spirv::OpConstantFalse, _boolType, { });
	}
	// Only p + n and p - n are pointers among binary expressions, and an overloaded operator is a call.
	if (expression.kind == ExpressionKind::Binary && expression.binaryOperator != BinaryOperator::Add
		&& expression.binaryOperator != BinaryOperator::Subtract) {
		return std::nullopt;
	}
	if ((expression.kind == ExpressionKind::Binary || expression.kind == ExpressionKind::Unary)
		&& operatorCall(expression)) {
		return std::nullopt;
	}
	if (ExpressionPtr truth = arrayPointerTruth(expression)) {
		_loweredPointerExpressions.push_back(std::move(truth));
		return emitExpression(*_loweredPointerExpressions.back());
	}
	// A reference to an atomic is held as a pointer and is not one in the source.
	if (expression.kind == ExpressionKind::Identifier) {
		if (const Binding* named = findBinding(expression); named && named->atomicReference) {
			return std::nullopt;
		}
	}
	if (pointerForm(expression)) {
		const Id address = pointerAddress(expression, *pointerRoot(expression), "a pointer used as a condition");
		return _builder.emitTyped(spirv::OpINotEqual, _boolType, { address, constantU64(0) });
	}
	// An array of more than one dimension, a member or a file-scope one: it decays to an address that is not null.
	// An element of a buffer pointer is left alone: its binding does not say whether it is a row.
	if ((expression.kind == ExpressionKind::Identifier || expression.kind == ExpressionKind::Member
			|| (expression.kind == ExpressionKind::Index && !pointerForm(*expression.left)))
		&& !hasSideEffects(expression)) {
		if (const std::optional<Type> array = arrayExpressionType(expression); array && array->arrayLength
			&& !array->isPointer && !array->isStdArray && array->resource == ResourceKind::None) {
			return _builder.emitDeclTyped(spirv::OpConstantTrue, _boolType, { });
		}
	}
	return std::nullopt;
}

// A member array in device or constant memory, such as s.v or p->v, where a pointer is taken: &s.v[0].
// Kept like the other rewritten nodes. Anything else is the expression itself.
const Expression& Emitter::decayed(const Expression& expression) {
	if (expression.kind != ExpressionKind::Member || isComputedValue(expression) || isVectorComponent(expression)
		|| (!inDeviceSpace(expression) && !inConstantSpace(expression))) {
		return expression;
	}
	const std::optional<Type> type = placeType(expression);
	if (!type || !type->arrayLength || type->isStdArray || type->isPointer || !type->innerArrayLengths.empty()) {
		return expression;
	}
	const auto known = _decayed.find(&expression);
	if (known != _decayed.end()) {
		return *known->second;
	}
	auto zero = std::make_unique<Expression>();
	zero->kind = ExpressionKind::IntLiteral;
	zero->line = expression.line;
	auto element = std::make_unique<Expression>();
	element->kind = ExpressionKind::Index;
	element->line = expression.line;
	element->left = cloneExpression(expression);
	element->arguments.push_back(std::move(zero));
	_pointerTemps.emplace_back();
	Expression& address = _pointerTemps.back();
	address.kind = ExpressionKind::Unary;
	address.unaryOperator = UnaryOperator::AddressOf;
	address.line = expression.line;
	address.left = std::move(element);
	_decayed[&expression] = &address;
	return address;
}

// b[i] of a buffer or a pointer named b (or a device/constant pointer member).
bool Emitter::isBufferElement(const Expression& element) {
	return element.kind == ExpressionKind::Index && !element.isDereference
		&& (element.left->kind == ExpressionKind::Identifier || isBufferPointerMember(*element.left)
			|| (element.left->kind == ExpressionKind::Construct && element.left->isPointerCast))
		&& element.arguments.size() == 1
		&& pointerForm(*element.left);
}

const Binding* Emitter::placeAddressRoot(const Expression& addressOf) {
	const Expression& place = *addressOf.left;
	if ((place.kind != ExpressionKind::Identifier && place.kind != ExpressionKind::Member
			&& place.kind != ExpressionKind::Index) || isBufferElement(place) || isComputedValue(place)
		|| isVectorComponent(place)) {
		return nullptr;
	}
	const Expression& root = storeRoot(place);
	if (root.kind == ExpressionKind::Construct && root.isPointerCast && root.constructType->isAtomic) {
		return nullptr;
	}
	if (root.kind == ExpressionKind::Identifier) {
		const auto binding = root.fileScope ? _bindings.end() : _bindings.find(root.name);
		if (binding == _bindings.end()
			|| binding->second.storageClass != spirv::StorageClass::PhysicalStorageBuffer) {
			return nullptr;
		}
		if (binding->second.allBytesStruct
			|| (_byteAddresses.count(binding->second.id) > 0 && !_types.hasStorageForm(valueTypeAt(binding->second.id)))) {
			return nullptr;
		}
		// A name of its own has to be a reference; a buffer or pointer is a pointer already.
		if (place.kind == ExpressionKind::Identifier && (binding->second.elementPointer || binding->second.isBuffer
				|| (!binding->second.isAddress && binding->second.bufferPointeeType == InvalidId))) {
			return nullptr;
		}
	}
	const bool device = inDeviceSpace(place);
	if (!device && !inConstantSpace(place)) {
		return nullptr;
	}
	std::optional<Type> type = placeType(place);
	// An element of a buffer pointer's element, as in s.p[i].m, has the type the pointer names.
	if (!type || type->isPointer || type->arrayLength || type->isAtomic || type->isMatrix()
		|| type->resource != ResourceKind::None || hasPackedMember(place)
		|| (type->namedType.empty() ? type->scalar == ScalarKind::Bool : !_unit.findStruct(type->namedType))) {
		return nullptr;
	}
	Binding bound;
	bound.pointeeType = bufferParamTypes(*type).first;
	bound.isPointer = true;
	bound.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
	bound.structType = type->namedType.empty() ? nullptr : _unit.findStruct(type->namedType);
	bound.elementPointer = true;
	bound.readOnly = !device || type->isConst || readOnlyRoot(root) || hasConstMember(place);
	bound.pointeeMsl = *type;
	bound.pointeeMsl.isConst = false;
	bound.pointeeMsl.addressSpace = device ? AddressSpace::Device : AddressSpace::Constant;
	return &(_castRoots[&addressOf] = std::move(bound));
}

// The buffer or pointer binding a pointer expression starts from.
const Binding* Emitter::pointerRoot(const Expression& expression) {
	if (const Expression& bare = withoutReference(expression); &bare != &expression) {
		return pointerRoot(bare);
	}
	switch (expression.kind) {
		case ExpressionKind::Identifier: {
			const auto binding = _bindings.find(expression.name);
			return binding == _bindings.end() ? nullptr : &binding->second;
		}
		case ExpressionKind::Unary:
			return isStep(expression.unaryOperator) ? pointerRoot(*expression.left)
				: isBufferElement(*expression.left) ? pointerRoot(*expression.left->left)
				: placeAddressRoot(expression);
		case ExpressionKind::Conditional:
			return pointerRoot(*expression.arguments[pointerForm(*expression.arguments[0]) ? 0 : 1]);
		case ExpressionKind::Construct:
			return expression.isPointerCast ? castRoot(expression) : nullptr;
		case ExpressionKind::Member: {
			const auto known = _castRoots.find(&expression);
			if (known != _castRoots.end()) {
				return &known->second;
			}
			return !isBufferPointerMember(expression) ? nullptr
				: &_castRoots.emplace(&expression, pointeeBinding(*pointerMemberType(expression))).first->second;
		}
		case ExpressionKind::Binary:
			return pointerRoot(decayed(pointerForm(decayed(*expression.left)) ? *expression.left : *expression.right));
		default:
			return nullptr;
	}
}

// The pointee a C-style pointer cast names, bound as a helper's pointer parameter of that type is.
// Casting const away is C++'s to allow, so the target's own const decides whether it can write.
const Binding* Emitter::castRoot(const Expression& cast) {
	const auto known = _castRoots.find(&cast);
	if (known != _castRoots.end()) {
		return &known->second;
	}
	const Type& target = *cast.constructType;
	requireNoMemFlags(target, "the pointee of a pointer cast");
	if (target.isAtomic || ((target.scalar == ScalarKind::Bool || target.scalar == ScalarKind::BFloat)
			&& target.namedType.empty())
		|| (!target.namedType.empty() && !_unit.findStruct(target.namedType))
		|| target.isMatrix()) {
		throw CompileError("a cast to " + typeName(target) + " is not lowered: its pointee is an atomic, "
			"a bool, a bfloat, a matrix or not a struct, scalar or vector");
	}
	return &_castRoots.emplace(&cast, pointeeBinding(target)).first->second;
}

Binding Emitter::pointeeBinding(const Type& target) {
	if (!target.namedType.empty() && !_unit.findStruct(target.namedType)) {
		throw CompileError("a pointer to \"" + target.namedType + "\", which is not a complete struct, "
			"cannot be used");
	}
	Binding bound;
	bound.pointeeType = bufferParamTypes(target).first;
	bound.isPointer = true;
	bound.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
	bound.structType = target.namedType.empty() ? nullptr : _unit.findStruct(target.namedType);
	bound.elementPointer = true;
	bound.readOnly = target.isConst || target.addressSpace == AddressSpace::Constant;
	bound.pointeeMsl = target;
	bound.pointeeMsl.isPointer = false;
	bound.pointeeMsl.isConst = false;
	return bound;
}

// The address a C-style cast to a device or constant pointer holds, as a pointer to the target's
// storage form. A pointer operand keeps its address (Apple refuses a change of address space), an
// integer operand is the address itself.
Id Emitter::pointerCastValue(const Expression& cast) {
	const Binding& to = *castRoot(cast);
	const Type& target = *cast.constructType;
	const Expression& operand = *cast.arguments[0];
	const bool packed = to.pointeeMsl.isPacked;
	const Id storage = packed
		? _types.packedStorage(to.pointeeMsl.scalar, to.pointeeMsl.vectorWidth)
		: to.pointeeType;
	const Id pointerType = _types.pointer(spirv::StorageClass::PhysicalStorageBuffer, storage);

	if (pointerForm(operand)) {
		const Binding& from = *pointerRoot(operand);
		if (from.pointeeMsl.addressSpace != target.addressSpace) {
			throw CompileError("a cast from a pointer in the " + std::string(addressSpaceName(from.pointeeMsl.addressSpace))
				+ " address space to one in the " + addressSpaceName(target.addressSpace)
				+ " one converts between mismatching address spaces, which Metal rejects");
		}
		Parameter source;
		source.type = from.pointeeMsl;
		source.type.isPointer = true;
		source.type.isConst = true;
		source.type.coherent = true;  // a cast is how coherent is dropped
		source.name = "cast operand";
		const Id address = bufferPointerArgument(operand, source, "the operand of a pointer cast");
		return _builder.emitTyped(spirv::OpBitcast, pointerType, { address });
	}

	const Id value = isNullptr(operand) ? constantU64(0) : emitExpression(operand);
	const Id valueType = _builder.typeOf(value);
	const std::optional<ScalarKind> valueKind = _types.scalarKindOf(valueType);
	if (!valueKind || _types.vectorWidth(valueType) != 1 || !isIntegerKind(*valueKind)
		|| *valueKind == ScalarKind::Bool) {
		throw CompileError("the operand of a pointer cast is neither a pointer into a buffer nor a scalar "
			"integer, so mslc has no address to read it as");
	}
	const Id u64 = _types.scalar(ScalarKind::ULong);
	return _builder.emitTyped(spirv::OpConvertUToPtr, pointerType, { convert(value, valueType, u64) });
}

// The pointer a binding holds: a helper's parameter is the value itself, and a
// local is a variable that holds one.
Id Emitter::pointerValueOf(const Binding& binding) {
	if (!binding.pointerVariable) {
		// A pointer to bool or bfloat addresses the stored form, so what is read or written through it converts.
		return _types.hasStorageForm(binding.pointeeType) ? boolAddress(binding.id, binding.pointeeType) : binding.id;
	}
	const bool stored = _types.holdsBFloat(binding.pointeeType);
	const Id loaded = _builder.emitTyped(spirv::OpLoad,
		_types.pointer(spirv::StorageClass::PhysicalStorageBuffer,
			stored ? _types.boolStorage(binding.pointeeType) : binding.pointeeType), { binding.id });
	return stored ? boolAddress(loaded, binding.pointeeType) : loaded;
}

// What a refusal adds when the two types differ in packing alone.
static std::string packingNote(const Type& given, const Type& wanted) {
	const bool alone = given.isPacked != wanted.isPacked && given.scalar == wanted.scalar
		&& given.vectorWidth == wanted.vectorWidth;
	return alone ? "; a packed vector and an unpacked one are different types, so declare both with the same one" : "";
}

// A device or constant pointer argument is a pointer to one element the
// helper can index: a whole buffer named by an entry point's parameter or by
// the calling helper's own pointer parameter, &b[i], the address of a member
// or element in device or constant memory, or pointer arithmetic p + n, n + p
// and p - n over one of those.
Id Emitter::bufferPointerArgument(const Expression& argument, const Parameter& parameter,
	const std::string& what) {
	const std::string space = addressSpaceName(parameter.type.addressSpace);
	if (isNullPointerConstant(argument)) {
		return nullPointer(parameter.type);
	}
	// T *p = {} and {q}.
	if (argument.kind == ExpressionKind::InitList && !argument.constructType && argument.elements.size() <= 1) {
		if (argument.elements.empty()) {
			return nullPointer(parameter.type);
		}
		if (argument.elements.front().fieldName.empty()) {
			return bufferPointerArgument(*argument.elements.front().value, parameter, what);
		}
	}
	if (argument.kind == ExpressionKind::Conditional) {
		// A pointer is chosen as a 64-bit address, without a variable pointer: by a
		// select when both arms can be evaluated, and by a branch and a phi otherwise.
		const std::function<bool(const Expression&)> pure = [&](const Expression& written) {
			const Expression& arm = withoutReference(written);
			switch (arm.kind) {
				case ExpressionKind::Identifier: return true;
				case ExpressionKind::IntLiteral: return isNullPointerConstant(arm);
				// Only s.p, whose struct is there to be read: a load through n->next could fault.
				case ExpressionKind::Member:
					return !arm.isArrow && arm.left->kind == ExpressionKind::Identifier;
				case ExpressionKind::Unary:
					// Only &x[i] can be looked into. Any other & is left to the branch, which lowers or refuses it.
					return arm.unaryOperator == UnaryOperator::AddressOf && arm.left->kind == ExpressionKind::Index
						&& arm.left->arguments.size() == 1 && pure(*arm.left->left)
						&& isSafeToEvaluateUnchosen(*arm.left->arguments[0]);
				case ExpressionKind::Binary:
					return pointerForm(*arm.left) ? pure(*arm.left) && isSafeToEvaluateUnchosen(*arm.right)
						: pure(*arm.right) && isSafeToEvaluateUnchosen(*arm.left);
				case ExpressionKind::Conditional:
					return isSafeToEvaluateUnchosen(*arm.left) && pure(*arm.arguments[0]) && pure(*arm.arguments[1]);
				default: return false;
			}
		};
		const Id condition = emitCondition(*argument.left);
		if (!pure(*argument.arguments[0]) || !pure(*argument.arguments[1])) {
			// Only the chosen arm runs, as in p ? p->l : p->r: a load or a step in the other must not happen.
			const Id u64 = _types.scalar(ScalarKind::ULong);
			const Id labels[] = { _builder.nextId(), _builder.nextId() };
			const Id mergeLabel = _builder.nextId();
			_builder.emit(spirv::OpSelectionMerge, { mergeLabel, kSelectionControlNone });
			terminate(spirv::OpBranchConditional, { condition, labels[0], labels[1] });
			std::vector<uint32_t> incoming;
			Id pointerType = InvalidId;
			for (size_t arm = 0; arm < 2; ++arm) {
				beginBlock(labels[arm]);
				const Id value = bufferPointerArgument(*argument.arguments[arm], parameter, what);
				pointerType = _builder.typeOf(value);
				incoming.push_back(_builder.emitTyped(spirv::OpConvertPtrToU, u64, { value }));
				incoming.push_back(_currentBlock);
				terminate(spirv::OpBranch, { mergeLabel });
			}
			beginBlock(mergeLabel);
			return _builder.emitTyped(spirv::OpConvertUToPtr, pointerType,
				{ _builder.emitTyped(spirv::OpPhi, u64, incoming) });
		}
		const Id first = bufferPointerArgument(*argument.arguments[0], parameter, what);
		const Id second = bufferPointerArgument(*argument.arguments[1], parameter, what);
		const Id u64 = _types.scalar(ScalarKind::ULong);
		const Id chosen = _builder.emitTyped(spirv::OpSelect, u64, { condition,
			_builder.emitTyped(spirv::OpConvertPtrToU, u64, { first }),
			_builder.emitTyped(spirv::OpConvertPtrToU, u64, { second }) });
		return _builder.emitTyped(spirv::OpConvertUToPtr, _builder.typeOf(first), { chosen });
	}
	// &s.n of a device atomic member: the member's own address.
	if (parameter.type.isAtomic && argument.kind == ExpressionKind::Unary
		&& argument.unaryOperator == UnaryOperator::AddressOf) {
		const Expression& member = *argument.left;
		if (member.kind == ExpressionKind::Member || (member.kind == ExpressionKind::Index && !member.isDereference
				&& member.left->kind != ExpressionKind::Identifier && !isBufferPointerMember(*member.left))) {
			ScalarKind held = ScalarKind::UInt;
			const Id address = atomicMemberAddress(member,
				parameter.type.isConst ? std::string("atomic_load_explicit") : what, held);
			const auto storage = _types.storageClassOf(_builder.typeOf(address));
			if (!storage || *storage != spirv::StorageClass::PhysicalStorageBuffer
				|| held != parameter.type.scalar || valueTypeAt(address) != bufferParamTypes(parameter.type).first) {
				throw CompileError(what + " is not the atomic type of parameter \"" + parameter.name + "\" in device memory");
			}
			return address;
		}
	}
	// The buffer the pointer is taken from, and how far into it the element
	// sits: a bare name with no offset, an &b[i] address, or an arithmetic
	// step over one of those.
	const Binding* root = nullptr;
	const Expression* offset = nullptr;
	Id base = InvalidId;
	bool negate = false;
	// The buffer a pointer member holds the address of, loaded once it is used.
	std::optional<Binding> member;
	const auto isPointerForm = [this](const Expression& expression) { return pointerForm(decayed(expression)); };
	std::function<void(const Expression&)> resolve = [&](const Expression& written) {
		const Expression& expression = withoutReference(written);
		if (const Expression& address = decayed(expression); &address != &expression) {
			resolve(address);
			return;
		}
		if (expression.kind == ExpressionKind::Identifier) {
			if (expression.fileScope) {
				// A file-scope object is a constant, a sampler or a struct, never a
				// buffer; without this a "::data" spelled past a kernel buffer of the
				// same name would silently bind the buffer, because this path never
				// calls emitExpression's file-scope correction.
				throw CompileError(what + " is \"" + expression.name + "\", which names a "
					+ "file-scope object, and a file-scope object is not a buffer; parameter \""
					+ parameter.name + "\" is a pointer in the " + space + " address space "
					+ "and takes one");
			}
			const auto binding = _bindings.find(expression.name);
			if (binding == _bindings.end()) {
				throw CompileError(what + " is \"" + expression.name + "\", which is not a "
					+ "buffer or a pointer; parameter \"" + parameter.name + "\" is a pointer "
					+ "in the " + space + " address space and takes one");
			}
			if (binding->second.elementPointer) {
				// A pointer parameter of the calling helper, already at an element.
				root = &binding->second;
				return;
			}
			if (!binding->second.isPointer || !binding->second.isBuffer
				|| binding->second.bufferPointeeType == InvalidId) {
				throw CompileError(what + " is \"" + expression.name + "\", which is not a buffer; "
					+ "parameter \"" + parameter.name + "\" is a pointer in the " + space
					+ " address space and takes one");
			}
			root = &binding->second;
			return;
		}
		if (expression.kind == ExpressionKind::Member && isBufferPointerMember(expression)) {
			member = pointerMemberBinding(expression);
			root = &*member;
			return;
		}
		if (expression.kind == ExpressionKind::Construct && expression.isPointerCast) {
			// (device T*)operand: the operand's address read as a pointer to T.
			base = pointerCastValue(expression);
			root = castRoot(expression);
			return;
		}
		if (expression.kind == ExpressionKind::Unary && isStep(expression.unaryOperator)) {
			const Binding* variable = findBinding(*expression.left);
			if (variable->pointerConst) {
				throw CompileError("cannot step the pointer \"" + expression.left->name + "\", which is const");
			}
			Expression one;
			one.kind = ExpressionKind::IntLiteral;
			one.intValue = 1;
			one.line = expression.line;
			const Id before = pointerValueOf(*variable);
			const Id after = pointerStep(*variable, InvalidId, &one,
				expression.unaryOperator == UnaryOperator::PreDecrement
					|| expression.unaryOperator == UnaryOperator::PostDecrement);
			_builder.emit(spirv::OpStore, { variable->id, after });
			root = variable;
			base = expression.unaryOperator == UnaryOperator::PostIncrement
				|| expression.unaryOperator == UnaryOperator::PostDecrement ? before : after;
			return;
		}
		if (expression.kind == ExpressionKind::Unary
			&& expression.unaryOperator == UnaryOperator::AddressOf) {
			// &b[i]: the address of one element of a whole buffer; a step from it walks
			// the buffer. Any other place is a pointer of its own type, as &s.m is. &p on
			// a pointer is a pointer to a pointer, which is not lowered.
			const Expression& element = *expression.left;
			if (!isBufferElement(element)) {
				const Binding* member = placeAddressRoot(expression);
				if (!member) {
					const Expression& elementRoot = storeRoot(element);
					const Binding* rootBinding = elementRoot.kind == ExpressionKind::Identifier && !elementRoot.fileScope
						? findBinding(elementRoot) : nullptr;
					const bool unalignedRoot = rootBinding && (rootBinding->allBytesStruct
						|| (_byteAddresses.count(rootBinding->id) > 0 && !_types.hasStorageForm(valueTypeAt(rootBinding->id))));
					if (hasPackedMember(element) || unalignedRoot) {
						throw CompileError(what + " is & of a packed member; &b[i].m is not lowered yet");
					}
					throw CompileError(what + " is & of something whose address is not lowered: a member or an "
						"element in device or constant memory that is not packed, bool, atomic or an array is");
				}
				const Id address = emitPlaceAddress(element);
				base = _builder.emitTyped(spirv::OpBitcast,
					_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, member->pointeeType), { address });
				root = member;
				return;
			}
			resolve(*element.left);
			if (offset) {
				throw CompileError(what + " is & of an element of something that is already an "
					+ "addressed element, which is not lowered yet");
			}
			offset = element.arguments[0].get();
			return;
		}
		if (expression.kind == ExpressionKind::Binary
			&& (expression.binaryOperator == BinaryOperator::Add
				|| expression.binaryOperator == BinaryOperator::Subtract)) {
			// p + n, n + p and p - n: a step from a pointer the forms above name.
			if (!isPointerForm(*expression.left) && !isPointerForm(*expression.right)) {
				throw CompileError(what + " is arithmetic on a pointer mslc does not lower; "
					+ "a pointer plus or minus an integer is the form that is lowered");
			}
			const bool leftIsPointer = isPointerForm(*expression.left);
			const Expression* pointerSide = &decayed(leftIsPointer ? *expression.left : *expression.right);
			const Expression* integerSide = leftIsPointer
				? expression.right.get() : expression.left.get();
			if (!leftIsPointer
				&& expression.binaryOperator != BinaryOperator::Add) {
				throw CompileError(what + " subtracts a pointer from an integer, which is not "
					+ "lowered; p - n is the form that is lowered");
			}
			negate = expression.binaryOperator == BinaryOperator::Subtract;
			if (pointerSide->kind != ExpressionKind::Identifier) {
				// A step from a step, or from a conditional: the inner pointer is a value.
				base = bufferPointerArgument(*pointerSide, parameter, what);
				root = pointerRoot(*pointerSide);
				offset = integerSide;
				return;
			}
			resolve(*pointerSide);
			if (offset) {
				throw CompileError(what + " steps a pointer that is already at an element of a "
					+ "buffer, which is not lowered yet; step from &b[0] or the buffer itself");
			}
			offset = integerSide;
			return;
		}
		throw CompileError(what + " is not a form that names a buffer or one of its elements; "
			+ "a whole buffer, &b[i] or p + n is what a pointer parameter takes");
	};
	resolve(argument);

	if (root->pointeeMsl.coherent && !parameter.type.coherent) {
		throw CompileError(what + " is a coherent pointer, and \"" + parameter.name
			+ "\" is not coherent-qualified; only a cast drops coherent");
	}
	if (root->pointeeMsl.addressSpace != parameter.type.addressSpace) {
		throw CompileError(what + " is in the "
			+ addressSpaceName(root->pointeeMsl.addressSpace) + " address space, but "
			+ "parameter \"" + parameter.name + "\" takes a pointer in the " + space
			+ " one, and Metal does not convert between address spaces");
	}
	// The pointee has to be the type the parameter names, as the source spells it
	// and as it is laid out: an atomic_uint buffer and a uint one share a block
	// struct, an enum and its underlying type share the scalar, and a float3
	// buffer and a packed_float3 one share a vector type but stride 16 and 12.
	// Ordinary loads and stores through the parameter would read or write the
	// wrong thing, so only a difference in const qualification is allowed.
	const Type& given = root->pointeeMsl;
	// atomic_bool and atomic_uint share a storage type, so the block structs alone do not tell them apart.
	if (given.isAtomic != parameter.type.isAtomic || (given.isAtomic && given.scalar != parameter.type.scalar)
		|| given.enumName != parameter.type.enumName || given.isPacked != parameter.type.isPacked
		|| (root->elementPointer
			? root->pointeeType != bufferParamTypes(parameter.type).first
			: root->bufferPointeeType != bufferParamTypes(parameter.type).second)) {
		throw CompileError(what + " is a buffer of " + typeName(given) + ", and parameter \""
			+ parameter.name + "\" points at " + typeName(parameter.type)
			+ ", which is not the same element type" + packingNote(given, parameter.type));
	}
	// A constant-space pointer can never write, so a read-only buffer binds it;
	// only a device pointer that is not const could change a const buffer.
	const bool canWrite = parameter.type.addressSpace == AddressSpace::Device
		&& !parameter.type.isConst;
	if (root->readOnly && canWrite) {
		throw CompileError(what + " is const, and parameter \"" + parameter.name
			+ "\" is a pointer that can change it");
	}

	// The value: a pointer to the element the helper starts at. A pointer
	// parameter of the calling helper is the value itself; a whole buffer's
	// pointer is stepped to element 0 of its runtime array, and &b[i] and
	// p + n step it further, in bytes.
	if (root->elementPointer && !offset && base == InvalidId) {
		return pointerValueOf(*root);
	}
	return pointerStep(*root, base, offset, negate);
}

// The pointer to the element a step from root reaches: from base, from the
// pointer root holds, or from element 0 of a whole buffer, and offset elements
// further when there is one.
Id Emitter::pointerStep(const Binding& root, Id base, const Expression* offset, bool negate) {
	const bool packed = root.pointeeMsl.isPacked;
	const bool bytes = _types.hasStorageForm(root.pointeeType);
	const Id pointee = packed
		? _types.packedStorage(root.pointeeMsl.scalar, root.pointeeMsl.vectorWidth)
		: bytes ? _types.boolStorage(root.pointeeType) : root.pointeeType;
	Id stepped = base != InvalidId
		? base
		: root.elementPointer
		? pointerValueOf(root)
		: _builder.emitTyped(spirv::OpAccessChain,
			_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, pointee),
			{ bufferBase(root), constantU32(0), constantU32(0) });
	if (offset) {
		stepped = elementStep(stepped, *offset, pointee,
			_types.blockStride(root.pointeeType, packed), negate);
	}
	if (packed) {
		return packedVectorAddress(stepped, root.pointeeType);
	}
	if (bytes) {
		return boolAddress(stepped, root.pointeeType);
	}
	return stepped;
}

// The array<T, N> as a buffer lays it out: the type a struct member of it has there.
Id Emitter::laidOutArrayType(const Type& type) {
	const std::vector<uint32_t> strides = arrayStrides(type, &_unit);
	std::vector<uint32_t> lengths { *type.arrayLength };
	lengths.insert(lengths.end(), type.innerArrayLengths.begin(), type.innerArrayLengths.end());
	Type element = type;
	element.arrayLength.reset();
	element.innerArrayLengths.clear();
	Id id = !type.namedType.empty() ? _types.arrayElementStruct(type.namedType)
		: element.isPacked ? _types.packedStorage(element.scalar, element.vectorWidth)
		: element.scalar == ScalarKind::Bool ? _types.boolStorage(declaredTypeOf(element))
		: declaredTypeOf(element);
	for (size_t dimension = lengths.size(); dimension-- > 0;) {
		id = _types.laidOutArray(id, lengths[dimension], strides[dimension]);
	}
	return id;
}

// What a "device array<T, N>&" parameter is passed: the address of the array the argument names.
Id Emitter::deviceArrayArgument(const Expression& argument, const Parameter& parameter,
	const std::string& function, size_t position) {
	const std::string what = "argument " + std::to_string(position) + " of the call to \"" + function + "\"";
	const bool named = argument.kind == ExpressionKind::Identifier || argument.kind == ExpressionKind::Index
		|| argument.kind == ExpressionKind::Member;
	const std::optional<Type> written = named ? placeType(argument) : std::nullopt;
	if (!written || !sameArrayType(parameter.type, *written)) {
		throw CompileError(what + " is not an array of the type of parameter \"" + parameter.name + "\"");
	}
	const Id address = emitPlaceAddress(argument);
	const auto storage = _types.storageClassOf(_builder.typeOf(address));
	if (!storage || *storage != spirv::StorageClass::PhysicalStorageBuffer || inConstantSpace(argument)) {
		throw CompileError(what + " is not in the device address space, and parameter \"" + parameter.name
			+ "\" is a reference into it");
	}
	if (!parameter.type.isConst && (readOnlyRoot(storeRoot(argument)) || hasConstMember(argument))) {
		throw CompileError(what + " is const, and parameter \"" + parameter.name + "\" can change it");
	}
	if (const Expression& root = storeRoot(argument); !parameter.type.coherent) {
		const Binding* from = root.kind == ExpressionKind::Identifier ? findBinding(root)
			: pointerForm(root) ? pointerRoot(root) : nullptr;
		if (from && from->pointeeMsl.coherent) {
			throw CompileError(what + " is in coherent memory, and parameter \"" + parameter.name
				+ "\" is not coherent-qualified; only a cast drops coherent");
		}
	}
	return address;
}

// A thread pointer parameter takes a local array, a pointer into one or a whole
// variable. Vulkan without VariablePointers cannot index a pointer to an element
// by a run-time value, so the helper is emitted once per list of array lengths
// (none for a single variable), its parameter is a pointer to the whole object,
// and a start inside the array is an int offset parameter. The helper then reads
// and writes the caller's own storage.
Emitter::HelperFunction& Emitter::pointerSpecialisation(const Expression& call, HelperFunction& generic,
	size_t first, std::vector<Id>& arrays, std::vector<Id>& offsets, std::vector<std::pair<Id, Id>>& copyOuts) {
	const FunctionDecl& definition = *generic.definition;
	offsets.assign(definition.parameters.size(), InvalidId);
	std::vector<uint32_t> lengths(definition.parameters.size(), 0);
	std::vector<Id> variables(definition.parameters.size(), InvalidId);
	std::vector<std::shared_ptr<Binding>> resourceStructs(definition.parameters.size());
	std::vector<Id> resourceLeaves;
	std::vector<std::shared_ptr<ArgumentReference>> argumentReferences(definition.parameters.size());
	rewriteArgumentReferences(definition);
	std::vector<bool> offsetParameters(definition.parameters.size(), false);
	std::vector<Id> types(definition.parameters.size(), InvalidId);
	std::vector<bool> atomicImages(definition.parameters.size(), false);
	bool anyAtomicImage = false;
	bool any = false;
	for (size_t i = 0; i < call.arguments.size(); ++i) {
		const Parameter& parameter = definition.parameters[first + i];
		if (const StructDecl* resources = resourceStructOf(parameter.type)) {
			const std::string what = "argument " + std::to_string(i + 1) + " of the call to \"" + definition.name
				+ "\"";
			if (parameter.isReference && parameter.type.addressSpace == AddressSpace::Constant) {
				throw CompileError(what + ": parameter \"" + parameter.name + "\" is a constant reference to a "
					"struct of texture and sampler pointers, which is not lowered; take it by thread reference");
			}
			const Binding* aggregate = resourceAggregate(*call.arguments[i]);
			if (!aggregate || aggregate->resourceStruct != resources) {
				throw CompileError(what + " has to name a " + resources->name + " (a local, a member of one, or "
					"a parameter of the calling function)");
			}
			resourceStructLeaves(*aggregate, "", resourceLeaves, what);
			resourceLeaves.push_back(InvalidId);
			auto snapshot = std::make_shared<Binding>(*aggregate);
			snapshot->resourceParameter = true;
			resourceStructs[first + i] = snapshot;
			any = true;
			continue;
		}
		if (const StructDecl* decl = argumentReferenceStruct(_unit, parameter)) {
			auto reference = std::make_shared<ArgumentReference>(argumentReference(*call.arguments[i], *decl,
				"argument " + std::to_string(i + 1) + " of the call to \"" + definition.name + "\"", arrays[first + i]));
			for (const auto& [path, binding]: reference->descriptors) {
				resourceLeaves.push_back(binding.id);
			}
			resourceLeaves.push_back(reference->pointerType);
			argumentReferences[first + i] = std::move(reference);
			any = true;
			continue;
		}
		if (parameter.type.isTexture() && !parameter.type.arrayLength && definition.body) {
			const std::optional<ResolvedResource> resolved = peekResource(*call.arguments[i]);
			if (resolved && resolved->binding.atomicImage) {
				atomicImages[first + i] = true;
				anyAtomicImage = any = true;
			}
		}
		const bool threadgroupArray = parameter.isMemoryArrayReference()
			&& parameter.type.addressSpace == AddressSpace::Threadgroup;
		if (!threadgroupArray && (!parameter.type.isPointer || parameter.type.resource != ResourceKind::None)) {
			continue;
		}
		any = true;

		const std::string what = "argument " + std::to_string(i + 1) + " of the call to \""
			+ definition.name + "\"";
		const Expression& argument = parameter.atomicReference ? atomicPointerTo(*call.arguments[i])
			: withoutReference(*call.arguments[i]);

		// "T (&a)[N]" binds an array of N elements and nothing else: a buffer declared so, or an array.
		if (parameter.referencedLength) {
			const Binding* named = findBinding(argument);
			if (!named || named->arrayElements() != parameter.referencedLength) {
				if (named && named->pointeeMsl.isStdArray) {
					throw CompileError(what + " is a metal::array, a class, which parameter \"" + parameter.name
						+ "\", a reference to a built-in array, does not bind");
				}
				const std::optional<Type> type = argument.kind == ExpressionKind::Index
					|| argument.kind == ExpressionKind::Member ? sizeofExpressionType(argument) : std::nullopt;
				if (type && !type->isStdArray && type->arrayLength == parameter.referencedLength) {
					throw CompileError(what + " is a row of an array or an array member, which parameter \""
						+ parameter.name + "\", a reference to an array, does not bind yet; name a whole array");
				}
				throw CompileError(what + " is not an array of " + std::to_string(parameter.referencedLength)
					+ " elements, and parameter \"" + parameter.name + "\" is a reference to one");
			}
		}

		// A device or constant pointer takes a whole buffer: an entry point's
		// own buffer parameter, or the pointer parameter of the calling helper.
		// A constant pointer also takes a file-scope constant array.
		const bool constantArray = parameter.type.addressSpace == AddressSpace::Constant && definition.body
			&& !isExported(definition) && pointsIntoConstantArray(&argument);
		if (parameter.type.addressSpace == AddressSpace::Device
			|| (parameter.type.addressSpace == AddressSpace::Constant && !constantArray)) {
			arrays[first + i] = bufferPointerArgument(argument, parameter, what);
			continue;
		}

		// A thread or threadgroup pointer takes a local array, a pointer into one, or a whole variable.
		const bool threadgroup = parameter.type.addressSpace == AddressSpace::Threadgroup;
		const spirv::StorageClassValue storage = threadgroup ? spirv::StorageClass::Workgroup
			: constantArray ? spirv::StorageClass::Private : spirv::StorageClass::Function;
		if (isNullPointerConstant(argument)) {
			throw CompileError(what + " is a null pointer, and parameter \"" + parameter.name + "\" is a "
				+ (threadgroup ? "threadgroup" : "thread") + " pointer; a null thread or threadgroup pointer is "
				"not lowered");
		}
		if (isThreadMemberAddress(parameter, argument)) {
			continue;  // emitHelperCall copies it in once the other arguments are evaluated.
		}
		const Binding* binding = findBinding(argument);
		if (threadgroupArray) {
			if (!binding || binding->storageClass != storage) {
				throw CompileError(what + " has to name a threadgroup local array, since parameter \""
					+ parameter.name + "\" is a threadgroup reference");
			}
			if (!sameArrayType(parameter.type, binding->pointeeMsl)) {
				throw CompileError(what + " is not the type of parameter \"" + parameter.name + "\"");
			}
			if (binding->readOnly && !parameter.type.isConst) {
				throw CompileError(what + " is const, and parameter \"" + parameter.name + "\" can change it");
			}
			variables[first + i] = binding->id;
			continue;
		}
		// array<T, N> is a class: unlike T[N] it converts to no pointer.
		std::optional<Type> given;
		if (binding) {
			given = binding->pointeeMsl;
		} else if (argument.kind == ExpressionKind::Index || argument.kind == ExpressionKind::Member) {
			given = sizeofExpressionType(argument);
		}
		if (given && given->isStdArray && given->arrayLength) {
			Parameter instead;
			instead.type = *given;
			instead.type.addressSpace = AddressSpace::Thread;
			instead.type.isConst = parameter.type.isConst || (binding && binding->readOnly);
			instead.isReference = true;
			throw CompileError(what + " is a metal::array, a class, which converts to no pointer: "
				+ (threadgroup ? std::string("pass a built-in threadgroup array")
					// A member or an element may be const, or in another address space, than any one reference says.
					: binding && binding->storageClass == spirv::StorageClass::Function
						? "give parameter \"" + parameter.name + "\" the type \"" + parameterSignature(instead)
							+ "\", or pass a built-in array"
						: "pass a built-in array"));
		}
		std::optional<ArrayPointerValue> value;
		if (!binding || !binding->isPointer || !binding->pointeeMsl.arrayLength || binding->isAddress) {
			value = arrayPointerValue(argument, false);
			binding = value ? &_bindings.at(value->base) : nullptr;
		}
		if (!binding || binding->storageClass != storage) {
			throw CompileError(what + " has to name a " + (threadgroup ? "threadgroup " : "") + "local array, "
				"a pointer into one, or &x of a " + (threadgroup ? "threadgroup " : "") + "variable, since "
				"parameter \"" + parameter.name + "\" is a " + (threadgroup ? "threadgroup " : "")
				+ "pointer; a threadgroup member and pointers into a buffer are not lowered yet");
		}
		const bool offset = value && value->offset
			&& !(value->offset->kind == ExpressionKind::IntLiteral && value->offset->intValue == 0);
		const PointerFit fit = pointerFit(*binding, parameter.type);
		const Type& element = fit.element;
		const Type& wanted = fit.wanted;
		const std::vector<uint32_t>& shape = fit.shape;
		const std::vector<uint32_t>& wantedShape = fit.wantedShape;
		if (!fit.matches) {
			const auto spelled = [&](const Type& base, const std::vector<uint32_t>& lengths) {
				std::string name = typeName(base);
				for (const uint32_t length: lengths) { name += "[" + std::to_string(length) + "]"; }
				return name;
			};
			throw CompileError(what + " is an array of " + spelled(element, shape) + ", and parameter \""
				+ parameter.name + "\" points at " + spelled(wanted, wantedShape)
				+ packingNote(element, wanted));
		}
		if ((value ? value->readOnly : binding->readOnly) && !parameter.type.isConst && !constantArray) {
			throw CompileError(what + " is const, and parameter \"" + parameter.name
				+ "\" is a pointer that can change it");
		}

		lengths[first + i] = binding->pointeeMsl.arrayLength.value_or(0);
		arrays[first + i] = binding->id;
		// A module-scope variable is named by the helper itself, not passed to it.
		if (threadgroup || constantArray) {
			variables[first + i] = binding->id;
			types[first + i] = binding->pointeeType;
		}
		if (offset) {
			offsetParameters[first + i] = true;
			offsets[first + i] = convertImplicit(emitExpression(*value->offset), _types.scalar(ScalarKind::Int));
		}
	}

	if (!any) {
		return generic;
	}

	std::vector<uint32_t> key = lengths;
	key.insert(key.end(), variables.begin(), variables.end());
	key.insert(key.end(), offsetParameters.begin(), offsetParameters.end());
	key.insert(key.end(), resourceLeaves.begin(), resourceLeaves.end());
	if (anyAtomicImage) {
		key.insert(key.end(), atomicImages.begin(), atomicImages.end());
	}
	const auto slot = _pointerSpecialisations.try_emplace(std::make_pair(generic.definition, key));
	if (slot.second) {
		// A function of its own: nothing of what the generic one was typed with carries over.
		slot.first->second.definition = generic.definition;
		slot.first->second.firstOrder = generic.firstOrder;
		if (anyAtomicImage) {
			slot.first->second.atomicImages = atomicImages;
		}
		slot.first->second.arrayLengths = lengths;
		slot.first->second.threadgroupVariables = variables;
		slot.first->second.offsetParameters = offsetParameters;
		slot.first->second.threadgroupTypes = types;
		slot.first->second.resourceStructs = resourceStructs;
		slot.first->second.argumentReferences = argumentReferences;
	}
	return slot.first->second;
}

bool Emitter::isThreadMemberAddress(const Parameter& parameter, const Expression& argument) {
	return parameter.type.isPointer && parameter.type.addressSpace == AddressSpace::Thread
		&& parameter.type.innerArrayLengths.empty() && argument.kind == ExpressionKind::Unary
		&& argument.unaryOperator == UnaryOperator::AddressOf && argument.left->kind == ExpressionKind::Member;
}

std::optional<Emitter::ReadPlace> Emitter::stablePlace(const Expression& operand) {
	const Expression& root = storeRoot(operand);
	if (root.kind == ExpressionKind::Conditional) {
		if (hasSideEffects(operand)) {
			return std::nullopt;
		}
		// (c ? a : b).m names a.m or b.m.
		const auto arm = [&](size_t i) {
			ExpressionPtr copy = cloneExpression(operand);
			ExpressionPtr* node = &copy;
			while ((*node)->kind != ExpressionKind::Conditional) {
				node = &(*node)->left;
			}
			ExpressionPtr chosen = std::move((*node)->arguments[i]);
			*node = std::move(chosen);
			return stablePlace(*copy);
		};
		const auto whenTrue = arm(0);
		const auto whenFalse = arm(1);
		// A vector condition picks by component, which is not a choice of place.
		if (!whenTrue || !whenFalse || whenTrue->type != whenFalse->type
			|| _types.vectorWidth(_builder.typeOf(emitExpression(*root.left))) > 1) {
			return std::nullopt;
		}
		return ReadPlace { whenTrue->type, InvalidId, emitCondition(*root.left), { *whenTrue, *whenFalse } };
	}
	if ((operand.kind != ExpressionKind::Identifier && operand.kind != ExpressionKind::Index
			&& operand.kind != ExpressionKind::Member) || isComputedValue(operand) || bindsTemporary(operand)
		|| isVectorComponent(operand)) {
		return std::nullopt;
	}
	if (operand.kind == ExpressionKind::Member && pointerMemberType(operand)) {
		return std::nullopt;
	}
	if (root.kind == ExpressionKind::Identifier) {
		const Binding* binding = findBinding(root);
		if (!binding || !binding->isPointer || (&root == &operand && binding->elementPointer)) {
			return std::nullopt;
		}
	}
	// Device and constant objects cannot be written by what a call here can pass.
	if (const OverloadArgument argument = classifyArgument(operand); !argument.inThread
		&& !(argument.kind == OverloadArgument::Kind::Array
			&& argument.binding->storageClass == spirv::StorageClass::Function
			&& argument.binding->pointeeMsl.isStdArray)) {
		return std::nullopt;
	}
	const Id address = emitPlaceAddress(operand);
	return ReadPlace { valueTypeAt(address), address, InvalidId, {} };
}

bool Emitter::onlyReads(const Expression& expression) {
	if (hasSideEffects(expression) || operatorCall(expression)) {
		return false;
	}
	if (expression.kind == ExpressionKind::Call && expression.left->kind == ExpressionKind::Identifier) {
		const std::string library = builtinCalleeName(expression.left->name);
		if (library == "sincos" || library == "modf" || library == "frexp") {
			return false;
		}
	}
	if (expression.kind == ExpressionKind::Construct) {
		if (const StructDecl* built = structOf(expression); built && built->hasConstructors) {
			return false;
		}
	}
	for (const Expression* child: { expression.left.get(), expression.right.get() }) {
		if (child && !onlyReads(*child)) {
			return false;
		}
	}
	return std::all_of(expression.arguments.begin(), expression.arguments.end(),
			[&](const ExpressionPtr& a) { return onlyReads(*a); })
		&& std::all_of(expression.elements.begin(), expression.elements.end(),
			[&](const InitializerElement& e) { return onlyReads(*e.value); });
}

// Whether C++ makes a conditional a temporary, which holds its value from before the arguments: an arm is a
// prvalue, or the arms differ in type. Calls are left to the caller, since one may return a reference.
bool Emitter::isTemporaryChoice(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::Comma: return isTemporaryChoice(*expression.right);
		case ExpressionKind::IntLiteral:
		case ExpressionKind::FloatLiteral:
		case ExpressionKind::BoolLiteral:
		case ExpressionKind::Sizeof:
		case ExpressionKind::Construct:
		case ExpressionKind::InitList: return true;
		case ExpressionKind::Binary: return !operatorCall(expression);
		case ExpressionKind::Unary: return !operatorCall(expression)
			&& expression.unaryOperator != UnaryOperator::PreIncrement
			&& expression.unaryOperator != UnaryOperator::PreDecrement;
		case ExpressionKind::Conditional: break;
		default: return false;
	}
	const Expression& whenTrue = *expression.arguments[0];
	const Expression& whenFalse = *expression.arguments[1];
	// enumOf does not know every form (a step, for one), which says nothing about the arm's type.
	const auto trueEnum = enumOf(whenTrue);
	const auto falseEnum = enumOf(whenFalse);
	if (isTemporaryChoice(whenTrue) || isTemporaryChoice(whenFalse)
		|| (trueEnum && falseEnum && *trueEnum != *falseEnum)) {
		return true;
	}
	Id trueType = InvalidId;
	Id falseType = InvalidId;
	discardLifted([&] {
		trueType = _builder.typeOf(emitExpression(whenTrue));
		falseType = _builder.typeOf(emitExpression(whenFalse));
	});
	return trueType != falseType;
}

void Emitter::rejectUnreadablePlace(const Expression& operand, Id value, const Expression& call,
	const std::string& function) {
	const Expression* place = &operand;
	while (place->kind == ExpressionKind::Comma) {
		place = place->right.get();
	}
	const Expression& root = storeRoot(*place);
	if (root.kind != ExpressionKind::Conditional || _readPlaces.count(value) || isTemporaryChoice(root)) {
		return;
	}
	const auto byReference = [&](const Expression& arm) {
		for (const Expression* node = &arm; node; node = node->left.get()) {
			if (_referenceCalls.count(node)) {
				return true;
			}
			if (const StructDecl* owner = node->kind == ExpressionKind::Index ? indexOperatorOwner(*node) : nullptr) {
				const std::vector<HelperFunction*> set = helpersNamed(owner->name + "::operator[]");
				return std::any_of(set.begin(), set.end(),
					[](const HelperFunction* op) { return op->definition->returnsReference; });
			}
		}
		return false;
	};
	if (isComputedValue(*place) && !byReference(*root.arguments[0]) && !byReference(*root.arguments[1])) {
		return;
	}
	// Nothing an argument does reaches an object outside thread storage.
	if (!classifyArgument(*root.arguments[0]).inThread && !classifyArgument(*root.arguments[1]).inThread) {
		return;
	}
	if (!std::all_of(call.arguments.begin(), call.arguments.end(),
			[&](const ExpressionPtr& a) { return onlyReads(*a); })) {
		throw CompileError("the call to \"" + function + "\" has an argument that may write the object a conditional "
			"expression names here, and that is not lowered; name the object with a reference or a local first");
	}
}

Id Emitter::loadPlace(const ReadPlace& place) {
	if (place.arms.empty()) {
		return loadFrom(place.address, place.type);
	}
	const Id trueLabel = _builder.nextId();
	const Id falseLabel = _builder.nextId();
	const Id mergeLabel = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { mergeLabel, kSelectionControlNone });
	terminate(spirv::OpBranchConditional, { place.condition, trueLabel, falseLabel });
	beginBlock(trueLabel);
	const Id whenTrue = loadPlace(place.arms[0]);
	const Id trueEnd = _currentBlock;
	terminate(spirv::OpBranch, { mergeLabel });
	beginBlock(falseLabel);
	const Id whenFalse = loadPlace(place.arms[1]);
	const Id falseEnd = _currentBlock;
	terminate(spirv::OpBranch, { mergeLabel });
	beginBlock(mergeLabel);
	return _builder.emitTyped(spirv::OpPhi, _builder.typeOf(whenTrue), { whenTrue, trueEnd, whenFalse, falseEnd });
}

Id Emitter::emitNamed(const Expression& operand) {
	const Expression* last = &operand;
	while (last->kind == ExpressionKind::Comma) {
		emitExpression(*last->left);
		last = last->right.get();
	}
	// A conditional's place is taken after its branches, so what evaluating it changes is done first.
	std::vector<std::string> saved;
	ExpressionPtr unchanging;
	if (storeRoot(*last).kind == ExpressionKind::Conditional && hasSideEffects(*last) && canSaveEffects(*last)) {
		unchanging = cloneExpression(*last);
		saveEffects(unchanging, saved);
		last = unchanging.get();
	}
	const auto place = stablePlace(*last);
	const Id value = place ? loadPlace(*place) : emitExpression(*last);
	if (place) {
		_readPlaces[value] = *place;
	}
	if (Referred referred; !place && referredRoots(*last, referred) && !referred.variables.empty()) {
		_referenceCopies[value] = std::move(referred);
	}
	for (const std::string& name: saved) {
		_bindings.erase(name);
	}
	return value;
}

// Adds the variables an expression may name, and says whether it names them through a returned reference.
bool Emitter::referredRoots(const Expression& expression, Referred& referred) {
	switch (expression.kind) {
		case ExpressionKind::Comma: return referredRoots(*expression.right, referred);
		case ExpressionKind::Member: return referredRoots(*expression.left, referred);
		case ExpressionKind::Index:
			if (!indexOperatorOwner(expression)) {
				return referredRoots(*expression.left, referred);
			}
			break;
		case ExpressionKind::Identifier:
			if (const Binding* binding = findBinding(expression); binding && binding->isPointer) {
				// A thread pointer local names the array it points into.
				const auto base = _bindings.find(binding->pointerBase);
				referred.variables.insert(base != _bindings.end() ? base->second.id : binding->id);
			}
			return false;
		case ExpressionKind::Conditional:
			if (!operatorCall(expression)) {
				const bool whenTrue = referredRoots(*expression.arguments[0], referred);
				const bool whenFalse = referredRoots(*expression.arguments[1], referred);
				return (whenTrue || whenFalse) && !isTemporaryChoice(expression);
			}
			break;
		default: break;
	}
	const Expression* call = operatorCall(expression);
	if (const auto found = _referenceRoots.find(call ? call : &expression); found != _referenceRoots.end()) {
		const Referred& returned = found->second;
		referred.variables.insert(returned.variables.begin(), returned.variables.end());
		referred.calls.insert(referred.calls.end(), returned.calls.begin(), returned.calls.end());
		return true;
	}
	// The built-in forms that are lvalues: &x, ++x, x = y.
	if (!call && (expression.kind == ExpressionKind::Assign || (expression.kind == ExpressionKind::Unary
			&& (expression.unaryOperator == UnaryOperator::AddressOf
				|| expression.unaryOperator == UnaryOperator::PreIncrement
				|| expression.unaryOperator == UnaryOperator::PreDecrement)))) {
		return referredRoots(*expression.left, referred);
	}
	return false;
}

void Emitter::copyReferred(const Expression& to, const Expression& from) {
	if (const auto found = _referenceRoots.find(&from); found != _referenceRoots.end()) {
		Referred& referred = _referenceRoots[&to];
		referred.variables.insert(found->second.variables.begin(), found->second.variables.end());
		referred.calls.insert(referred.calls.end(), found->second.calls.begin(), found->second.calls.end());
	}
}

// Refuses a copy taken through a returned reference when the code between the copy and its use stores to what
// it may refer to, or passes that to a helper that does. Read off the emitted functions, so that it sees every
// form of write in the version of a helper that is called.
void Emitter::checkReferenceWrites() {
	if (_referenceChecks.empty()) {
		return;
	}
	std::vector<spirv::Instruction> code = _builder.takeFunctionsFrom(0);
	std::map<Id, Id> bases, loaded;
	std::set<Id> parameters;
	std::map<Id, size_t> begins, results;
	for (size_t i = 0; i < code.size(); ++i) {
		const uint16_t opcode = code[i].opcode;
		const std::vector<uint32_t>& words = code[i].words;
		if (opcode == spirv::OpStore || opcode == spirv::OpCopyMemory || opcode == spirv::OpBranchConditional
			|| opcode == spirv::OpSelectionMerge || opcode == spirv::OpLoopMerge || opcode == spirv::OpSwitch
			|| words.size() < 2) {
			continue;
		}
		results[words[1]] = i;
		if (opcode == spirv::OpFunction) {
			begins[words[1]] = i;
		} else if (opcode == spirv::OpFunctionParameter) {
			parameters.insert(words[1]);
		} else if (opcode == spirv::OpLoad) {
			loaded[words[1]] = words[2];
		} else if (opcode == spirv::OpAccessChain || opcode == spirv::OpInBoundsAccessChain
			|| opcode == spirv::OpPtrAccessChain) {
			bases[words[1]] = words[2];
		}
	}
	const auto root = [&](Id id) {
		if (const auto place = _copyPlaces.find(id); place != _copyPlaces.end()) {
			id = place->second;
		}
		for (auto base = bases.find(id); base != bases.end(); base = bases.find(id)) {
			id = base->second;
		}
		return id;
	};
	std::map<std::pair<Id, size_t>, bool> memo;
	std::function<bool(Id, size_t)> writesParameter;
	// Whether the instructions from "from" up to "to" write a pointer "is" says yes to.
	const auto writes = [&](size_t from, size_t to, const std::function<bool(Id)>& is) {
		for (size_t i = from; i < to; ++i) {
			const uint16_t opcode = code[i].opcode;
			const std::vector<uint32_t>& words = code[i].words;
			if (opcode == spirv::OpStore || opcode == spirv::OpCopyMemory || opcode == spirv::OpAtomicStore) {
				// Filling a temporary writes nothing, and a copy back writes only if the call it was passed to did.
				if (_copyPlaces.count(words[0])) {
					continue;
				}
				const auto value = opcode == spirv::OpStore ? loaded.find(words[1]) : loaded.end();
				if ((value == loaded.end() || !_copyPlaces.count(value->second)) && is(words[0])) {
					return true;
				}
			} else if (opcode >= spirv::OpAtomicExchange && opcode <= spirv::OpAtomicXor) {
				if (is(words[2])) {
					return true;
				}
			} else if (opcode == spirv::OpExtInst || opcode == spirv::OpFunctionCall) {
				for (size_t j = opcode == spirv::OpExtInst ? 4 : 3; j < words.size(); ++j) {
					if (_types.storageClassOf(_builder.typeOf(words[j])) && is(words[j])
						&& (opcode == spirv::OpExtInst || writesParameter(words[2], j - 3))) {
						return true;
					}
				}
			}
		}
		return false;
	};
	writesParameter = [&](Id function, size_t index) {
		const auto [known, fresh] = memo.emplace(std::make_pair(function, index), false);
		if (!fresh) {
			return known->second;
		}
		const auto begin = begins.find(function);
		if (begin == begins.end()) {
			return known->second = true;
		}
		size_t end = begin->second;
		Id parameter = InvalidId;
		bool hasBody = false;
		for (size_t seen = 0; end < code.size() && code[end].opcode != spirv::OpFunctionEnd; ++end) {
			if (code[end].opcode == spirv::OpFunctionParameter && seen++ == index) {
				parameter = code[end].words[1];
			}
			hasBody = hasBody || code[end].opcode == spirv::OpLabel;
		}
		// A function another library defines may write whatever it is given.
		const bool written = !hasBody || parameter == InvalidId
			|| writes(begin->second, end, [&](Id pointer) { return root(pointer) == parameter; });
		return memo[{ function, index }] = written;
	};
	// Any two reference parameters may name one variable: of different types too, where one is a member of the
	// other. A const reference passed by pointer was a copy before (cristim/mslc#574), so where the returned
	// reference is to one, only a thread parameter of its type, or an element pointer, counts.
	const auto elementOf = [&](Id parameter) {
		Id type = _types.pointeeOf(_builder.typeOf(parameter));
		for (Id inner = _types.arrayElement(type); inner != InvalidId; inner = _types.arrayElement(inner)) {
			type = inner;
		}
		return type;
	};
	const auto mayBeOne = [&](Id stored, Id referred) {
		if (!parameters.count(stored) || !parameters.count(referred)) {
			return false;
		}
		return !_pointerConstReferences.count(referred)
			|| (_types.storageClassOf(_builder.typeOf(stored)) == spirv::StorageClass::Function
				&& elementOf(stored) == elementOf(referred));
	};
	std::string refused;
	for (const ReferenceCheck& check: _referenceChecks) {
		const auto consumer = results.find(check.consumer);
		if (consumer == results.end()) {
			continue; // emitted only to learn a type, and discarded
		}
		size_t from = consumer->second;
		while (from > 0 && code[from].opcode != spirv::OpFunction) {
			--from;
		}
		// From the earliest of the calls that copied, when it is known.
		size_t first = consumer->second;
		for (const Id call: check.referred.calls) {
			if (const auto at = results.find(call); at != results.end() && at->second > from) {
				first = std::min(first, at->second);
			}
		}
		if (first < consumer->second) {
			from = first;
		}
		const bool conflict = writes(from + 1, consumer->second + 1, [&](Id pointer) {
			const Id stored = root(pointer);
			return std::any_of(check.referred.variables.begin(), check.referred.variables.end(), [&](Id variable) {
				const Id referred = root(variable);
				return stored == referred || mayBeOne(stored, referred);
			});
		});
		if (conflict) {
			refused = check.what;
			break;
		}
	}
	_builder.appendFunctions(std::move(code));
	if (!refused.empty()) {
		throw CompileError(refused + " may write the object that a returned reference refers to after it was "
			"copied, which is not lowered; copy the result to a local first, or name the object itself");
	}
}
// Whether a place is a variable, or elements, members and conditionals of variables.
bool Emitter::canSaveEffects(const Expression& place) {
	switch (place.kind) {
		case ExpressionKind::Comma: return canSaveEffects(*place.right);
		case ExpressionKind::Conditional:
			return canSaveEffects(*place.arguments[0]) && canSaveEffects(*place.arguments[1]);
		case ExpressionKind::Member:
			return !pointerMemberType(place) && !isVectorComponent(place) && canSaveEffects(*place.left);
		case ExpressionKind::Index:
			return !indexOperatorOwner(place) && !isVectorComponent(place) && canSaveEffects(*place.left);
		case ExpressionKind::Identifier: {
			const Binding* binding = findBinding(place);
			return binding && binding->isPointer && !binding->elementPointer;
		}
		default: return false;
	}
}

// Evaluates a place's conditions and indices once, each arm's inside its branch, and leaves in their stead
// the variables that hold them, so that the place can be taken again after the branches.
void Emitter::saveEffects(ExpressionPtr& node, std::vector<std::string>& saved) {
	const auto save = [&](Id value, uint32_t line) {
		Type type;
		type.scalar = ScalarKind::UInt;
		const Id uintType = declaredTypeOf(type);
		// Zero for the arm not taken, whose address is computed and never loaded.
		const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, uintType),
			{ static_cast<uint32_t>(spirv::StorageClass::Function), constantU32(0) });
		_builder.emit(spirv::OpStore, { variable, convertImplicit(value, uintType) });
		auto name = std::make_unique<Expression>();
		name->kind = ExpressionKind::Identifier;
		name->name = "$saved" + std::to_string(variable);
		name->line = line;
		bindLocal(name->name, variable, uintType, type);
		saved.push_back(name->name);
		return name;
	};
	if (node->kind == ExpressionKind::Comma) {
		emitExpression(*node->left);
		ExpressionPtr right = std::move(node->right);
		node = std::move(right);
		saveEffects(node, saved);
	} else if (node->kind == ExpressionKind::Conditional) {
		const Id condition = emitCondition(*node->left);
		node->left = save(condition, node->line);
		const Id trueLabel = _builder.nextId();
		const Id falseLabel = _builder.nextId();
		const Id mergeLabel = _builder.nextId();
		_builder.emit(spirv::OpSelectionMerge, { mergeLabel, kSelectionControlNone });
		terminate(spirv::OpBranchConditional, { condition, trueLabel, falseLabel });
		beginBlock(trueLabel);
		saveEffects(node->arguments[0], saved);
		terminate(spirv::OpBranch, { mergeLabel });
		beginBlock(falseLabel);
		saveEffects(node->arguments[1], saved);
		terminate(spirv::OpBranch, { mergeLabel });
		beginBlock(mergeLabel);
	} else if (node->kind == ExpressionKind::Member || node->kind == ExpressionKind::Index) {
		saveEffects(node->left, saved);
		for (ExpressionPtr& index: node->arguments) {
			if (index->kind != ExpressionKind::IntLiteral) {
				index = save(emitExpression(*index), index->line);
			}
		}
	}
}

// An element, a member, or a reference local bound to one is passed through a
// temporary copied back after the call, so a second reference argument naming
// the same storage would have its write overwritten by the stale copy. Two
// bare variables are the same pointer and alias as C++ does.
void Emitter::rejectAliasedReferenceArguments(const Expression& call, const FunctionDecl& definition,
	size_t first, const Expression* receiver) {
	struct Passed { const Expression* rootExpr; std::string root; bool temporary; std::vector<AccessStep> steps; };
	std::vector<Passed> passed;
	const auto consider = [&](const Expression& argument) {
		if (argument.kind != ExpressionKind::Identifier && argument.kind != ExpressionKind::Index
			&& argument.kind != ExpressionKind::Member) {
			return;
		}
		const Expression& root = storeRoot(argument);
		// What an overloaded operator[] refers to is copied in and out like an element, and may be any part
		// of the object the call is made on.
		if (root.kind == ExpressionKind::Identifier && throughIndexOperator(argument)) {
			passed.push_back({ &root, root.name, true, {} });
			return;
		}
		if (root.kind != ExpressionKind::Identifier || isComputedValue(argument)) {
			return;
		}
		const Binding* bound = findBinding(root);
		std::string rootName;
		std::vector<AccessStep> steps;
		accessChain(argument, rootName, steps);
		passed.push_back({ &root, root.name, argument.kind != ExpressionKind::Identifier
			|| (bound && (bound->isAddress || bound->isElement)), std::move(steps) });
	};
	if (first && receiver && definition.parameters[0].isMutableReference()) {
		consider(*receiver);
	}
	for (size_t i = 0; i < call.arguments.size(); ++i) {
		if (definition.parameters[first + i].isMutableReference()) {
			consider(*call.arguments[i]);
		} else if (isThreadMemberAddress(definition.parameters[first + i], *call.arguments[i])) {
			consider(*call.arguments[i]->left);
		}
	}

	// A copied-in element or member is stale for anything else that reads or writes the same
	// storage during the call: a pointer parameter handed the whole array, or an argument that
	// writes (assignment, a call of a helper) while naming that storage.
	const bool copiedIn = std::any_of(passed.begin(), passed.end(), [](const Passed& p) { return p.temporary; });
	if (copiedIn) {
		std::set<std::string> roots;
		// Per copied-in variable, the members its copied places start at; an empty name is the whole variable.
		std::map<std::string, std::set<std::string>> copiedMembers;
		for (const Passed& p: passed) {
			if (p.temporary) {
				roots.insert(p.root);
				const auto member = std::find_if(p.steps.begin(), p.steps.end(),
					[](const AccessStep& step) { return !step.isIndex; });
				copiedMembers[p.root].insert(member == p.steps.end() ? std::string() : member->memberName);
			}
		}
		const auto mayWrite = [&](const auto& self, const Expression& e) -> bool {
			if (e.kind == ExpressionKind::Assign) {
				return true;
			}
			// A helper writes the caller's storage only through a reference or a pointer parameter.
			if (e.kind == ExpressionKind::Call && e.left->kind == ExpressionKind::Identifier) {
				const auto takesAddress = [](const HelperFunction& helper) {
					return std::any_of(helper.definition->parameters.begin(), helper.definition->parameters.end(),
						[](const Parameter& p) { return p.isMutableReference() || p.isMemoryArrayReference() || p.type.isPointer; });
				};
				const auto overloads = _overloads.find(e.left->name);
				const auto single = _helpers.find(e.left->name);
				if (overloads != _overloads.end()
					? std::any_of(overloads->second.begin(), overloads->second.end(),
						[&](const HelperFunction* h) { return takesAddress(*h); })
					: single != _helpers.end() && takesAddress(single->second)) {
					return true;
				}
			}
			// So does a non-const operator[] called on a copied-in object, through "this", when its body may
			// write a member a copied-in place lies in. The body is read in the callee's scope, so by its shape,
			// the struct's fields and the operator's parameters alone.
			if (const StructDecl* owner = e.kind == ExpressionKind::Index ? indexOperatorOwner(e) : nullptr) {
				const FunctionDecl* callee = nullptr;
				std::map<std::string, Type> locals;
				// The type of a parameter or of a chain of members and elements of the object, when it has one
				// the declarations state.
				const auto typeOf = [&](const auto& self, const Expression& part) -> std::optional<Type> {
					const auto fieldOf = [&](const StructDecl& decl, const std::string& member) -> std::optional<Type> {
						std::string name;
						const size_t field = fieldIndexOf(decl, member, name);
						return field < decl.fields.size() ? std::optional<Type>(decl.fields[field].type) : std::nullopt;
					};
					if (part.kind == ExpressionKind::Identifier) {
						for (const Parameter& parameter: callee->parameters) {
							if (parameter.name == part.name && part.name != "this") {
								return parameter.type;
							}
						}
						const auto local = locals.find(part.name);
						return local != locals.end() ? std::optional<Type>(local->second) : std::nullopt;
					}
					if (part.kind == ExpressionKind::Member) {
						if (part.left->kind == ExpressionKind::Identifier && part.left->name == "this") {
							return fieldOf(*owner, part.memberName);
						}
						const std::optional<Type> object = self(self, *part.left);
						const StructDecl* decl = object && !object->arrayLength && !object->isPointer
							? _unit.findStruct(object->namedType) : nullptr;
						return decl ? fieldOf(*decl, part.memberName) : std::nullopt;
					}
					if (part.kind == ExpressionKind::Index) {
						std::optional<Type> object = self(self, *part.left);
						if (!object || object->isPointer || (!object->arrayLength && !object->namedType.empty())) {
							return std::nullopt;
						}
						if (!object->arrayLength) {
							Type component;
							component.scalar = object->scalar;
							return component;
						}
						object->arrayLength.reset();
						if (!object->innerArrayLengths.empty()) {
							object->arrayLength = object->innerArrayLengths.front();
							object->innerArrayLengths.erase(object->innerArrayLengths.begin());
						}
						return object;
					}
					return std::nullopt;
				};
				const auto isStruct = [](const std::optional<Type>& type) {
					return type && !type->arrayLength && !type->isPointer && !type->namedType.empty();
				};
				// A store through a chain of members and elements. The parser spells a member of the object
				// this->v, so that names the member written; a chain from "this" itself may write any, and one
				// from a bare name is the operator's own parameter or local.
				std::set<std::string> written;
				std::map<std::string, const Expression*> references;
				const auto storesTo = [&](const auto& self, const Expression& chain) -> bool {
					const Expression* node = &chain;
					while (node->kind == ExpressionKind::Member || node->kind == ExpressionKind::Index) {
						if (node->kind == ExpressionKind::Member && node->left->kind == ExpressionKind::Identifier
							&& node->left->name == "this") {
							written.insert(node->memberName);
							return false;
						}
						node = node->left.get();
					}
					if (node->kind != ExpressionKind::Identifier || node->name == "this") {
						return true;
					}
					const auto reference = references.find(node->name);
					return reference != references.end() && self(self, *reference->second);
				};
				const auto writesTo = [&](const Expression& chain) { return storesTo(storesTo, chain); };
				const auto writes = [&](const auto& self, const Expression& part) -> bool {
					if ((part.kind == ExpressionKind::Assign || (part.kind == ExpressionKind::Unary && isStep(part.unaryOperator)))
						&& writesTo(*part.left)) {
						return true;
					}
					if (part.kind == ExpressionKind::Call) {
						// A member function that is not const, a function taking a reference or a pointer, or one
						// that cannot be named here.
						const Expression& function = *part.left;
						const bool ownMember = function.kind == ExpressionKind::Member
							&& function.left->kind == ExpressionKind::Identifier && function.left->name == "this";
						// A member function of something else may write what it is called on, unless it is const.
						if (function.kind == ExpressionKind::Member && !ownMember) {
							const std::optional<Type> object = typeOf(typeOf, *function.left);
							// A member template may write as well, and is not read here.
							const std::vector<HelperFunction*> methods = isStruct(object)
								&& memberTemplatesOf(object->namedType, function.memberName).empty()
								? helpersNamed(object->namedType + "::" + function.memberName) : std::vector<HelperFunction*>();
							const bool allConst = !methods.empty() && std::none_of(methods.begin(), methods.end(),
								[](const HelperFunction* method) { return method->definition->parameters[0].isMutableReference(); });
							// Whatever its "this", it may write a place it is handed by reference or pointer.
							const bool takesPlace = std::any_of(methods.begin(), methods.end(), [](const HelperFunction* method) {
								const std::vector<Parameter>& parameters = method->definition->parameters;
								return std::any_of(parameters.begin() + 1, parameters.end(),
									[](const Parameter& p) { return p.isMutableReference() || p.isMemoryArrayReference() || p.type.isPointer; }); });
							// One that cannot be named may write any place among its arguments.
							const bool unnamedWrites = methods.empty() && std::any_of(part.arguments.begin(), part.arguments.end(),
								[&](const ExpressionPtr& argument) {
									return (argument->kind == ExpressionKind::Identifier || argument->kind == ExpressionKind::Member
										|| argument->kind == ExpressionKind::Index) && writesTo(*argument); });
							if (takesPlace || unnamedWrites || (!allConst && writesTo(*function.left))) {
								return true;
							}
						} else if (function.kind != ExpressionKind::Identifier && !ownMember) {
							return true;
						}
						if (function.kind == ExpressionKind::Identifier || ownMember) {
							const std::string& name = ownMember ? function.memberName : function.name;
							if (!memberTemplatesOf(owner->name, name).empty()) {
								return true;
							}
							std::vector<HelperFunction*> named = helpersNamed(owner->name + "::" + name);
							if (named.empty() && !ownMember) {
								named = helpersNamed(name);
							}
							const std::string library = builtinCalleeName(name);
							// The library functions with an output parameter store to the place it is given.
							const bool output = named.empty() && (library == "sincos" || library == "modf" || library == "frexp");
							if (output && std::any_of(part.arguments.begin(), part.arguments.end(),
									[&](const ExpressionPtr& argument) {
										return (argument->kind == ExpressionKind::Identifier || argument->kind == ExpressionKind::Member
											|| argument->kind == ExpressionKind::Index) && writesTo(*argument); })) {
								return true;
							}
							if (named.empty() ? library.find("atomic_") != std::string::npos
									|| !(isMSLBuiltinName(library) || findMathBuiltin(library))
								: std::any_of(named.begin(), named.end(), [](const HelperFunction* helper) {
									return std::any_of(helper->definition->parameters.begin(), helper->definition->parameters.end(),
										[](const Parameter& p) { return p.isMutableReference() || p.isMemoryArrayReference() || p.type.isPointer; }); })) {
								return true;
							}
						}
					}
					// An element of a struct is its operator[], and an operator on a struct may be a member: each
					// may write the struct it is applied to.
					if (part.kind == ExpressionKind::Index) {
						const std::optional<Type> object = typeOf(typeOf, *part.left);
						if (!object || (isStruct(object) && writesTo(*part.left))) {
							return true;
						}
					}
					if (part.kind == ExpressionKind::Binary || part.kind == ExpressionKind::Unary) {
						for (const Expression* operand: { part.left.get(), part.right.get() }) {
							if (operand && isStruct(typeOf(typeOf, *operand)) && writesTo(*operand)) {
								return true;
							}
						}
					}
					for (const Expression* child: { part.left.get(), part.right.get() }) {
						if (child && part.kind != ExpressionKind::Call && self(self, *child)) return true;
					}
					return std::any_of(part.arguments.begin(), part.arguments.end(),
						[&](const ExpressionPtr& argument) { return self(self, *argument); });
				};
				const Expression& object = storeRoot(*e.left);
				const std::vector<HelperFunction*> ops = helpersNamed(owner->name + "::operator[]");
				if (object.kind == ExpressionKind::Identifier && roots.count(object.name)
					&& std::any_of(ops.begin(), ops.end(), [&](const HelperFunction* op) {
						callee = op->definition;
						const Statement* body = callee->body.get();
						if (!callee->parameters[0].isMutableReference()) {
							return false;
						}
						written.clear();
						locals.clear();
						references.clear();
						// Every statement of the body is read; one this does not know counts as a write.
						const auto statementWrites = [&](const auto& self, const Statement& statement) -> bool {
							const auto declares = [&](const VariableDeclaration& local) {
								locals[local.name] = local.type;
								if (local.isReference && local.initializer) {
									references[local.name] = local.initializer.get();
								}
								return (local.isReference && !local.initializer)
									|| (local.initializer && writes(writes, *local.initializer));
							};
							switch (statement.kind) {
								case StatementKind::Compound:
									return std::any_of(statement.children.begin(), statement.children.end(),
										[&](const StatementPtr& child) { return self(self, *child); });
								case StatementKind::DeclarationStatement:
									return !statement.declaration || !statement.children.empty() || declares(*statement.declaration);
								case StatementKind::If:
									return !statement.expression || writes(writes, *statement.expression)
										|| (statement.thenBranch && self(self, *statement.thenBranch))
										|| (statement.elseBranch && self(self, *statement.elseBranch));
								case StatementKind::For:
									return (statement.forInitializer && declares(*statement.forInitializer))
										|| (statement.expression && writes(writes, *statement.expression))
										|| (statement.forCondition && writes(writes, *statement.forCondition))
										|| (statement.forIncrement && writes(writes, *statement.forIncrement))
										|| (statement.forBody && self(self, *statement.forBody));
								case StatementKind::While:
									return (statement.whileCondition && writes(writes, *statement.whileCondition))
										|| (statement.whileBody && self(self, *statement.whileBody));
								case StatementKind::Switch:
									return (statement.expression && writes(writes, *statement.expression))
										|| std::any_of(statement.switchPreamble.begin(), statement.switchPreamble.end(),
											[&](const StatementPtr& child) { return self(self, *child); })
										|| std::any_of(statement.switchCases.begin(), statement.switchCases.end(),
											[&](const SwitchCase& label) {
												return std::any_of(label.body.begin(), label.body.end(),
													[&](const StatementPtr& child) { return self(self, *child); }); });
								case StatementKind::ExpressionStatement:
								case StatementKind::Return:
									return statement.expression && writes(writes, *statement.expression);
								case StatementKind::Break:
								case StatementKind::Continue:
									return false;
								default:
									return true;
							}
						};
						if (!body || statementWrites(statementWrites, *body)) {
							return true;
						}
						// Called on a member of the variable, anything written is inside that member; called on
						// the variable or an element of it, the members written are the variable's own.
						const Expression* inMember = nullptr;
						for (const Expression* node = e.left.get(); node != &object; node = node->left.get()) {
							inMember = node->kind == ExpressionKind::Member ? node : inMember;
						}
						const std::set<std::string>& copied = copiedMembers[object.name];
						if (inMember) {
							return !written.empty() && (copied.count(std::string()) || copied.count(inMember->memberName));
						}
						return !written.empty() && (copied.count(std::string())
							|| std::any_of(written.begin(), written.end(),
								[&](const std::string& member) { return copied.count(member) > 0; })); })) {
					return true;
				}
			}
			for (const Expression* child: { e.left.get(), e.right.get() }) {
				if (child && self(self, *child)) return true;
			}
			return std::any_of(e.arguments.begin(), e.arguments.end(),
				[&](const ExpressionPtr& a) { return self(self, *a); });
		};
		for (size_t i = 0; i < call.arguments.size(); ++i) {
			const Parameter& parameter = definition.parameters[first + i];
			if (parameter.isMutableReference() || isThreadMemberAddress(parameter, *call.arguments[i])) {
				continue;
			}
			std::set<std::string> names;
			collectIdentifiers(*call.arguments[i], names, false);
			bool sharesRoot = std::any_of(names.begin(), names.end(),
				[&](const std::string& n) { return roots.count(n) > 0; });
			// A pointer local names its array or variable under another name.
			if (parameter.type.isPointer && parameter.type.addressSpace == AddressSpace::Thread) {
				if (const auto value = arrayPointerValue(*call.arguments[i], false)) {
					const Id base = _bindings.at(value->base).id;
					sharesRoot = sharesRoot || std::any_of(roots.begin(), roots.end(), [&](const std::string& n) {
						const auto found = _bindings.find(n);
						return found != _bindings.end() && found->second.id == base;
					});
				}
			}
			if (((parameter.type.isPointer || parameter.isMemoryArrayReference()) && sharesRoot) || mayWrite(mayWrite, *call.arguments[i])) {
				throw CompileError("the call to \"" + definition.name + "\" passes an element or member through "
					"a reference parameter, and another argument reads or writes the same storage "
					"(a pointer to it, or an expression with side effects); the reference is a copy "
					"that is written back after the call, so that is not lowered yet");
			}
		}
	}

	// Two places of one variable that no run can make the same (different members, or different
	// literal indices at the first step they differ) are separate copies in and out, so the callee
	// cannot tell them from two variables. One that is a prefix of the other, or a dynamic index,
	// may overlap and stays refused.
	const auto disjoint = [](const std::vector<AccessStep>& a, const std::vector<AccessStep>& b) {
		for (size_t k = 0; k < a.size() && k < b.size(); ++k) {
			if (a[k].isDereference || a[k].isArrow || b[k].isDereference || b[k].isArrow
				|| a[k].isIndex != b[k].isIndex) {
				return false;
			}
			if (!a[k].isIndex) {
				if (a[k].memberName != b[k].memberName) {
					return true;
				}
				continue;
			}
			const bool literals = a[k].index->kind == ExpressionKind::IntLiteral
				&& b[k].index->kind == ExpressionKind::IntLiteral;
			if (!literals) {
				return false;
			}
			if (a[k].index->intValue != b[k].index->intValue) {
				return true;
			}
		}
		return false;
	};

	for (size_t i = 0; i < passed.size(); ++i) {
		for (size_t j = i + 1; j < passed.size(); ++j) {
			const Binding* bi = findBinding(*passed[i].rootExpr);
			const Binding* bj = findBinding(*passed[j].rootExpr);
			const bool sameBinding = bi && bj && bi->id != InvalidId
				&& bi->storageClass == spirv::StorageClass::Function
				&& bj->storageClass == spirv::StorageClass::Function
				&& bi->id == bj->id;
			const bool sameRoot = (passed[i].root == passed[j].root
				&& passed[i].rootExpr->fileScope == passed[j].rootExpr->fileScope) || sameBinding;
			const bool viaAddress = (passed[i].temporary || passed[j].temporary)
				&& ((bi && bi->isAddress) || (bj && bj->isAddress));
			const bool apart = sameRoot && !viaAddress && disjoint(passed[i].steps, passed[j].steps);
			if (!apart && ((sameRoot && (passed[i].temporary || passed[j].temporary)) || viaAddress)) {
				throw CompileError("the call to \"" + definition.name + "\" passes the same variable "
					"through two reference parameters, one of them as a member or element, and the two "
					"places may overlap (one holds the other, or an index is not a literal); that is "
					"not lowered yet");
			}
		}
	}
}

} // namespace mslc

namespace mslc {

// A device or constant pointer local. It is a Function variable holding a
// PhysicalStorageBuffer pointer to one element, the way a helper's pointer
// parameter is, so it can be assigned, stepped and compared; each use loads it.
void Emitter::declarePointerLocal(const VariableDeclaration& declaration, const Type& type) {
	if (type.arrayLength || !type.innerArrayLengths.empty()) {
		throw CompileError("an array of pointers (\"" + declaration.name + "\") is not lowered yet");
	}
	if (type.storageScalar() == ScalarKind::Bool && type.namedType.empty()) {
		throw CompileError("a bool pointer local (\"" + declaration.name + "\") is not lowered yet");
	}
	const Id pointee = bufferParamTypes(type).first;
	const Id stored = type.scalar == ScalarKind::BFloat && type.namedType.empty()
		? _types.boolStorage(pointee) : pointee;
	const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Function,
			_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, stored)),
		{ static_cast<uint32_t>(spirv::StorageClass::Function) });

	Binding bound;
	bound.id = variable;
	bound.isPointer = true;
	bound.pointeeType = pointee;
	bound.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
	bound.structType = type.namedType.empty() ? nullptr : _unit.findStruct(type.namedType);
	bound.elementPointer = true;
	bound.pointerVariable = true;
	bound.pointerConst = type.isPointerConst;
	bound.readOnly = type.isConst || type.addressSpace == AddressSpace::Constant;
	bound.pointeeMsl = type;
	bound.pointeeMsl.isPointer = false;
	bound.pointeeMsl.isConst = false;

	Id initial = InvalidId;
	if (declaration.initializer) {
		Parameter parameter;
		parameter.type = type;
		parameter.name = declaration.name;
		// "T *p(q)" initialises as "T *p = q" does. A static_cast to another type stays as written.
		const Expression* from = declaration.initializer.get();
		if (from->kind == ExpressionKind::Construct && from->convertsOnly && !from->isPointerCast
			&& from->constructType && from->constructType->isPointer && from->arguments.size() == 1
			&& typeName(*from->constructType) == typeName(type)) {
			from = from->arguments.front().get();
		}
		initial = bufferPointerArgument(*from, parameter, "the initialiser of the pointer \"" + declaration.name + "\"");
	}
	_bindings[declaration.name] = bound;
	if (initial != InvalidId) {
		_builder.emit(spirv::OpStore, { variable, initial });
	}
}

// p = q, p += n and p -= n on a pointer local; p++ and ++p as a statement come
// here as p += 1.
bool Emitter::assignPointerLocal(const Expression& left, const Expression& right,
	std::optional<BinaryOperator> compound) {
	if (left.kind != ExpressionKind::Identifier || left.fileScope) {
		return false;
	}
	const Binding* found = findBinding(left);
	if (!found || !found->pointerVariable) {
		return false;
	}
	const Binding binding = *found;
	if (binding.pointerConst) {
		throw CompileError("cannot assign to the pointer \"" + left.name + "\", which is const");
	}
	Id value = InvalidId;
	if (!compound) {
		Parameter parameter;
		parameter.type = binding.pointeeMsl;
		parameter.type.isPointer = true;
		parameter.type.isConst = binding.pointeeMsl.isConst || binding.readOnly;
		parameter.name = left.name;
		value = bufferPointerArgument(right, parameter, "the value assigned to the pointer \"" + left.name + "\"");
	} else if (*compound == BinaryOperator::Add || *compound == BinaryOperator::Subtract) {
		value = pointerStep(binding, InvalidId, &right, *compound == BinaryOperator::Subtract);
	} else {
		throw CompileError("only = += and -= apply to the pointer \"" + left.name + "\"");
	}
	_builder.emit(spirv::OpStore, { binding.id, value });
	return true;
}

// d.p = s.p: the address the right side names, stored where the struct holds the member.
void Emitter::assignPointerMember(const Expression& left, const Expression& right,
	std::optional<BinaryOperator> compound) {
	const Type type = *pointerMemberType(left);
	const std::string quoted = "the pointer member \"" + left.memberName + "\"";
	if (compound) {
		throw CompileError("only = applies to " + quoted);
	}
	if (type.isPointerConst) {
		throw CompileError("cannot assign to " + quoted + ", which is const");
	}
	requireStorable(left);
	// The pointer is part of its struct, so the struct says whether it can be written, not the pointee.
	if (readOnlyRoot(storeRoot(*left.left))) {
		throw CompileError("cannot assign to " + quoted + " of a struct in the constant address space or "
			"declared const");
	}
	Parameter parameter;
	parameter.type = type;
	parameter.name = left.memberName;
	Id value = bufferPointerArgument(right, parameter, "the value assigned to " + quoted);
	Id slotType = InvalidId;
	const Id address = emitMemberAddress(left, slotType);
	// A pointer to a struct is held as its address, any other as a pointer to the whole buffer.
	value = type.namedType.empty()
		? _builder.emitTyped(spirv::OpBitcast, slotType, { value })
		: _builder.emitTyped(spirv::OpConvertPtrToU, _types.scalar(ScalarKind::ULong), { value });
	storeIntoBuffer(address, value);
}

// p == q, p != q, p < q and so on between two pointers into buffers: the
// addresses compared as 64-bit integers.
std::optional<Id> Emitter::emitPointerComparison(const Expression& expression) {
	uint16_t opcode = 0;
	switch (expression.binaryOperator) {
		case BinaryOperator::Equal: opcode = spirv::OpIEqual; break;
		case BinaryOperator::NotEqual: opcode = spirv::OpINotEqual; break;
		case BinaryOperator::Less: opcode = spirv::OpULessThan; break;
		case BinaryOperator::LessEqual: opcode = spirv::OpULessThanEqual; break;
		case BinaryOperator::Greater: opcode = spirv::OpUGreaterThan; break;
		case BinaryOperator::GreaterEqual: opcode = spirv::OpUGreaterThanEqual; break;
		default: return std::nullopt;
	}
	const Expression& left = *expression.left;
	const Expression& right = *expression.right;
	const bool equality = expression.binaryOperator == BinaryOperator::Equal
		|| expression.binaryOperator == BinaryOperator::NotEqual;
	// p == nullptr, 0 != p and the like: the other side converted to bool, negated for ==.
	for (const auto& [null, other]: { std::pair(&right, &left), std::pair(&left, &right) }) {
		if (!equality || !isNullPointerConstant(*null)) {
			continue;
		}
		if (const std::optional<Id> truth = emitPointerTruth(*other)) {
			return expression.binaryOperator == BinaryOperator::NotEqual ? *truth
				: _builder.emitTyped(spirv::OpLogicalNot, _boolType, { *truth });
		}
	}
	const bool leftPointer = pointerForm(left);
	const bool rightPointer = pointerForm(right);
	if (!leftPointer || !rightPointer) {
		if ((leftPointer || rightPointer) && !operatorCall(expression)) {
			throw CompileError("a pointer is compared with another pointer, and with nullptr or a literal 0 by "
				"== and != only");
		}
		return std::nullopt;
	}
	const Binding& root = *pointerRoot(left);
	Id sides[2];
	const Expression* operands[2] = { &left, &right };
	for (int i = 0; i < 2; ++i) {
		sides[i] = pointerAddress(*operands[i], root, "an operand of a pointer comparison");
	}
	return _builder.emitTyped(opcode, _boolType, { sides[0], sides[1] });
}

// A pointer-valued expression that is not a name, such as p - 1 or p++, bound as a helper's pointer
// parameter is: the value is the element it points at, so the access chain built on it indexes or
// reaches into that element.
Binding Emitter::pointerTempBinding(const Expression& expression) {
	const Binding* root = pointerRoot(expression);
	Parameter parameter;
	parameter.type = root->pointeeMsl;
	parameter.type.isPointer = true;
	parameter.type.isConst = true;
	parameter.type.coherent = true;
	parameter.name = "pointer";
	const Id value = bufferPointerArgument(expression, parameter, "a pointer expression");
	Binding bound;
	bound.id = value;
	bound.isPointer = true;
	bound.pointeeType = root->pointeeType;
	bound.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
	bound.structType = root->structType;
	bound.elementPointer = true;
	bound.readOnly = root->readOnly;
	bound.pointeeMsl = root->pointeeMsl;
	return bound;
}

// The name a pointer expression is bound to for the statement being emitted, or none when the expression
// is not a pointer form.
const Expression* Emitter::pointerTailRoot(const Expression& tail) {
	if (!pointerForm(tail)) {
		return nullptr;
	}
	const auto known = _pointerTempOf.find(&tail);
	if (known != _pointerTempOf.end()) {
		return known->second;
	}
	Binding bound = pointerTempBinding(tail);
	_pointerTemps.emplace_back();
	Expression& name = _pointerTemps.back();
	name.kind = ExpressionKind::Identifier;
	name.name = "<pointer " + std::to_string(_pointerTemps.size()) + ">";
	name.line = tail.line;
	_bindings[name.name] = std::move(bound);
	_pointerTempOf[&tail] = &name;
	return &name;
}

} // namespace mslc
