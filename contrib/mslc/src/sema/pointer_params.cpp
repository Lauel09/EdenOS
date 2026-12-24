#include "sema/emitter.h"

namespace mslc {

namespace {

bool stores(const Expression& expression, const std::string& name) {
	// The operand of sizeof is not evaluated, so what it steps stays as it was.
	if (expression.kind == ExpressionKind::Sizeof) return false;
	const bool step = expression.kind == ExpressionKind::Unary && isStep(expression.unaryOperator);
	if ((expression.kind == ExpressionKind::Assign || step) && expression.left
		&& expression.left->kind == ExpressionKind::Identifier && !expression.left->fileScope
		&& expression.left->name == name) {
		return true;
	}
	if ((expression.left && stores(*expression.left, name)) || (expression.right && stores(*expression.right, name))) {
		return true;
	}
	for (const ExpressionPtr& argument: expression.arguments) {
		if (stores(*argument, name)) return true;
	}
	for (const InitializerElement& element: expression.elements) {
		if (stores(*element.value, name)) return true;
	}
	return false;
}

bool reassigns(const Statement& statement, const std::string& name);

bool declares(const std::optional<VariableDeclaration>& declaration, const std::string& name) {
	return declaration && declaration->name == name;
}

// The statements of one block, up to a local of the same name, which hides the parameter from there on.
bool reassigns(const std::vector<StatementPtr>& block, const std::string& name) {
	for (const StatementPtr& child: block) {
		if (reassigns(*child, name)) return true;
		if (declares(child->declaration, name)) break;
	}
	return false;
}

// Whether the statement assigns to or steps the name itself. p[i] = v stores through p and does not count.
bool reassigns(const Statement& statement, const std::string& name) {
	const auto written = [&](const std::optional<VariableDeclaration>& declaration) {
		return declaration && declaration->initializer && stores(*declaration->initializer, name);
	};
	if (written(statement.declaration) || written(statement.forInitializer)) return true;
	if (declares(statement.forInitializer, name)) return false;
	for (const Expression* expression: { statement.expression.get(), statement.forCondition.get(),
		statement.forIncrement.get(), statement.whileCondition.get() }) {
		if (expression && stores(*expression, name)) return true;
	}
	if (reassigns(statement.children, name) || reassigns(statement.switchPreamble, name)) return true;
	for (const Statement* nested: { statement.thenBranch.get(), statement.elseBranch.get(),
		statement.forBody.get(), statement.whileBody.get() }) {
		if (nested && reassigns(*nested, name)) return true;
	}
	for (const SwitchCase& kase: statement.switchCases) {
		if (reassigns(kase.body, name)) return true;
	}
	return false;
}

} // namespace

// A pointer parameter is a variable of the function that the body may assign and step. A parameter is bound
// as the value it was passed, so one the body writes is turned into a pointer local holding that value.
void Emitter::makeReassignedPointersVariables(const std::vector<Parameter>& parameters, const Statement& body) {
	for (const Parameter& parameter: parameters) {
		if (!parameter.type.isPointer || parameter.type.resource != ResourceKind::None
			|| parameter.type.arrayLength || parameter.atomicReference || parameter.name.empty()
			|| !reassigns(body, parameter.name)) {
			continue;
		}
		const auto found = _bindings.find(parameter.name);
		if (found == _bindings.end()) continue;
		const Binding binding = found->second;
		if (parameter.type.addressSpace == AddressSpace::Device
			|| parameter.type.addressSpace == AddressSpace::Constant) {
			// A helper's parameter given a file-scope constant array is a pointer local already.
			if (binding.pointerVariable || !binding.pointerBase.empty()) continue;
			if (!isPointerBaseArray(binding)) {
				VariableDeclaration local;
				local.type = parameter.type;
				local.name = parameter.name;
				local.initializer = std::make_unique<Expression>();
				local.initializer->kind = ExpressionKind::Identifier;
				local.initializer->name = parameter.name;
				declarePointerLocal(local, parameter.type);
				continue;
			}
		}
		// A thread or threadgroup pointer bound as the whole array: a pointer local at its first element.
		if (!isPointerBaseArray(binding)) continue;
		const std::string base = "<pointee of " + parameter.name + ">";
		_bindings[base] = binding;
		Type element = binding.pointeeMsl;
		element.dropOuterDimension();
		bindPointer(parameter.name, base, element, _builder.emitDeclTyped(spirv::OpConstant, _types.scalar(ScalarKind::Int), { 0 }), binding.readOnly || parameter.type.isConst,
			parameter.type.isPointerConst);
		_bindings[parameter.name].pointerParameter = binding.pointerParameter;
	}
}

// Whether a pointer is into a file-scope constant array, which lives in Private storage and has no address,
// so it is followed as an array and an offset and not as a buffer pointer.
bool Emitter::pointsIntoConstantArray(const Expression* expression) {
	const auto value = expression ? arrayPointerValue(*expression, true) : std::nullopt;
	return value && _bindings.at(value->base).storageClass == spirv::StorageClass::Private;
}

// p - q between two pointers to one type: the distance in elements, a ptrdiff_t.
std::optional<Id> Emitter::emitPointerDifference(const Expression& expression) {
	if (expression.binaryOperator != BinaryOperator::Subtract) {
		return std::nullopt;
	}
	if (const Expression* difference = arrayPointerDifference(expression)) {
		return emitExpression(*difference);
	}
	const Expression& left = decayed(*expression.left);
	const Expression& right = decayed(*expression.right);
	if (!pointerForm(left) || !pointerForm(right)) {
		return std::nullopt;
	}
	const Binding& first = *pointerRoot(left);
	const Binding& second = *pointerRoot(right);
	if (first.pointeeMsl.addressSpace != second.pointeeMsl.addressSpace) {
		throw CompileError("the two sides of a pointer difference are in the "
			+ std::string(addressSpaceName(first.pointeeMsl.addressSpace)) + " and "
			+ addressSpaceName(second.pointeeMsl.addressSpace) + " address spaces");
	}
	if (first.pointeeType != second.pointeeType || first.pointeeMsl.isPacked != second.pointeeMsl.isPacked
		|| first.pointeeMsl.enumName != second.pointeeMsl.enumName) {
		throw CompileError("'" + typeName(first.pointeeMsl) + " *' and '" + typeName(second.pointeeMsl)
			+ " *' are not pointers to compatible types");
	}
	const Id from = pointerAddress(left, first, "an operand of a pointer difference");
	const Id to = pointerAddress(right, second, "an operand of a pointer difference");
	const Id u64 = _types.scalar(ScalarKind::ULong);
	const Id i64 = _types.scalar(ScalarKind::Long);
	const Id bytes = _builder.emitTyped(spirv::OpBitcast, i64,
		{ _builder.emitTyped(spirv::OpISub, u64, { from, to }) });
	const uint32_t stride = _types.blockStride(first.pointeeType, first.pointeeMsl.isPacked);
	const Id step = _builder.emitTyped(spirv::OpBitcast, i64, { constantU64(stride) });
	return _builder.emitTyped(spirv::OpSDiv, i64, { bytes, step });
}

} // namespace mslc
