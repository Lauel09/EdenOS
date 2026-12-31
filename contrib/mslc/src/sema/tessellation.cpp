// Copyright (C) 2026 Lubos Dolezel
#include "sema/emitter.h"

namespace mslc {

std::vector<StageVariable> Emitter::declarePatchInputs(const StructDecl& decl) {
	std::vector<StageVariable> variables;
	bool foundControlPoints = false;
	uint32_t highestLocation = _nextPatchBuiltinLocation;

	for (const StructField& field: decl.fields) {
		const std::string what = "field \"" + field.name + "\" of \"" + decl.name + "\"";
		if (field.type.isPatchControlPoint) {
			if (foundControlPoints) {
				throw CompileError("a [[stage_in]] patch struct has more than one patch_control_point<T> field");
			}
			if (!_entryPoint->patchControlPoints) {
				throw CompileError("patch_control_point<T> needs a control-point count in [[patch(..., N)]]");
			}
			const StructDecl* point = _unit.findStruct(field.type.namedType);
			if (!point || point->fields.empty()) {
				throw CompileError(what + " has no declared control-point fields");
			}
			if (!point->fields.front().attributes.attributeIndex) {
				throw CompileError("the first control-point field has no [[attribute(n)]]");
			}
			const uint32_t location = *point->fields.front().attributes.attributeIndex;
			for (size_t i = 0; i < point->fields.size(); ++i) {
				const StructField& member = point->fields[i];
				if (!member.attributes.attributeIndex || *member.attributes.attributeIndex != location + i
					|| member.type.isPointer || member.type.arrayLength || !member.type.namedType.empty()
					|| member.type.isMatrix() || member.type.scalar == ScalarKind::Half
					|| scalarBitWidth(member.type.scalar) != 32) {
					throw CompileError("control-point fields must be 32-bit scalars or vectors with consecutive [[attribute(n)]] indices");
				}
				addReflectionEntry("{ \"kind\": \"PatchControlPointInput\", \"metal_index\": "
					+ std::to_string(*member.attributes.attributeIndex) + ", \"location\": "
					+ std::to_string(*member.attributes.attributeIndex) + ", \"name\": \""
					+ member.name + "\" }");
			}
			StageVariable variable;
			variable.valueType = declaredTypeOf(field.type);
			variable.interfaceType = variable.valueType;
			variable.variable = _builder.emitDeclTyped(spirv::OpVariable,
				_types.pointer(spirv::StorageClass::Input, variable.interfaceType),
				{ static_cast<uint32_t>(spirv::StorageClass::Input) });
			_interface.push_back(variable.variable);
			_builder.emit(spirv::OpDecorate, { variable.variable,
				static_cast<uint32_t>(spirv::Decoration::Location), location });
			variables.push_back(variable);
			highestLocation = std::max<uint32_t>(highestLocation, location + point->fields.size());
			foundControlPoints = true;
			continue;
		}
		if (!field.attributes.attributeIndex) {
			throw CompileError(what + " has no [[attribute(n)]]");
		}
		const uint32_t location = *field.attributes.attributeIndex;

		StageVariable variable = declareStageVariable(field.type, spirv::StorageClass::Input, what);
		_builder.emit(spirv::OpDecorate, { variable.variable,
			static_cast<uint32_t>(spirv::Decoration::Patch) });
		_builder.emit(spirv::OpDecorate, { variable.variable,
			static_cast<uint32_t>(spirv::Decoration::Location), location });
		addReflectionEntry("{ \"kind\": \"PatchInput\", \"metal_index\": "
			+ std::to_string(location) + ", \"location\": " + std::to_string(location)
			+ ", \"name\": \"" + field.name + "\" }");
		variables.push_back(variable);
		highestLocation = std::max(highestLocation, location + 1);
	}

	_nextPatchBuiltinLocation = highestLocation;
	return variables;
}

StageVariable Emitter::declarePatchBuiltin(const Parameter& parameter, spirv::BuiltInValue builtin,
	Id interfaceType, const char* reflectedName, bool patchValue) {
	StageVariable input;
	input.valueType = declaredTypeOf(parameter.type);
	input.interfaceType = interfaceType;
	input.variable = _builder.emitDeclTyped(spirv::OpVariable,
		_types.pointer(spirv::StorageClass::Input, interfaceType),
		{ static_cast<uint32_t>(spirv::StorageClass::Input) });
	_interface.push_back(input.variable);
	if (patchValue) {
		const uint32_t location = _nextPatchBuiltinLocation++;
		_builder.emit(spirv::OpDecorate, { input.variable,
			static_cast<uint32_t>(spirv::Decoration::Patch) });
		_builder.emit(spirv::OpDecorate, { input.variable,
			static_cast<uint32_t>(spirv::Decoration::Location), location });
		addReflectionEntry("{ \"kind\": \"PatchBuiltin\", \"builtin\": \""
			+ std::string(reflectedName) + "\", \"location\": " + std::to_string(location)
			+ ", \"param_index\": " + std::to_string(&parameter - _entryPoint->parameters.data())
			+ ", \"name\": \"" + parameter.name + "\" }");
	} else {
		_builder.emit(spirv::OpDecorate, { input.variable,
			static_cast<uint32_t>(spirv::Decoration::BuiltIn), static_cast<uint32_t>(builtin) });
	}
	return input;
}

} // namespace mslc
