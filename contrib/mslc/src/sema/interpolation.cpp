#include "sema/emitter.h"

namespace mslc {

// Pull-model interpolation (MSL 6.12). An interpolant value is a struct of one uint, the input's place among the
// stage inputs, so it is copied, passed and returned like any struct.

const StructDecl* Emitter::interpolantReceiver(const Expression& call) {
	if (!call.left || call.left->kind != ExpressionKind::Member || call.left->isArrow) {
		return nullptr;
	}
	const std::string& method = call.left->memberName;
	if (method != "interpolate_at_center" && method != "interpolate_at_centroid"
		&& method != "interpolate_at_sample" && method != "interpolate_at_offset") {
		return nullptr;
	}
	const StructDecl* owner = structOf(*call.left->left);
	return owner && owner->interpolant ? owner : nullptr;
}

Id Emitter::emitInterpolation(const Expression& call, const StructDecl& interpolant) {
	constexpr uint32_t kInterpolateAtCentroid = 76;
	constexpr uint32_t kInterpolateAtSample = 77;
	constexpr uint32_t kInterpolateAtOffset = 78;

	const std::string& method = call.left->memberName;
	if (_entryPoint->stage != Stage::Fragment) {
		throw StageError(method + " is only valid in a fragment function");
	}
	const bool takesArgument = method == "interpolate_at_sample" || method == "interpolate_at_offset";
	if (call.arguments.size() != (takesArgument ? 1u : 0u)) {
		throw CompileError(method + (takesArgument ? " takes one argument" : " takes no argument"));
	}

	const Id handle = emitExpression(*call.left->left);
	const Id offsetType = _types.vector(ScalarKind::Float, 2);
	uint32_t instruction = kInterpolateAtCentroid;
	Id operand = InvalidId;
	if (method == "interpolate_at_sample") {
		instruction = kInterpolateAtSample;
		operand = convertImplicit(emitExpression(*call.arguments[0]), _types.scalar(ScalarKind::UInt));
	} else if (method == "interpolate_at_offset") {
		// Metal measures from the pixel's top-left corner and Vulkan from its centre, both with y downwards.
		instruction = kInterpolateAtOffset;
		const Id corner = convertImplicit(emitExpression(*call.arguments[0]), offsetType);
		operand = _builder.emitTyped(spirv::OpFSub, offsetType, { corner, packFloatConstant(offsetType, 0.5f) });
	} else if (method == "interpolate_at_center") {
		// Offset zero rather than a load of the input: it stays at the centre when the fragment runs per sample.
		instruction = kInterpolateAtOffset;
		operand = _types.zero(offsetType);
	}

	_types.requireCapability(spirv::Capability::InterpolationFunction);

	// Every input of this type is interpolated and the handle picks one: which it is may be known only at run time.
	const Id handleType = _types.valueStruct(interpolant.name);
	Id index = InvalidId;
	Id result = InvalidId;
	Id interfaceType = InvalidId;
	Id valueType = InvalidId;
	for (size_t k = 0; k < _stageInputs.size(); ++k) {
		const StageVariable& input = _stageInputs[k];
		if (input.interpolantType != handleType) {
			continue;
		}
		std::vector<Id> operands { input.variable };
		if (operand != InvalidId) {
			operands.push_back(operand);
		}
		const Id value = glslInstruction(instruction, input.interfaceType, operands);
		if (result == InvalidId) {
			result = value;
			interfaceType = input.interfaceType;
			valueType = input.valueType;
			continue;
		}
		if (index == InvalidId) {
			index = _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { handle, 0 });
		}
		const Id chosen = _builder.emitTyped(spirv::OpIEqual, _boolType,
			{ index, constantU32(static_cast<uint32_t>(k)) });
		result = _builder.emitTyped(spirv::OpSelect, interfaceType, { chosen, value, result });
	}
	if (result == InvalidId) {
		throw CompileError(method + " is called on a " + interpolant.name + ", and \"" + _entryPoint->name
			+ "\" has no [[stage_in]] input of that type");
	}
	return convert(result, interfaceType, valueType);
}

} // namespace mslc
