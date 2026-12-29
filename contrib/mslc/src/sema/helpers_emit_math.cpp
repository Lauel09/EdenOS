#include "sema/emitter.h"

namespace mslc {

// A parameter is a value the body may assign to, as in C++, and the caller's
// copy must not change, so each named one is copied into a variable of the
// helper's own and the body reads and writes that.
void Emitter::emitHelper(const HelperFunction& helper) {
	const FunctionDecl& definition = *helper.definition;
	requireLowerableBody(definition);

	_helper = &definition;
	_bindings.clear();
	bindFileScopeArrays(definition.globalsBefore);
	_terminated = false;
	_controlDepth = 0;

	_builder.setSection(spirv::Section::Functions);
	const Id function = helper.ids.at(helperScope(helper));
	_builder.emitDeclTypedAt(spirv::OpFunction, helper.returnType, function,
		{ kFunctionControlNone, helper.type });

	// Two Function memory objects a function declares are assumed distinct unless decorated Aliased, and one
	// variable or array can reach a thread pointer, or a const reference passed by pointer, and a second pointer
	// or reference parameter. Mutable references alone are left undecorated.
	const auto threadPointer = [](const Parameter& p) {
		return p.type.isPointer && p.type.addressSpace == AddressSpace::Thread && p.type.resource == ResourceKind::None;
	};
	size_t threadObjects = 0;
	bool sharesObject = false;
	for (size_t i = 0; i < helper.parameterTypes.size(); ++i) {
		const Parameter& parameter = definition.parameters[i];
		if (helper.parameterTypes[i] != InvalidId) {
			const bool shares = threadPointer(parameter) || isConstReferenceByPointer(definition, i);
			sharesObject = sharesObject || shares;
			threadObjects += shares || parameter.isMutableReference();
		}
	}
	const bool mayAlias = sharesObject && threadObjects > 1;

	std::vector<Id> values;
	for (size_t i = 0; i < helper.parameterTypes.size(); ++i) {
		if (helper.parameterTypes[i] == InvalidId) {
			values.push_back(i < helper.threadgroupVariables.size() ? helper.threadgroupVariables[i] : InvalidId);
			continue;
		}
		values.push_back(_builder.emitTyped(spirv::OpFunctionParameter, helper.parameterTypes[i], { }));
		if (isConstReferenceByPointer(definition, i)) {
			_pointerConstReferences.insert(values.back());
		}

		// SPV_KHR_physical_storage_buffer wants exactly one of Aliased or Restrict on a
		// pointer parameter. Metal pointers may alias (f(out, out) is legal), so a
		// driver must not assume otherwise.
		const Parameter& parameter = definition.parameters[i];
		if (parameter.isDeviceReference()
			|| (i < helper.argumentReferences.size() && helper.argumentReferences[i])
			|| (parameter.type.isPointer
				&& (parameter.type.addressSpace == AddressSpace::Device
					|| parameter.type.addressSpace == AddressSpace::Constant))
			|| (parameter.isMemoryArrayReference() && parameter.type.addressSpace == AddressSpace::Device)
			|| (mayAlias && (threadPointer(parameter) || parameter.isMutableReference()
				|| isConstReferenceByPointer(definition, i)))) {
			_builder.emit(spirv::OpDecorate, { values.back(), static_cast<uint32_t>(spirv::Decoration::Aliased) });
		}
	}

	// A declaration is a function with no blocks, resolved when the module is linked.
	if (!definition.body) {
		_builder.emit(spirv::OpFunctionEnd, { });
		linkageAttributes(function, linkageName(definition), kLinkageImport);
		_helper = nullptr;
		return;
	}

	std::vector<Id> offsets(values.size(), InvalidId);
	for (size_t i = 0; i < helper.offsetParameters.size(); ++i) {
		if (helper.offsetParameters[i]) {
			offsets[i] = _builder.emitTyped(spirv::OpFunctionParameter, _types.scalar(ScalarKind::Int), { });
		}
	}

	std::vector<Id> textureIndices(values.size(), InvalidId);
	if (!isExported(definition)) {
		for (const size_t i: helper.flagParameters) {
			textureIndices[i] = _builder.emitTyped(spirv::OpFunctionParameter, _uintType, { });
		}
	}

	// A helper emitted to deduce its return type is emitted inside another's body, which keeps its own.
	Prologue outer = std::exchange(_prologue, Prologue());
	const Id entryBlock = _builder.nextId();
	const size_t body = _builder.functionsMark();
	beginBlock(entryBlock);
	for (size_t i = 0; i < values.size(); ++i) {
		const Parameter& parameter = definition.parameters[i];
		if (parameter.name.empty()) {
			continue;
		}

		if (i < helper.resourceStructs.size() && helper.resourceStructs[i]) {
			_bindings[parameter.name] = *helper.resourceStructs[i];
			continue;
		}

		if (i < helper.argumentReferences.size() && helper.argumentReferences[i]) {
			bindArgumentReference(parameter, *helper.argumentReferences[i], values[i]);
			continue;
		}

		if (parameter.type.resource != ResourceKind::None) {
			Binding bound;
			bound.functionResource = true;
			bound.id = values[i];
			// A caller may pass an element picked by a non-uniform index, which a helper emitted once cannot
			// tell from a uniform one, so with a descriptor array in the entry point what it loads is non-uniform.
			if (hasResourceArrays() && !parameter.type.arrayLength) {
				_nonUniformIds.insert(values[i]);
			}
			bound.isPointer = true;
			bound.atomicImage = i < helper.atomicImages.size() && helper.atomicImages[i];
			bound.pointeeType = resourcePointee(parameter.type, bound.atomicImage);
			bound.storageClass = spirv::StorageClass::UniformConstant;
			bound.pointeeMsl = parameter.type;
			bound.pointeeMsl.isPointer = false;
			bound.pointeeMsl.addressSpace = AddressSpace::None;
			bound.resourceArrayLength = parameter.type.arrayLength.value_or(0);
			bound.pointeeMsl.arrayLength.reset();
			bound.pointeeMsl.isStdArray = false;
			bound.resourcePointer = parameter.type.isPointer;
			// An exported helper's signature is fixed, so no call chooses its format.
			if (parameter.type.isTexture() && !parameter.type.arrayLength && !isExported(definition)) {
				bound.formatKey = imageFormatKey(definition, i);
			}
			if (parameter.type.isTexture()) {
				bound.textureParameter = textureParameterKey(definition, i);
				bound.metalIndexPassed = textureIndices[i] != InvalidId;
				bound.hasMetalIndex = bound.metalIndexPassed;
				bound.metalIndexOffset = textureIndices[i];
			}
			_bindings[parameter.name] = bound;
			continue;
		}

		if (parameter.type.isPointer) {
			const bool constantArray = parameter.type.addressSpace == AddressSpace::Constant
				&& i < helper.threadgroupVariables.size() && helper.threadgroupVariables[i] != InvalidId;
			if (parameter.type.addressSpace == AddressSpace::Device
				|| (parameter.type.addressSpace == AddressSpace::Constant && !constantArray)) {
				// A pointer to one element of the buffer the argument named: p[i]
				// steps by the element's Metal size, and *p and p->field reach
				// element 0; the element is the laid-out form a buffer member has.
				Binding bound;
				bound.id = values[i];
				bound.isPointer = true;
				bound.pointeeType = bufferParamTypes(parameter.type).first;
				bound.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
				bound.structType = parameter.type.namedType.empty()
					? nullptr : _unit.findStruct(parameter.type.namedType);
				bound.elementPointer = true;
				bound.atomicReference = parameter.atomicReference;
				bound.pointerConst = parameter.atomicReference;
				bound.referencedLength = parameter.referencedLength;
				bound.readOnly = parameter.type.isConst
					|| parameter.type.addressSpace == AddressSpace::Constant;
				bound.pointeeMsl = parameter.type;
				bound.pointeeMsl.isPointer = false;
				bound.pointeeMsl.isConst = false;
				_bindings[parameter.name] = bound;
				continue;
			}
			// An array, or (no length) one variable. A pointer that starts elsewhere in the array, or points
			// at a variable, is bound as a pointer local over it.
			const uint32_t length = helper.arrayLengths[i];
			Type pointee = length ? boundArray(parameter.type, length) : parameter.type;
			pointee.isPointer = false;
			// A constant array is always a pointer at an offset, so that every pointer form the helper
			// writes is lowered, as for one given a buffer.
			if (constantArray && offsets[i] == InvalidId) {
				offsets[i] = _builder.emitDeclTyped(spirv::OpConstant, _types.scalar(ScalarKind::Int), { 0 });
			}
			const bool direct = length && offsets[i] == InvalidId;
			const std::string base = direct ? parameter.name : "<pointee of " + parameter.name + ">";
			const bool threadgroup = parameter.type.addressSpace == AddressSpace::Threadgroup;
			bindLocal(base, values[i], threadgroup || constantArray ? helper.threadgroupTypes[i]
					: length ? arrayTypeOf(pointee) : declaredTypeOf(pointee), pointee,
				threadgroup ? spirv::StorageClass::Workgroup
					: constantArray ? spirv::StorageClass::Private : spirv::StorageClass::Function);
			if (constantArray) {
				_bindings[base].readOnly = true;
			}
			if (!direct) {
				Type element = pointee;
				element.dropOuterDimension();
				bindPointer(parameter.name, base, element, offsets[i], _bindings.at(base).readOnly,
					parameter.type.isPointerConst || parameter.atomicReference);
				_bindings[parameter.name].atomicReference = parameter.atomicReference;
			}
			_bindings[parameter.name].pointerParameter = !parameter.referencedLength;
			_bindings[parameter.name].referencedLength = parameter.referencedLength;
			continue;
		}

		if (parameter.isMemoryArrayReference() && parameter.type.addressSpace == AddressSpace::Threadgroup) {
			bindLocal(parameter.name, values[i], arrayTypeOf(parameter.type), parameter.type,
				spirv::StorageClass::Workgroup);
			_bindings[parameter.name].readOnly = parameter.type.isConst;
			continue;
		}

		if (parameter.isMemoryArrayReference()) {
			Binding bound;
			bound.id = values[i];
			bound.isPointer = true;
			bound.pointeeType = laidOutArrayType(parameter.type);
			bound.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
			bound.pointeeMsl = parameter.type;
			bound.structType = parameter.type.namedType.empty()
				? nullptr : _unit.findStruct(parameter.type.namedType);
			bound.readOnly = parameter.type.isConst;
			bound.isAddress = true;
			_bindings[parameter.name] = bound;
			continue;
		}

		if (parameter.isReference && parameter.type.addressSpace == AddressSpace::ObjectData) {
			Binding bound;
			bound.id = values[i];
			bound.isPointer = true;
			bound.pointeeType = declaredTypeOf(parameter.type);
			bound.storageClass = spirv::StorageClass::Function;
			bound.pointeeMsl = parameter.type;
			bound.structType = _unit.findStruct(parameter.type.namedType);
			bound.readOnly = parameter.type.isConst;
			bound.isAddress = true;
			_bindings[parameter.name] = bound;
			continue;
		}

		if (parameter.isDeviceReference()) {
			// The address of the caller's place, read and written where it is, as a local reference is.
			Binding bound;
			bound.id = values[i];
			bound.isPointer = true;
			bound.pointeeType = deviceReferentType(parameter.type);
			// The place of a bool or bfloat holds its storage form, and loads and stores through it convert.
			Type pointer = parameter.type;
			pointer.isPointer = true;
			if (const Id element = bufferParamTypes(pointer).first; _types.hasStorageForm(element)) {
				_byteAddresses[values[i]] = element;
			}
			// Loads and stores through a packed place carry its own alignment.
			if (parameter.type.isPacked) {
				_packedAddresses.insert(values[i]);
			}
			bound.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
			bound.pointeeMsl = parameter.type;
			bound.pointeeMsl.isConst = false;
			bound.structType = parameter.type.namedType.empty()
				? nullptr : _unit.findStruct(parameter.type.namedType);
			bound.readOnly = parameter.type.isConst;
			bound.isAddress = true;
			_bindings[parameter.name] = bound;
			continue;
		}

		if (parameter.isMutableReference() || isConstReferenceByPointer(definition, i)) {
			bindLocal(parameter.name, values[i], declaredTypeOf(parameter.type), parameter.type);
			continue;
		}

		const Id type = helper.parameterTypes[i];
		const Id variable = _builder.emitDeclTyped(spirv::OpVariable,
			_types.pointer(spirv::StorageClass::Function, type),
			{ static_cast<uint32_t>(spirv::StorageClass::Function) });
		_builder.emit(spirv::OpStore, { variable, values[i] });
		bindLocal(parameter.name, variable, type, parameter.type);
	}

	bindCaptures(definition);

	// decltype's operand is typed with the parameters alone in scope, and not evaluated.
	if (definition.decltypeReturn) {
		Type declared;
		discardLifted([&] {
			const Id value = emitExpression(*definition.decltypeReturn);
			declared = deducedTypeOf(*definition.decltypeReturn, value, "\"" + definition.name + "\"");
		});
		_deducedReturns[&definition] = declared;
	}

	makeReassignedPointersVariables(definition.parameters, *definition.body);
	emitFunctionBody(*definition.body);
	// An auto function no return gave a value to returns void.
	if (returnTypeOf(definition).isAuto) {
		_deducedReturns[&definition] = Type();
	}


	// A path that reaches the end of a function returning a value is undefined
	// in C++ and Apple only warns for it, so it is not made up a value. A block
	// left open by a structured if whose branches all return is dead, and this
	// terminates that too.
	if (!_terminated) {
		if (returnsVoid(definition)) {
			terminate(spirv::OpReturn, { });
		} else if (_entryPoint->stage == Stage::Fragment) {
			// A fragment reaches this after discard_fragment(), which it runs past, so it must not be
			// undefined behaviour. The caller goes on as a helper and may index with the value, so it is zero.
			terminate(spirv::OpReturnValue, { _types.zero(declaredTypeOf(returnTypeOf(definition))) });
		} else {
			terminate(spirv::OpUnreachable, { });
		}
	}
	placePrologue(body, entryBlock);
	_prologue = std::move(outer);
	_builder.emit(spirv::OpFunctionEnd, { });

	_helper = nullptr;
	flushDeferredFunctions();
}

// The operand of a return in a function returning void: an expression of type void, such as a call to another
// function returning void, is allowed and evaluated ([stmt.return]); any other value is an error.
// A comma's left operand is a statement of its own, and each value of a conditional is a return operand too.
void Emitter::emitVoidReturnValue(const Expression& expression, const std::string& quoted) {
	if (isVoidCast(expression)) {
		emitExpressionStatement(expression);
		return;
	}
	if (expression.kind == ExpressionKind::Comma) {
		emitExpressionStatement(*expression.left);
		emitVoidReturnValue(*expression.right, quoted);
		return;
	}
	if (expression.kind == ExpressionKind::Conditional) {
		emitVoidConditional(expression, &quoted);
		return;
	}
	if (expression.kind == ExpressionKind::Call && emitVoidCall(expression, &quoted)) {
		return;
	}
	throw CompileError(quoted + " returns void, so its return cannot carry a value");
}

// A call that has no value, or whose value is dropped: a helper, or a builtin returning void (an atomic store,
// a barrier, a texture write). Returns false for any other call, which is then an expression. With
// returnedBy, the call is the operand of a return in that function, so a helper has to return void.
bool Emitter::emitVoidCall(const Expression& call, const std::string* returnedBy) {
	if (emitMeshVoidCall(call)) {
		return true;
	}
	if (const Expression* object = operatorCall(call)) {
		return emitVoidCall(*object, returnedBy);
	}
	// A method of an interpolant has a value, whatever member functions the source's own structs have.
	if (interpolantReceiver(call)) {
		return false;
	}
	const Expression* receiver = nullptr;
	std::vector<Id> prepared;
	if (HelperFunction* helper = findHelper(call, receiver, prepared)) {
		if (returnedBy && !returnsVoid(*helper->definition)) {
			throw CompileError(*returnedBy + " returns void, so its return cannot carry a value");
		}
		emitHelperCall(call, *helper, receiver, prepared);
		return true;
	}
	const std::string name = call.left->kind == ExpressionKind::Identifier
		? builtinCalleeName(call.left->name) : std::string();
	if (name == "atomic_store_explicit") {
		emitAtomicCall(call);
		return true;
	}
	if (name == "threadgroup_barrier" || name == "simdgroup_barrier" || name == kSimdgroupMatrixBarrier) {
		emitBarrierCall(call);
		return true;
	}
	if (name == "atomic_thread_fence") {
		emitFenceCall(call);
		return true;
	}
	if (isImageblockCall(call)) {
		std::string method;
		isImageblockCall(call, &method);
		if (method == "write" && _imageblock && _imageblock->implicit) {
			emitImplicitImageblockWrite(call);
			return true;
		}
	}
	if (call.left->kind == ExpressionKind::Member && call.left->memberName == "write") {
		const Binding texture = textureReceiver(call);
		if (!call.arguments.empty() && isImageblockCall(*call.arguments.front())) {
			emitImageblockSliceWrite(call, texture);
		} else {
			emitTextureWrite(call, texture);
		}
		return true;
	}
	if (call.left->kind == ExpressionKind::Member && call.left->memberName == "atomic_store") {
		emitTextureAtomic(call, textureReceiver(call));
		return true;
	}
	if (call.left->kind == ExpressionKind::Member && call.left->memberName == "fence") {
		emitTextureFence(call, textureReceiver(call));
		return true;
	}
	return false;
}

// c ? a : b with no value, as the if it stands for. With returnedBy, each value is a return operand.
void Emitter::emitVoidConditional(const Expression& expression, const std::string* returnedBy) {
	const Id condition = emitCondition(*expression.left);
	const Id thenLabel = _builder.nextId();
	const Id elseLabel = _builder.nextId();
	const Id mergeLabel = _builder.nextId();
	_builder.emit(spirv::OpSelectionMerge, { mergeLabel, kSelectionControlNone });
	terminate(spirv::OpBranchConditional, { condition, thenLabel, elseLabel });

	const ControlDepthScope depth(_controlDepth);
	for (size_t i = 0; i < 2; ++i) {
		beginBlock(i == 0 ? thenLabel : elseLabel);
		if (returnedBy) {
			emitVoidReturnValue(*expression.arguments.at(i), *returnedBy);
		} else {
			emitExpressionStatement(*expression.arguments.at(i));
		}
		branchUnlessTerminated(mergeLabel);
	}
	beginBlock(mergeLabel);
}

void Emitter::emitHelperReturn(const Statement& statement) {
	const std::string quoted = "\"" + _helper->name + "\"";
	// The first return of an auto function gives it its type; a later one has to give the same type
	// ([dcl.spec.auto]: each return deduces, and the deductions have to agree). A braced list deduces none.
	if (_helper->returnType.isAuto && statement.expression
		&& statement.expression->kind == ExpressionKind::InitList && !statement.expression->constructType) {
		throw CompileError(quoted + " is declared auto, and a braced list deduces no return type");
	}
	// A decltype type is known before the body, and each return converts to it.
	if (_helper->decltypeReturn && statement.expression) {
		const Id value = emitExpression(*statement.expression);
		terminate(spirv::OpReturnValue, { convertImplicit(value, declaredTypeOf(returnTypeOf(*_helper))) });
		return;
	}
	if (returnTypeOf(*_helper).isAuto) {
		if (!statement.expression) {
			_deducedReturns[_helper] = Type();
			terminate(spirv::OpReturn, { });
			return;
		}
		const Id value = emitExpression(*statement.expression);
		const Type deduced = deducedTypeOf(*statement.expression, value, quoted);
		if (!deduced.isPointer && declaresCopy(deduced.namedType)) {
			throw CompileError(quoted + " is declared auto and returns \"" + deduced.namedType
				+ "\", which has a copy constructor, and that is not lowered yet");
		}
		if (hasHiddenCaptures(deduced.namedType)) {
			throw CompileError(quoted + " returns a lambda that captures by reference (or a buffer, texture or "
				"sampler), which is not lowered");
		}
		_deducedReturns[_helper] = deduced;
		// A struct read from a buffer is the laid-out form; the function returns the value form.
		terminate(spirv::OpReturnValue, { convertImplicit(value, declaredTypeOf(returnTypeOf(*_helper))) });
		return;
	}
	if (_helper->returnType.isAuto && !returnsVoid(*_helper) && statement.expression) {
		const Id value = emitExpression(*statement.expression);
		const Type& deduced = returnTypeOf(*_helper);
		const Type here = deducedTypeOf(*statement.expression, value, quoted);
		if (typeName(here) != typeName(deduced)) {
			throw CompileError(quoted + " is declared auto, and its returns deduce " + typeName(deduced)
				+ " and " + typeName(here) + ", which have to be one type");
		}
		terminate(spirv::OpReturnValue, { convertImplicit(value, declaredTypeOf(deduced)) });
		return;
	}


	if (returnsVoid(*_helper)) {
		if (statement.expression) {
			emitVoidReturnValue(*statement.expression, quoted);
		}

		terminate(spirv::OpReturn, { });
		return;
	}

	if (!statement.expression) {
		throw CompileError(quoted + " returns " + typeName(returnTypeOf(*_helper))
			+ ", so a return needs a value");
	}
	if (!returnTypeOf(*_helper).enumName.empty()) {
		requireEnumValue(_helper->returnType.enumName, *statement.expression, "the value " + quoted + " returns");
	} else {
		// A scoped enum converts to no return type. (A call, a comma's last operand included, is left out:
		// enumOf refuses some it cannot type.)
		const Expression* returned = statement.expression.get();
		while (returned->kind == ExpressionKind::Comma) {
			returned = returned->right.get();
		}
		if (returned->kind != ExpressionKind::Call) {
			requireEnumValue("", *returned, "the value " + quoted + " returns");
		}
	}
	const bool braced = statement.expression->kind == ExpressionKind::InitList && !statement.expression->constructType;
	if (braced && !_helper->returnType.enumName.empty()) {
		throw CompileError("a braced list is returned as " + typeName(_helper->returnType) + ", an enum, which is not lowered");
	}
	const Expression& returned = braced ? *statement.expression
		: returnedExpression(statement, returnTypeOf(*_helper));
	std::vector<const Expression*> referenceCalls;
	if (_helper->returnsReference) {
		checkReferenceReturned(*statement.expression, referenceCalls);
	}
	const Id value = braced ? emitInitListValue(_helper->returnType, *statement.expression)
		: emitExpression(returned);
	for (const Expression* call: referenceCalls) {
		if (!_referenceCalls.count(call)) {
			throw CompileError(quoted + " returns a reference, and a call that returns a value cannot be bound "
				"to it");
		}
	}
	terminate(spirv::OpReturnValue, { convertImplicit(value, declaredTypeOf(_helper->returnType)) });
}
// The declarations a return sees, by name.
using Visible = std::map<std::string, const VariableDeclaration*>;

static void collectReturns(const Statement& statement, Visible& visible,
	std::vector<std::pair<const Statement*, Visible>>& returns) {

	if (statement.kind == StatementKind::Return) {
		returns.emplace_back(&statement, visible);
	}
	if (statement.declaration) {
		visible[statement.declaration->name] = &*statement.declaration;
	}
	const auto nested = [&](const std::vector<StatementPtr>& children, Visible& scope) {
		for (const StatementPtr& child: children) { collectReturns(*child, scope, returns); }
	};
	if (statement.kind == StatementKind::Compound) {
		Visible scope = visible;
		nested(statement.children, scope);
	}
	Visible scope = visible;
	if (statement.forInitializer) {
		scope[statement.forInitializer->name] = &*statement.forInitializer;
	}
	for (const Statement* body: { statement.thenBranch.get(), statement.elseBranch.get(), statement.forBody.get(),
			statement.whileBody.get() }) {
		if (body) {
			Visible inner = scope;
			collectReturns(*body, inner, returns);
		}
	}
	nested(statement.switchPreamble, scope);
	for (const SwitchCase& label: statement.switchCases) {
		nested(label.body, scope);
	}
}

static const VariableDeclaration* declaredAs(const Expression& expression, const Visible& visible) {
	if (expression.kind != ExpressionKind::Identifier || expression.fileScope) {
		return nullptr;
	}
	const auto found = visible.find(expression.name);
	return found == visible.end() ? nullptr : found->second;
}

// Whether an expression names, through a comma or a conditional, a parameter passed by value.
static bool namesValueParameter(const Expression& expression, const FunctionDecl& function, const Visible& visible) {
	if (expression.kind == ExpressionKind::Comma) {
		return namesValueParameter(*expression.right, function, visible);
	}
	if (expression.kind == ExpressionKind::Conditional) {
		return namesValueParameter(*expression.arguments[0], function, visible)
			|| namesValueParameter(*expression.arguments[1], function, visible);
	}
	return expression.kind == ExpressionKind::Identifier && !declaredAs(expression, visible)
		&& std::any_of(function.parameters.begin(), function.parameters.end(), [&](const Parameter& parameter) {
			return parameter.name == expression.name && parameter.name != "this" && !parameter.isReference;
		});
}

const Expression& Emitter::returnedExpression(const Statement& statement, const Type& type) {
	const Expression& returned = *statement.expression;
	if (_helper->isConstructor || _helper->returnsReference || type.isPointer || !declaresCopy(type.namedType)) {
		return returned;
	}
	Visible none;
	std::vector<std::pair<const Statement*, Visible>> returns;
	collectReturns(*_helper->body, none, returns);
	const auto own = std::find_if(returns.begin(), returns.end(),
		[&](const auto& entry) { return entry.first == &statement; });
	const Visible visible = own == returns.end() ? Visible() : own->second;
	if (namesValueParameter(returned, *_helper, visible)) {
		throw CompileError("\"" + _helper->name + "\" returns a \"" + type.namedType + "\" parameter passed by "
			"value, which has a copy constructor the call does not run, and that is not lowered yet (#559)");
	}
	// Clang elides the copy of a local where every return in the local's scope returns it.
	const VariableDeclaration* local = declaredAs(returned, visible);
	if (local && !local->isReference && (local->type.addressSpace == AddressSpace::None
			|| local->type.addressSpace == AddressSpace::Thread)
		&& std::all_of(returns.begin(), returns.end(), [&](const auto& entry) {
			const bool inScope = std::any_of(entry.second.begin(), entry.second.end(),
				[&](const auto& named) { return named.second == local; });
			return !inScope || (entry.first->expression
				&& declaredAs(*entry.first->expression, entry.second) == local);
		})) {
		return returned;
	}
	if (type.arrayLength) {
		refuseUnrunCopy(returned, type, InvalidId, "\"" + _helper->name + "\" returning an array");
		return returned;
	}
	return copiedExpression(type.namedType, returned);
}

const Expression& Emitter::copiedExpression(const std::string& type, const Expression& source) {
	auto call = std::make_unique<Expression>();
	call->kind = ExpressionKind::Call;
	call->line = source.line;
	call->constructorCall = true;
	call->constructType = Type();
	call->constructType->namedType = type;
	call->left = std::make_unique<Expression>();
	call->left->kind = ExpressionKind::Identifier;
	const size_t tail = type.rfind("::");
	call->left->name = type + "::" + (tail == std::string::npos ? type : type.substr(tail + 2));
	call->arguments.push_back(cloneExpression(source));
	_defaultCalls.push_back(std::move(call));
	return *_defaultCalls.back();
}

const Expression& Emitter::copyInitialiser(const Type& type, const Expression& source) {
	if (type.isPointer || type.arrayLength || type.namedType.empty() || source.kind == ExpressionKind::InitList
		|| source.constructorCall || !declaresCopy(type.namedType)) {
		return source;
	}
	const StructDecl* found = classOf(source);
	return found && found->name == type.namedType ? copiedExpression(type.namedType, source) : source;
}

// For a place that copies a value and runs no constructor: C++ would run one for an lvalue.
void Emitter::refuseUnrunCopy(const Expression& source, const Type& target, Id value, const std::string& place) {
	if (target.isPointer || target.namedType.empty() || !declaresCopy(target.namedType)) {
		return;
	}
	if (!target.arrayLength) {
		const std::string* name = value == InvalidId ? nullptr : _types.structNameOf(_builder.typeOf(value), nullptr);
		if (!name || *name != target.namedType) {
			return;
		}
	}
	if (!isPrvalue(source).value_or(false)) {
		throw CompileError(place + " copies \"" + target.namedType + "\", which has a copy constructor to run, "
			"and that is not lowered yet (#559)");
	}
}

// What a function returning a reference returns has to be a place the reference binds to: a variable, an
// element, a member, a conditional of two of them, or the result of a call that returns a reference, which
// is checked once it is emitted. Its type is the one the reference names, and a reference that is not const
// cannot bind a const place, as C++ requires ([dcl.init.ref]).
void Emitter::checkReferenceReturned(const Expression& returned, std::vector<const Expression*>& calls) {
	const std::string quoted = "\"" + _helper->name + "\"";
	if (returned.kind == ExpressionKind::Conditional) {
		checkReferenceReturned(*returned.arguments[0], calls);
		checkReferenceReturned(*returned.arguments[1], calls);
		return;
	}
	if (returned.kind == ExpressionKind::Call) {
		calls.push_back(&returned);
		return;
	}
	const bool place = returned.kind == ExpressionKind::Identifier || returned.kind == ExpressionKind::Member
		|| returned.kind == ExpressionKind::Index;
	if (place && !_helper->returnType.isConst && isVectorComponent(returned)) {
		throw CompileError(quoted + " returns a non-const reference, which cannot bind to a vector element "
			"(Apple rejects it)");
	}
	std::optional<Type> type = place && !isTemporaryPart(returned) ? placeType(returned) : std::nullopt;
	// p[i] on a device or constant pointer.
	if (!type && returned.kind == ExpressionKind::Index && returned.left->kind == ExpressionKind::Identifier
		&& pointerForm(*returned.left)) {
		type = pointerRoot(*returned.left)->pointeeMsl;
	}
	if (!type) {
		throw CompileError(quoted + " returns a reference, which has to be bound to a variable, an element or a "
			"member");
	}
	// Apple converts no address space: the place has to be in the one the reference names.
	const AddressSpace space = _helper->referenceSpace;
	const bool there = space == AddressSpace::Device ? inDeviceSpace(returned)
		: space == AddressSpace::Constant ? inConstantSpace(returned)
		: space == AddressSpace::Threadgroup ? inThreadgroupSpace(returned)
		: !inDeviceSpace(returned) && !inConstantSpace(returned) && !inThreadgroupSpace(returned);
	if (!there) {
		throw CompileError(quoted + " returns a reference to " + std::string(addressSpaceName(space))
			+ " memory, which cannot be bound to a place in another address space");
	}
	const auto bare = [](Type t) {
		t.isConst = false;
		t.isVolatile = false;
		t.coherent = false;
		t.isConstexpr = false;
		t.addressSpace = AddressSpace::None;
		return typeName(t);
	};
	if (bare(*type) != bare(_helper->returnType)) {
		throw CompileError(quoted + " returns a reference to " + bare(_helper->returnType) + ", which cannot be "
			"bound to a " + bare(*type));
	}
	if (type->coherent && !_helper->returnType.coherent) {
		throw CompileError(quoted + " returns a reference that is not coherent-qualified, which cannot be bound "
			"to a coherent place");
	}
	if (!_helper->returnType.isConst && (type->isConst || readOnlyRoot(storeRoot(returned)))) {
		throw CompileError(quoted + " returns a reference that is not const, which cannot be bound to a const "
			"place");
	}
}


// The store a builtin's out parameter makes: the argument has to be a place of exactly the type the
// function writes, as a reference parameter binds only that (Apple rejects a swizzle, a constant
// and a rvalue, and an int for a float).
void Emitter::storeOutParameter(const Expression& target, Id value, const std::string& function) {
	if (target.kind == ExpressionKind::Member && !structOf(*target.left)) {
		throw CompileError(function + "'s out parameter has to be a variable, and a vector component "
			"does not bind to a reference");
	}
	requireStorable(target);
	if (readOnlyRoot(storeRoot(target))) {
		throw CompileError(function + "'s out parameter is not writable: it is in the constant address space "
			"or declared const");
	}
	const Id address = emitPlaceAddress(target);
	const auto storage = _types.storageClassOf(_builder.typeOf(address));
	if (!storage || *storage != spirv::StorageClass::Function) {
		throw CompileError(function + "'s out parameter is a thread reference, and cannot bind to a place in "
			"device, constant or threadgroup memory; use a local variable");
	}
	const Id pointee = valueTypeAt(address);
	if (pointee != _builder.typeOf(value)) {
		throw CompileError(function + "'s out parameter has to be the same type as its first argument "
			"(an integer vector of that width for frexp)");
	}
	storeToAddress(address, pointee, value);
}

// ldexp, frexp, modf and sincos. A half goes through float, which holds every half exactly, so the
// result narrows without a second rounding.
Id Emitter::emitExponentBuiltin(const MathBuiltin& builtin, const std::vector<ExpressionPtr>& arguments,
	const std::string* floatVariant) {
	constexpr uint32_t kModfStruct = 36;
	constexpr uint32_t kFAbs = 4;
	constexpr uint32_t kSin = 13;
	constexpr uint32_t kCos = 14;
	constexpr uint32_t kFrexpStruct = 52;
	constexpr uint32_t kLdexp = 53;
	const std::string name = builtin.name;
	Id value = emitNonComponent(*arguments[0], name);
	// ldexp, frexp, modf and sincos take a scalar bfloat as a float and give a float (measured with Apple's compiler).
	if (_types.isBFloat(_builder.typeOf(value))) {
		value = widenBFloat(value);
	}
	if (floatVariant) {
		value = floatVariantResult(value, *floatVariant);
	}
	const Id type = _builder.typeOf(value);
	if (_types.matrixInfo(type) || !_types.isFloat(type) || _types.bitWidth(type) > 32) {
		throw CompileError(name + " takes float or half scalars or vectors");
	}
	const uint32_t width = _types.vectorWidth(type);
	const bool isHalf = _types.bitWidth(type) == 16;
	const auto vectorOf = [&](ScalarKind kind) {
		return width > 1 ? _types.vector(kind, width) : _types.scalar(kind);
	};
	const Id wide = isHalf ? vectorOf(ScalarKind::Float) : type;
	const Id intType = vectorOf(ScalarKind::Int);
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	const Id widened = isHalf ? convert(value, type, wide) : value;
	const auto narrow = [&](Id result) { return isHalf ? convert(result, wide, type) : result; };
	const auto field = [&](Id structure, Id fieldType, uint32_t index) {
		return _builder.emitTyped(spirv::OpCompositeExtract, fieldType, { structure, index });
	};

	if (builtin.shape == MathShape::Sincos) {
		const Id sine = glslInstruction(kSin, type, { value });
		storeOutParameter(*arguments[1], glslInstruction(kCos, type, { value }), name);
		return sine;
	}

	if (builtin.shape == MathShape::Modf) {
		const Id pair = glslInstruction(kModfStruct, _builder.emitDecl(spirv::OpTypeStruct, { wide, wide }), { widened });
		const Id whole = narrow(field(pair, wide, 1));
		storeOutParameter(*arguments[1], whole, name);
		return narrow(field(pair, wide, 0));
	}

	const auto floatConstant = [&](float constantValue) { return packFloatConstant(wide, constantValue); };
	const auto isInfinity = [&](Id operand) { return _builder.emitTyped(spirv::OpIsInf, boolType, { operand }); };

	if (builtin.shape == MathShape::Frexp) {
		// Apple's frexp (measured on the GPU): an infinity or a NaN keeps itself as the mantissa with
		// exponent 0, a zero gives a positive-zero mantissa with exponent 0, and a float denormal is
		// decomposed like any other value. GLSL's FrexpStruct gives the exponent 129 for an infinity and -0
		// for -0, and a device may flush a denormal, so that one is taken apart on its bits.
		const Id pair = glslInstruction(kFrexpStruct, _builder.emitDecl(spirv::OpTypeStruct, { wide, intType }), { widened });
		const FloatBits bits = emitFloatBits(widened);
		const Id noExponent = _builder.emitTyped(spirv::OpLogicalOr, boolType,
			{ bits.isZero, _builder.emitTyped(spirv::OpLogicalOr, boolType,
				{ isInfinity(widened), _builder.emitTyped(spirv::OpIsNan, boolType, { widened }) }) });
		const Id uintType = vectorOf(ScalarKind::UInt);
		const auto word = [&](uint32_t value) {
			return packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(width, value));
		};
		const auto number = [&](int32_t value) {
			return packConstantVector(ScalarKind::Int, std::vector<uint32_t>(width, static_cast<uint32_t>(value)));
		};
		const Id whole = _builder.emitTyped(spirv::OpSelect, intType, { noExponent, number(0), field(pair, intType, 1) });
		const Id denormalExponent = _builder.emitTyped(spirv::OpISub, intType, { bits.highestBit, number(148) });
		storeOutParameter(*arguments[1],
			_builder.emitTyped(spirv::OpSelect, intType, { bits.isDenormal, denormalExponent, whole }), name);
		// The denormal's mantissa in [0.5, 1): its highest set bit becomes the implicit one.
		const Id shift = _builder.emitTyped(spirv::OpBitcast, uintType,
			{ _builder.emitTyped(spirv::OpISub, intType, { number(23), bits.highestBit }) });
		const Id fraction = _builder.emitTyped(spirv::OpBitwiseAnd, uintType,
			{ _builder.emitTyped(spirv::OpShiftLeftLogical, uintType, { bits.fraction, shift }), word(0x007FFFFF) });
		const Id denormalMantissa = _builder.emitTyped(spirv::OpBitcast, wide,
			{ _builder.emitTyped(spirv::OpBitwiseOr, uintType,
				{ _builder.emitTyped(spirv::OpBitwiseOr, uintType,
					{ _builder.emitTyped(spirv::OpBitwiseAnd, uintType, { bits.bits, word(0x80000000u) }), word(0x3F000000) }),
					fraction }) });
		const Id normalMantissa = _builder.emitTyped(spirv::OpSelect, wide,
			{ bits.isZero, floatConstant(0.0f), field(pair, wide, 0) });
		const Id mantissa = _builder.emitTyped(spirv::OpSelect, wide, { bits.isDenormal, denormalMantissa, normalMantissa });
		return narrow(mantissa);
	}

