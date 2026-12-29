#include "sema/emitter.h"

namespace mslc {

// A struct value that is computed rather than named: S{...}, a call, or a conditional with
// such an arm. A conditional of named arms may yield a place, so it is not one.
bool Emitter::isComputedValue(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::Identifier: return false;
		case ExpressionKind::Member: return isComputedValue(*expression.left);
		case ExpressionKind::Index: return indexOperatorOwner(expression) != nullptr || isComputedValue(*expression.left);
		case ExpressionKind::Comma: return isComputedValue(*expression.right);
		// One prvalue arm makes the whole conditional a prvalue.
		case ExpressionKind::Conditional:
			return isComputedValue(*expression.arguments[0]) || isComputedValue(*expression.arguments[1]);
		case ExpressionKind::Call:
		case ExpressionKind::InitList: return true;
		case ExpressionKind::Binary:
		case ExpressionKind::Unary:
		case ExpressionKind::Assign: return operatorCall(expression) != nullptr;
		default: return false;
	}
}

// A member or element of a computed value: a prvalue, so nothing can be stored to it
// or bound to a reference.
bool Emitter::isTemporaryPart(const Expression& target) {
	return (target.kind == ExpressionKind::Member || target.kind == ExpressionKind::Index)
		&& isComputedValue(target);
}

// The messages for a place that is a member of a conditional or comma whose arms are
// named: Apple takes them, mslc does not lower them.
void rejectPlaceThroughConditional(const Expression& target, const char* what) {
	if (target.kind != ExpressionKind::Member && target.kind != ExpressionKind::Index) {
		return;
	}
	const Expression* root = &target;
	while (root->kind == ExpressionKind::Member || root->kind == ExpressionKind::Index) {
		root = root->left.get();
	}
	if (root->kind == ExpressionKind::Conditional) {
		throw CompileError(std::string(what) + " a member or element of a conditional expression is not "
			"supported; use the variable in an if instead");
	}
	if (root->kind == ExpressionKind::Comma) {
		throw CompileError(std::string(what) + " a member or element of a comma expression is not "
			"lowered yet; use its right operand on its own");
	}
}

// The variable a non-const reference parameter names: the caller's own, so a
// store in the helper is a store to it. Only a place in the thread's own
// storage can be passed, since the parameter is a pointer into it.
Id Emitter::referenceArgument(const Expression& argument, const Parameter& parameter,
	const std::string& function, size_t position, std::vector<std::pair<Id, Id>>& copyOuts, Id preAddress) {
	// mut(a[1]): what a[1] refers to through an overloaded operator[] is the place the parameter names.
	if (const Expression* place = bindIndexOperatorPlace(argument, IndexPlace::Reference)) {
		return referenceArgument(*place, parameter, function, position, copyOuts, InvalidId);
	}
	const std::string what = "argument " + std::to_string(position) + " of the call to \"" + function + "\"";
	if (argument.kind != ExpressionKind::Identifier && argument.kind != ExpressionKind::Index
		&& argument.kind != ExpressionKind::Member) {
		throw CompileError(what + " has to be a variable, an element or a member: parameter \""
			+ parameter.name + "\" is a reference to it");
	}
	if (bindsTemporary(argument)) {
		throw CompileError("no matching function for call to \"" + function + "\": " + what
			+ " is a temporary, which parameter \"" + parameter.name + "\" cannot bind as a reference");
	}
	if (isVectorComponent(argument)) {
		throw CompileError(what + " is a component of a vector, which a reference parameter cannot "
			"name (Apple refuses it too)");
	}
	rejectPlaceThroughConditional(argument, "passing by reference");

	const Expression& root = storeRoot(argument);
	if (root.kind == ExpressionKind::Identifier && isComputedValue(argument)) {
		throw CompileError(what + " is a member or element of a temporary, which parameter \""
			+ parameter.name + "\" cannot bind as a reference");
	}
	if (root.kind == ExpressionKind::Identifier) {
		const Binding* binding = findBinding(root);
		if (((binding && binding->readOnly) || (!binding && _constants.count(root.name))
			|| hasConstMember(argument)) && !parameter.type.isConst) {
			throw CompileError(what + " is const or in constant memory, and parameter \""
				+ parameter.name + "\" is a reference that can change it");
		}
	}

	const Id address = preAddress != InvalidId ? preAddress : emitPlaceAddress(argument);
	const auto storageClass = _types.storageClassOf(_builder.typeOf(address));
	const bool payload = parameter.type.addressSpace == AddressSpace::ObjectData
		&& storageClass == spirv::StorageClass::TaskPayloadWorkgroupEXT;
	if ((!storageClass || *storageClass != spirv::StorageClass::Function) && !payload) {
		throw CompileError(what + " is not a variable of this function; a reference parameter takes "
			"a local, a member of one, or a reference parameter of the caller");
	}
	if (valueTypeAt(address) != declaredTypeOf(parameter.type)
		|| (parameter.type.enumName == "metal::component") != isComponentValue(argument)) {
		throw CompileError(what + " is not the type of parameter \"" + parameter.name + "\", "
			+ typeName(parameter.type) + "; a conversion would make a temporary");
	}

	// A function parameter has to be a pointer to a variable, which an element
	// or a member of one is not, so those go through a temporary copied back
	// after the call. The caller copies in, once every argument has run.
	if (const Binding* named = findBinding(argument); !payload && named && !named->isAddress && !named->isElement) {
		return address;
	}

	const Id type = declaredTypeOf(parameter.type);
	const Id temporary = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Function, type),
		{ static_cast<uint32_t>(spirv::StorageClass::Function) });
	_copyPlaces[temporary] = address;
	copyOuts.emplace_back(address, temporary);
	return temporary;
}

// Whether a name, an element or a member lives in the constant address space: a constant buffer, a
// file-scope constant, or a constant reference parameter of the function being emitted.
bool Emitter::inConstantSpace(const Expression& place) {
	if (isComputedValue(place)) { return false; }
	const Expression& root = storeRoot(place);
	if (const Type* pointer = pointerMemberType(root)) {
		return pointer->addressSpace == AddressSpace::Constant;
	}
	if (root.kind != ExpressionKind::Identifier) { return false; }
	const auto& table = root.fileScope ? _fileScopeBound : _bindings;
	if (const auto binding = table.find(root.name); binding != table.end()) {
		return binding->second.pointeeMsl.addressSpace == AddressSpace::Constant;
	}
	return _constants.count(root.name) > 0;
}

// The same for device memory: a device buffer, or what a device pointer or reference reaches.
bool Emitter::inDeviceSpace(const Expression& place) {
	if (isComputedValue(place)) { return false; }
	const Expression& root = storeRoot(place);
	if (const Type* pointer = pointerMemberType(root)) {
		return pointer->addressSpace == AddressSpace::Device;
	}
	// *(p + 1): the pointer the expression starts from.
	if (root.kind != ExpressionKind::Identifier && pointerForm(root)) {
		const Binding* pointed = pointerRoot(root);
		return pointed && pointed->pointeeMsl.addressSpace == AddressSpace::Device;
	}
	if (root.kind != ExpressionKind::Identifier || root.fileScope) { return false; }
	const auto binding = _bindings.find(root.name);
	return binding != _bindings.end() && binding->second.pointeeMsl.addressSpace == AddressSpace::Device;
}

// The same for threadgroup memory: a threadgroup variable or array, or what a threadgroup pointer reaches.
bool Emitter::inThreadgroupSpace(const Expression& place) {
	if (isComputedValue(place)) { return false; }
	const Expression& root = storeRoot(place);
	if (const Type* pointer = pointerMemberType(root)) {
		return pointer->addressSpace == AddressSpace::Threadgroup;
	}
	if (root.kind != ExpressionKind::Identifier || root.fileScope) { return false; }
	const auto binding = _bindings.find(root.name);
	return binding != _bindings.end() && (binding->second.storageClass == spirv::StorageClass::Workgroup
		|| binding->second.pointeeMsl.addressSpace == AddressSpace::Threadgroup);
}

