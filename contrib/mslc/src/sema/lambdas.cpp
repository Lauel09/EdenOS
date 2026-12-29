#include "sema/emitter.h"

namespace mslc {

bool Emitter::hasHiddenCaptures(const std::string& structName) const {
	const StructDecl* closure = structName.empty() ? nullptr : _unit.findStruct(structName);
	return closure && closure->lambda && std::any_of(closure->lambda->captures.begin(),
		closure->lambda->captures.end(), [](const LambdaCapture& capture) { return capture.hidden; });
}

// Every lambda of a statement's expression gets its type here, before any of it is lowered: a declaration or a
// call's overload resolution may ask for the closure's struct, which is cached as it is first seen.
void Emitter::resolveLambdas(const Expression* expression) {
	if (!expression) {
		return;
	}
	resolveLambdas(expression->left.get());
	resolveLambdas(expression->right.get());
	for (const ExpressionPtr& argument: expression->arguments) {
		resolveLambdas(argument.get());
	}
	for (const InitializerElement& element: expression->elements) {
		resolveLambdas(element.value.get());
	}
	resolveLambda(*expression);
}

void Emitter::resolveLambda(const Expression& list) {
	if (list.kind != ExpressionKind::InitList || !list.constructType) {
		return;
	}
	const StructDecl* closure = _unit.findStruct(list.constructType->namedType);
	if (!closure || !closure->lambda) {
		return;
	}
	LambdaInfo& info = *closure->lambda;
	if (!info.resolved) {
		info.resolved = true;
		const std::string operatorName = closure->name + "::operator()";
		const auto found = std::find_if(_unit.helpers.begin(), _unit.helpers.end(),
			[&](const FunctionDecl& helper) { return helper.name == operatorName; });
		// The captured types are known only here, where the variables are: the struct gets its fields and
		// operator() its hidden parameters before anything has asked for either.
		StructDecl& fields = const_cast<StructDecl&>(*closure);
		// A generic lambda has no operator() yet: its instances take the parameters from the captures.
		FunctionDecl* call = found == _unit.helpers.end() ? nullptr : &const_cast<FunctionDecl&>(*found);
		size_t hidden = 0;
		for (size_t i = 0; i < info.captures.size(); ++i) {
			LambdaCapture& capture = info.captures[i];
			const Expression& value = *list.elements[i].value;
			const std::string what = "a lambda captures \"" + capture.name + "\", ";
			const Binding* resource = value.kind == ExpressionKind::Identifier
				? findResourceBinding(value.name, value.fileScope) : nullptr;
			const bool isResource = resource && resource->pointeeMsl.resource != ResourceKind::None;
			const Binding* binding = value.kind == ExpressionKind::Identifier ? findBinding(value) : nullptr;
			// An auto pointer has no declared type, so its binding says what it is.
			const bool isPointer = capture.declared ? capture.declared->isPointer : value.kind == ExpressionKind::Identifier
				? binding && (binding->pointerVariable || binding->elementPointer || !binding->pointerBase.empty())
				: pointerForm(value);
			// A hidden parameter is passed the variable of the capture's name, which an init-capture's is not.
			if (capture.isInit && (isResource || isPointer)) {
				throw CompileError("a lambda's init-capture \"" + capture.name + "\" of a pointer, texture or sampler "
					"is not lowered");
			}
			Parameter parameter;
			parameter.name = capture.name;
			if (isResource) {
				if (resource->resourceArrayLength) {
					throw CompileError(what + "an array of textures or samplers, which is not lowered");
				}
				capture.hidden = true;
				parameter.type = resource->pointeeMsl;
				parameter.type.addressSpace = AddressSpace::None;
			} else if (capture.declared && capture.declared->isAtomic) {
				throw CompileError(what + "an atomic or a pointer to one, which is not lowered");
			} else if (isPointer) {
				if (binding && !binding->pointerBase.empty()) {
					throw CompileError(what + "a thread or threadgroup pointer, which is not lowered");
				}
				// The pointer is passed at each call, which reads what a reference reads; a copy is the same only of
				// a pointer that cannot change.
				if (!capture.byReference && binding && binding->pointerVariable && !binding->pointerConst) {
					throw CompileError(what + "a pointer that is not const, by copy; mslc does not copy a pointer into "
						"a lambda, so declare it const or capture it by reference");
				}
				capture.hidden = true;
				if (capture.declared) {
					parameter.type = *capture.declared;
				} else {
					parameter.type = binding->pointeeMsl;
					parameter.type.isPointer = true;
					parameter.type.isConst = binding->readOnly;
				}
			} else {
				std::optional<Type> type = capture.declared;
				if (!type && value.kind == ExpressionKind::Identifier) {
					type = placeType(value);
				}
				if (!type) {
					discardLifted([&] {
						const Id produced = emitExpression(value);
						type = deducedTypeOf(value, produced, "a lambda's capture \"" + capture.name + "\"");
					});
				}
				if (type->isPointer || (type->arrayLength && !type->isStdArray)) {
					throw CompileError(what + "a pointer or an array, which is not lowered");
				}
				if (type->addressSpace == AddressSpace::Threadgroup) {
					throw CompileError(what + "a threadgroup variable, which is not lowered");
				}
				const bool constant = type->addressSpace == AddressSpace::Constant;
				const bool readOnly = type->isConst || (binding && binding->readOnly);
				// Constant memory cannot change, so a reference into it reads what a copy holds.
				if (capture.byReference && !constant) {
					if (type->addressSpace == AddressSpace::Device) {
						throw CompileError(what + "a reference into device memory, by reference; that is not lowered");
					}
					capture.hidden = true;
					parameter.isReference = true;
					parameter.type = *type;
					parameter.type.addressSpace = AddressSpace::Thread;
					parameter.type.isConst = readOnly;
					parameter.type.isConstexpr = parameter.type.isStatic = false;
				} else {
					StructField field;
					field.name = capture.name;
					field.type = *type;
					field.type.addressSpace = AddressSpace::None;
					field.type.isConst = field.type.isConstexpr = field.type.isStatic = false;
					rejectAtomicStructCopy(field.type, "the capture \"" + capture.name + "\"");

					auto object = std::make_unique<Expression>();
					object->kind = ExpressionKind::Identifier;
					object->name = "this";
					object->line = list.line;
					auto member = std::make_unique<Expression>();
					member->kind = ExpressionKind::Member;
					member->memberName = capture.name;
					member->left = std::move(object);
					member->line = list.line;
					member->height = 2;
					VariableDeclaration local;
					local.name = capture.name;
					local.type = field.type;
					local.type.addressSpace = AddressSpace::Thread;
					// A reference to constant memory is read from a copy, which a write must not reach.
					local.type.isConst = !info.isMutable || readOnly || constant;
					local.isReference = true;
					local.initializer = std::move(member);
					capture.local = std::move(local);
					fields.fields.push_back(std::move(field));
				}
			}
			if (!capture.hidden) {
				continue;
			}
			if (call) {
				// Ahead of the written parameters, whose trailing ones may have defaults.
				call->parameters.insert(call->parameters.begin() + 1 + hidden++, std::move(parameter));
			} else {
				capture.parameter = std::move(parameter);
			}
		}
	}

	LambdaHome& home = _lambdaHomes[closure->name];
	home.function = _helper ? _helper : _entryPoint;
	home.captured.clear();
	for (const LambdaCapture& capture: info.captures) {
		const auto binding = _bindings.find(capture.name);
		if (capture.hidden && binding != _bindings.end()) {
			home.captured[capture.name] = variableKey(binding->second);
		}
	}
}

Id Emitter::emitLambda(const Expression& list) {
	resolveLambda(list);
	const Type& type = *list.constructType;
	const StructDecl& closure = *_unit.findStruct(type.namedType);
	std::vector<uint32_t> parts;
	for (size_t i = 0; i < closure.lambda->captures.size(); ++i) {
		if (closure.lambda->captures[i].hidden) {
			continue;
		}
		const Id value = emitExpression(*list.elements[i].value);
		const Type& field = closure.fields[parts.size()].type;
		refuseUnrunCopy(*list.elements[i].value, field, value, "a lambda's capture by copy");
		parts.push_back(convertImplicit(value, declaredTypeOf(field)));
	}
	return parts.empty() ? _types.zero(declaredTypeOf(type)) : composeStruct(declaredTypeOf(type), parts);
}

std::vector<ExpressionPtr> Emitter::hiddenArguments(const StructDecl& closure, size_t line) {
	std::vector<ExpressionPtr> arguments;
	const auto home = _lambdaHomes.find(closure.name);
	for (const LambdaCapture& capture: closure.lambda->captures) {
		if (!capture.hidden) {
			continue;
		}
		// The hidden argument is the variable itself, which only the function that created the lambda names.
		if (home == _lambdaHomes.end() || home->second.function != (_helper ? _helper : _entryPoint)) {
			throw CompileError("a lambda that refers to \"" + capture.name + "\" of its function (a reference "
				"capture, or a buffer, texture or sampler) is called outside that function, from a function "
				"template or another lambda; that is not lowered");
		}
		const auto binding = _bindings.find(capture.name);
		const auto then = home->second.captured.find(capture.name);
		if (binding == _bindings.end() || then == home->second.captured.end() || variableKey(binding->second) != then->second) {
			throw CompileError("a lambda that refers to \"" + capture.name + "\" is called where that name is "
				"another variable, which is not lowered");
		}
		auto argument = std::make_unique<Expression>();
		argument->kind = ExpressionKind::Identifier;
		argument->name = capture.name;
		argument->line = line;
		arguments.push_back(std::move(argument));
	}
	return arguments;
}

// The instance's lambdas behave as its body does: lookups from them are a template's.
void Emitter::adoptLambdas(TemplateInstance& instance) {
	if (!instance.decl.lambdas) {
		return;
	}
	TranslationUnit& unit = const_cast<TranslationUnit&>(_unit);
	for (StructDecl& closure: instance.decl.lambdas->structs) {
		const std::string operatorName = closure.name + "::operator()";
		// An earlier emitter over this unit may have added it.
		if (!unit.findStruct(closure.name)) {
			unit.structs.push_back(std::move(closure));
			for (FunctionDecl& call: instance.decl.lambdas->helpers) {
				if (call.name == operatorName) {
					unit.helpers.push_back(std::move(call));
				}
			}
			for (FunctionTemplate& call: instance.decl.lambdas->templates) {
				if (call.name == operatorName) {
					unit.templates.push_back(std::move(call));
				}
			}
		}
		for (size_t i = 0; i < unit.templates.size(); ++i) {
			if (unit.templates[i].name == operatorName) {
				_templatesByName[operatorName] = { &unit.templates[i] };
				_templateIndex.try_emplace(&unit.templates[i], i);
				_memberTemplateNames.insert("operator()");
				_declaresOperators = true;
			}
		}
		for (const FunctionDecl& call: unit.helpers) {
			if (call.name == operatorName) {
				HelperFunction& helper = _helpers[operatorName];
				helper.definition = &call;
				helper.firstOrder = call.order;
				_instanceOf[&call] = &instance;
				_declaresOperators = true;
			}
		}
	}
	instance.decl.lambdas.reset();
}

// A captured copy is named in the body as a reference to the member of this object that holds it.
void Emitter::bindCaptures(const FunctionDecl& definition) {
	const size_t tail = definition.name.rfind("::operator()");
	const StructDecl* closure = tail == std::string::npos ? nullptr : _unit.findStruct(definition.name.substr(0, tail));
	if (!closure || !closure->lambda) {
		return;
	}
	for (const LambdaCapture& capture: closure->lambda->captures) {
		if (capture.local) {
			emitReferenceDeclaration(*capture.local);
		}
	}
}

} // namespace mslc