	Id exponent = emitNonComponent(*arguments[1], name);
	const Id exponentType = _builder.typeOf(exponent);
	const bool exponentIsNumber = !_types.matrixInfo(exponentType) && _types.bitWidth(exponentType) >= 8;
	if (!exponentIsNumber || (_types.vectorWidth(exponentType) != 1 && _types.vectorWidth(exponentType) != width)) {
		throw CompileError("ldexp's exponent has to be an integer scalar, or a vector as wide as its first argument");
	}
	// Apple takes a vector exponent only as intN: ldexp(float3, uint3) has no matching function.
	if (_types.vectorWidth(exponentType) != 1 && _types.componentOf(exponentType) != _types.scalar(ScalarKind::Int)) {
		throw CompileError("ldexp's vector exponent has to be an int vector, as Apple's has no overload for another element type");
	}
	if (_types.vectorWidth(exponentType) == 1) {
		exponent = convert(exponent, exponentType, _types.scalar(ScalarKind::Int));
		if (width > 1) {
			exponent = broadcast(exponent, intType);
		}
	} else {
		exponent = convert(exponent, exponentType, intType);
	}
	// lavapipe's ldexp turns an infinity into a NaN; it stays itself.
	return narrow(_builder.emitTyped(spirv::OpSelect, wide,
		{ isInfinity(widened), widened, glslInstruction(kLdexp, wide, { widened, exponent }) }));
}