// The type a name, an element or a member has, as the source spelled it; a buffer pointer counts as an
// array. Nothing for an expression that is not one of these.
std::optional<Type> Emitter::placeType(const Expression& place) {
	switch (place.kind) {
		case ExpressionKind::Identifier: {
			// "::x" is the file-scope x, whatever local hides it.
			const auto binding = place.fileScope ? _bindings.end() : _bindings.find(place.name);
			if (binding != _bindings.end()) {
				Type type = binding->second.pointeeMsl;
				if (binding->second.isBuffer) {
					if (type.arrayLength) {
						type.innerArrayLengths.insert(type.innerArrayLengths.begin(), *type.arrayLength);
					}
					type.arrayLength = 1;
				}
				return type;
			}
			for (const VariableDeclaration& global: _unit.globals) {
				if (global.name == place.name) {
					return global.type;
				}
			}
			return std::nullopt;
		}
		case ExpressionKind::Member: {
			// A member of "::s" finds its struct from the file-scope s, not the local that hides it.
			const Expression* root = place.left.get();
			while (root->kind == ExpressionKind::Member || root->kind == ExpressionKind::Index) {
				root = root->left.get();
			}
			const StructDecl* decl = nullptr;
			if (root->kind == ExpressionKind::Identifier && root->fileScope) {
				const std::optional<Type> owner = placeType(*place.left);
				decl = owner && !owner->isPointer ? _unit.findStruct(owner->namedType) : nullptr;
			} else {
				decl = structOf(*place.left);
			}
			if (!decl) {
				return std::nullopt;
			}
			std::string name;
			const size_t field = fieldIndexOf(*decl, place.memberName, name);
			return field == decl->fields.size() ? std::nullopt : std::optional<Type>(decl->fields[field].type);
		}
		case ExpressionKind::Index: {
			if (const StructDecl* owner = indexOperatorOwner(place)) {
				return place.arguments.size() != 1 ? std::nullopt : commonIndexOperatorReturnType(*owner);
			}
			std::optional<Type> type = placeType(*place.left);
			if (!type) {
				return std::nullopt;
			}
			// An index of a pointer member, s.p[i] or *s.p, is its pointee.
			if (type->isPointer) {
				type->isPointer = false;
				return type;
			}
			if (type->arrayLength) {
				type->dropOuterDimension();
			} else if (type->isMatrix()) {
				type->matrixColumns = 0;
			} else if (type->vectorWidth > 1) {
				type->vectorWidth = 0;
			} else {
				return std::nullopt;
			}
			return type;
		}
		default: return std::nullopt;
	}
}

// The type a sizeof operand that is a name, an element or a member has, as the source spelled it:
// a packed vector is 12 bytes where the value of one is a float3 of 16. A swizzle of a vector
// place is an unpacked vector of its length.
std::optional<Type> Emitter::sizeofPlaceType(const Expression& place) {
	if (place.kind == ExpressionKind::Member && !structOf(*place.left)) {
		std::optional<Type> base = isComputedValue(*place.left)
			? sizeofExpressionType(*place.left) : sizeofPlaceType(*place.left);
		if (base && !base->namedType.empty() && !base->isPointer) {
			// structOf found the struct of a local that hides "::name"; placeType reads the file-scope one.
			if (const std::optional<Type> type = placeType(place)) {
				return type;
			}
			// A member of a value only typed here, as the result of a function template.
			const StructField* field = isComputedValue(*place.left) ? typedMember(place) : nullptr;
			return field ? std::optional<Type>(field->type) : std::nullopt;
		}
		const size_t lanes = place.memberName.size();
		if (!base || !base->isVector() || base->isMatrix() || base->arrayLength || base->isPointer
			|| lanes < 1 || lanes > 4) {
			return std::nullopt;
		}
		// Letters of one set, each naming a component the vector has.
		const std::string letters = place.memberName.find_first_of("xyzw") == 0 ? "xyzw" : "rgba";
		for (const char letter: place.memberName) {
			const size_t index = letters.find(letter);
			if (index == std::string::npos || index >= base->vectorWidth) {
				return std::nullopt;
			}
		}
		base->isPacked = false;
		base->vectorWidth = lanes > 1 ? static_cast<uint32_t>(lanes) : 0;
		return base;
	}
	if ((place.kind == ExpressionKind::Member || place.kind == ExpressionKind::Index)
		&& isComputedValue(*place.left) && !sizeofExpressionType(*place.left)) return std::nullopt;
	return placeType(place);
}

// An enumerator, or a comma or a conditional of two that yields one: a value of the enum's type, which the walk
// reads as its underlying integer.
static bool isEnumerator(const Expression& expression) {
	switch (expression.kind) {
		case ExpressionKind::IntLiteral: return !expression.enumName.empty();
		case ExpressionKind::Comma: return isEnumerator(*expression.right);
		case ExpressionKind::Conditional:
			return expression.arguments.size() == 2
				&& isEnumerator(*expression.arguments[0]) && isEnumerator(*expression.arguments[1]);
		default: return false;
	}
}

// An address, or one moved by an integer: &x, &x + 1, 1 + &x.
static bool isAddressExpression(const Expression& expression) {
	if (expression.kind == ExpressionKind::Unary) {
		return expression.unaryOperator == UnaryOperator::AddressOf;
	}
	return expression.kind == ExpressionKind::Binary
		&& (expression.binaryOperator == BinaryOperator::Add || expression.binaryOperator == BinaryOperator::Subtract)
		&& (isAddressExpression(*expression.left)
			|| (expression.binaryOperator == BinaryOperator::Add && isAddressExpression(*expression.right)));
}

