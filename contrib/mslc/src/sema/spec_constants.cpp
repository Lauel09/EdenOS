#include "sema/emitter.h"

namespace mslc {

// A file-scope "constant" is folded to one of the module's constants, with no binding of its own.
Id Emitter::declareGlobalConstant(const VariableDeclaration& declaration) {
	if (declaration.type.isAtomic) {
		throw CompileError("a file-scope atomic constant is not lowered");
	}
	if (declaration.type.isMatrix() && declaration.type.isConstexpr) {
		throw CompileError("constexpr variable \"" + declaration.name
			+ "\" must be initialized by a constant expression");
	}
	if (!declaration.type.isPointer && declaration.type.isScalar() && declaration.type.namedType.empty()) {
		const Expression* entry = declaration.initializer.get();
		while (entry->kind == ExpressionKind::InitList && !entry->constructType
			&& entry->elements.size() == 1 && entry->elements.front().fieldName.empty()) {
			entry = entry->elements.front().value.get();
		}
		if (entry->kind != ExpressionKind::InitList) {
			requireEnumValue(declaration.type.enumName, *entry,
				"the constant \"" + declaration.name + "\"");
		}
	}
	_foldDomainError = false;
	const FoldedConstant folded = foldInitializer(declaration.type, *declaration.initializer);
	if (declaration.type.isPointer) {
		throw CompileError("a file-scope pointer constant is not lowered yet");
	}
	if (_foldDomainError && declaration.type.isConstexpr) {
		throw CompileError("constexpr variable \"" + declaration.name + "\" must be initialized by a "
			"constant expression");
	}
	_foldDomainError = false;
	const Id id = emitConstant(folded);

	ConstantBinding binding;
	binding.id = id;
	binding.structType = _unit.findStruct(declaration.type.namedType);
	_constants[declaration.name] = binding;
	_folded[declaration.name] = folded;
	recordIntVector(id, declaration.type, *declaration.initializer);

	return id;
}

// A [[function_constant(n)]] is recorded here and declared where it is first read. Of the other constants,
// only "constant bool b = is_function_constant_defined(c);" may read one, as another name for whether c
// is defined: an initialiser computed from a value given at pipeline creation is not folded.
void Emitter::declareFunctionConstant(const VariableDeclaration& declaration) {
	for (const auto& [name, other]: _functionConstants) {
		if (*other.declaration->functionConstantIndex == *declaration.functionConstantIndex) {
			throw CompileError("the function constants \"" + name + "\" and \"" + declaration.name
				+ "\" have the same index " + std::to_string(*declaration.functionConstantIndex));
		}
	}
	_functionConstants[declaration.name].declaration = &declaration;
}

// "constant bool b = is_function_constant_defined(c);" makes b another name for whether c is defined. Any
// other initialiser that reads a function constant is a derived one (declareDerivedFunctionConstant).
bool Emitter::isFunctionConstantDefinedAlias(const VariableDeclaration& declaration) const {
	const Expression& initializer = *declaration.initializer;
	return initializer.kind == ExpressionKind::Call && initializer.left
		&& initializer.left->kind == ExpressionKind::Identifier
		&& builtinCalleeName(initializer.left->name) == "__metal_is_function_constant_defined"
		&& initializer.arguments.size() == 1 && initializer.arguments[0]->kind == ExpressionKind::Identifier
		&& _functionConstants.count(initializer.arguments[0]->name);
}

void Emitter::declareFunctionConstantAlias(const VariableDeclaration& declaration) {
	const Type& type = declaration.type;
	if (type.scalar != ScalarKind::Bool || type.vectorWidth > 1 || type.isPointer || type.arrayLength) {
		throw CompileError("the constant \"" + declaration.name + "\" holds is_function_constant_defined(...) "
			"and has to be a bool");
	}
	_functionConstantDefinedAliases[declaration.name] = declaration.initializer->arguments[0]->name;
}

// The function constant a name stands for, through "constant bool b = is_function_constant_defined(c);" too.
const std::string* Emitter::functionConstantNamed(const std::string& name) const {
	const auto constant = _functionConstants.find(name);
	if (constant != _functionConstants.end()) {
		return &constant->first;
	}
	const auto alias = _functionConstantDefinedAliases.find(name);
	return alias == _functionConstantDefinedAliases.end() ? nullptr : &alias->second;
}

// The value of a function constant, or with `defined` the bool that says whether it was given one, as a
// specialization constant that defaults to zero (false).
Id Emitter::functionConstantValue(const std::string& name, bool defined) {
	FunctionConstant& constant = _functionConstants.at(name);
	_functionConstantReads[_helper ? _helper : _entryPoint].insert(name);
	if (defined) _functionConstantDefinedReads[_helper ? _helper : _entryPoint].insert(name);
	const uint32_t index = *constant.declaration->functionConstantIndex;
	if (constant.value == InvalidId) {
		const Type& declared = constant.declaration->type;
		const ScalarKind kind = declared.scalar;
		const Id type = _types.scalar(kind);
		const auto scalar = [&](uint32_t specId) {
			Id id = InvalidId;
			if (kind == ScalarKind::Bool) {
				id = _builder.emitDeclTyped(spirv::OpSpecConstantFalse, type, { });
			} else if (kind == ScalarKind::Long || kind == ScalarKind::ULong) {
				id = _builder.emitDeclTyped(spirv::OpSpecConstant, type, { 0u, 0u });
			} else {
				id = _builder.emitDeclTyped(spirv::OpSpecConstant, type, { 0u });
			}
			_builder.emit(spirv::OpDecorate, { id, static_cast<uint32_t>(spirv::Decoration::SpecId), specId });
			return id;
		};
		if (declared.vectorWidth > 1) {
			std::vector<uint32_t> parts;
			for (uint32_t i = 0; i < declared.vectorWidth; ++i) {
				parts.push_back(scalar(kFunctionConstantVectorSpecializationID + index * 4 + i));
			}
			constant.value = _builder.emitDeclTyped(spirv::OpSpecConstantComposite,
				_types.vector(kind, declared.vectorWidth), parts);
		} else {
			constant.value = scalar(kFunctionConstantSpecializationID + index);
		}
		constant.defined = _builder.emitDeclTyped(spirv::OpSpecConstantFalse, _types.scalar(ScalarKind::Bool), { });
		_builder.emit(spirv::OpDecorate, { constant.defined, static_cast<uint32_t>(spirv::Decoration::SpecId),
			kFunctionConstantDefinedSpecializationID + index });
	}
	return defined ? constant.defined : constant.value;
}

// The size in bits of a component of a scalar kind, or 0 for one as_type does not take: bool, whose
// storage Apple does not define, void and double.
static uint32_t asTypeComponentBits(ScalarKind kind) {
	switch (kind) {
		case ScalarKind::Char: case ScalarKind::UChar: return 8;
		case ScalarKind::Short: case ScalarKind::UShort: case ScalarKind::Half: case ScalarKind::BFloat: return 16;
		case ScalarKind::Int: case ScalarKind::UInt: case ScalarKind::Float: return 32;
		case ScalarKind::Long: case ScalarKind::ULong: return 64;
		default: return 0;
	}
}

// as_type<T>(x): x's bits as a T, one OpBitcast. T and x are scalars or vectors of the same size in
// bytes, a three-component vector being the size of four (MSL specification 2.23). To a
// three-component vector from another vector, T's components are the first three of the bits seen
// as four, as the specification's float4 to float3 example has it. From a three-component vector
// only another three-component vector is taken, since the fourth component it is stored with has
// no value.
Id Emitter::emitAsType(const Expression& call) {
	const Expression& callee = *call.left;
	if (callee.templateArguments.size() != 1 || !callee.templateArguments[0].isType || call.arguments.size() != 1) {
		throw CompileError("as_type takes one type as its template argument and one operand");
	}
	const Type& target = callee.templateArguments[0].type;
	const std::string spelled = typeName(target);
	if (target.isPointer || target.arrayLength || !target.namedType.empty() || target.isMatrix()
		|| target.isPacked || target.isAtomic || !target.enumName.empty() || target.resource != ResourceKind::None
		|| target.addressSpace != AddressSpace::None || asTypeComponentBits(target.scalar) == 0) {
		throw CompileError("as_type<" + spelled + "> is not lowered: mslc reinterprets as a scalar or a vector "
			"of the integer, half and float types");
	}
	requireEnumValue("", *call.arguments[0], "as_type<" + spelled + ">");
	Id value = emitNonComponent(*call.arguments[0], "as_type<" + spelled + ">");
	refusePixel(_builder.typeOf(value));
	if (_types.isBFloatVector(_builder.typeOf(value))
		|| (target.scalar == ScalarKind::BFloat && target.vectorWidth > 1)) {
		throw CompileError("as_type of a bfloat vector is not lowered");
	}
	// A bfloat is read as the ushort it holds, and made from one below.
	if (_types.isBFloat(_builder.typeOf(value))) {
		value = bfloatBits(value);
	}
	const Id valueType = _builder.typeOf(value);
	ScalarKind fromScalar;
	uint32_t fromWidth = 1;
	if (const auto scalar = _types.scalarKindOf(valueType)) {
		fromScalar = *scalar;
	} else if (const Id component = _types.componentOf(valueType); component != InvalidId
		&& !_types.matrixInfo(valueType)) {
		fromScalar = *_types.scalarKindOf(component);
		fromWidth = _types.vectorWidth(valueType);
	} else {
		throw CompileError("as_type<" + spelled + "> of this operand is not lowered: mslc reinterprets a "
			"scalar or a vector of the integer, half and float types");
	}
	const uint32_t fromBits = asTypeComponentBits(fromScalar);
	if (fromBits == 0) {
		throw CompileError("as_type<" + spelled + "> of a " + scalarKindName(fromScalar) + " value is not "
			"lowered: mslc reinterprets a scalar or a vector of the integer, half and float types");
	}
	const uint32_t toBits = asTypeComponentBits(target.scalar);
	const uint32_t toWidth = target.vectorWidth ? target.vectorWidth : 1;
	const auto stored = [](uint32_t width) { return width == 3 ? 4u : width; };
	if (fromBits * stored(fromWidth) != toBits * stored(toWidth)) {
		throw CompileError("as_type<" + spelled + "> needs an operand of the same size: it is "
			+ std::to_string(toBits * stored(toWidth) / 8) + " bytes, and the operand is "
			+ std::to_string(fromBits * stored(fromWidth) / 8));
	}
	if (fromWidth == 3 && toWidth != 3) {
		throw CompileError("as_type<" + spelled + "> of a three-component vector is lowered only to another "
			"three-component vector: the fourth component it is stored with has no value");
	}
	const Id toType = declaredTypeOf(target);
	if (toType == valueType) {
		return value;
	}
	if (_types.isBFloat(toType)) {
		const Id ushortType = _types.scalar(ScalarKind::UShort);
		return bfloatFromBits(valueType == ushortType ? value
			: _builder.emitTyped(spirv::OpBitcast, ushortType, { value }));
	}
	if (toWidth == 3 && fromWidth != 3) {
		const Id four = _types.vector(target.scalar, 4);
		const Id bits = _builder.emitTyped(spirv::OpBitcast, four, { value });
		return _builder.emitTyped(spirv::OpVectorShuffle, toType, { bits, bits, 0, 1, 2 });
	}
	return _builder.emitTyped(spirv::OpBitcast, toType, { value });
}
// get_num_samples(), the number of samples of what a fragment function renders to. A helper is emitted for each
// stage that calls it, so the stage is the caller's; Apple's compiler refuses it in a vertex or kernel
// function, a helper's call included. Its default is 1, a pipeline that does not set it renders one sample.
// The helper's body is shared by the fragment functions that call it, so the read is kept with the function
// and the reflection of each entry point that reaches it names the constant.
Id Emitter::emitNumSamples(const Expression& call) {
	if (!call.arguments.empty()) {
		throw CompileError("get_num_samples() takes no arguments");
	}
	if (_entryPoint == &_libraryScope) {
		throw StageError("get_num_samples() reads the sample count of a fragment function, and this is not in one");
	}
	if (_entryPoint->stage != Stage::Fragment) {
		throw StageError(std::string("get_num_samples() is not allowed within a ")
			+ (_entryPoint->stage == Stage::Vertex ? "vertex" : "kernel")
			+ " function: it is the sample count of what a fragment function renders to");
	}
	if (_numSamples == InvalidId) {
		_numSamples = _builder.emitDeclTyped(spirv::OpSpecConstant, _uintType, { 1u });
		_builder.emit(spirv::OpDecorate, { _numSamples, static_cast<uint32_t>(spirv::Decoration::SpecId),
			kNumSamplesSpecializationID });
	}
	_numSamplesReaders.insert(_helper ? _helper : _entryPoint);
	return _numSamples;
}


Id Emitter::emitIsFunctionConstantDefined(const Expression& call) {
	if (call.arguments.size() != 1 || call.arguments[0]->kind != ExpressionKind::Identifier
		|| !_functionConstants.count(call.arguments[0]->name) || findResourceBinding(call.arguments[0]->name)) {
		throw CompileError("is_function_constant_defined takes the name of a function constant");
	}
	const std::string& name = call.arguments[0]->name;
	return functionConstantValue(name, true);
}

// A specialization constant is emitted once, but its definition checks belong to every entry point that uses it.
template<typename DerivedConstants>
static void collectDefinitionChecks(const Expression& initializer, const std::map<std::string, std::string>& aliases,
	const DerivedConstants& derived, std::set<std::string>& checks) {
	std::set<std::string> visited;
	auto scan = [&](auto& recurse, const Expression& expression) -> void {
		if (expression.kind == ExpressionKind::Identifier) {
			if (auto alias = aliases.find(expression.name); alias != aliases.end()) {
				checks.insert(alias->second);
			} else if (auto dependency = derived.find(expression.name);
				dependency != derived.end() && visited.insert(expression.name).second) {
				recurse(recurse, *dependency->second.declaration->initializer);
			}
			return;
		}
		if (expression.kind == ExpressionKind::Call && expression.left
			&& expression.left->kind == ExpressionKind::Identifier
			&& builtinCalleeName(expression.left->name) == "__metal_is_function_constant_defined"
			&& expression.arguments.size() == 1 && expression.arguments[0]->kind == ExpressionKind::Identifier) {
			checks.insert(expression.arguments[0]->name);
			return;
		}
		if (expression.left) recurse(recurse, *expression.left);
		if (expression.right) recurse(recurse, *expression.right);
		for (const auto& operand: expression.arguments) recurse(recurse, *operand);
		for (const auto& element: expression.elements) recurse(recurse, *element.value);
	};
	scan(scan, initializer);
}

// What a float, half or vector initialiser computed from function constants may hold. It is evaluated ahead of
// the body of a function that reads it, so nothing in it may have an effect, and it calls nothing an ordinary constant's could not.
static void requireComputable(const Expression& expression, const std::string& constant) {
	bool allowed = expression.kind != ExpressionKind::Assign && expression.kind != ExpressionKind::Comma;
	if (expression.kind == ExpressionKind::Unary) {
		const UnaryOperator op = expression.unaryOperator;
		allowed = op == UnaryOperator::Plus || op == UnaryOperator::Negate || op == UnaryOperator::Not
			|| op == UnaryOperator::BitNot;
	}
	if (expression.kind == ExpressionKind::Call) {
		allowed = isAsTypeCall(expression) || (expression.left && expression.left->kind == ExpressionKind::Identifier
			&& builtinCalleeName(expression.left->name) == "__metal_is_function_constant_defined");
	}
	if (!allowed) {
		throw CompileError("the initialiser of \"" + constant + "\" reads a function constant, and mslc lowers "
			"such an initialiser only with literals, constants, operators, conversions and constructors");
	}
	if (expression.kind != ExpressionKind::Call && expression.left) {
		requireComputable(*expression.left, constant);
	}
	if (expression.right) {
		requireComputable(*expression.right, constant);
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		requireComputable(*argument, constant);
	}
	for (const InitializerElement& element: expression.elements) {
		requireComputable(*element.value, constant);
	}
}

// A constant computed from function constants. A scalar bool, int or uint, "constant bool b = n > 0;", is a
// specialization constant of its own, an OpSpecConstantOp over theirs, so it can gate. An OpSpecConstantOp
// takes no floating-point operation in a shader, so a float, half or vector one is computed at run time,
// by each function that reads it.
void Emitter::declareDerivedFunctionConstant(const VariableDeclaration& declaration) {
	const Type& type = declaration.type;
	const bool computed = type.vectorWidth > 1 || type.scalar == ScalarKind::Float || type.scalar == ScalarKind::Half;
	const bool specialized = !computed && (type.scalar == ScalarKind::Bool || type.scalar == ScalarKind::Int
		|| type.scalar == ScalarKind::UInt);
	if ((!computed && !specialized) || type.scalar == ScalarKind::Void || type.scalar == ScalarKind::Double
		|| type.isMatrix() || type.isPointer || type.isPacked || type.isAtomic || type.arrayLength
		|| !type.namedType.empty() || !type.enumName.empty() || !declaration.initializer) {
		throw CompileError("the constant \"" + declaration.name + "\" is initialised from a function constant, and "
			"mslc lowers such a constant only as a bool, an int, a uint, a float, a half or a vector that is not packed");
	}
	if (computed) {
		requireComputable(*declaration.initializer, declaration.name);
	}
	DerivedFunctionConstant& derived = _derivedFunctionConstants[declaration.name];
	derived.declaration = &declaration;
	derived.computed = computed;
	std::set<std::string> read;
	collectIdentifiers(*declaration.initializer, read);
	for (const std::string& name: read) {
		if (const std::string* constant = functionConstantNamed(name)) {
			derived.reads.insert(*constant);
		} else if (const auto other = _derivedFunctionConstants.find(name); other != _derivedFunctionConstants.end()
			&& name != declaration.name) {
			derived.reads.insert(other->second.reads.begin(), other->second.reads.end());
		}
	}
}

std::string Emitter::metalIndexJson(const ResourceIndex& index) {
	if (const auto* fixed = std::get_if<uint32_t>(&index)) {
		return "\"metal_index\": " + std::to_string(*fixed);
	}
	const auto& from = std::get<FunctionConstantIndex>(index);
	_functionConstantReads[_entryPoint].insert(from.constant);
	const uint32_t specId = kFunctionConstantSpecializationID
		+ *_functionConstants.at(from.constant).declaration->functionConstantIndex;
	return "\"metal_index_constant\": { \"spec_id\": " + std::to_string(specId)
		+ ", \"offset\": " + std::to_string(from.offset) + " }";
}

std::string Emitter::gateJson(const std::string& gate) {
	if (gate.empty()) {
		return std::string();
	}
	std::set<std::string>& reads = _functionConstantReads[_entryPoint];
	if (const std::string* constant = functionConstantNamed(gate)) {
		reads.insert(*constant);
		if (_functionConstantDefinedAliases.count(gate)) {
			_functionConstantDefinedReads[_entryPoint].insert(*constant);
		}
	} else if (const auto derived = _derivedFunctionConstants.find(gate); derived != _derivedFunctionConstants.end()) {
		reads.insert(derived->second.reads.begin(), derived->second.reads.end());
		collectDefinitionChecks(*derived->second.declaration->initializer, _functionConstantDefinedAliases,
			_derivedFunctionConstants, _functionConstantDefinedReads[_entryPoint]);
	} else if (const auto constant = _constants.find(gate); constant == _constants.end()) {
		throw CompileError("the [[function_constant]] gate \"" + gate + "\" is not a program-scope constant");
	} else if (_types.vectorWidth(_builder.typeOf(constant->second.id)) > 1) {
		throw CompileError("the [[function_constant]] gate \"" + gate + "\" is a vector; a gate is a scalar");
	}
	return ", \"function_constant\": \"" + gate + "\"";
}

// The bool a [[function_constant(name)]] gate reads: name is a program-scope constant, which the parser
// checked, and a numeric one gates as "not zero".
Id Emitter::gateValue(const std::string& name) {
	Id value = InvalidId;
	if (_functionConstants.count(name)) {
		value = functionConstantValue(name, false);
	} else if (const auto alias = _functionConstantDefinedAliases.find(name);
		alias != _functionConstantDefinedAliases.end()) {
		value = functionConstantValue(alias->second, true);
	} else if (_derivedFunctionConstants.count(name)) {
		value = derivedFunctionConstantValue(name);
	} else if (const auto constant = _constants.find(name); constant != _constants.end()) {
		value = constant->second.id;
	} else {
		throw CompileError("the [[function_constant]] gate \"" + name + "\" is not a program-scope constant");
	}
	const Id type = _builder.typeOf(value);
	if (_types.vectorWidth(type) > 1) {
		throw CompileError("the [[function_constant]] gate \"" + name + "\" is a vector; a gate is a scalar");
	}
	return _types.isBool(type) ? value : convert(value, type, _boolType);
}

// A gate is a bool fixed when the function is made, which a vector is not and a value computed at run time is not.
// The gates of entry point parameters and struct fields. A helper's parameter drops its attributes
// (checkHelperParameterAttributes), so it has none to check.
void Emitter::requireScalarGates() const {
	const auto require = [&](const std::string& name) {
		const auto constant = _functionConstants.find(name);
		if (constant != _functionConstants.end() && constant->second.declaration->type.vectorWidth > 1) {
			throw CompileError("the [[function_constant]] gate \"" + name + "\" is a vector; a gate is a scalar");
		}
		const auto derived = _derivedFunctionConstants.find(name);
		if (derived != _derivedFunctionConstants.end() && derived->second.computed) {
			throw CompileError("the [[function_constant]] gate \"" + name + "\" is a float, half or vector computed "
				"from function constants; a gate is a bool");
		}
	};
	for (const FunctionDecl& function: _unit.functions) {
		for (const Parameter& parameter: function.parameters) {
			require(parameter.attributes.functionConstant);
		}
	}
	for (const StructDecl& decl: _unit.structs) {
		for (const StructField& field: decl.fields) {
			require(field.attributes.functionConstant);
		}
	}
}

// The initialiser as file-scope code in the function being emitted: a local or parameter is not in its scope.
Id Emitter::computeDerivedConstant(const VariableDeclaration& declaration) {
	const Expression& initializer = *declaration.initializer;
	// The value is not in the constant address space the declaration names.
	Type type = declaration.type;
	type.addressSpace = AddressSpace::None;
	const FileScopeView suspended(_fileScopeViews, true);
	const BindingScope scope(_bindings);
	_bindings = _fileScopeBound;
	if (initializer.kind == ExpressionKind::InitList) {
		return convertImplicit(emitInitListValue(type, initializer), declaredTypeOf(type));
	}
	requireEnumValue("", initializer, "the constant \"" + declaration.name + "\"");
	return convertImplicit(emitExpression(initializer), declaredTypeOf(type));
}

// Puts the prologue ahead of the body that starts at `start` with the block `entry`: in a block of its own that
// branches to it, so the body's phis keep naming the blocks they come from.
void Emitter::placePrologue(size_t start, Id entry) {
	if (_prologue.first != InvalidId) {
		std::vector<spirv::Instruction> body = _builder.takeFunctionsFrom(start);
		_builder.emit(spirv::OpLabel, { _prologue.first });
		_builder.appendFunctions(std::move(_prologue.code));
		_builder.emit(spirv::OpBranch, { entry });
		_builder.appendFunctions(std::move(body));
	}
	_prologue = Prologue();
}

Id Emitter::derivedFunctionConstantValue(const std::string& name) {
	DerivedFunctionConstant& derived = _derivedFunctionConstants.at(name);
	std::set<std::string>& reads = _functionConstantReads[_helper ? _helper : _entryPoint];
	reads.insert(derived.reads.begin(), derived.reads.end());
	collectDefinitionChecks(*derived.declaration->initializer, _functionConstantDefinedAliases,
		_derivedFunctionConstants, _functionConstantDefinedReads[_helper ? _helper : _entryPoint]);
	if (derived.computed) {
		if (const auto known = _prologue.values.find(name); known != _prologue.values.end()) {
			return known->second;
		}
		if (derived.emitting) {
			throw CompileError("the constant \"" + name + "\" is initialised from itself");
		}
		struct Emitting {
			bool& flag;
			~Emitting() { flag = false; }
		} emitting { derived.emitting };
		derived.emitting = true;
		// What it reads of the others goes into the prologue first, so reading them below emits nothing.
		std::set<std::string> read;
		collectIdentifiers(*derived.declaration->initializer, read);
		for (const std::string& other: read) {
			const auto found = _derivedFunctionConstants.find(other);
			if (found != _derivedFunctionConstants.end() && found->second.computed) {
				derivedFunctionConstantValue(other);
			}
		}
		if (_prologue.first == InvalidId) {
			_prologue.first = _prologue.last = _builder.nextId();
		}
		const size_t mark = _builder.functionsMark();
		const Id block = std::exchange(_currentBlock, _prologue.last);
		const bool terminated = std::exchange(_terminated, false);
		const bool computing = std::exchange(_computingConstant, true);
		const Id value = computeDerivedConstant(*derived.declaration);
		std::vector<spirv::Instruction> code = _builder.takeFunctionsFrom(mark);
		_prologue.code.insert(_prologue.code.end(), std::make_move_iterator(code.begin()),
			std::make_move_iterator(code.end()));
		_prologue.last = std::exchange(_currentBlock, block);
		_terminated = terminated;
		_computingConstant = computing;
		_prologue.values[name] = value;
		return value;
	}
	if (derived.value == InvalidId) {
		if (derived.emitting) {
			throw CompileError("the constant \"" + name + "\" is initialised from itself");
		}
		derived.emitting = true;
		const Type& type = derived.declaration->type;
		requireEnumValue("", *derived.declaration->initializer, "the constant \"" + name + "\"");
		const Id value = emitSpecConstantExpression(*derived.declaration->initializer, name);
		derived.value = specConstantConvert(value, _types.scalar(type.scalar));
		derived.emitting = false;
	}
	return derived.value;
}

// A bool or a 32-bit integer specialization constant as another of those types, as an implicit conversion
// does: a bool from the comparison with zero, an integer from a bool as 1 or 0, an int to a uint and back
// keeping the bits (an OpIAdd with zero, as OpBitcast is not one of the operations a shader may use).
Id Emitter::specConstantConvert(Id value, Id type) {
	const Id from = _builder.typeOf(value);
	if (from == type) {
		return value;
	}
	const auto operation = [&](Id resultType, uint16_t op, std::vector<uint32_t> operands) {
		operands.insert(operands.begin(), static_cast<uint32_t>(op));
		return _builder.emitDeclTyped(spirv::OpSpecConstantOp, resultType, operands);
	};
	if (type == _boolType) {
		return operation(_boolType, spirv::OpINotEqual, { value, _types.zero(from) });
	}
	if (from == _boolType) {
		return operation(type, spirv::OpSelect, { value, _types.one(type), _types.zero(type) });
	}
	return operation(type, spirv::OpIAdd, { value, _types.zero(type) });
}

// The initialiser of a derived function constant as specialization constant operations. A name in it is a
// function constant, another derived one, or a constant of the source (an enumerator is a literal by now).
Id Emitter::emitSpecConstantExpression(const Expression& expression, const std::string& constant) {
	const auto refuse = [&]() -> Id {
		throw CompileError("the initialiser of \"" + constant + "\" reads a function constant, and mslc lowers "
			"such an initialiser only with literals, constants and the integer and logical operators");
	};
	const auto operation = [&](Id resultType, uint16_t op, std::vector<uint32_t> operands) {
		operands.insert(operands.begin(), static_cast<uint32_t>(op));
		return _builder.emitDeclTyped(spirv::OpSpecConstantOp, resultType, operands);
	};
	const auto checked = [&](Id value) {
		const Id type = _builder.typeOf(value);
		if (type != _boolType && type != _intType && type != _uintType) {
			refuse();
		}
		return value;
	};
	switch (expression.kind) {
		case ExpressionKind::IntLiteral:
		case ExpressionKind::BoolLiteral:
			return checked(emitExpression(expression));
		case ExpressionKind::Identifier: {
			// The initialiser is file-scope code: a local or parameter of the function that first reads the
			// constant, however it is named, is not in its scope.
			if (_functionConstants.count(expression.name)) {
				return checked(functionConstantValue(expression.name, false));
			}
			const auto alias = _functionConstantDefinedAliases.find(expression.name);
			if (alias != _functionConstantDefinedAliases.end()) {
				return checked(functionConstantValue(alias->second, true));
			}
			if (const auto other = _derivedFunctionConstants.find(expression.name);
				other != _derivedFunctionConstants.end()) {
				return other->second.computed ? refuse() : checked(derivedFunctionConstantValue(expression.name));
			}
			const auto found = _constants.find(expression.name);
			if (found != _constants.end()) {
				return checked(found->second.id);
			}
			return refuse();
		}
		case ExpressionKind::Call:
			if (expression.left && expression.left->kind == ExpressionKind::Identifier
				&& builtinCalleeName(expression.left->name) == "__metal_is_function_constant_defined") {
				return checked(emitIsFunctionConstantDefined(expression));
			}
			return refuse();
		case ExpressionKind::Construct: {
			const ScalarKind target = expression.constructType ? expression.constructType->scalar : ScalarKind::Void;
			if (expression.arguments.size() != 1 || expression.constructType->vectorWidth > 1
				|| (target != ScalarKind::Bool && target != ScalarKind::Int && target != ScalarKind::UInt)) {
				return refuse();
			}
			return specConstantConvert(emitSpecConstantExpression(*expression.arguments[0], constant),
				_types.scalar(target));
		}
		case ExpressionKind::Unary: {
			if (const std::string scoped = scopedEnumOf(*expression.left); !scoped.empty()) {
				throw CompileError("unary operator does not accept a value of scoped enum " + scoped + withoutCast(scoped));
			}
			const Id operand = emitSpecConstantExpression(*expression.left, constant);
			switch (expression.unaryOperator) {
				case UnaryOperator::Plus:
					return specConstantConvert(operand, _builder.typeOf(operand) == _boolType ? _intType
						: _builder.typeOf(operand));
				case UnaryOperator::Not:
					return operation(_boolType, spirv::OpLogicalNot, { specConstantConvert(operand, _boolType) });
				case UnaryOperator::Negate:
				case UnaryOperator::BitNot: {
					const Id type = _builder.typeOf(operand) == _boolType ? _intType : _builder.typeOf(operand);
					return operation(type, expression.unaryOperator == UnaryOperator::Negate ? spirv::OpSNegate
						: spirv::OpNot, { specConstantConvert(operand, type) });
				}
				default:
					return refuse();
			}
		}
		case ExpressionKind::Conditional: {
			if (expression.arguments.size() != 2) {
				return refuse();
			}
			checkConditionalOperands(*expression.left, *expression.arguments[0], *expression.arguments[1]);
			const Id condition = specConstantConvert(emitSpecConstantExpression(*expression.left, constant), _boolType);
			Id yes = emitSpecConstantExpression(*expression.arguments[0], constant);
			Id no = emitSpecConstantExpression(*expression.arguments[1], constant);
			if (_builder.typeOf(yes) != _builder.typeOf(no)) {
				// The usual arithmetic conversions: a bool is promoted, and an int beside a uint becomes one.
				const Id type = _builder.typeOf(yes) == _uintType || _builder.typeOf(no) == _uintType
					? _uintType : _intType;
				yes = specConstantConvert(yes, type);
				no = specConstantConvert(no, type);
			}
			return operation(_builder.typeOf(yes), spirv::OpSelect, { condition, yes, no });
		}
		case ExpressionKind::Binary: {
			checkBinaryComponentOperands(expression.binaryOperator, *expression.left, *expression.right);
			const Id left = emitSpecConstantExpression(*expression.left, constant);
			const Id right = emitSpecConstantExpression(*expression.right, constant);
			const BinaryOperator op = expression.binaryOperator;
			if (op == BinaryOperator::LogicalAnd || op == BinaryOperator::LogicalOr) {
				return operation(_boolType, op == BinaryOperator::LogicalAnd ? spirv::OpLogicalAnd
					: spirv::OpLogicalOr, { specConstantConvert(left, _boolType), specConstantConvert(right, _boolType) });
			}
			const bool comparison = op == BinaryOperator::Equal || op == BinaryOperator::NotEqual
				|| op == BinaryOperator::Less || op == BinaryOperator::LessEqual || op == BinaryOperator::Greater
				|| op == BinaryOperator::GreaterEqual;
			if (comparison && _builder.typeOf(left) == _boolType && _builder.typeOf(right) == _boolType
				&& (op == BinaryOperator::Equal || op == BinaryOperator::NotEqual)) {
				return operation(_boolType, op == BinaryOperator::Equal ? spirv::OpLogicalEqual
					: spirv::OpLogicalNotEqual, { left, right });
			}
			// The usual arithmetic conversions: bools are promoted to int, and an int beside a uint becomes one.
			// A shift is the exception: it has the type of its promoted left operand alone.
			const bool shift = op == BinaryOperator::ShiftLeft || op == BinaryOperator::ShiftRight;
			const Id type = shift ? (_builder.typeOf(left) == _uintType ? _uintType : _intType)
				: _builder.typeOf(left) == _uintType || _builder.typeOf(right) == _uintType ? _uintType : _intType;
			const Id a = specConstantConvert(left, type);
			const Id b = specConstantConvert(right, type);
			const bool isSigned = type == _intType;
			if (comparison) {
				return operation(_boolType, comparisonOpcode(op, false, isSigned), { a, b });
			}
			return operation(type, arithmeticOpcode(op, false, isSigned), { a, b });
		}
		default:
			return refuse();
	}
}
// The entry point and every function its emitted code reaches through calls.
std::set<const FunctionDecl*> Emitter::reachedFunctions() {
	std::set<const FunctionDecl*> reached { _entryPoint };
	std::vector<const FunctionDecl*> pending { _entryPoint };
	while (!pending.empty()) {
		const FunctionDecl* function = pending.back();
		pending.pop_back();
		for (const FunctionDecl* callee: _functionCallees[function]) {
			if (reached.insert(callee).second) {
				pending.push_back(callee);
			}
		}
	}
	return reached;
}

// The reflection of the function constants the entry point reads, itself or in a function it reaches, by index.
std::string Emitter::functionConstantsJson(const std::set<const FunctionDecl*>& reached) {
	std::map<uint32_t, std::string> byIndex;
	for (const FunctionDecl* function: reached) {
		for (const std::string& name: _functionConstantReads[function]) {
			byIndex[*_functionConstants.at(name).declaration->functionConstantIndex] = name;
		}
	}
	std::string json;
	for (const auto& [index, name]: byIndex) {
		const Type& type = _functionConstants.at(name).declaration->type;
		std::string typeText = scalarKindName(type.scalar);
		uint32_t specId = kFunctionConstantSpecializationID + index;
		std::string components;
		// A vector has a SpecId per component, and its type, "float4", is not one a scalar-only host takes.
		if (type.vectorWidth > 1) {
			typeText += std::to_string(type.vectorWidth);
			specId = kFunctionConstantVectorSpecializationID + index * 4;
			for (uint32_t i = 0; i < type.vectorWidth; ++i) {
				components += (i ? ", " : ", \"component_spec_ids\": [") + std::to_string(specId + i);
			}
			components += "]";
		}
		const VariableDeclaration& declaration = *_functionConstants.at(name).declaration;
		const std::string& reflectedName = declaration.reflectionName.empty() ? name : declaration.reflectionName;
		json += std::string(json.empty() ? "" : ",") + "\n\t\t\t\t{ \"name\": \"" + reflectedName + "\", \"type\": \""
			+ typeText + "\", \"index\": " + std::to_string(index)
			+ ", \"spec_id\": " + std::to_string(specId) + components
			+ ", \"defined_spec_id\": " + std::to_string(kFunctionConstantDefinedSpecializationID + index)
			+ " }";
	}
	return json;
}

std::string Emitter::optionalFunctionConstantIndicesJson(const std::set<const FunctionDecl*>& reached) {
	if (_functionConstantDefinedReads.empty()) return {};
	std::map<uint32_t, std::string> byIndex;
	std::set<std::string> optional;
	for (const FunctionDecl* function: reached) {
		for (const std::string& name: _functionConstantReads[function]) {
			byIndex[*_functionConstants.at(name).declaration->functionConstantIndex] = name;
		}
		if (const auto found = _functionConstantDefinedReads.find(function); found != _functionConstantDefinedReads.end()) {
			optional.insert(found->second.begin(), found->second.end());
		}
	}
	std::string json;
	for (const auto& [index, name]: byIndex) {
		if (optional.count(name)) json += (json.empty() ? "" : ", ") + std::to_string(index);
	}
	return json;
}

// The module's own declarations, in source order. A constant is declared
// before the entry point that reads it, which is what lets the folder resolve
// one constant's initialiser against the ones above it.
void Emitter::declareGlobals() {
	for (size_t position = 0; position < _unit.globals.size(); ++position) {
		const VariableDeclaration& global = _unit.globals[position];
		if (global.sampler) {
			_fileScopeSamplers[global.name] = &global;
			continue;
		}
		_builder.setSection(spirv::Section::TypesGlobals);
		if (global.functionConstantIndex) {
			declareFunctionConstant(global);
			continue;
		}
		if (global.initializer && !_functionConstants.empty()) {
			std::set<std::string> read;
			collectIdentifiers(*global.initializer, read);
			const auto constant = std::find_if(read.begin(), read.end(), [&](const std::string& name) {
					return functionConstantNamed(name) != nullptr || _derivedFunctionConstants.count(name);
				});
			if (constant != read.end()) {
				// A float, half or vector holding is_function_constant_defined(...) converts the bool: a computed one.
				const bool computed = global.type.vectorWidth > 1 || global.type.scalar == ScalarKind::Float
					|| global.type.scalar == ScalarKind::Half;
				if (isFunctionConstantDefinedAlias(global) && !computed) {
					declareFunctionConstantAlias(global);
				} else {
					declareDerivedFunctionConstant(global);
				}
				continue;
			}
		}
		if (global.type.arrayLength) {
			// A static member is named by its struct wherever that is, so no function is above it.
			declareFileScopeArray(global, global.isStaticMember ? 0 : position + 1);
			continue;
		}
		declareGlobalConstant(global);
	}
	requireScalarGates();
}

} // namespace mslc