// The specification names bfloat for the relational functions (MSL 6.5) and for no math or common one
// (6.3, 6.6). A bfloat widens exactly, so the relational ones are answered on the float, vectors included.
// Measured with Apple's compiler for the others: a scalar bfloat converts to float and the float overload
// takes the call, while a bfloat vector matches nothing. abs, max, min, clamp, max3 and median3 also have
// integer overloads, so there a float argument has to pick the float one.
void Emitter::promoteBFloatArguments(const MathBuiltin& builtin, std::vector<Id>& values) {
	const std::string name = builtin.name;
	bool anyBFloat = false;
	bool anyFloat = false;
	for (const Id value: values) {
		const Id type = _builder.typeOf(value);
		if (builtin.shape != MathShape::Classify && _types.isBFloatVector(type)) {
			throw CompileError(name + " takes no bfloat vector; convert the argument, as float3(x)");
		}
		anyBFloat = anyBFloat || _types.holdsBFloat(type);
		anyFloat = anyFloat || (_types.isFloat(type) && _types.bitWidth(type) == 32);
	}
	if (!anyBFloat) {
		return;
	}
	if (builtin.shape != MathShape::Classify) {
		if (isIntegerOnlyShape(builtin.shape)) {
			throw CompileError(name + " takes integers, not a bfloat");
		}
		if (builtin.signedInstruction != kNoInstruction && !anyFloat) {
			throw CompileError("a call of " + name + " with a bfloat and no float argument is ambiguous; "
				"convert an argument, as float(x)");
		}
	}
	for (Id& value: values) {
		const Id type = _builder.typeOf(value);
		if (_types.holdsBFloat(type)) {
			value = widenBFloat(value);
		} else if (builtin.signedInstruction == kNoInstruction
				&& _types.vectorWidth(type) == 1
				&& !(_types.isFloat(type) && _types.bitWidth(type) == 32)
				&& (_types.isFloat(type) || _types.bitWidth(type) >= 8)) {
			value = convert(value, type, _types.scalar(ScalarKind::Float));
		}
	}
}