// The type of a sizeof operand worked out from the source alone, by C's rules, without building a
// value: nothing in the operand runs or is emitted. A packed vector keeps its packed type through
// the unary and binary operators (Apple: sizeof is 12). Nothing for an operand whose type is not
// certain, so the caller refuses it rather than guess.
std::optional<Type> Emitter::sizeofExpressionType(const Expression& expression) {
	const auto plain = [](const Type& type) {
		return !type.isPointer && !type.arrayLength && !type.isMatrix() && type.namedType.empty()
			&& type.enumName.empty() && type.resource == ResourceKind::None && !type.isAtomic
			&& !type.isAuto && type.scalar != ScalarKind::Void && type.scalar != ScalarKind::Double;
	};
	const auto scalarOf = [](ScalarKind kind) { Type type; type.scalar = kind; return type; };
	// A lowered call has its callee's return type, which the walk below cannot always find. An unpacked one is
	// taken only with every argument typed: a T deduced from an untyped one may have lost its packing.
	const auto built = _operatorCalls.find(&expression);
	const Expression& call = built == _operatorCalls.end() ? expression : *built->second->call;
	if (call.calledType) {
		if (call.calledType->isPacked || std::all_of(call.arguments.begin(), call.arguments.end(),
				[&](const ExpressionPtr& argument) { return sizeofExpressionType(*argument).has_value(); })) {
			return call.calledType;
		}
		return std::nullopt;
	}
	// The integer promotions: anything narrower than an int, a bool included, is an int.
	const auto promoted = [&](Type type) {
		if (type.vectorWidth == 0 && !isFloatKind(type.scalar)
			&& (type.scalar == ScalarKind::Bool || promotedKind(type.scalar) != type.scalar)) {
			type.scalar = ScalarKind::Int;
		}
		return type;
	};
	// The usual arithmetic conversions of two scalar kinds: a float beats an integer and a float is
	// the wider of the two, then C's integer rules.
	const auto commonKind = [](ScalarKind left, ScalarKind right) {
		const bool leftFloat = isFloatKind(left);
		const bool rightFloat = isFloatKind(right);
		if (left == ScalarKind::BFloat || right == ScalarKind::BFloat) {
			return left == ScalarKind::Float || right == ScalarKind::Float ? ScalarKind::Float : ScalarKind::BFloat;
		}
		if (leftFloat || rightFloat) {
			return leftFloat && rightFloat ? (left == ScalarKind::Float || right == ScalarKind::Float
				? ScalarKind::Float : ScalarKind::Half) : leftFloat ? left : right;
		}
		const auto promoteInt = [](ScalarKind kind) {
			return kind == ScalarKind::Bool ? ScalarKind::Int : promotedKind(kind);
		};
		return commonIntegerKind(promoteInt(left), promoteInt(right));
	};
	// What a binary operator of two plain arithmetic operands gives: scalars meet in the usual
	// conversions; two vectors of one element type and width give the left one's type, packed or
	// not (Apple: packed - float3 is 12, float3 - packed is 16); a vector beside a scalar is the vector, packed or
	// not, the scalar converting to its element unless it is floating and the element is not (Apple refuses
	// int3 * 2.0f); anything else is not modelled.
	const auto arithmetic = [&](const Type& left, const Type& right) -> std::optional<Type> {
		if (left.isScalar() && right.isScalar()) {
			return scalarOf(commonKind(left.scalar, right.scalar));
		}
		if (left.isScalar() != right.isScalar()) {
			const Type& scalar = left.isScalar() ? left : right;
			const Type& vector = left.isScalar() ? right : left;
			// No float or half converts to the element of a bfloat vector.
			return vector.scalar == ScalarKind::Bool || (isFloatKind(scalar.scalar) && !isFloatKind(vector.scalar))
				|| (vector.scalar == ScalarKind::BFloat && scalar.scalar != ScalarKind::BFloat && isFloatKind(scalar.scalar))
				? std::nullopt : std::optional<Type>(vector);
		}
		if (left.scalar != right.scalar || left.scalar == ScalarKind::Bool || left.vectorWidth != right.vectorWidth) {
			return std::nullopt;
		}
		return left;
	};

	// What a binary operator gives for operands of these types, or nothing where the operator does not
	// take them (a shift or a remainder of a float) or the result is not modelled.
	const auto integer = [&](const Type& type) { return plain(type) && type.isScalar() && !isFloatKind(type.scalar); };
	// Two pointers to one type in one address space, whatever const says.
	const auto samePointee = [](const Type& left, const Type& right) {
		return left.isPointer && right.isPointer && !left.arrayLength && !right.arrayLength
			&& left.scalar == right.scalar && left.namedType == right.namedType && left.vectorWidth == right.vectorWidth
			&& left.matrixColumns == right.matrixColumns && left.isPacked == right.isPacked
			&& left.addressSpace == right.addressSpace;
	};
	const auto binaryType = [&](BinaryOperator op, const Type& left, const Type& right) -> std::optional<Type> {
		// A pointer moved by an integer is that pointer.
		const bool offset = op == BinaryOperator::Add || op == BinaryOperator::Subtract;
		if (offset && left.isPointer && !left.arrayLength && integer(right)) {
			return left;
		}
		if (op == BinaryOperator::Add && right.isPointer && !right.arrayLength && integer(left)) {
			return right;
		}
		// The distance between two pointers to one type is a ptrdiff_t.
		if (op == BinaryOperator::Subtract && samePointee(left, right)) {
			return scalarOf(ScalarKind::Long);
		}
		if (!plain(left) || !plain(right)) {
			return std::nullopt;
		}
		switch (op) {
			case BinaryOperator::Less: case BinaryOperator::LessEqual: case BinaryOperator::Greater:
			case BinaryOperator::GreaterEqual: case BinaryOperator::Equal: case BinaryOperator::NotEqual:
				// A comparison with a vector is a bool vector of the arithmetic result's width, packed as it is
				// (Apple: sizeof(pk > v) is 3, sizeof(v > pk) is 4).
				if (!left.isScalar() || !right.isScalar()) {
					std::optional<Type> compared = arithmetic(left, right);
					if (compared) {
						compared->scalar = ScalarKind::Bool;
					}
					return compared;
				}
				return scalarOf(ScalarKind::Bool);
			case BinaryOperator::LogicalAnd: case BinaryOperator::LogicalOr:
				return left.isScalar() && right.isScalar() ? std::optional<Type>(scalarOf(ScalarKind::Bool)) : std::nullopt;
			case BinaryOperator::ShiftLeft: case BinaryOperator::ShiftRight:
				return left.isScalar() && right.isScalar() && !isFloatKind(left.scalar) && !isFloatKind(right.scalar)
					? std::optional<Type>(promoted(left)) : std::nullopt;
			case BinaryOperator::Modulo:
			case BinaryOperator::BitAnd: case BinaryOperator::BitOr: case BinaryOperator::BitXor:
				return isFloatKind(left.scalar) || isFloatKind(right.scalar) ? std::nullopt : arithmetic(left, right);
			default:
				return arithmetic(left, right);
		}
	};
	// Whether a value of type `from` converts to an object of type `to` the way Apple accepts: any
	// scalar to any scalar, otherwise the same vector, matrix, struct or pointer.
	const auto converts = [&](const Type& to, const Type& from) {
		if (to.isPointer || from.isPointer) {
			return to.isPointer && from.isPointer && !to.arrayLength && !from.arrayLength && to.scalar == from.scalar
				&& to.namedType == from.namedType && to.vectorWidth == from.vectorWidth
				&& to.matrixColumns == from.matrixColumns && to.isPacked == from.isPacked;
		}
		if (to.arrayLength || from.arrayLength || to.resource != ResourceKind::None || from.resource != ResourceKind::None
			|| to.isAuto || from.isAuto || !to.enumName.empty() || !from.enumName.empty() || to.isAtomic || from.isAtomic) {
			return false;
		}
		if (!to.namedType.empty() || !from.namedType.empty()) {
			return to.namedType == from.namedType;
		}
		if (to.isScalar() && from.isScalar() && !to.isMatrix() && !from.isMatrix()) {
			return to.scalar != ScalarKind::Void && from.scalar != ScalarKind::Void;
		}
		return to.scalar == from.scalar && to.vectorWidth == from.vectorWidth && to.matrixColumns == from.matrixColumns;
	};
	// Whether a place cannot be written: a const object, one in the constant address space, or a member of one.
	const auto readOnly = [&](const Expression& place) {
		if (hasConstMember(place)) {
			return true;
		}
		const Expression* found = &storeRoot(place);
		if (pointerMemberType(*found)) {
			// Through the pointer its pointee decides; the pointer itself is part of its struct.
			if (found != &place) {
				return readOnlyRoot(*found);
			}
			found = &storeRoot(*place.left);
		}
		const Expression& root = *found;
		if (root.kind != ExpressionKind::Identifier) {
			return true;
		}
		const auto binding = root.fileScope ? _bindings.end() : _bindings.find(root.name);
		if (binding != _bindings.end()) {
			return binding->second.readOnly || binding->second.pointeeMsl.isConst;
		}
		return true;
	};

	// What a call of the one function template a name finds returns. A parameter either has a type of its own, which
	// the argument converts to, or is exactly a type parameter by value, which takes the argument's type (twice, the
	// same type). A reference, a pointer, vec<T, N>, a class template instance, a default and an auto result need
	// the argument itself (resolveOverload), so they have no type here.
	const auto templateCallType = [&](const FunctionTemplate& declaration, const Expression& call) -> std::optional<Type> {
		std::vector<TemplateArgument> arguments;
		const FunctionDecl* pattern = templatePattern(declaration, call.left->templateArguments, arguments);
		// (The loop below indexes the parameters by argument.)
		if (!pattern || !declaration.memberOf.empty() || pattern->parameters.size() != call.arguments.size()) {
			return std::nullopt;
		}
		const size_t given = call.left->templateArguments.size();
		std::vector<bool> known(arguments.size(), false);
		for (size_t i = 0; i < call.arguments.size(); ++i) {
			const Parameter& parameter = pattern->parameters[i];
			const Type& type = parameter.type;
			// An enumerator is a literal of its underlying type here, which is not what Apple deduces or converts.
			const std::optional<Type> argument = sizeofExpressionType(*call.arguments[i]);
			if (!argument || isEnumerator(*call.arguments[i]) || parameter.isReference || type.isPointer || type.arrayLength
				|| type.addressSpace != AddressSpace::None || type.resource != ResourceKind::None
				|| type.hasSizeParam() || pattern->dependentInstances.count(type.namedType)) {
				return std::nullopt;
			}
			if (!isTemplateMarker(type)) {
				if (!converts(type, *argument)) {
					return std::nullopt;
				}
				continue;
			}
			size_t slot = given;
			while (slot < declaration.parameters.size() && !(declaration.parameters[slot].isType
					&& templateMarker(declaration.parameters[slot]) == type.namedType)) {
				++slot;
			}
			if (slot == declaration.parameters.size() || type.isVector() || type.isMatrix() || argument->isPointer
				|| argument->arrayLength || argument->resource != ResourceKind::None || argument->isAuto
				|| argument->isAtomic || (argument->scalar == ScalarKind::Void && argument->namedType.empty())) {
				return std::nullopt;
			}
			Type value;
			value.scalar = argument->scalar;
			value.vectorWidth = argument->vectorWidth;
			value.matrixColumns = argument->matrixColumns;
			value.isPacked = argument->isPacked;
			value.namedType = argument->namedType;
			value.enumName = argument->enumName;
			if (known[slot] && !sameValueType(arguments[slot].type, value)) {
				return std::nullopt;
			}
			known[slot] = true;
			arguments[slot].type = value;
		}
		for (size_t slot = given; slot < arguments.size(); ++slot) {
			const TemplateParameter& parameter = declaration.parameters[slot];
			if (parameter.isType ? !known[slot] : arguments[slot].unbound) {
				// The pattern leaves a constant with a default unknown for deduction; nothing deduces it here, so
				// it takes its default.
				if (parameter.isType || !parameter.hasDefault) {
					return std::nullopt;
				}
				try {
					arguments[slot] = templateDefault(declaration, slot, arguments);
				} catch (const SubstitutionFailure&) {
					return std::nullopt;
				}
				if (!fitsTemplateConstant(parameter.kind, arguments[slot].value)) {
					return std::nullopt;
				}
			}
		}
		try {
			const Type& result = returnTypeOf(templateInstance(declaration, std::move(arguments)).decl);
			return result.isAuto || (result.scalar == ScalarKind::Void && result.namedType.empty() && !result.isPointer)
				? std::nullopt : std::optional<Type>(result);
		} catch (const SubstitutionFailure&) {
			return std::nullopt;
		}
	};

	switch (expression.kind) {
		case ExpressionKind::IntLiteral: return scalarOf(expression.intKind);
		case ExpressionKind::FloatLiteral: return scalarOf(expression.floatIsBFloat ? ScalarKind::BFloat
			: expression.floatIsHalf ? ScalarKind::Half : ScalarKind::Float);
		case ExpressionKind::BoolLiteral: return scalarOf(ScalarKind::Bool);
		case ExpressionKind::Sizeof: return scalarOf(ScalarKind::ULong);
		case ExpressionKind::Construct:
			if (expression.constructType && expression.constructType->arrayLength && !expression.constructType->isStdArray) {
				throw CompileError("a cast to the array type " + typeName(*expression.constructType) + " is not allowed");
			}
			return expression.constructType;
		case ExpressionKind::InitList:
			if (expression.namesConcreteStruct && expression.constructType) {
				return expression.constructType;
			}
			return std::nullopt;
		case ExpressionKind::Identifier:
		case ExpressionKind::Member:
		case ExpressionKind::Index: {
			if (const StructField* member = qualifiedMember(expression)) {
				return member->type;
			}
			if (namesUnsizedObject(expression)) {
				return std::nullopt;
			}
			// *&x, (&x)[i], *(&x + 1) and (&t)->b: the pointee of the address, or a field of it.
			if (expression.kind != ExpressionKind::Identifier && isAddressExpression(*expression.left)) {
				if (expression.kind == ExpressionKind::Member) {
					const StructField* field = typedMember(expression);
					return field ? std::optional<Type>(field->type) : std::nullopt;
				}
				std::optional<Type> base = sizeofExpressionType(*expression.left);
				const std::optional<Type> index = expression.arguments.size() == 1
					? sizeofExpressionType(*expression.arguments[0]) : std::nullopt;
				if (!base || !base->isPointer || base->arrayLength || !index || !integer(*index)) {
					return std::nullopt;
				}
				base->isPointer = false;
				return base;
			}
			if (expression.kind == ExpressionKind::Identifier && !expression.fileScope) {
				const auto binding = _bindings.find(expression.name);
				if (binding != _bindings.end() && binding->second.isBuffer) {
					Type pointer = binding->second.pointeeMsl;
					pointer.isPointer = true;
					pointer.arrayLength.reset();
					pointer.innerArrayLengths.clear();
					return pointer;
				}
				// A helper's pointer parameter is bound like a local array, so a local that hides it
				// cannot be told apart there. An entry point's is a buffer binding, which a hiding
				// local is not.
				if (_helper && namesPointerParameter(expression.name)) {
					return std::nullopt;
				}
			} else if (expression.kind == ExpressionKind::Index) {
				if (const StructDecl* owner = indexOperatorOwner(expression)) {
					if (expression.arguments.size() != 1 || !sizeofExpressionType(*expression.left)) {
						return std::nullopt;
					}
					const std::optional<Type> arg = sizeofExpressionType(*expression.arguments[0]);
					if (!arg) {
						return std::nullopt;
					}
					std::optional<bool> receiverConst;
					const OverloadArgument receiverObj = classifyReceiver(*expression.left, receiverConst, false);
					if (!receiverConst) {
						return std::nullopt;
					}
					OverloadArgument argInfo = classifyArgument(*expression.arguments[0]);
					// An enumerator is typed here as its underlying integer; enumOf still knows its enum.
					Type indexType = *arg;
					if (indexType.enumName.empty()) {
						indexType.enumName = enumOf(*expression.arguments[0]).value_or(std::string());
					}
					const auto indexTypeCost = [&](const OverloadArgument& argInfo, const Type& argType,
						const Parameter& parameter) {
						const ConversionCost none;
						const Type& type = parameter.type;
						const auto exact = [](int qualification) { return ConversionCost { kExact, qualification }; };
						if (type.isPointer || type.arrayLength || type.resource != ResourceKind::None
							|| argType.isPointer || argType.arrayLength || argType.resource != ResourceKind::None) {
							return none;
						}
						const bool sameShape = sameValueType(argType, type);
						const bool enumArgument = !argType.enumName.empty();
						if (parameter.isReference && type.addressSpace == AddressSpace::Constant) {
							if (argInfo.kind == OverloadArgument::Kind::Variable && argInfo.inConstant
								&& isVectorComponent(*argInfo.expression)) {
								throw CompileError("an argument that is a component of a constant vector chooses among overloads "
									"one of which takes a constant reference; Apple binds it and errors, which is not modelled");
							}
							return argInfo.kind == OverloadArgument::Kind::Variable && argInfo.inConstant && sameShape ? exact(1) : none;
						}
						if (parameter.isDeviceReference()) {
							return argInfo.kind == OverloadArgument::Kind::Variable && argInfo.inDevice && sameShape
								? exact(type.isConst ? 1 : 0) : none;
						}
						if (parameter.isMutableReference()) {
							return argInfo.changeable && sameShape ? exact(0) : none;
						}
						const int qualification = parameter.isReference ? 1 : -1;
						if (parameter.isReference && argInfo.kind == OverloadArgument::Kind::Variable && !argInfo.inThread
							&& sameShape) {
							return none;
						}
						if (!type.enumName.empty()) {
							return enumArgument && argType.enumName == type.enumName ? exact(qualification) : none;
						}
						if (!enumArgument && sameShape) {
							return exact(qualification);
						}
						if (!type.namedType.empty()) {
							return argType.namedType == type.namedType
								&& !(parameter.isReference && argInfo.kind == OverloadArgument::Kind::Variable && !argInfo.inThread)
								? exact(qualification) : none;
						}
						if (!argType.isScalar() || argType.isMatrix() || !argType.namedType.empty()
							|| _unit.scopedEnums.count(argType.enumName)) {
							return none;
						}
						if (type.isVector()) {
							return type.isMatrix() || !type.namedType.empty() ? none : ConversionCost { kSplat, -1 };
						}
						if (type.isMatrix() || !type.namedType.empty() || !type.isScalar() || type.scalar == ScalarKind::Void) {
							return none;
						}
						return scalarConversionCost(argType.scalar, type.scalar, argType.enumName);
					};
					std::vector<std::pair<HelperFunction*, std::vector<ConversionCost>>> viable;
					for (HelperFunction* op: helpersNamed(owner->name + "::operator[]")) {
						if (op->definition->parameters.size() != 2) {
							continue;
						}
						const ConversionCost rCost = receiverCost(receiverObj, *receiverConst, op->definition->parameters[0]);
						if (rCost.rank == kNoConversion) {
							continue;
						}
						const Parameter& idx = op->definition->parameters[1];
						if (idx.type.isPointer || idx.type.arrayLength || idx.type.resource != ResourceKind::None) {
							return std::nullopt;
						}
						const ConversionCost aCost = indexTypeCost(argInfo, indexType, idx);
						if (aCost.rank == kNoConversion) {
							continue;
						}
						viable.push_back({ op, { rCost, aCost } });
					}
					if (viable.empty()) {
						return std::nullopt;
					}
					const HelperFunction* winner = selectBestOverload("operator[]", viable);
					const Type& returned = returnTypeOf(*winner->definition);
					return returned.isAuto || returnsVoid(*winner->definition)
						? std::nullopt : std::optional<Type>(returned);
				}
			}
			return sizeofPlaceType(expression);
		}
		case ExpressionKind::Conditional: {
			const std::optional<Type> condition = sizeofExpressionType(*expression.left);
			if (!condition || !plain(*condition) || !condition->isScalar()) {
				return std::nullopt;
			}
			const std::optional<Type> yes = sizeofExpressionType(*expression.arguments[0]);
			const std::optional<Type> no = sizeofExpressionType(*expression.arguments[1]);
			if (yes && no && samePointee(*yes, *no)) {
				return yes;
			}
			// A pointer beside a null pointer constant, a literal 0 or nullptr, is that pointer.
			if (yes && yes->isPointer && !yes->arrayLength && isNullPointerConstant(*expression.arguments[1])) {
				return yes;
			}
			if (no && no->isPointer && !no->arrayLength && isNullPointerConstant(*expression.arguments[0])) {
				return no;
			}
			if (yes && no && !yes->isPointer && !no->isPointer && !yes->arrayLength && !no->arrayLength
				&& !yes->namedType.empty() && yes->namedType == no->namedType) {
				return yes;
			}
			if (!yes || !no || !plain(*yes) || !plain(*no)) {
				return std::nullopt;
			}
			if (yes->scalar == no->scalar && yes->vectorWidth == no->vectorWidth) {
				// Two different enums, or an enum and an integer, stored alike still meet as int.
				const auto first = enumOf(*expression.arguments[0]);
				const auto second = enumOf(*expression.arguments[1]);
				if (yes->isScalar() && first && second && *first != *second) {
					return promoted(*yes);
				}
				return yes;
			}
			if (yes->isScalar() != no->isScalar()) {
				// The scalar becomes the vector, packed or not, unless it is floating and the vector's elements are not.
				// An enumerator, which is a literal here, does not (Apple: "cannot convert between vector values").
				const Type& scalar = yes->isScalar() ? *yes : *no;
				const Type& vector = yes->isScalar() ? *no : *yes;
				const Expression& scalarArm = *expression.arguments[yes->isScalar() ? 0 : 1];
				return (isFloatKind(scalar.scalar) && !isFloatKind(vector.scalar)) || isEnumerator(scalarArm)
					? std::nullopt : std::optional<Type>(vector);
			}
			return yes->isScalar() && no->isScalar() ? std::optional<Type>(scalarOf(commonKind(yes->scalar, no->scalar)))
				: std::nullopt;
		}
		case ExpressionKind::Comma:
			// The left side is not built, but Apple still rejects one that is not an expression.
			return sizeofExpressionType(*expression.left) ? sizeofExpressionType(*expression.right) : std::nullopt;
		case ExpressionKind::Call: {
			if (expression.left->kind == ExpressionKind::Identifier
				&& expression.left->name == kImageblockOffsetCallee) {
				return scalarOf(ScalarKind::UInt);
			}
			std::string imageblockMethod;
			if (isImageblockCall(expression, &imageblockMethod) && _imageblock) {
				if (imageblockMethod == "data") {
					Type pointer = _imageblock->element;
					pointer.isPointer = true;
					pointer.addressSpace = AddressSpace::Threadgroup;
					return pointer;
				}
				if (imageblockMethod == "read") return _imageblock->element;
				if (imageblockMethod == "get_width" || imageblockMethod == "get_height"
					|| imageblockMethod == "get_num_samples" || imageblockMethod == "get_num_colors") {
					return scalarOf(ScalarKind::UShort);
				}
				if (imageblockMethod == "get_color_coverage_mask") return scalarOf(ScalarKind::UInt);
			}
			// The return type of the one function the name can find: any overload, template, library
			// function beside it or argument-dependent lookup would need the arguments' types.
			if (expression.left->kind == ExpressionKind::InitList
				|| (expression.left->kind == ExpressionKind::Identifier && _bindings.count(expression.left->name))) {
				// A lambda's call: its type is the one the call produces, read from code that is dropped.
				if (const StructDecl* owner = structValueOf(*expression.left); owner && owner->lambda) {
					std::optional<Type> type;
					const std::optional<Type> savedCalledType = expression.calledType;
					discardLifted([&] {
						const Id value = emitExpression(expression);
						// Not deducedTypeOf, which asks for the type of this very call.
						if (value != InvalidId) {
							type = deducedShapeOf(expression, value, "sizeof of a lambda's call");
						}
					});
					expression.calledType = savedCalledType;
					// A 3-component result may be packed, which the value does not tell.
					if (type && type->vectorWidth == 3 && !type->isMatrix()) {
						return std::nullopt;
					}
					return type;
				}
			}
			if (expression.left->kind != ExpressionKind::Identifier
				|| (!expression.left->fileScope && _bindings.count(expression.left->name) > 0)) {
				return std::nullopt;
			}
			if (isAsTypeCall(expression)) {
				const auto& target = expression.left->templateArguments;
				return target.size() == 1 && target[0].isType ? std::optional<Type>(target[0].type) : std::nullopt;
			}
			std::set<std::string> adl;
			const std::vector<std::string> names = namesOfCall(expression, &adl);
			if (names.size() != 1 || !adl.empty()) {
				return std::nullopt;
			}
			const std::vector<HelperFunction*> set = helpersNamed(names.front());
			const std::vector<const FunctionTemplate*> templates = visibleTemplates(names, adl, expression);
			std::set<std::string> beside = expression.left->stdlibBeside;
			if (names.front().compare(0, stdlibPrefix.size(), stdlibPrefix) == 0 && !isMemberName(names.front())) {
				beside.insert(names.front().substr(stdlibPrefix.size()));
			}
			const bool competesWithStdlib = std::any_of(beside.begin(), beside.end(), [](const std::string& sub) {
				return sub == "select" || sub == "precise::select" || sub == "fast::select"
					|| sub == "all" || sub == "any" || findPackBuiltin(sub) != nullptr || findFieldPackBuiltin(sub) != nullptr
					|| findScopedMathBuiltin("metal::" + sub).has_value();
			});
			if (!templates.empty()) {
				// One template and no function beside it: choosing among several needs the arguments evaluated. A
				// template named as anything the library's headers declare competes with it wherever "using
				// namespace metal" reaches (Apple: the library's overload wins, or the call is ambiguous).
				const size_t tail = names.front().rfind("::");
				const std::string last = tail == std::string::npos ? names.front() : names.front().substr(tail + 2);
				return templates.size() == 1 && set.empty() && !stdlibLookup("metal!", last).hasName && last != "as_type"
					? templateCallType(*templates.front(), expression) : std::nullopt;
			}
			if (expression.left->hasTemplateArguments) {
				return std::nullopt;
			}
			if (set.empty()) {
				const std::string& callee = names.front();
				const bool fpSelect = callee == "metal::precise::select" || callee == "metal::fast::select";
				const bool isSelect = callee == "select" || callee == "metal::select" || fpSelect;
				const std::optional<MathBuiltin> builtin = isSelect ? std::nullopt : findScopedMathBuiltin(callee);
				const bool isDerivative = builtin && (builtin->shape == MathShape::Fwidth
					|| builtin->shape == MathShape::Dfdx || builtin->shape == MathShape::Dfdy);
				// ldexp, frexp, modf and sincos take an exponent or an out parameter beside the value.
				if ((isSelect ? expression.arguments.size() != 3 : (!builtin || expression.arguments.size() != builtin->arity
						|| isOutParameterShape(builtin->shape)))
					|| (isDerivative && (!_entryPoint || _entryPoint->stage != Stage::Fragment))) {
					return std::nullopt;
				}
				std::vector<Type> args;
				for (const ExpressionPtr& entry: expression.arguments) {
					const std::optional<Type> arg = sizeofExpressionType(*entry);
					if (!arg || !plain(*arg) || arg->isPacked || (!isSelect && arg->scalar == ScalarKind::Bool)) {
						return std::nullopt;
					}
					args.push_back(*arg);
				}
				// A scalar bfloat converts to float, as promoteBFloatArguments lowers it.
				if (builtin && builtin->shape != MathShape::Classify
					&& std::any_of(args.begin(), args.end(), [](const Type& arg) { return arg.scalar == ScalarKind::BFloat; })) {
					const bool anyFloat = std::any_of(args.begin(), args.end(),
						[](const Type& arg) { return arg.scalar == ScalarKind::Float; });
					const bool refused = std::any_of(args.begin(), args.end(),
						[](const Type& arg) { return arg.scalar == ScalarKind::BFloat && arg.isVector(); })
						|| (builtin->signedInstruction != kNoInstruction && !anyFloat);
					if (refused) {
						return std::nullopt;
					}
					for (Type& arg: args) {
						if (!arg.isVector()) {
							arg.scalar = ScalarKind::Float;
						}
					}
				}
				// The fast and precise scopes declare float overloads only, and a scalar of another type converts
				// to float (Apple types metal::fast::clamp(5, 0, 3) as float), as emitCall lowers it.
				const bool floatScope = callee.compare(0, 13, "metal::fast::") == 0
					|| callee.compare(0, 16, "metal::precise::") == 0;
				const size_t operands = isSelect ? 2 : args.size();
				const bool scalarOperands = std::none_of(args.begin(), args.begin() + operands,
					[](const Type& arg) { return arg.isVector(); });
				const bool takesScalarsHere = isSelect || !takesVectorsOnly(builtin->shape);
				if (floatScope && scalarOperands && takesScalarsHere
					&& (!isSelect || (!args[2].isVector() && args[2].scalar == ScalarKind::Bool))) {
					Type out = args[0];
					// ilogb returns an int whatever it takes.
					out.scalar = builtin && builtin->shape == MathShape::Ilogb ? ScalarKind::Int : ScalarKind::Float;
					out.isConst = false;
					out.addressSpace = AddressSpace::None;
					return out;
				}
				if (isSelect) {
					Type out = args[0].isVector() ? args[0] : args[1];
					if ((fpSelect && !isFloatKind(out.scalar))
						|| (args[0].isVector() == args[1].isVector()
							? (args[0].scalar != args[1].scalar || args[0].vectorWidth != args[1].vectorWidth)
							: !converts(scalarOf(out.scalar), args[0].isVector() ? args[1] : args[0]))
						|| (args[2].isVector() && (!out.isVector() || args[2].scalar != ScalarKind::Bool
							|| args[2].vectorWidth != out.vectorWidth))) {
						return std::nullopt;
					}
					out.isConst = false;
					out.addressSpace = AddressSpace::None;
					return out;
				}
				const size_t sharing = builtin->shape == MathShape::Refract ? 2 : args.size();
				const bool takesIntegers = builtin->signedInstruction != kNoInstruction;
				Type type = args[0];
				for (size_t i = 0; i < sharing; ++i) {
					if (args[i].isVector()) { type = args[i]; break; }
					if (!isFloatKind(type.scalar) && isFloatKind(args[i].scalar)) { type = args[i]; }
				}
				const bool takesScalars = !takesVectorsOnly(builtin->shape);
				if ((isIntegerOnlyShape(builtin->shape) && isFloatKind(type.scalar))
					|| (isDerivative ? !isFloatKind(type.scalar)
						: (!isFloatKind(type.scalar) && (!takesIntegers
							|| (!isSignedInteger(type.scalar) && builtin->unsignedInstruction == kNoInstruction))))
					|| (!takesScalars && !type.isVector())
					|| (builtin->shape == MathShape::Cross && type.vectorWidth != 3)
					|| (builtin->shape == MathShape::Refract && args[2].isVector())) {
					return std::nullopt;
				}
				for (size_t i = 0; i < sharing; ++i) {
					if (args[i].scalar == type.scalar && args[i].vectorWidth == type.vectorWidth) { continue; }
					const bool converts = !type.isVector() && !takesIntegers && !isFloatKind(args[i].scalar);
					if (args[i].isVector() || (!type.isVector() && !converts)
						|| (!isFloatKind(type.scalar) && isFloatKind(args[i].scalar))) {
						return std::nullopt;
					}
				}
				if (returnsComponent(builtin->shape)) {
					return scalarOf(type.scalar);
				}
				if (builtin->shape == MathShape::Ilogb) {
					type.scalar = ScalarKind::Int;
				}
				if (builtin->shape == MathShape::Classify) {
					type.scalar = ScalarKind::Bool;
				}
				if (builtin->shape == MathShape::AbsDiff && isSignedInteger(type.scalar)) {
					type.scalar = *integerKind(mappingFor(type.scalar).width, false);
				}
				type.isConst = false;
				type.addressSpace = AddressSpace::None;
				return type;
			}
			if (set.size() != 1 || competesWithStdlib
				|| set.front()->definition->parameters.size() != expression.arguments.size()) {
				return std::nullopt;
			}
			// Each argument has to be one the parameter takes: a mismatch is an error in Apple, and
			// a reference parameter binds to a place, which is not modelled.
			for (size_t i = 0; i < expression.arguments.size(); ++i) {
				const Parameter& parameter = set.front()->definition->parameters[i];
				const std::optional<Type> argument = sizeofExpressionType(*expression.arguments[i]);
				if (!argument || parameter.isReference || parameter.type.addressSpace != AddressSpace::None
					|| !converts(parameter.type, *argument)) {
					return std::nullopt;
				}
			}
			const Type& result = returnTypeOf(*set.front()->definition);
			if (result.isAuto) {
				return std::nullopt;
			}
			return result.scalar == ScalarKind::Void && result.namedType.empty() && !result.isPointer
				? std::nullopt : std::optional<Type>(result);
		}
		case ExpressionKind::Assign: {
			if (operatorCall(expression)) {
				return std::nullopt;
			}
			// The type of the place written; the value is never stored.
			const ExpressionKind target = expression.left->kind;
			if (target != ExpressionKind::Identifier && target != ExpressionKind::Member && target != ExpressionKind::Index) {
				return std::nullopt;
			}
			const std::optional<Type> place = sizeofExpressionType(*expression.left);
			const std::optional<Type> value = sizeofExpressionType(*expression.right);
			if (!place || !value || place->isConst || isComputedValue(*expression.left) || readOnly(*expression.left)
				|| (!expression.compoundOperator && !converts(*place, *value))) {
				return std::nullopt;
			}
			if (expression.compoundOperator) {
				// x op= y is x = x op y, which has to be a valid operator and convert back.
				if (place->isPointer) {
					return std::nullopt;
				}
				const std::optional<Type> result = binaryType(*expression.compoundOperator, *place, *value);
				if (!result || !converts(*place, *result)) {
					return std::nullopt;
				}
			}
			return place;
		}
		case ExpressionKind::Unary: {
			if (expression.unaryOperator == UnaryOperator::AddressOf) {
				// A pointer to an array, a pointer or a resource has no Type; measuredOperand sizes "&a" itself.
				std::optional<Type> pointee = isAddressable(*expression.left)
					? sizeofExpressionType(*expression.left) : std::nullopt;
				if (!pointee || pointee->isPointer || pointee->arrayLength || pointee->resource != ResourceKind::None) {
					return std::nullopt;
				}
				pointee->isPointer = true;
				return pointee;
			}
			const std::optional<Type> operand = sizeofExpressionType(*expression.left);
			const bool incdec = expression.unaryOperator == UnaryOperator::PreIncrement
				|| expression.unaryOperator == UnaryOperator::PreDecrement
				|| expression.unaryOperator == UnaryOperator::PostIncrement
				|| expression.unaryOperator == UnaryOperator::PostDecrement;
			if (!operand || !(plain(*operand) || (incdec && operand->isPointer && !operand->arrayLength))) {
				return std::nullopt;
			}
			switch (expression.unaryOperator) {
				case UnaryOperator::Not: return operand->isScalar() ? std::optional<Type>(scalarOf(ScalarKind::Bool)) : std::nullopt;
				case UnaryOperator::PreIncrement:
				case UnaryOperator::PreDecrement:
				case UnaryOperator::PostIncrement:
				case UnaryOperator::PostDecrement: {
					const ExpressionKind target = expression.left->kind;
					return (target == ExpressionKind::Identifier || target == ExpressionKind::Member
						|| target == ExpressionKind::Index) && operand->scalar != ScalarKind::Bool && !operand->isConst
						&& !isComputedValue(*expression.left) && !readOnly(*expression.left) ? operand : std::nullopt;
				}
				case UnaryOperator::BitNot:
					return isFloatKind(operand->scalar) || operand->scalar == ScalarKind::Bool ? std::nullopt
						: std::optional<Type>(promoted(*operand));
				default: return promoted(*operand);
			}
		}
		case ExpressionKind::Binary: {
			const std::optional<Type> left = sizeofExpressionType(*expression.left);
			const std::optional<Type> right = sizeofExpressionType(*expression.right);
			return left && right ? binaryType(expression.binaryOperator, *left, *right) : std::nullopt;
		}
		default:
			return std::nullopt;
	}
}

bool Emitter::namesPointerParameter(const std::string& name) const {
	const FunctionDecl* function = _helper ? _helper : _entryPoint;
	return function && std::any_of(function->parameters.begin(), function->parameters.end(),
		[&](const Parameter& parameter) { return parameter.name == name && parameter.type.isPointer; });
}

// The size sizeof gives the expression's type; the expression itself is never evaluated. Only what
// can be typed from the declarations, or an arithmetic result of such parts, is sized: a guess at
// the type of anything else would be a silent wrong size.
uint64_t Emitter::sizeofOperand(const Expression& operand) {
	const auto sized = [&](const Type& type) {
		if (type.scalar == ScalarKind::Void && type.namedType.empty() && !type.isPointer
			&& type.resource == ResourceKind::None && !type.isAuto) {
			throw CompileError("the type of this sizeof operand is not recorded; write sizeof(<type>)");
		}
		requireSizeGiven(type, _unit);
		return sizeofType(type, _unit);
	};

	if (const std::optional<Type> type = sizeofExpressionType(operand)) {
		return sized(*type);
	}
	throw CompileError("sizeof of this expression is not lowered: its type is not one mslc reads "
		"from the declarations; write sizeof(<type>)");
}

uint64_t Emitter::measuredOperand(const Expression& node) {
	// The address of a place is a pointer whatever the place is: an array and a pointer too.
	const Expression& operand = *node.left;
	if (operand.kind == ExpressionKind::Unary && operand.unaryOperator == UnaryOperator::AddressOf) {
		const ExpressionKind target = operand.left->kind;
		if (target != ExpressionKind::Identifier && target != ExpressionKind::Member && target != ExpressionKind::Index) {
			throw CompileError(std::string("cannot take the address of an rvalue in ") + (node.isAlignof ? "alignof" : "sizeof"));
		}
		if (isAddressable(*operand.left)) {
			Type pointer;
			pointer.isPointer = true;
			return node.isAlignof ? alignofType(pointer, _unit) : sizeofType(pointer, _unit);
		}
	}
	return node.isAlignof ? alignofOperand(operand) : sizeofOperand(operand);
}