Id Emitter::emitMathBuiltin(const MathBuiltin& builtin,
	const std::vector<ExpressionPtr>& arguments, const std::string* floatVariant) {

	const std::string name = builtin.name;
	if (arguments.size() != builtin.arity) {
		throw CompileError(name + " takes " + std::to_string(builtin.arity) + " argument"
			+ (builtin.arity == 1 ? "" : "s") + ", and this call passes "
			+ std::to_string(arguments.size()));
	}

	if (isOutParameterShape(builtin.shape)) {
		return emitExponentBuiltin(builtin, arguments, floatVariant);
	}

	const bool isDerivative = builtin.shape == MathShape::Fwidth || builtin.shape == MathShape::Dfdx
		|| builtin.shape == MathShape::Dfdy;
	if (isDerivative && _entryPoint->stage != Stage::Fragment) {
		throw StageError(name + " is only available in fragment functions");
	}

	std::vector<Id> values;
	for (const ExpressionPtr& argument: arguments) {
		values.push_back(emitNonComponent(*argument, name));
	}
	promoteBFloatArguments(builtin, values);
	for (Id& value: values) {
		const Id type = _builder.typeOf(value);
		if (_types.matrixInfo(type)) {
			throw CompileError(name + " takes scalars or vectors, not a matrix");
		}
		// A bool is one bit wide and a struct or pointer has no width at all.
		// (a bool offset or width of extract_bits and insert_bits converts to uint, as in Apple's compiler)
		const bool bitFieldCount = (builtin.shape == MathShape::ExtractBits || builtin.shape == MathShape::InsertBits)
			&& values.size() >= (builtin.shape == MathShape::ExtractBits ? 1u : 2u);
		if (!_types.isFloat(type) && _types.bitWidth(type) < 8 && !(bitFieldCount && _types.isBool(type))) {
			throw CompileError(name + " takes numeric scalars or vectors");
		}
		if (floatVariant) {
			value = floatVariantResult(value, *floatVariant);
		}
	}

	if (isDerivative) {
		const spirv::Opcode opcode = builtin.shape == MathShape::Dfdx ? spirv::OpDPdx
			: builtin.shape == MathShape::Dfdy ? spirv::OpDPdy : spirv::OpFwidth;
		const Id type = _builder.typeOf(values[0]);
		if (!_types.isFloat(type)) {
			throw CompileError(name + " takes float or half scalars or vectors");
		}

		if (_types.bitWidth(type) == 16) {
			const Id float32Type = _types.vector(ScalarKind::Float, _types.vectorWidth(type));
			const Id widened = convert(values[0], type, float32Type);
			if (builtin.shape != MathShape::Fwidth) {
				const Id result = _builder.emitTyped(opcode, float32Type, { widened });
				return convert(result, float32Type, type);
			}
			// Apple narrows |dx| and |dy| to half before adding them (measured on the GPU:
			// 1024 - 2^-10 plus 1.5 is 1026, not the 1025 a float32 sum gives). Core
			// SPIR-V derivatives are 32-bit, so each is taken in float32 and narrowed.
			if (_glslSet == InvalidId) {
				std::vector<uint32_t> setName;
				spirv::Builder::appendString(setName, "GLSL.std.450");
				_glslSet = _builder.emitDecl(spirv::OpExtInstImport, setName);
			}
			constexpr uint32_t kFAbs = 4;
			const auto magnitude = [&](spirv::Opcode derivative) {
				const Id difference = convert(_builder.emitTyped(derivative, float32Type, { widened }), float32Type, type);
				return _builder.emitTyped(spirv::OpExtInst, type, { _glslSet, kFAbs, difference });
			};
			const Id horizontal = magnitude(spirv::OpDPdx);
			const Id vertical = magnitude(spirv::OpDPdy);
			return _builder.emitTyped(spirv::OpFAdd, type, { horizontal, vertical });
		}

		return _builder.emitTyped(opcode, type, { values[0] });
	}

	// refract's eta is a scalar of its own, so only the first two of its
	// arguments say what type the call is in.
	// extract_bits and insert_bits take their offset and width as scalar uints beside the value or values.
	const size_t sharing = builtin.shape == MathShape::Refract || builtin.shape == MathShape::InsertBits ? 2
		: builtin.shape == MathShape::ExtractBits ? 1 : values.size();

	const bool takesIntegers = builtin.signedInstruction != kNoInstruction;

	// The type the call is in: the first vector argument's, since a scalar
	// beside it is broadcast. Among scalars alone it is the first float
	// argument's, as Apple types pow(x, 2) as float, or else the first's.
	Id type = _builder.typeOf(values[0]);
	for (size_t i = 0; i < sharing; ++i) {
		const Id argumentType = _builder.typeOf(values[i]);
		if (_types.vectorWidth(argumentType) > 1) {
			type = argumentType;
			break;
		}
		if (!_types.isFloat(type) && _types.isFloat(argumentType)) {
			type = argumentType;
		}
	}

	const uint32_t width = _types.vectorWidth(type);
	const Id component = width > 1 ? _types.componentOf(type) : type;
	const bool isFloat = _types.isFloat(type);
	const bool isSigned = _types.isSignedInt(type);
	const uint32_t bits = _types.bitWidth(type);

	const bool takesScalars = builtin.shape == MathShape::Componentwise
		|| builtin.shape == MathShape::Saturate || builtin.shape == MathShape::RoundHalfAway
		|| builtin.shape == MathShape::SignExact || builtin.shape == MathShape::FloatRemainder
		|| builtin.shape == MathShape::Classify || builtin.shape == MathShape::NextAfter
		|| builtin.shape == MathShape::Ilogb || builtin.shape == MathShape::Divide
		|| isComposedMathShape(builtin.shape)
		|| isIntegerBuiltinShape(builtin.shape);
	// Metal has no double, and GLSL.std.450's transcendentals take only 16 and
	// 32 bits.
	if (isFloat ? bits > 32 : !takesIntegers) {
		throw CompileError(name + " takes float or half" + (takesIntegers ? " or integer" : "")
			+ (takesScalars ? " scalars or vectors" : " vectors"));
	}

	if (!takesScalars && width == 1) {
		throw CompileError(name + " takes vectors, and Metal has no scalar " + name);
	}

	if (builtin.shape == MathShape::Cross && width != 3) {
		throw CompileError("cross takes three-component vectors, and these have "
			+ std::to_string(width));
	}

	// A scalar beside a vector is broadcast, as Metal converts a scalar to any
	// vector. Beside a float scalar only an integer is converted, and only
	// for a builtin with no integer form: Apple reports min(int, float) and
	// mix(half, half, float) as ambiguous.
	for (size_t i = 0; i < sharing; ++i) {
		const Id argumentType = _builder.typeOf(values[i]);
		if (argumentType == type) {
			continue;
		}

		const bool converts = width == 1 && !takesIntegers && !_types.isFloat(argumentType);
		if (_types.vectorWidth(argumentType) != 1 || (width == 1 && !converts)) {
			throw CompileError("the arguments of " + name + " have to be one type, or a "
				"scalar beside a vector");
		}

		values[i] = width > 1 ? broadcast(values[i], type) : convert(values[i], argumentType, type);
	}

	if (builtin.shape == MathShape::Refract) {
		if (_types.vectorWidth(_builder.typeOf(values[2])) != 1) {
			throw CompileError("refract's third argument is the scalar ratio of the indices "
				"of refraction, not a vector");
		}
		values[2] = convert(values[2], _builder.typeOf(values[2]), component);
	}

	if (builtin.shape == MathShape::ExtractBits || builtin.shape == MathShape::InsertBits) {
		const Id uintScalar = _types.scalar(ScalarKind::UInt);
		for (size_t i = sharing; i < values.size(); ++i) {
			const Id argumentType = _builder.typeOf(values[i]);
			if (_types.vectorWidth(argumentType) != 1 || _types.isFloat(argumentType)) {
				throw CompileError(name + "'s offset and width are scalar unsigned integers");
			}
			values[i] = convert(values[i], argumentType, uintScalar);
		}
	}

	if (builtin.shape == MathShape::Classify) {
		return emitClassify(name, values, type);
	}

	if (isIntegerBuiltinShape(builtin.shape)) {
		return emitIntegerBuiltin(builtin, values, type);
	}

	if (builtin.shape == MathShape::Dot) {
		return _builder.emitTyped(spirv::OpDot, component, { values[0], values[1] });
	}
	if (builtin.shape == MathShape::LengthSquared) {
		return _builder.emitTyped(spirv::OpDot, component, { values[0], values[0] });
	}
	if (builtin.shape == MathShape::DistanceSquared) {
		const Id difference = _builder.emitTyped(spirv::OpFSub, type, { values[0], values[1] });
		return _builder.emitTyped(spirv::OpDot, component, { difference, difference });
	}
	if (builtin.shape == MathShape::Divide) {
		if (!isFloat) {
			throw CompileError("divide takes float or half scalars or vectors");
		}
		return _builder.emitTyped(spirv::OpFDiv, type, { values[0], values[1] });
	}
	if (builtin.shape == MathShape::Ilogb) {
		if (!isFloat) {
			throw CompileError("ilogb takes float or half scalars or vectors");
		}
		return emitIlogb(values[0], type);
	}
	if (builtin.shape == MathShape::NextAfter) {
		if (!isFloat) {
			throw CompileError("nextafter takes float or half scalars or vectors");
		}
		return emitNextAfter(values[0], values[1], type);
	}

	if (builtin.shape == MathShape::Saturate) {
		Id zero = _builder.emitDeclTyped(spirv::OpConstant, component, { 0u });
		// 1.0 as a half is 0x3C00, not the float's bits; 0.0 is zero bits in both.
		Id one = _builder.emitDeclTyped(spirv::OpConstant, component,
			{ bits == 16 ? 0x3C00u : 0x3F800000u });
		if (width > 1) {
			zero = _builder.emitDeclTyped(spirv::OpConstantComposite, type,
				std::vector<uint32_t>(width, zero));
			one = _builder.emitDeclTyped(spirv::OpConstantComposite, type,
				std::vector<uint32_t>(width, one));
		}
		values.push_back(zero);
		values.push_back(one);
	}

	if (builtin.shape == MathShape::RoundHalfAway) {
		return emitRoundHalfAway(values[0], type, bits);
	}
	if (isComposedMathShape(builtin.shape)) {
		return emitComposedMath(builtin.shape, values, type,
			floatVariant && floatVariant->find("precise::") != std::string::npos);
	}
	if (builtin.shape == MathShape::SignExact) {
		return emitSignExact(values[0], type, bits);
	}
	if (builtin.shape == MathShape::FloatRemainder) {
		if (bits == 16) {
			// The quotient of a half remainder can pass the half range (65504 / 6), and a
			// driver that forms it in half precision answers infinity where Apple answers
			// the remainder, so it is computed in float and narrowed.
			const uint32_t width = _types.vectorWidth(type);
			const Id wide = width > 1 ? _types.vector(ScalarKind::Float, width) : _types.scalar(ScalarKind::Float);
			const Id a = convert(values[0], type, wide);
			const Id b = convert(values[1], type, wide);
			return convert(_builder.emitTyped(spirv::OpFRem, wide, { a, b }), wide, type);
		}
		return _builder.emitTyped(spirv::OpFRem, type, { values[0], values[1] });
	}

	const uint32_t instruction = isFloat ? builtin.floatInstruction
		: isSigned ? builtin.signedInstruction : builtin.unsignedInstruction;
	if (instruction == kIdentityInstruction) {
		return values[0];
	}
	if (instruction == kNoInstruction) {
		throw CompileError(name + " of an unsigned integer is not lowered yet");
	}

	if (_glslSet == InvalidId) {
		// The set name is a literal string operand, not an OpString id.
		std::vector<uint32_t> setName;
		spirv::Builder::appendString(setName, "GLSL.std.450");
		_glslSet = _builder.emitDecl(spirv::OpExtInstImport, setName);
	}

	// Apple forms these in float and narrows: tanh, asinh, acosh and atanh overflow or cancel in half
	// (asinh(3000h) is 8.7, not inf). pow and atan2 of a half, also beside an integer, are composed in float by
	// emitComposedMath.
	// Still differing from Apple: acosh below 1 (mslc -inf, Apple NaN), and asinh/atanh of -0h and of subnormals.
	constexpr uint32_t kTanh = 21;
	constexpr uint32_t kAtanh = 24;
	if (isFloat && bits == 16 && builtin.shape == MathShape::Componentwise
		&& instruction >= kTanh && instruction <= kAtanh) {
		const Id wide = width > 1 ? _types.vector(ScalarKind::Float, width) : _types.scalar(ScalarKind::Float);
		std::vector<uint32_t> wideOperands { _glslSet, instruction };
		for (const Id value: values) {
			wideOperands.push_back(convert(value, type, wide));
		}
		return convert(_builder.emitTyped(spirv::OpExtInst, wide, wideOperands), wide, type);
	}

	const Id result = builtin.shape == MathShape::VectorToScalar ? component : type;
	std::vector<uint32_t> operands { _glslSet, instruction };
	operands.insert(operands.end(), values.begin(), values.end());
	return _builder.emitTyped(spirv::OpExtInst, result, operands);
}

// A float constant of a scalar or vector float type: every component is the value.
Id Emitter::packFloatConstant(Id type, float value) {
	uint32_t bits = 0;
	std::memcpy(&bits, &value, sizeof bits);
	const uint32_t width = _types.vectorWidth(type);
	const Id component = _types.scalar(ScalarKind::Float);
	const Id scalar = _builder.emitDeclTyped(spirv::OpConstant, component, { bits });
	if (width <= 1) {
		return scalar;
	}
	return _builder.emitDeclTyped(spirv::OpConstantComposite, type, std::vector<uint32_t>(width, scalar));
}

// A constant vector of 32-bit integers, one word per component.
Id Emitter::packConstantVector(ScalarKind kind, const std::vector<uint32_t>& words) {
	const Id component = _types.scalar(kind);
	if (words.size() == 1) {
		return _builder.emitDeclTyped(spirv::OpConstant, component, { words[0] });
	}
	std::vector<uint32_t> parts;
	for (const uint32_t word: words) {
		parts.push_back(_builder.emitDeclTyped(spirv::OpConstant, component, { word }));
	}
	return _builder.emitDeclTyped(spirv::OpConstantComposite, _types.vector(kind, uint32_t(words.size())), parts);
}

Id Emitter::glslInstruction(uint32_t instruction, Id type, const std::vector<Id>& operands) {
	if (_glslSet == InvalidId) {
		std::vector<uint32_t> setName;
		spirv::Builder::appendString(setName, "GLSL.std.450");
		_glslSet = _builder.emitDecl(spirv::OpExtInstImport, setName);
	}
	std::vector<uint32_t> words { _glslSet, instruction };
	words.insert(words.end(), operands.begin(), operands.end());
	return _builder.emitTyped(spirv::OpExtInst, type, words);
}

// a / (2^period - 1), correctly rounded, for each of count fields of a magnitude 0 <= a <= 2^period - 1.
// The quotient's binary expansion is a's period bits repeated without end, so its float is made from
// the bits rather than by a division, which Vulkan lets be 2.5 ULP out: L, the zeros ahead of a's top
// bit, puts the leading 1 at 2^-(L + 1), after which come a's bits rotated left by L, repeated. The
// first 32 of them give the 24 bits of the significand and the bit below, which rounds it up when set;
// the bits further on are never all 0, so there is no tie. 0 and 1 are their own values.
Id Emitter::normalizedQuotient(Id magnitudes, uint32_t period, uint32_t count) {
	constexpr uint32_t kFindUMsb = 75;
	const Id uintVector = _types.vector(ScalarKind::UInt, count);
	const Id floatVector = _types.vector(ScalarKind::Float, count);
	const Id boolVector = _types.vector(ScalarKind::Bool, count);
	const auto splat = [&](uint32_t word) {
		return packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(count, word));
	};
	const auto op = [&](spirv::Opcode opcode, Id a, Id b) { return _builder.emitTyped(opcode, uintVector, { a, b }); };
	const uint32_t top = (1u << period) - 1;
	const Id a = magnitudes;
	// FindUMsb of 0 is -1: L is then period, whose shifts below stay in range; the lane is replaced.
	const Id msb = _builder.emitTyped(spirv::OpBitcast, uintVector,
		{ glslInstruction(kFindUMsb, _types.vector(ScalarKind::Int, count), { a }) });
	const Id leading = op(spirv::OpISub, splat(period - 1), msb);
	const Id rotated = op(spirv::OpBitwiseAnd, op(spirv::OpBitwiseOr, op(spirv::OpShiftLeftLogical, a, leading),
		op(spirv::OpShiftRightLogical, a, op(spirv::OpISub, splat(period), leading))), splat(top));
	Id window = InvalidId;
	for (uint32_t k = 1;; ++k) {
		const int shift = 32 - int(k * period);
		const Id part = shift >= 0 ? op(spirv::OpShiftLeftLogical, rotated, splat(uint32_t(shift)))
			: op(spirv::OpShiftRightLogical, rotated, splat(uint32_t(-shift)));
		window = window == InvalidId ? part : op(spirv::OpBitwiseOr, window, part);
		if (shift <= 0) {
			break;
		}
	}
	const Id significand = op(spirv::OpIAdd, op(spirv::OpShiftRightLogical, window, splat(8)),
		op(spirv::OpBitwiseAnd, op(spirv::OpShiftRightLogical, window, splat(7)), splat(1)));
	// The exponent field of 2^-(L + 1) is 126 - L; a significand that rounded up to 2^24 carries into it.
	const Id bits = op(spirv::OpISub, op(spirv::OpIAdd, op(spirv::OpShiftLeftLogical,
		op(spirv::OpISub, splat(126), leading), splat(23)), significand), splat(0x800000));
	const Id quotient = _builder.emitTyped(spirv::OpBitcast, floatVector, { bits });
	const Id isZero = _builder.emitTyped(spirv::OpIEqual, boolVector, { a, splat(0) });
	const Id isOne = _builder.emitTyped(spirv::OpUGreaterThanEqual, boolVector, { a, splat(top) });
	return _builder.emitTyped(spirv::OpSelect, floatVector, { isZero, packFloatConstant(floatVector, 0.0f),
		_builder.emitTyped(spirv::OpSelect, floatVector, { isOne, packFloatConstant(floatVector, 1.0f), quotient }) });
}