// Whether a name is an auto local whose initialiser may be a packed vector the walk did not type, so that the walk
// cannot size it.
bool Emitter::namesUnsizedObject(const Expression& place) {
	const auto bound = place.kind == ExpressionKind::Identifier && !place.fileScope ? _bindings.find(place.name)
		: _bindings.end();
	return bound != _bindings.end() && bound->second.packedUnknown;
}

// The walk's type for an expression that has been lowered, so is known to be well formed: a braced list of a scalar,
// vector or matrix type, "packed_float3{1, 2, 3}", is that type, which the walk leaves untyped since it does not
// check the list.
std::optional<Type> Emitter::loweredExpressionType(const Expression& expression) {
	if (expression.kind == ExpressionKind::InitList && expression.constructType
		&& expression.constructType->namedType.empty() && !expression.constructType->isPointer
		&& !expression.constructType->arrayLength) {
		return expression.constructType;
	}
	return sizeofExpressionType(expression);
}

// Whether an expression the walk has no type for may still be a packed vector: it reads a name the walk cannot
// type, or calls a function whose result is packed or only known once the call is lowered.
bool Emitter::mayBePacked(const Expression& expression) {
	if (const std::optional<Type> type = loweredExpressionType(expression)) {
		return type->isPacked;
	}
	if (expression.kind == ExpressionKind::Identifier) {
		return true;
	}
	if (expression.kind == ExpressionKind::Call) {
		if (expression.left->kind != ExpressionKind::Identifier) {
			return true;
		}
		// A candidate that takes this many arguments and returns a packed vector (a function's auto result is
		// deduced by now, a template's pattern is not); one that returns its own type parameter is packed only if
		// an argument is, which the scan below finds.
		const size_t count = expression.arguments.size();
		// A name no function or template of the file has is a library function's, which returns nothing packed.
		if (helpersCalled(expression).empty() && templatesCalled(expression).empty()
			&& !_bindings.count(expression.left->name)) {
			return false;
		}
		for (const HelperFunction* helper: helpersCalled(expression)) {
			const Type& result = returnTypeOf(*helper->definition);
			if (acceptsArgumentCount(helper->definition->parameters, count) && result.isPacked) {
				return true;
			}
		}
		for (const FunctionTemplate* declaration: templatesCalled(expression)) {
			std::vector<TemplateArgument> arguments;
			const FunctionDecl* pattern = templatePattern(*declaration, expression.left->templateArguments, arguments);
			if (pattern && acceptsArgumentCount(pattern->parameters, count)
				&& (pattern->returnType.isPacked || pattern->returnType.isAuto)) {
				return true;
			}
		}
	}
	const auto any = [&](const ExpressionPtr& child) { return child && mayBePacked(*child); };
	return (expression.kind != ExpressionKind::Call && any(expression.left)) || any(expression.right)
		|| std::any_of(expression.arguments.begin(), expression.arguments.end(), any);
}

std::optional<bool> Emitter::writtenPacking(const Expression& expression) {
	if (const std::optional<Type> type = loweredExpressionType(expression)) {
		return type->isPacked;
	}
	if (const Expression* call = operatorCall(expression)) {
		return writtenPacking(*call);
	}
	switch (expression.kind) {
		case ExpressionKind::Identifier:
			return std::nullopt;
		case ExpressionKind::Member: {
			// A field has its declared type; anything else that is a vector here is a swizzle.
			const Expression* call = operatorCall(*expression.left);
			const StructDecl* owner = structOf(call ? *call : *expression.left);
			if (!owner) {
				return false;
			}
			std::string declared;
			const size_t field = fieldIndexOf(*owner, expression.memberName, declared);
			return field < owner->fields.size() ? std::optional<bool>(owner->fields[field].type.isPacked) : std::nullopt;
		}
		case ExpressionKind::Index: {
			// *(p + i), *q++: the pointee of the pointer that is stepped. Otherwise an element or a column of
			// something that is not packed is not packed either.
			if (const Binding* root = pointerForm(*expression.left) ? pointerRoot(*expression.left) : nullptr) {
				return root->pointeeMsl.isPacked;
			}
			return structOf(*expression.left) ? std::nullopt : writtenPacking(*expression.left);
		}
		case ExpressionKind::Call: {
			const Expression& callee = *expression.left;
			std::vector<const Type*> results;
			if (callee.kind == ExpressionKind::Member) {
				const StructDecl* owner = structOf(*callee.left);
				if (!owner) {
					return false; // a texture's or another library member
				}
				for (const HelperFunction* member: helpersNamed(owner->name + "::" + callee.memberName)) {
					results.push_back(&returnTypeOf(*member->definition));
				}
				if (results.empty()) {
					return std::nullopt;
				}
			} else {
				for (const HelperFunction* helper: helpersCalled(expression)) {
					results.push_back(&returnTypeOf(*helper->definition));
				}
				const std::vector<const FunctionTemplate*> templates = templatesCalled(expression);
				// A template named as a library function competes with it, and the winner is not known here.
				if (!templates.empty() && stdlibLookup("metal!", callee.name).hasName) {
					return mayBePacked(expression) ? std::nullopt : std::optional<bool>(false);
				}
				for (const FunctionTemplate* declaration: templates) {
					std::vector<TemplateArgument> arguments;
					if (const FunctionDecl* pattern = templatePattern(*declaration, callee.templateArguments, arguments)) {
						results.push_back(&pattern->returnType);
					}
				}
				if (results.empty()) {
					// A library function returns a vector; a lambda or another object that is called may not.
					return _bindings.count(callee.name) ? std::nullopt : std::optional<bool>(false);
				}
			}
			for (const Type* result: results) {
				if (result->isAuto || (isTemplateMarker(*result) && !result->isVector()) || result->isPacked != results.front()->isPacked) {
					return mayBePacked(expression) ? std::nullopt : std::optional<bool>(false);
				}
			}
			return results.front()->isPacked;
		}
		default: {
			// A shift keeps its left operand's packing, and a packed left operand keeps its own under every binary
			// operator (Apple). Otherwise what the walk does not model is a vector only where no operand is packed.
			if (expression.kind == ExpressionKind::Binary) {
				const auto left = writtenPacking(*expression.left);
				if (left == true || expression.binaryOperator == BinaryOperator::ShiftLeft
					|| expression.binaryOperator == BinaryOperator::ShiftRight) {
					return left;
				}
			}
			bool unknown = false;
			const auto operand = [&](const ExpressionPtr& child) {
				unknown = unknown || (child && writtenPacking(*child) != std::optional<bool>(false));
			};
			operand(expression.left);
			operand(expression.right);
			std::for_each(expression.arguments.begin(), expression.arguments.end(), operand);
			return unknown ? std::nullopt : std::optional<bool>(false);
		}
	}
}