// c / max (Table 8.6, and 8.7.7 for sRGB) of the low "bits" bits of each component of a uint vector.
Id Emitter::unpackNormalized(Id words, PackEncoding encoding, uint32_t bits, uint32_t n) {
	constexpr uint32_t kPow = 26;
	constexpr uint32_t kUMin = 38;
	const Id uintVector = _types.vector(ScalarKind::UInt, n);
	const Id intVector = _types.vector(ScalarKind::Int, n);
	const Id floatVector = _types.vector(ScalarKind::Float, n);
	const Id boolVector = _types.vector(ScalarKind::Bool, n);
	const uint32_t unormMax = (1u << bits) - 1;
	const uint32_t snormMax = (1u << (bits - 1)) - 1;
	// sRGB keeps the alpha channel linear: the colour components come from one vector and the
	// fourth from the other.
	const auto colourAndAlpha = [&](Id colour, Id alpha, Id type) {
		return _builder.emitTyped(spirv::OpVectorShuffle, type, { colour, alpha, 0, 1, 2, 7 });
	};
	Id result;
	if (encoding == PackEncoding::Snorm) {
		// Each field moved to the top of a word and back down with its sign: max(-1, c / max).
		const Id raised = _builder.emitTyped(spirv::OpShiftLeftLogical, uintVector,
			{ words, packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(n, 32 - bits)) });
		const Id signedFields = _builder.emitTyped(spirv::OpShiftRightArithmetic, intVector,
			{ _builder.emitTyped(spirv::OpBitcast, intVector, { raised }),
				packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(n, 32 - bits)) });
		// max(-1, c / max): the magnitude, at most max, over max, with the field's sign.
		constexpr uint32_t kSAbs = 5;
		const Id magnitudes = glslInstruction(kUMin, uintVector,
			{ _builder.emitTyped(spirv::OpBitcast, uintVector, { glslInstruction(kSAbs, intVector, { signedFields }) }),
				packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(n, snormMax)) });
		const Id quotient = normalizedQuotient(magnitudes, bits - 1, n);
		const Id negative = _builder.emitTyped(spirv::OpSLessThan, boolVector,
			{ signedFields, packConstantVector(ScalarKind::Int, std::vector<uint32_t>(n, 0)) });
		result = _builder.emitTyped(spirv::OpSelect, floatVector,
			{ negative, _builder.emitTyped(spirv::OpFNegate, floatVector, { quotient }), quotient });
	} else {
		// c / max for each field.
		const Id fields = _builder.emitTyped(spirv::OpBitwiseAnd, uintVector,
			{ words, packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(n, unormMax)) });
		result = normalizedQuotient(fields, bits, n);
		if (encoding == PackEncoding::Srgb) {
			// c <= 0.04045 ? c / 12.92 : powr((c + 0.055) / 1.055, 2.4)
			const Id low = _builder.emitTyped(spirv::OpFDiv, floatVector,
				{ result, packFloatConstant(floatVector, 12.92f) });
			const Id shifted = _builder.emitTyped(spirv::OpFDiv, floatVector,
				{ _builder.emitTyped(spirv::OpFAdd, floatVector, { result, packFloatConstant(floatVector, 0.055f) }),
					packFloatConstant(floatVector, 1.055f) });
			const Id high = glslInstruction(kPow, floatVector, { shifted, packFloatConstant(floatVector, 2.4f) });
			const Id isLow = _builder.emitTyped(spirv::OpFOrdLessThanEqual, boolVector,
				{ result, packFloatConstant(floatVector, 0.04045f) });
			const Id linear = _builder.emitTyped(spirv::OpSelect, floatVector, { isLow, low, high });
			result = colourAndAlpha(linear, result, floatVector);
		}
	}
	return result;
}

// roundeven(f * max) of the exact product, for f in [-1, 1] and each component's max one below a power of two:
// f * (max + 1) - f rounds once, and what it rounds away (Fast2Sum) says which side of a half the exact product is on.
Id Emitter::roundProduct(Id f, const std::vector<uint32_t>& maxima) {
	const auto n = static_cast<uint32_t>(maxima.size());
	constexpr uint32_t kRoundEven = 2;
	constexpr uint32_t kFloor = 8;
	const Id floatVector = _types.vector(ScalarKind::Float, n);
	const Id boolVector = _types.vector(ScalarKind::Bool, n);
	// Exact because spirv.cpp decorates every OpFMul, OpFAdd and OpFSub with NoContraction.
	const auto exactly = [&](spirv::Opcode opcode, Id a, Id b) {
		return _builder.emitTyped(opcode, floatVector, { a, b });
	};
	const auto compare = [&](spirv::Opcode opcode, Id a, Id b) {
		return _builder.emitTyped(opcode, boolVector, { a, b });
	};
	const Id zero = packFloatConstant(floatVector, 0.0f);
	std::vector<uint32_t> scales;
	for (const uint32_t max: maxima) {
		const float scale = float(max + 1);
		std::memcpy(&scales.emplace_back(), &scale, sizeof scale);
	}
	const Id shifted = exactly(spirv::OpFMul, f, packConstantVector(ScalarKind::Float, scales));
	const Id product = exactly(spirv::OpFSub, shifted, f);
	const Id error = exactly(spirv::OpFSub, exactly(spirv::OpFSub, shifted, product), f);
	const Id whole = glslInstruction(kFloor, floatVector, { product });
	const Id tie = _builder.emitTyped(spirv::OpLogicalAnd, boolVector,
		{ compare(spirv::OpFOrdEqual, exactly(spirv::OpFSub, product, whole), packFloatConstant(floatVector, 0.5f)),
			compare(spirv::OpFOrdNotEqual, error, zero) });
	const Id away = exactly(spirv::OpFAdd, whole, _builder.emitTyped(spirv::OpSelect, floatVector,
		{ compare(spirv::OpFOrdGreaterThan, error, zero), packFloatConstant(floatVector, 1.0f), zero }));
	return _builder.emitTyped(spirv::OpSelect, floatVector,
		{ tie, away, glslInstruction(kRoundEven, floatVector, { product }) });
}

// The stored field of each float component (Table 8.7, and 8.7.7 for sRGB), in the low "bits" bits of a uint.
// The exact product with the largest field is rounded, not the float one: measured on Apple's GPU for every such pack
// function and for stores to the pixel data types.
Id Emitter::packNormalized(Id floats, PackEncoding encoding, uint32_t bits, uint32_t n) {
	constexpr uint32_t kPow = 26;
	constexpr uint32_t kNClamp = 81;
	const Id uintVector = _types.vector(ScalarKind::UInt, n);
	const Id intVector = _types.vector(ScalarKind::Int, n);
	const Id floatVector = _types.vector(ScalarKind::Float, n);
	const Id boolVector = _types.vector(ScalarKind::Bool, n);
	const uint32_t unormMax = (1u << bits) - 1;
	const uint32_t snormMax = (1u << (bits - 1)) - 1;
	// sRGB keeps the alpha channel linear: the colour components come from one vector and the
	// fourth from the other.
	const auto colourAndAlpha = [&](Id colour, Id alpha, Id type) {
		return _builder.emitTyped(spirv::OpVectorShuffle, type, { colour, alpha, 0, 1, 2, 7 });
	};
	const Id zero = packFloatConstant(floatVector, 0.0f);
	// A NaN converts to 0 (8.7.1.2 and 8.7.7), by a select rather than by NClamp's handling of it.
	const Id isNan = _builder.emitTyped(spirv::OpIsNan, boolVector, { floats });
	const Id cleaned = _builder.emitTyped(spirv::OpSelect, floatVector, { isNan, zero, floats });
	Id fields;
	if (encoding == PackEncoding::Snorm) {
		const Id rounded = roundProduct(glslInstruction(kNClamp, floatVector, { cleaned,
			packFloatConstant(floatVector, -1.0f), packFloatConstant(floatVector, 1.0f) }),
			std::vector<uint32_t>(n, snormMax));
		fields = _builder.emitTyped(spirv::OpBitwiseAnd, uintVector,
			{ _builder.emitTyped(spirv::OpBitcast, uintVector,
					{ _builder.emitTyped(spirv::OpConvertFToS, intVector, { rounded }) }),
				packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(n, unormMax)) });
	} else {
		const Id rounded = roundProduct(glslInstruction(kNClamp, floatVector, { cleaned, zero,
			packFloatConstant(floatVector, 1.0f) }), std::vector<uint32_t>(n, unormMax));
		fields = _builder.emitTyped(spirv::OpConvertFToU, uintVector, { rounded });
		if (encoding == PackEncoding::Srgb) {
			// The colour: c clamped to [0, 1] (a NaN to 0), then c < 0.0031308 ? 12.92 * c :
			// 1.055 * powr(c, 1 / 2.4) - 0.055, scaled to 255, plus 0.5, its fraction dropped.
			const Id one = packFloatConstant(floatVector, 1.0f);
			const Id c = glslInstruction(kNClamp, floatVector, { cleaned, zero, one });
			const Id low = _builder.emitTyped(spirv::OpFMul, floatVector, { c, packFloatConstant(floatVector, 12.92f) });
			const Id curve = glslInstruction(kPow, floatVector, { c, packFloatConstant(floatVector, 1.0f / 2.4f) });
			const Id high = _builder.emitTyped(spirv::OpFSub, floatVector,
				{ _builder.emitTyped(spirv::OpFMul, floatVector, { curve, packFloatConstant(floatVector, 1.055f) }),
					packFloatConstant(floatVector, 0.055f) });
			const Id isLow = _builder.emitTyped(spirv::OpFOrdLessThan, boolVector,
				{ c, packFloatConstant(floatVector, 0.0031308f) });
			const Id encoded = _builder.emitTyped(spirv::OpSelect, floatVector, { isLow, low, high });
			const Id scaled = _builder.emitTyped(spirv::OpFAdd, floatVector,
				{ _builder.emitTyped(spirv::OpFMul, floatVector, { encoded, packFloatConstant(floatVector, 255.0f) }),
					packFloatConstant(floatVector, 0.5f) });
			const Id colour = _builder.emitTyped(spirv::OpConvertFToU, uintVector, { scaled });
			fields = colourAndAlpha(colour, fields, uintVector);
		}
	}
	return fields;
}

// The unorm10a2 and unorm565 fields of a word as floats, and back.
Id Emitter::unpackFields(const FieldPackBuiltin& builtin, Id word) {
	const uint32_t n = builtin.count;
	const bool isShort = n == 3;
	const Id floatType = _types.scalar(ScalarKind::Float);
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const auto uintConstant = [&](uint32_t value) { return packConstantVector(ScalarKind::UInt, { value }); };
	std::vector<Id> fields;
	for (uint32_t i = 0, shift = 0; i < n; shift += builtin.bits[i++]) {
		const Id field = _builder.emitTyped(spirv::OpBitwiseAnd, uintType,
			{ _builder.emitTyped(spirv::OpShiftRightLogical, uintType, { word, uintConstant(shift) }),
				uintConstant((1u << builtin.bits[i]) - 1) });
		if (builtin.encoding == PackEncoding::Snorm) {
			fields.push_back(emitSignedFieldToFloat(word, builtin.bits[i], shift));
			continue;
		}
		// Measured on the Apple GPU: unorm10a2 is the correctly rounded c / max, but unorm565 is c * (1 / max),
		// which is a unit in the last place off for 4 of the 5-bit and 30 of the 6-bit values.
		fields.push_back(!isShort ? normalizedQuotient(field, builtin.bits[i], 1)
			: _builder.emitTyped(spirv::OpFMul, floatType, { _builder.emitTyped(spirv::OpConvertUToF, floatType,
				{ field }), packFloatConstant(floatType, 1.0f / float((1u << builtin.bits[i]) - 1)) }));
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::Float, n), fields);
}

Id Emitter::packFields(const FieldPackBuiltin& builtin, Id floats) {
	// snorm10a2 rounds the float product, as unorm565 does: the exact product was not measured for it.
	if (builtin.encoding == PackEncoding::Snorm) {
		return packSignedFields(builtin, floats);
	}
	constexpr uint32_t kNClamp = 81;
	const uint32_t n = builtin.count;
	const Id floatVector = _types.vector(ScalarKind::Float, n);
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id uintVector = _types.vector(ScalarKind::UInt, n);
	std::vector<uint32_t> maxima, shifts;
	for (uint32_t i = 0, shift = 0; i < n; shift += builtin.bits[i++]) {
		maxima.push_back((1u << builtin.bits[i]) - 1);
		shifts.push_back(shift);
	}
	// NClamp turns a NaN into the lower bound, 0.
	const Id clamped = glslInstruction(kNClamp, floatVector, { floats,
		packFloatConstant(floatVector, 0.0f), packFloatConstant(floatVector, 1.0f) });
	// Measured on Apple's GPU: unorm10a2 rounds the exact product, unorm565 the float one.
	Id rounded;
	if (n == 3) {
		std::vector<uint32_t> scales;
		for (const uint32_t max: maxima) {
			const float scale = float(max);
			std::memcpy(&scales.emplace_back(), &scale, sizeof scale);
		}
		constexpr uint32_t kRoundEven = 2;
		rounded = glslInstruction(kRoundEven, floatVector, { _builder.emitTyped(spirv::OpFMul, floatVector,
			{ clamped, packConstantVector(ScalarKind::Float, scales) }) });
	} else {
		rounded = roundProduct(clamped, maxima);
	}
	const Id placed = _builder.emitTyped(spirv::OpShiftLeftLogical, uintVector,
		{ _builder.emitTyped(spirv::OpConvertFToU, uintVector, { rounded }), packConstantVector(ScalarKind::UInt, shifts) });
	Id word = _builder.emitTyped(spirv::OpCompositeExtract, uintType, { placed, 0 });
	for (uint32_t i = 1; i < n; ++i) {
		word = _builder.emitTyped(spirv::OpBitwiseOr, uintType,
			{ word, _builder.emitTyped(spirv::OpCompositeExtract, uintType, { placed, i }) });
	}
	return word;
}