// Whether Apple takes "&operand": a place whose type is known, and no component of a vector ("address of vector
// element requested").
bool Emitter::isAddressable(const Expression& operand) {
	if ((operand.kind != ExpressionKind::Identifier && operand.kind != ExpressionKind::Member
			&& operand.kind != ExpressionKind::Index) || isComputedValue(operand)) {
		return false;
	}
	if (operand.kind == ExpressionKind::Member && !structOf(*operand.left) && !typedMember(operand)) {
		return false;
	}
	if (operand.kind == ExpressionKind::Index) {
		const std::optional<Type> base = sizeofExpressionType(*operand.left);
		if (!base || (!base->isPointer && !base->arrayLength && base->vectorWidth > 1 && !base->isMatrix())) {
			return false;
		}
	}
	return sizeofExpressionType(operand).has_value();
}

// The field a member expression names when its object is not a bound place but has a type here: the pointee of an
// address, (&t)->b.
const StructField* Emitter::typedMember(const Expression& member, const StructDecl** ownerOut) {
	const std::optional<Type> object = sizeofExpressionType(*member.left);
	const StructDecl* owner = object && !object->arrayLength && object->isPointer == member.isArrow
		&& !object->namedType.empty() ? _unit.findStruct(object->namedType) : nullptr;
	std::string name;
	const size_t field = owner ? fieldIndexOf(*owner, member.memberName, name) : 0;
	if (ownerOut && owner && field != owner->fields.size()) {
		*ownerOut = owner;
	}
	return owner && field != owner->fields.size() ? &owner->fields[field] : nullptr;
}