// The <metal_pack> functions, written out as the conversions the MSL specification gives in 8.7.1
// (normalized integers) and 8.7.7 (sRGB), rather than with GLSL.std.450's Pack and Unpack
// instructions, whose rounding and precision Vulkan leaves to the implementation. Component i is
// held in bits [i * bits, (i + 1) * bits) of the uint, the first component in the lowest bits.
// The work is done in float; a half result is converted from it, a half argument converted to it.
// c / max is the correctly rounded quotient (see normalizedQuotient), as 8.7.1.2 says Metal 2's
// conversions round, and so exact at 0, -1 and 1 as Table 8.6 asks.
Id Emitter::emitPackBuiltin(const PackBuiltin& builtin, const std::vector<ExpressionPtr>& arguments) {
	const std::string name = builtin.name;
	if (arguments.size() != 1) {
		throw CompileError(name + " takes 1 argument, and this call passes " + std::to_string(arguments.size()));
	}
	const uint32_t n = builtin.count;
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id uintVector = _types.vector(ScalarKind::UInt, n);
	const Id floatVector = _types.vector(ScalarKind::Float, n);
	const Id floatTypeOut = _types.vector(builtin.floatKind, n);
	std::vector<uint32_t> shiftWords;
	for (uint32_t i = 0; i < n; ++i) {
		shiftWords.push_back(i * builtin.bits);
	}
	const Id shifts = packConstantVector(ScalarKind::UInt, shiftWords);
	const std::string vectorName = std::string(scalarKindName(builtin.floatKind)) + std::to_string(n);

	if (!builtin.pack) {
		// The argument is a uint, any other scalar converted to one as a call converts it (MSL 2.24).
		const Id value = emitNonComponent(*arguments[0], name);
		const Id valueType = _builder.typeOf(value);
		if (!_types.scalarKindOf(valueType) || _types.bitWidth(valueType) == 0) {
			throw CompileError(name + " takes a uint");
		}
		const Id word = convert(value, valueType, uintType);
		const Id words = _builder.emitTyped(spirv::OpCompositeConstruct, uintVector, std::vector<Id>(n, word));
		// Each field moved to the bottom of its own word; unpackNormalized ignores the bits above it.
		const Id fields = _builder.emitTyped(spirv::OpShiftRightLogical, uintVector, { words, shifts });
		const Id result = unpackNormalized(fields, builtin.encoding, builtin.bits, n);
		return builtin.floatKind == ScalarKind::Float ? result : convert(result, floatVector, floatTypeOut);
	}

	// A scalar fills the vector, converted as a call converts it; a vector has to be of the type (MSL 2.24).
	Id value = emitNonComponent(*arguments[0], name);
	Id valueType = _builder.typeOf(value);
	if (_types.scalarKindOf(valueType) && _types.bitWidth(valueType) != 0) {
		value = broadcast(convert(value, valueType, _types.scalar(builtin.floatKind)), floatTypeOut);
		valueType = floatTypeOut;
	}
	if (valueType != floatTypeOut) {
		throw CompileError(name + " takes a " + vectorName);
	}
	const Id floats = builtin.floatKind == ScalarKind::Float ? value : convert(value, valueType, floatVector);
	const Id fields = packNormalized(floats, builtin.encoding, builtin.bits, n);
	const Id placed = _builder.emitTyped(spirv::OpShiftLeftLogical, uintVector, { fields, shifts });
	Id word = _builder.emitTyped(spirv::OpCompositeExtract, uintType, { placed, 0 });
	for (uint32_t i = 1; i < n; ++i) {
		word = _builder.emitTyped(spirv::OpBitwiseOr, uintType,
			{ word, _builder.emitTyped(spirv::OpCompositeExtract, uintType, { placed, i }) });
	}
	return word;
}

// Pack of the signed fields: roundeven(clamp(f * max, -max, max)) per component, a NaN giving -max.
Id Emitter::packSignedFields(const FieldPackBuiltin& builtin, Id floats) {
	constexpr uint32_t kRoundEven = 2;
	constexpr uint32_t kNClamp = 81;
	const Id floatType = _types.scalar(ScalarKind::Float);
	const Id intType = _types.scalar(ScalarKind::Int);
	const Id uintType = _types.scalar(ScalarKind::UInt);
	Id word = InvalidId;
	for (uint32_t i = 0, shift = 0; i < builtin.count; shift += builtin.bits[i++]) {
		const Id lane = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { floats, i });
		const uint32_t mask = (1u << builtin.bits[i]) - 1;
		const float limit = float(mask >> 1);
		const Id rounded = glslInstruction(kRoundEven, floatType, { glslInstruction(kNClamp, floatType, {
			_builder.emitTyped(spirv::OpFMul, floatType, { lane, packFloatConstant(floatType, limit) }),
			packFloatConstant(floatType, -limit), packFloatConstant(floatType, limit) }) });
		const Id integer = _builder.emitTyped(spirv::OpConvertFToS, intType, { rounded });
		const Id field = _builder.emitTyped(spirv::OpBitwiseAnd, uintType,
			{ _builder.emitTyped(spirv::OpBitcast, uintType, { integer }), packConstantVector(ScalarKind::UInt, { mask }) });
		const Id placed = _builder.emitTyped(spirv::OpShiftLeftLogical, uintType,
			{ field, packConstantVector(ScalarKind::UInt, { shift }) });
		word = word == InvalidId ? placed : _builder.emitTyped(spirv::OpBitwiseOr, uintType, { word, placed });
	}
	return word;
}

// The unorm10a2, snorm10a2 and unorm565 functions, whose fields differ in width: pack is roundeven(f * max) for f
// clamped to the field's range, a NaN giving the lowest value (packFields), unpack goes field by field and is the
// correctly rounded c / max (normalizedQuotient, one scalar per field) for unorm10a2, and c * (1 / max) as Apple has
// it for unorm565 and snorm10a2. The result of a 565 pack is a ushort.
Id Emitter::emitFieldPackBuiltin(const FieldPackBuiltin& builtin, const std::vector<ExpressionPtr>& arguments) {
	const std::string name = builtin.name;
	if (arguments.size() != 1) {
		throw CompileError(name + " takes 1 argument, and this call passes " + std::to_string(arguments.size()));
	}
	const uint32_t n = builtin.count;
	const bool isShort = n == 3;
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id wordType = _types.scalar(isShort ? ScalarKind::UShort : ScalarKind::UInt);
	const Id vectorOut = _types.vector(builtin.floatKind, n);

	Id value = emitNonComponent(*arguments[0], name);
	Id valueType = _builder.typeOf(value);
	if (!builtin.pack) {
		if (!_types.scalarKindOf(valueType) || _types.bitWidth(valueType) == 0) {
			throw CompileError(name + " takes " + (isShort ? "a ushort" : "a uint"));
		}
		const Id floats = unpackFields(builtin, convert(value, valueType, uintType));
		return builtin.floatKind == ScalarKind::Float ? floats : convert(floats, _types.vector(ScalarKind::Float, n), vectorOut);
	}

	if (_types.scalarKindOf(valueType) && _types.bitWidth(valueType) != 0) {
		value = broadcast(convert(value, valueType, _types.scalar(builtin.floatKind)), vectorOut);
		valueType = vectorOut;
	}
	if (valueType != vectorOut) {
		throw CompileError(name + " takes a " + scalarKindName(builtin.floatKind) + std::to_string(n));
	}
	const Id floats = builtin.floatKind == ScalarKind::Float ? value
		: convert(value, valueType, _types.vector(ScalarKind::Float, n));
	const Id word = packFields(builtin, floats);
	return isShort ? convert(word, uintType, wordType) : word;
}

// The signed field of the given width at shift in word, times 1 / its largest value, at least -1. Measured on the
// Apple GPU: snorm10a2 multiplies by the rounded reciprocal, as unorm565 does (146 gives 0x3e924924).
Id Emitter::emitSignedFieldToFloat(Id word, uint32_t width, uint32_t shift) {
	constexpr uint32_t kNMax = 80;
	const Id uintType = _types.scalar(ScalarKind::UInt);
	const Id intType = _types.scalar(ScalarKind::Int);
	const Id floatType = _types.scalar(ScalarKind::Float);
	const auto uintConstant = [&](uint32_t value) { return packConstantVector(ScalarKind::UInt, { value }); };
	const Id raised = _builder.emitTyped(spirv::OpShiftLeftLogical, uintType, { word, uintConstant(32 - width - shift) });
	const Id field = _builder.emitTyped(spirv::OpShiftRightArithmetic, intType,
		{ _builder.emitTyped(spirv::OpBitcast, intType, { raised }), uintConstant(32 - width) });
	const float reciprocal = 1.0f / float((1u << (width - 1)) - 1);
	const Id scaled = _builder.emitTyped(spirv::OpFMul, floatType,
		{ _builder.emitTyped(spirv::OpConvertSToF, floatType, { field }), packFloatConstant(floatType, reciprocal) });
	return glslInstruction(kNMax, floatType, { scaled, packFloatConstant(floatType, -1.0f) });
}

// round(x): the whole number nearest x, a half going away from zero. Trunc
// gives the whole part; when the fraction is at least a half the result is one
// further along the sign of x. Infinity and NaN come out as themselves, since
// their fraction is NaN and so is never at least a half.
Id Emitter::emitRoundHalfAway(Id value, Id type, uint32_t bits) {
	if (_glslSet == InvalidId) {
		std::vector<uint32_t> setName;
		spirv::Builder::appendString(setName, "GLSL.std.450");
		_glslSet = _builder.emitDecl(spirv::OpExtInstImport, setName);
	}

	const auto extended = [&](uint32_t instruction, Id operand) {
		return _builder.emitTyped(spirv::OpExtInst, type, { _glslSet, instruction, operand });
	};
	constexpr uint32_t kTrunc = 3;
	constexpr uint32_t kFAbs = 4;
	constexpr uint32_t kFSign = 6;

	const uint32_t width = _types.vectorWidth(type);
	const Id component = width > 1 ? _types.componentOf(type) : type;
	Id half = _builder.emitDeclTyped(spirv::OpConstant, component, { bits == 16 ? 0x3800u : 0x3F000000u });
	if (width > 1) {
		half = _builder.emitDeclTyped(spirv::OpConstantComposite, type,
			std::vector<uint32_t>(width, half));
	}

	const Id whole = extended(kTrunc, value);
	const Id fraction = _builder.emitTyped(spirv::OpFSub, type, { value, whole });
	const Id magnitude = extended(kFAbs, fraction);
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	const Id atLeastHalf = _builder.emitTyped(spirv::OpFOrdGreaterThanEqual, boolType, { magnitude, half });
	const Id further = _builder.emitTyped(spirv::OpFAdd, type, { whole, extended(kFSign, value) });
	return _builder.emitTyped(spirv::OpSelect, type, { atLeastHalf, further, whole });
}

// sign(x): FSign, except that a zero keeps its own sign and a NaN gives 0.
Id Emitter::emitSignExact(Id value, Id type, uint32_t bits) {
	if (_glslSet == InvalidId) {
		std::vector<uint32_t> setName;
		spirv::Builder::appendString(setName, "GLSL.std.450");
		_glslSet = _builder.emitDecl(spirv::OpExtInstImport, setName);
	}

	const uint32_t width = _types.vectorWidth(type);
	const Id component = width > 1 ? _types.componentOf(type) : type;
	Id zero = _builder.emitDeclTyped(spirv::OpConstant, component, { 0u });
	if (width > 1) {
		zero = _builder.emitDeclTyped(spirv::OpConstantComposite, type,
			std::vector<uint32_t>(width, zero));
	}
	static_cast<void>(bits);

	constexpr uint32_t kFSign = 6;
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	const Id sign = _builder.emitTyped(spirv::OpExtInst, type, { _glslSet, kFSign, value });
	const Id isZero = _builder.emitTyped(spirv::OpFOrdEqual, boolType, { value, zero });
	const Id isNaN = _builder.emitTyped(spirv::OpIsNan, boolType, { value });
	const Id keptZero = _builder.emitTyped(spirv::OpSelect, type, { isZero, value, sign });
	return _builder.emitTyped(spirv::OpSelect, type, { isNaN, zero, keptZero });
}

// The parts of a 32-bit float (scalar or vector), read as integers so that no device flushes a denormal.
Emitter::FloatBits Emitter::emitFloatBits(Id value) {
	const uint32_t width = _types.vectorWidth(_builder.typeOf(value));
	const auto vectorOf = [&](ScalarKind kind) { return width > 1 ? _types.vector(kind, width) : _types.scalar(kind); };
	const Id uintType = vectorOf(ScalarKind::UInt);
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	const auto constant = [&](uint32_t word) {
		return packConstantVector(ScalarKind::UInt, std::vector<uint32_t>(width, word));
	};
	constexpr uint32_t kFindUMsb = 75;
	FloatBits parts;
	parts.bits = _builder.emitTyped(spirv::OpBitcast, uintType, { value });
	parts.field = _builder.emitTyped(spirv::OpBitwiseAnd, uintType,
		{ _builder.emitTyped(spirv::OpShiftRightLogical, uintType, { parts.bits, constant(23) }), constant(0xFF) });
	parts.fraction = _builder.emitTyped(spirv::OpBitwiseAnd, uintType, { parts.bits, constant(0x007FFFFF) });
	parts.isZero = _builder.emitTyped(spirv::OpIEqual, boolType,
		{ _builder.emitTyped(spirv::OpBitwiseAnd, uintType, { parts.bits, constant(0x7FFFFFFF) }), constant(0) });
	parts.isDenormal = _builder.emitTyped(spirv::OpLogicalAnd, boolType,
		{ _builder.emitTyped(spirv::OpIEqual, boolType, { parts.field, constant(0) }),
			_builder.emitTyped(spirv::OpLogicalNot, boolType, { parts.isZero }) });
	parts.highestBit = glslInstruction(kFindUMsb, vectorOf(ScalarKind::Int), { parts.fraction });
	return parts;
}

// ilogb(x): the unbiased exponent of x as an int, read from the float's bits (a half widens exactly, its
// denormals becoming normal floats). Apple's results at the edges are INT_MIN for a zero and a NaN and
// INT_MAX for an infinity, and a float denormal has its true exponent (measured with tools/diffcheck).
Id Emitter::emitIlogb(Id value, Id type) {
	const uint32_t width = _types.vectorWidth(type);
	const auto vectorOf = [&](ScalarKind kind) { return width > 1 ? _types.vector(kind, width) : _types.scalar(kind); };
	const Id floatType = vectorOf(ScalarKind::Float);
	const Id intType = vectorOf(ScalarKind::Int);
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	const Id wide = _types.bitWidth(type) == 16 ? convert(value, type, floatType) : value;
	const auto constant = [&](ScalarKind kind, uint32_t word) {
		return packConstantVector(kind, std::vector<uint32_t>(width, word));
	};
	const FloatBits bits = emitFloatBits(wide);
	const Id exponent = _builder.emitTyped(spirv::OpISub, intType,
		{ _builder.emitTyped(spirv::OpBitcast, intType, { bits.field }), constant(ScalarKind::Int, 127) });
	const Id denormal = _builder.emitTyped(spirv::OpISub, intType, { bits.highestBit, constant(ScalarKind::Int, 149) });
	const Id finite = _builder.emitTyped(spirv::OpSelect, intType, { bits.isDenormal, denormal, exponent });
	const Id minimum = constant(ScalarKind::Int, 0x80000000u);
	const Id isSpecial = _builder.emitTyped(spirv::OpIEqual, boolType, { bits.field, constant(ScalarKind::UInt, 0xFF) });
	const Id isInfinity = _builder.emitTyped(spirv::OpIEqual, boolType, { bits.fraction, constant(ScalarKind::UInt, 0) });
	const Id special = _builder.emitTyped(spirv::OpSelect, intType, { isInfinity, constant(ScalarKind::Int, 0x7FFFFFFF), minimum });
	return _builder.emitTyped(spirv::OpSelect, intType, { bits.isZero, minimum,
		_builder.emitTyped(spirv::OpSelect, intType, { isSpecial, special, finite }) });
}