// The alignment of an operand's type, raised by the alignas of the local or the member it names: that is the
// alignment of the object, which the type alone does not say. An element, a swizzle, arithmetic and a literal are
// values of their type.
const StructField* Emitter::qualifiedMember(const Expression& expression, const StructDecl** ownerOut) {
	const size_t scope = expression.kind == ExpressionKind::Identifier ? expression.name.rfind("::") : std::string::npos;
	if (scope == std::string::npos || scope == 0) {
		return nullptr;
	}
	const StructDecl* owner = _unit.findStruct(expression.name.substr(0, scope));
	std::string name;
	const size_t field = owner ? fieldIndexOf(*owner, expression.name.substr(scope + 2), name) : 0;
	if (ownerOut && owner && field != owner->fields.size()) {
		*ownerOut = owner;
	}
	return owner && field != owner->fields.size() ? &owner->fields[field] : nullptr;
}

uint64_t Emitter::alignofOperand(const Expression& operand) {
	const StructDecl* qualifiedOwner = nullptr;
	if (const StructField* member = qualifiedMember(operand, &qualifiedOwner)) {
		requireSizeGiven(member->type, _unit);
		return fieldAlignment(*qualifiedOwner, *member, static_cast<uint32_t>(alignofType(member->type, _unit)));
	}
	const std::optional<Type> type = sizeofExpressionType(operand);
	if (!type) {
		throw CompileError("alignof of this expression is not lowered: its type is not one mslc reads from the "
			"declarations; write alignof(<type>)");
	}
	requireSizeGiven(*type, _unit);
	uint64_t alignment = alignofType(*type, _unit);
	if (operand.kind == ExpressionKind::Identifier && !operand.fileScope) {
		const auto binding = _bindings.find(operand.name);
		// An alignas or aligned on the variable is its alignment, whatever its type's is.
		if (binding != _bindings.end() && binding->second.alignment != 0) {
			alignment = binding->second.alignment;
		}
	} else if (operand.kind == ExpressionKind::Member) {
		const StructDecl* owner = structOf(*operand.left);
		std::string name;
		const size_t field = owner ? fieldIndexOf(*owner, operand.memberName, name) : 0;
		if (owner && field != owner->fields.size()) {
			alignment = fieldAlignment(*owner, owner->fields[field], static_cast<uint32_t>(alignment));
		} else if (const StructDecl* typedOwner = nullptr; const StructField* typed = owner ? nullptr : typedMember(operand, &typedOwner)) {
			alignment = fieldAlignment(*typedOwner, *typed, static_cast<uint32_t>(alignment));
		}
	}
	return alignment;
}

// A place whose value is a whole vector.
bool Emitter::isVectorPlace(const Expression& place) {
	const std::optional<Type> type = placeType(place);
	return type && !type->arrayLength && type->vectorWidth > 1 && !type->isMatrix();
}

// The type of a member or element chain of a computed value, by the struct declarations alone.
std::optional<Type> Emitter::computedPartType(const Expression& part) {
	if (part.kind == ExpressionKind::Member) {
		const StructDecl* decl = structOf(*part.left);
		std::string name;
		const size_t field = decl ? fieldIndexOf(*decl, part.memberName, name) : 0;
		return decl && field != decl->fields.size() ? std::optional<Type>(decl->fields[field].type)
			: std::nullopt;
	}
	if (part.kind != ExpressionKind::Index) {
		return arrayExpressionType(part);
	}
	if (const StructDecl* owner = indexOperatorOwner(part)) {
		return part.arguments.size() != 1 ? std::nullopt : commonIndexOperatorReturnType(*owner);
	}
	std::optional<Type> type = computedPartType(*part.left);
	if (!type) {
		return std::nullopt;
	}
	if (type->arrayLength) {
		type->dropOuterDimension();
	} else if (type->isMatrix()) {
		type->matrixColumns = 0;
	} else {
		return std::nullopt;
	}
	return type;
}

// A member or element of a temporary that a reference cannot bind. A column of a matrix is left
// out: Metal's matrix operator[] gives an lvalue even for a prvalue, so Apple takes that.
bool Emitter::bindsTemporary(const Expression& place) {
	if (!isTemporaryPart(place)) {
		return false;
	}
	for (const Expression* node = &place; node->kind == ExpressionKind::Member
		|| node->kind == ExpressionKind::Index; node = node->left.get()) {
		if (node->kind != ExpressionKind::Index) {
			continue;
		}
		if (indexOperatorOwner(*node)) return true;
		// An element of a base that cannot be typed here (a call or a conditional) might be a matrix
		// column, so only a base known not to be a matrix may say temporary.
		const std::optional<Type> base = computedPartType(*node->left);
		if (!base || (!base->arrayLength && base->isMatrix())) {
			return false;
		}
	}
	return true;
}

// A component of a vector (v.x, v[1], m[1][0]), which no reference binds (Apple refuses it too).
bool Emitter::isVectorComponent(const Expression& place) {
	if (place.kind == ExpressionKind::Member) {
		return !structOf(*place.left);
	}
	// p[i] of a device or constant pointer to vectors is an element, not a component.
	return place.kind == ExpressionKind::Index && !pointerForm(*place.left) && isVectorPlace(*place.left);
}

// A reference into constant memory is passed as the value it names: the memory cannot change under
// the callee. Its argument has to be a place of that space and of exactly the parameter's type.
Id Emitter::constantReferenceArgument(const Expression& argument, const Parameter& parameter,
	const std::string& function, size_t position, Id prepared) {
	const std::string what = "argument " + std::to_string(position) + " of the call to \"" + function + "\"";
	const std::string reason = ", and parameter \"" + parameter.name + "\" is a reference to constant memory";
	if (argument.kind != ExpressionKind::Identifier && argument.kind != ExpressionKind::Index
		&& argument.kind != ExpressionKind::Member) {
		throw CompileError(what + " has to be a variable, an element or a member of constant memory" + reason);
	}
	if (isVectorComponent(argument)) {
		throw CompileError(what + " is a component of a vector, which a reference parameter cannot name" + reason);
	}
	if (const Expression& root = storeRoot(argument); root.kind == ExpressionKind::Identifier && !findBinding(root)
		&& (functionConstantNamed(root.name) || _derivedFunctionConstants.count(root.name))) {
		throw CompileError(what + " is a function constant or a constant derived from one, which mslc does not bind "
			"to a reference yet" + reason);
	}
	if (!inConstantSpace(argument)) {
		throw CompileError(what + " is not in the constant address space" + reason
			+ "; Apple does not bind it to a value of another address space");
	}
	const auto tag = enumOf(argument);
	if (!parameter.type.enumName.empty()) {
		requireEnumValue(parameter.type.enumName, argument, what);
	} else {
		requireEnumValue("", argument, what);
	}
	Id value = prepared != InvalidId ? prepared : emitExpression(argument);
	// An array<T, N> read out of a buffer has the buffer's layout too, and is copied into the value's.
	if (const std::optional<Type> written = placeType(argument);
		written && parameter.type.isStdArray && sameArrayType(parameter.type, *written)) {
		value = convertImplicit(value, declaredTypeOf(parameter.type));
	}
	// A struct read out of a buffer has the buffer's layout, which the by-value conversion maps.
	const bool structValue = !parameter.type.namedType.empty() && !parameter.type.isPointer;
	if ((!structValue && _builder.typeOf(value) != declaredTypeOf(parameter.type))
		|| (tag && *tag != parameter.type.enumName)
		|| (parameter.type.enumName == "metal::component" && (!tag || *tag != "metal::component"))) {
		throw CompileError(what + " is not the type of parameter \"" + parameter.name + "\", "
			+ typeName(parameter.type) + "; a conversion would make a temporary in another address space");
	}
	return value;
}

} // namespace mslc