// isnan and kin: bool or boolN. isfinite, isnormal and signbit are taken in float, where a half widens
// exactly: finite is |x| < inf, normal is also |x| >= the least normal of the argument's own type (a
// half denormal is a normal float once widened), and signbit tests the sign bit of the float's bits.
Id Emitter::emitClassify(const std::string& name, const std::vector<Id>& values, Id type) {
	const uint32_t width = _types.vectorWidth(type);
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	if (name == "isnan") { return _builder.emitTyped(spirv::OpIsNan, boolType, { values[0] }); }
	if (name == "isinf") { return _builder.emitTyped(spirv::OpIsInf, boolType, { values[0] }); }
	if (name == "isordered" || name == "isunordered") {
		// OpOrdered and OpUnordered need the Kernel capability, which Vulkan has not.
		const Id first = _builder.emitTyped(spirv::OpIsNan, boolType, { values[0] });
		const Id second = _builder.emitTyped(spirv::OpIsNan, boolType, { values[1] });
		const Id either = _builder.emitTyped(spirv::OpLogicalOr, boolType, { first, second });
		return name == "isunordered" ? either : _builder.emitTyped(spirv::OpLogicalNot, boolType, { either });
	}

	const Id wide = width > 1 ? _types.vector(ScalarKind::Float, width) : _types.scalar(ScalarKind::Float);
	const Id value = convert(values[0], type, wide);
	const auto splat = [&](Id element, Id vectorType, uint32_t word) {
		Id constant = _builder.emitDeclTyped(spirv::OpConstant, element, { word });
		return width > 1 ? _builder.emitDeclTyped(spirv::OpConstantComposite, vectorType,
			std::vector<uint32_t>(width, constant)) : constant;
	};
	if (name == "signbit") {
		const Id uintType = width > 1 ? _types.vector(ScalarKind::UInt, width) : _types.scalar(ScalarKind::UInt);
		const Id bitsOf = _builder.emitTyped(spirv::OpBitcast, uintType, { value });
		const Id sign = splat(_types.scalar(ScalarKind::UInt), uintType, 0x80000000u);
		const Id masked = _builder.emitTyped(spirv::OpBitwiseAnd, uintType, { bitsOf, sign });
		return _builder.emitTyped(spirv::OpINotEqual, boolType, { masked, splat(_types.scalar(ScalarKind::UInt), uintType, 0u) });
	}

	if (_glslSet == InvalidId) {
		std::vector<uint32_t> setName;
		spirv::Builder::appendString(setName, "GLSL.std.450");
		_glslSet = _builder.emitDecl(spirv::OpExtInstImport, setName);
	}
	constexpr uint32_t kFAbs = 4;
	const Id magnitude = _builder.emitTyped(spirv::OpExtInst, wide, { _glslSet, kFAbs, value });
	const Id floatElement = _types.scalar(ScalarKind::Float);
	const Id infinity = splat(floatElement, wide, 0x7F800000u);
	const Id below = _builder.emitTyped(spirv::OpFOrdLessThan, boolType, { magnitude, infinity });
	if (name == "isfinite") { return below; }

	// 2^-14 is a half's least normal, 2^-126 a float's.
	const Id least = splat(floatElement, wide, _types.bitWidth(type) == 16 ? 0x38800000u : 0x00800000u);
	const Id atLeast = _builder.emitTyped(spirv::OpFOrdGreaterThanEqual, boolType, { magnitude, least });
	return _builder.emitTyped(spirv::OpLogicalAnd, boolType, { below, atLeast });
}

// log10, exp10, tanpi, copysign and fdim have no GLSL.std.450 instruction. sinh and cosh have one, but a driver
// may form the two exponentials separately: that overflows before the result does (an argument of 89 gives
// infinity where sinh(89) is 2.2e38) and cancels near zero, so they are composed too. A half is widened to
// float first, which needs no 16-bit integer capability for copysign's bit ops and keeps the
// half range from overflowing in the intermediate.
Id Emitter::emitComposedMath(MathShape shape, const std::vector<Id>& values, Id type, bool preciseVariant) {
	constexpr uint32_t kRoundEven = 2;
	constexpr uint32_t kTrunc = 3;
	constexpr uint32_t kFAbs = 4;
	constexpr uint32_t kFSign = 6;
	constexpr uint32_t kFract = 10;
	constexpr uint32_t kAtan = 18;
	constexpr uint32_t kAtan2 = 25;
	constexpr uint32_t kPow = 26;
	constexpr uint32_t kSin = 13;
	constexpr uint32_t kCos = 14;
	constexpr uint32_t kTan = 15;
	constexpr uint32_t kExp2 = 29;
	constexpr uint32_t kLog2 = 30;

	const uint32_t width = _types.vectorWidth(type);
	const bool isHalf = _types.bitWidth(type) == 16;
	const Id wide = !isHalf ? type
		: width > 1 ? _types.vector(ScalarKind::Float, width) : _types.scalar(ScalarKind::Float);
	std::vector<Id> v;
	for (const Id value: values) {
		v.push_back(isHalf ? convert(value, type, wide) : value);
	}
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	const auto binary = [&](spirv::Opcode op, Id a, Id b) {
		return _builder.emitTyped(op, wide, { a, b });
	};
	const auto narrow = [&](Id result) { return isHalf ? convert(result, wide, type) : result; };
	const auto constant = [&](float value) { return packFloatConstant(wide, value); };
	const auto signBit = [&](Id value) {
		const Id uintType = width > 1 ? _types.vector(ScalarKind::UInt, width) : _types.scalar(ScalarKind::UInt);
		const Id word = _builder.emitDeclTyped(spirv::OpConstant, _types.scalar(ScalarKind::UInt), { 0x80000000u });
		const Id mask = width > 1 ? _builder.emitDeclTyped(spirv::OpConstantComposite, uintType,
			std::vector<uint32_t>(width, word)) : word;
		return _builder.emitTyped(spirv::OpINotEqual, boolType, { _builder.emitTyped(spirv::OpBitwiseAnd, uintType,
			{ _builder.emitTyped(spirv::OpBitcast, uintType, { value }), mask }), _builder.emitDeclTyped(spirv::OpConstantNull, uintType, {}) });
	};

	Id result = InvalidId;
	switch (shape) {
		case MathShape::Fract:
			// Apple's half fract never reaches 1: x - floor(x) of a tiny negative half rounds to 1, and
			// Apple answers the half below it. A float fract is x - floor(x), 1.0 included (measured).
			result = glslInstruction(kFract, wide, { v[0] });
			if (isHalf) {
				const Id below = constant(0.99951171875f);
				result = _builder.emitTyped(spirv::OpSelect, wide,
					{ _builder.emitTyped(spirv::OpFOrdGreaterThanEqual, boolType, { result, below }), below, result });
			}
			break;
		case MathShape::Atan2: {
			// A float atan2 is, in Apple's, atan(y / x) plus or minus pi when x < 0 (minus only for
			// y < 0, so a -0 gets +pi). That makes a -0 in x flip the sign of the quarter turn, and 0/0
			// and inf/inf NaN, where GLSL Atan2 follows C99 and is undefined for x = y = 0. Apple's half
			// and metal::precise::atan2 are C99's, so they keep the instruction.
			if (isHalf || preciseVariant) {
				// ... except at x = y = 0, which GLSL leaves undefined: y when x is +0, else +-pi by y's sign.
				const Id bothZero = _builder.emitTyped(spirv::OpLogicalAnd, boolType, { _builder.emitTyped(spirv::OpFOrdEqual,
					boolType, { v[0], constant(0.0f) }), _builder.emitTyped(spirv::OpFOrdEqual, boolType, { v[1], constant(0.0f) }) });
				const Id atZero = _builder.emitTyped(spirv::OpSelect, wide, { signBit(v[1]),
					_builder.emitTyped(spirv::OpSelect, wide, { signBit(v[0]), constant(-3.14159265359f), constant(3.14159265359f) }), v[0] });
				result = _builder.emitTyped(spirv::OpSelect, wide, { bothZero, atZero, glslInstruction(kAtan2, wide, { v[0], v[1] }) });
				break;
			}
			const Id xNegative = _builder.emitTyped(spirv::OpFOrdLessThan, boolType, { v[1], constant(0.0f) });
			const Id yNegative = _builder.emitTyped(spirv::OpFOrdLessThan, boolType, { v[0], constant(0.0f) });
			const Id arc = glslInstruction(kAtan, wide, { binary(spirv::OpFDiv, v[0], v[1]) });
			const Id turn = _builder.emitTyped(spirv::OpSelect, wide, { yNegative, constant(-3.14159265359f), constant(3.14159265359f) });
			result = _builder.emitTyped(spirv::OpSelect, wide, { xNegative, binary(spirv::OpFAdd, arc, turn), arc });
			break;
		}
		case MathShape::Pow:
		case MathShape::Powr: {
			// GLSL Pow is undefined for x < 0 and for x = 0 with y <= 0, and the driver's answer for the
			// rest of C99's table varies. Apple's pow is C99's (finite x < 0 with a non-integer y is NaN);
			// powr is NaN for x < 0 and for 0^0, and +inf for 0^negative. Pow itself takes |x|.
			const auto compare = [&](spirv::Opcode op, Id a, Id b) { return _builder.emitTyped(op, boolType, { a, b }); };
			const auto logical = [&](spirv::Opcode op, Id a, Id b) { return _builder.emitTyped(op, boolType, { a, b }); };
			const auto choose = [&](Id condition, Id yes, Id no) { return _builder.emitTyped(spirv::OpSelect, wide, { condition, yes, no }); };
			const auto negate = [&](Id condition) { return _builder.emitTyped(spirv::OpLogicalNot, boolType, { condition }); };
			const Id zero = constant(0.0f);
			const Id infinity = constant(INFINITY);
			const Id notANumber = constant(NAN);
			const Id xIsZero = compare(spirv::OpFOrdEqual, v[0], zero);
			const Id yNegative = compare(spirv::OpFOrdLessThan, v[1], zero);
			const Id raw = glslInstruction(kPow, wide, { glslInstruction(kFAbs, wide, { v[0] }), v[1] });
			if (shape == MathShape::Powr) {
				const Id yPositive = compare(spirv::OpFOrdGreaterThan, v[1], zero);
				const Id atZero = choose(yNegative, infinity, notANumber);
				result = choose(logical(spirv::OpLogicalAnd, xIsZero, negate(yPositive)), atZero, raw);
				result = choose(compare(spirv::OpFOrdLessThan, v[0], zero), notANumber, result);
				break;
			}
			const Id one = constant(1.0f);
			const Id xIsInfinite = _builder.emitTyped(spirv::OpIsInf, boolType, { v[0] });
			const Id yIsInfinite = _builder.emitTyped(spirv::OpIsInf, boolType, { v[1] });
			const Id yIsInteger = compare(spirv::OpFOrdEqual, glslInstruction(kTrunc, wide, { v[1] }), v[1]);
			const Id yHalved = binary(spirv::OpFMul, v[1], constant(0.5f));
			const Id yIsOdd = logical(spirv::OpLogicalAnd, yIsInteger,
				compare(spirv::OpFOrdNotEqual, glslInstruction(kTrunc, wide, { yHalved }), yHalved));
			const Id xSignBit = signBit(v[0]);
			const Id eitherNaN = logical(spirv::OpLogicalOr, _builder.emitTyped(spirv::OpIsNan, boolType, { v[0] }),
				_builder.emitTyped(spirv::OpIsNan, boolType, { v[1] }));
			result = choose(logical(spirv::OpLogicalAnd, xIsZero, yNegative), infinity, raw);
			result = choose(eitherNaN, notANumber, result);
			result = choose(logical(spirv::OpLogicalAnd, xSignBit, yIsOdd), _builder.emitTyped(spirv::OpFNegate, wide, { result }), result);
			const Id finiteNegative = logical(spirv::OpLogicalAnd, compare(spirv::OpFOrdLessThan, v[0], zero), negate(xIsInfinite));
			result = choose(logical(spirv::OpLogicalAnd, finiteNegative, negate(yIsInteger)), notANumber, result);
			const Id unitBase = logical(spirv::OpLogicalAnd,
				compare(spirv::OpFOrdEqual, glslInstruction(kFAbs, wide, { v[0] }), one), yIsInfinite);
			const Id isOne = logical(spirv::OpLogicalOr, compare(spirv::OpFOrdEqual, v[0], one),
				logical(spirv::OpLogicalOr, compare(spirv::OpFOrdEqual, v[1], zero), unitBase));
			result = choose(isOne, one, result);
			break;
		}
		case MathShape::Log10:
			result = binary(spirv::OpFMul, glslInstruction(kLog2, wide, { v[0] }), constant(0.30102999566f));
			break;
		case MathShape::Exp10:
			result = glslInstruction(kExp2, wide, { binary(spirv::OpFMul, v[0], constant(3.32192809489f)) });
			break;
		case MathShape::TanPi: {
			// tan has period pi, so the argument is reduced to [-0.5, 0.5] before the multiply by
			// pi; that keeps a large x accurate. A zero keeps its sign, as the reduction loses it.
			const Id reduced = binary(spirv::OpFSub, v[0], glslInstruction(kRoundEven, wide, { v[0] }));
			const Id rawTangent = glslInstruction(kTan, wide, { binary(spirv::OpFMul, reduced, constant(3.14159265359f)) });
			// At a half the tangent is infinite, with the sign of the reduced argument as Apple's;
			// tan of the float nearest pi / 2 is only finite.
			const Id atPole = _builder.emitTyped(spirv::OpFOrdEqual, boolType,
				{ glslInstruction(4, wide, { reduced }), constant(0.5f) });
			const Id tangent = _builder.emitTyped(spirv::OpSelect, wide,
				{ atPole, binary(spirv::OpFMul, reduced, constant(INFINITY)), rawTangent });
			const Id isZero = _builder.emitTyped(spirv::OpFOrdEqual, boolType, { v[0], constant(0.0f) });
			result = _builder.emitTyped(spirv::OpSelect, wide, { isZero, v[0], tangent });
			break;
		}
		case MathShape::SinPi:
		case MathShape::CosPi: {
			// The argument is reduced to r in [-1, 1] (the period is 2, and the halving and
			// doubling are exact), then folded onto [0, 0.5] where multiplying by pi is accurate.
			// cospi is even, so it reduces |x|.
			const Id half = constant(0.5f);
			const Id negativeZero = constant(-0.0f);
			const Id positiveZero = constant(0.0f);
			const Id argument = shape == MathShape::CosPi ? glslInstruction(kFAbs, wide, { v[0] }) : v[0];
			const Id reduced = binary(spirv::OpFSub, argument, binary(spirv::OpFMul, constant(2.0f),
				glslInstruction(kRoundEven, wide, { binary(spirv::OpFMul, argument, half) })));
			const Id magnitude = glslInstruction(kFAbs, wide, { reduced });
			const Id folded = _builder.emitTyped(spirv::OpFOrdGreaterThan, boolType, { magnitude, half });
			const Id reducedNegative = _builder.emitTyped(spirv::OpFOrdLessThan, boolType, { reduced, positiveZero });
			if (shape == MathShape::SinPi) {
				// sin(pi r) = sin(pi (sign(r) - r)) past a half.
				const Id arc = _builder.emitTyped(spirv::OpSelect, wide, { folded,
					binary(spirv::OpFSub, glslInstruction(kFSign, wide, { reduced }), reduced), reduced });
				const Id sine = glslInstruction(kSin, wide, { binary(spirv::OpFMul, arc, constant(3.14159265359f)) });
				// At an integer the sine is exactly zero, and the sign of Apple's zero was measured on the GPU.
				// Float: negative when x < 0 differs from x being odd (sinpi(1) = -0, sinpi(-1) = +0,
				// sinpi(-0) = +0), and always positive from |x| = 2^24 on. Half: negative when x is odd, and
				// -0 stays -0.
				const Id isOdd = _builder.emitTyped(spirv::OpFOrdEqual, boolType, { magnitude, constant(1.0f) });
				const Id isEven = _builder.emitTyped(spirv::OpFOrdEqual, boolType, { magnitude, positiveZero });
				Id zero = InvalidId;
				if (isHalf) {
					const Id isZeroArgument = _builder.emitTyped(spirv::OpFOrdEqual, boolType, { v[0], positiveZero });
					zero = _builder.emitTyped(spirv::OpSelect, wide, { isOdd, negativeZero,
						_builder.emitTyped(spirv::OpSelect, wide, { isZeroArgument, v[0], positiveZero }) });
				} else {
					const Id belowLimit = _builder.emitTyped(spirv::OpFOrdLessThan, boolType,
						{ glslInstruction(kFAbs, wide, { v[0] }), constant(16777216.0f) });
					const Id negativeArgument = _builder.emitTyped(spirv::OpLogicalAnd, boolType, { belowLimit,
						_builder.emitTyped(spirv::OpFOrdLessThan, boolType, { v[0], positiveZero }) });
					zero = _builder.emitTyped(spirv::OpSelect, wide, { _builder.emitTyped(spirv::OpLogicalNotEqual,
						boolType, { negativeArgument, isOdd }), negativeZero, positiveZero });
				}
				result = _builder.emitTyped(spirv::OpSelect, wide,
					{ _builder.emitTyped(spirv::OpLogicalOr, boolType, { isOdd, isEven }), zero, sine });
			} else {
				// cos(pi r) = -cos(pi (1 - |r|)) past a half. Exactly a half the answer is a zero, where
				// cos of the float nearest pi / 2 is not; Apple's is negative when r is.
				const Id arc = _builder.emitTyped(spirv::OpSelect, wide, { folded,
					binary(spirv::OpFSub, constant(1.0f), magnitude), magnitude });
				const Id cosine = glslInstruction(kCos, wide, { binary(spirv::OpFMul, arc, constant(3.14159265359f)) });
				const Id signed_ = _builder.emitTyped(spirv::OpSelect, wide,
					{ folded, binary(spirv::OpFSub, constant(0.0f), cosine), cosine });
				const Id atHalf = _builder.emitTyped(spirv::OpFOrdEqual, boolType, { magnitude, half });
				// Apple's half cospi has the opposite zero for a positive argument.
				const Id negativeZeroAtHalf = !isHalf ? reducedNegative : _builder.emitTyped(spirv::OpLogicalNotEqual,
					boolType, { reducedNegative, _builder.emitTyped(spirv::OpFOrdGreaterThan, boolType, { v[0], positiveZero }) });
				result = _builder.emitTyped(spirv::OpSelect, wide, { atHalf,
					_builder.emitTyped(spirv::OpSelect, wide, { negativeZeroAtHalf, negativeZero, positiveZero }), signed_ });
			}
			break;
		}
		case MathShape::Sinh:
		case MathShape::Cosh: {
			// For |x| >= 1, sinh and cosh are E -+ 1 / (4 E) with E = e^|x| / 2, formed as e^(|x| - ln2_hi) times
			// e^-(ln2 - ln2_hi): ln2_hi has few bits, so the subtraction is exact, and the product stays finite until
			// the result itself overflows (|x| about 89.4). Below 1 the Taylor series is used, since the difference
			// of two nearly equal exponentials loses all digits near zero (sinh(1e-7) would come out 19% off);
			// sinh keeps the sign of its argument, a zero included.
			constexpr uint32_t kFAbs = 4;
			constexpr uint32_t kExp = 27;
			const bool hyperbolicSine = shape == MathShape::Sinh;
			const Id magnitude = glslInstruction(kFAbs, wide, { v[0] });
			const Id halfExp = binary(spirv::OpFMul,
				glslInstruction(kExp, wide, { binary(spirv::OpFSub, magnitude, constant(0.693145751953125f)) }),
				constant(0.9999985713932f));
			const Id inverse = binary(spirv::OpFDiv, constant(0.25f), halfExp);
			Id large = binary(hyperbolicSine ? spirv::OpFSub : spirv::OpFAdd, halfExp, inverse);
			if (hyperbolicSine) {
				const Id negative = _builder.emitTyped(spirv::OpFOrdLessThan, boolType, { v[0], constant(0.0f) });
				large = _builder.emitTyped(spirv::OpSelect, wide,
					{ negative, _builder.emitTyped(spirv::OpFNegate, wide, { large }), large });
			}
			const Id square = binary(spirv::OpFMul, v[0], v[0]);
			// Horner form of the series: sinh x = x (1 + t/6 (1 + t/20 (1 + ...))), cosh x = 1 + t/2 (1 + t/12 (1 + ...))
			// with t = x * x; the divisors are the products of consecutive pairs of factorial factors
			const float sineDivisors[] = { 110.0f, 72.0f, 42.0f, 20.0f, 6.0f };
			const float cosineDivisors[] = { 132.0f, 90.0f, 56.0f, 30.0f, 12.0f, 2.0f };
			const float* divisors = hyperbolicSine ? sineDivisors : cosineDivisors;
			const size_t count = hyperbolicSine ? 5 : 6;
			Id series = constant(1.0f);
			for (size_t i = 0; i < count; ++i) {
				series = binary(spirv::OpFAdd, constant(1.0f), binary(spirv::OpFMul, binary(spirv::OpFMul, square, constant(1.0f / divisors[i])), series));
			}
			// the loop's first step wraps the innermost 1; the outermost factor multiplies x for sinh
			const Id small = hyperbolicSine ? binary(spirv::OpFMul, v[0], series) : series;
			const Id isSmall = _builder.emitTyped(spirv::OpFOrdLessThan, boolType, { magnitude, constant(1.0f) });
			result = _builder.emitTyped(spirv::OpSelect, wide, { isSmall, small, large });
			break;
		}
		case MathShape::Copysign: {
			const Id uintType = width > 1 ? _types.vector(ScalarKind::UInt, width) : _types.scalar(ScalarKind::UInt);
			const auto word = [&](uint32_t bits) {
				const Id one = _builder.emitDeclTyped(spirv::OpConstant, _types.scalar(ScalarKind::UInt), { bits });
				return width > 1 ? _builder.emitDeclTyped(spirv::OpConstantComposite, uintType,
					std::vector<uint32_t>(width, one)) : one;
			};
			const Id magnitude = _builder.emitTyped(spirv::OpBitwiseAnd, uintType,
				{ _builder.emitTyped(spirv::OpBitcast, uintType, { v[0] }), word(0x7FFFFFFFu) });
			const Id sign = _builder.emitTyped(spirv::OpBitwiseAnd, uintType,
				{ _builder.emitTyped(spirv::OpBitcast, uintType, { v[1] }), word(0x80000000u) });
			result = _builder.emitTyped(spirv::OpBitcast, wide,
				{ _builder.emitTyped(spirv::OpBitwiseOr, uintType, { magnitude, sign }) });
			break;
		}
		default: {
			// x - y when x > y, else +0; a NaN in either gives NaN.
			const Id greater = _builder.emitTyped(spirv::OpFOrdGreaterThan, boolType, { v[0], v[1] });
			const Id difference = _builder.emitTyped(spirv::OpSelect, wide,
				{ greater, binary(spirv::OpFSub, v[0], v[1]), constant(0.0f) });
			const Id eitherNaN = _builder.emitTyped(spirv::OpLogicalOr, boolType,
				{ _builder.emitTyped(spirv::OpIsNan, boolType, { v[0] }), _builder.emitTyped(spirv::OpIsNan, boolType, { v[1] }) });
			result = _builder.emitTyped(spirv::OpSelect, wide,
				{ eitherNaN, binary(spirv::OpFAdd, v[0], v[1]), difference });
			break;
		}
	}
	return narrow(result);
}

// nextafter, in the bits: one step away from x toward y, or toward zero when y is on that side. A zero
// goes to the smallest denormal with y's sign; x == y answers y, and a NaN in either answers NaN. A
// half has no 16-bit integer here (that would need Int16), so its bits come from PackHalf2x16, which
// holds the half's pattern in the low 16 bits.
Id Emitter::emitNextAfter(Id x, Id y, Id type) {
	constexpr uint32_t kPackHalf2x16 = 58;
	constexpr uint32_t kUnpackHalf2x16 = 62;
	const uint32_t width = _types.vectorWidth(type);
	const bool isHalf = _types.bitWidth(type) == 16;
	const Id floatType = width > 1 ? _types.vector(ScalarKind::Float, width) : _types.scalar(ScalarKind::Float);
	const Id uintScalar = _types.scalar(ScalarKind::UInt);
	const Id uintType = width > 1 ? _types.vector(ScalarKind::UInt, width) : uintScalar;
	const Id boolType = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	const Id fx = isHalf ? convert(x, type, floatType) : x;
	const Id fy = isHalf ? convert(y, type, floatType) : y;
	const auto splat = [&](uint32_t word) {
		const Id one = _builder.emitDeclTyped(spirv::OpConstant, uintScalar, { word });
		return width > 1 ? _builder.emitDeclTyped(spirv::OpConstantComposite, uintType,
			std::vector<uint32_t>(width, one)) : one;
	};
	const auto toBits = [&](Id value) {
		if (!isHalf) {
			return _builder.emitTyped(spirv::OpBitcast, uintType, { value });
		}
		std::vector<Id> lanes;
		const Id vec2 = _types.vector(ScalarKind::Float, 2);
		for (uint32_t lane = 0; lane < width; ++lane) {
			const Id scalar = width > 1 ? _builder.emitTyped(spirv::OpCompositeExtract, _types.scalar(ScalarKind::Float), { value, lane }) : value;
			const Id pair = _builder.emitTyped(spirv::OpCompositeConstruct, vec2,
				{ scalar, packFloatConstant(_types.scalar(ScalarKind::Float), 0.0f) });
			lanes.push_back(glslInstruction(kPackHalf2x16, uintScalar, { pair }));
		}
		return width > 1 ? _builder.emitTyped(spirv::OpCompositeConstruct, uintType, lanes) : lanes[0];
	};
	const auto fromBits = [&](Id bits) {
		if (!isHalf) {
			return _builder.emitTyped(spirv::OpBitcast, type, { bits });
		}
		std::vector<Id> lanes;
		const Id vec2 = _types.vector(ScalarKind::Float, 2);
		for (uint32_t lane = 0; lane < width; ++lane) {
			const Id word = width > 1 ? _builder.emitTyped(spirv::OpCompositeExtract, uintScalar, { bits, lane }) : bits;
			lanes.push_back(_builder.emitTyped(spirv::OpCompositeExtract, _types.scalar(ScalarKind::Float),
				{ glslInstruction(kUnpackHalf2x16, vec2, { word }), 0u }));
		}
		const Id assembled = width > 1 ? _builder.emitTyped(spirv::OpCompositeConstruct, floatType, lanes) : lanes[0];
		return convert(assembled, floatType, type);
	};

	// Everything is decided on the bits: the GPU flushes a denormal in a float comparison, which would
	// take nextafter(denormal, y) for a step from zero.
	const uint32_t signMask = isHalf ? 0x8000u : 0x80000000u;
	const uint32_t fullMask = isHalf ? 0xFFFFu : 0xFFFFFFFFu;
	const Id bitsX = toBits(fx);
	const Id bitsY = toBits(fy);
	const auto bitAnd = [&](Id a, uint32_t mask) { return _builder.emitTyped(spirv::OpBitwiseAnd, uintType, { a, splat(mask) }); };
	const auto isZeroWord = [&](Id a) { return _builder.emitTyped(spirv::OpIEqual, boolType, { a, splat(0) }); };
	// Unsigned order of the keys is numeric order of the floats, with -0 below +0.
	const auto key = [&](Id bits) {
		const Id negative = _builder.emitTyped(spirv::OpINotEqual, boolType, { bitAnd(bits, signMask), splat(0) });
		return _builder.emitTyped(spirv::OpSelect, uintType, { negative,
			bitAnd(_builder.emitTyped(spirv::OpNot, uintType, { bits }), fullMask),
			_builder.emitTyped(spirv::OpBitwiseOr, uintType, { bits, splat(signMask) }) });
	};
	const Id keyX = key(bitsX);
	const Id keyY = key(bitsY);
	const Id xIsZero = isZeroWord(bitAnd(bitsX, signMask - 1));
	const Id bothZero = _builder.emitTyped(spirv::OpLogicalAnd, boolType, { xIsZero, isZeroWord(bitAnd(bitsY, signMask - 1)) });
	const Id equal = _builder.emitTyped(spirv::OpLogicalOr, boolType,
		{ bothZero, _builder.emitTyped(spirv::OpIEqual, boolType, { keyX, keyY }) });
	const Id greater = _builder.emitTyped(spirv::OpUGreaterThan, boolType, { keyY, keyX });
	const Id positive = isZeroWord(bitAnd(bitsX, signMask));
	// Away from zero when the sign of x and the direction agree.
	const Id away = _builder.emitTyped(spirv::OpLogicalEqual, boolType, { positive, greater });
	const Id stepped = _builder.emitTyped(spirv::OpSelect, uintType, { away,
		_builder.emitTyped(spirv::OpIAdd, uintType, { bitsX, splat(1) }),
		_builder.emitTyped(spirv::OpISub, uintType, { bitsX, splat(1) }) });
	const Id fromZero = _builder.emitTyped(spirv::OpBitwiseOr, uintType, { bitAnd(bitsY, signMask), splat(1) });
	const Id moved = _builder.emitTyped(spirv::OpSelect, uintType, { xIsZero, fromZero, stepped });
	const Id result = fromBits(moved);
	const Id eitherNaN = _builder.emitTyped(spirv::OpLogicalOr, boolType,
		{ _builder.emitTyped(spirv::OpIsNan, boolType, { fx }), _builder.emitTyped(spirv::OpIsNan, boolType, { fy }) });
	const Id sum = _builder.emitTyped(spirv::OpFAdd, type, { x, y });
	return _builder.emitTyped(spirv::OpSelect, type, { eitherNaN, sum,
		_builder.emitTyped(spirv::OpSelect, type, { equal, y, result }) });
}

} // namespace mslc
