// Copyright (C) 2026 Lubos Dolezel
#include "sema/emitter.h"

#include "layout.h"
#include "translation_budget.h"

#include <functional>
#include <limits>
#include <set>

namespace mslc {

void Emitter::addArgumentTypeReflection(const char* kind, size_t index, const char* access, const std::string& type) {
	if (!_argumentTypeReflection.empty()) {
		_argumentTypeReflection += ",";
	}
	_argumentTypeReflection += std::string("\n\t\t\t\t{ \"kind\": \"ArgumentType\", \"argument_kind\": \"") + kind
		+ "\", \"param_index\": " + std::to_string(index);
	if (access) {
		_argumentTypeReflection += std::string(", \"access\": \"") + access + "\"";
	}
	_argumentTypeReflection += ", \"buffer_type\": " + type + " }";
}

namespace {

std::string quoted(const std::string& text) {
	std::string result = "\"";
	for (char c: text) {
		if (c == '\"' || c == '\\') result += '\\';
		result += c;
	}
	return result + "\"";
}

const char* reflectionKind(const Type& type) {
	if (type.arrayLength) return "Array";
	if (type.isPointer) return "Pointer";
	if (type.resource == ResourceKind::Sampler) return "Sampler";
	if (type.resource != ResourceKind::None) return "Texture";
	if (!type.namedType.empty()) return "Struct";
	return "Value";
}

uint64_t argumentSlots(const Type& type, const TranslationUnit& unit, unsigned depth = 0) {
	TranslationBudget::Nesting nesting("argument buffer reflection slots");
	if (depth > 16) throw CompileError("argument buffer reflection nests structs more than 16 deep");
	if (type.arrayLength) {
		Type element = type;
		element.dropOuterDimension();
		const uint64_t stride = argumentSlots(element, unit, depth);
		if (*type.arrayLength && stride > std::numeric_limits<uint64_t>::max() / *type.arrayLength) {
			throw CompileError("argument buffer array exceeds the index range");
		}
		return *type.arrayLength * stride;
	}
	if (!type.isPointer && type.resource == ResourceKind::None && !type.namedType.empty()) {
		const StructDecl* decl = unit.findStruct(type.namedType);
		if (!decl) throw CompileError("cannot reflect the undeclared type \"" + type.namedType + "\"");
		int64_t lastId = -1;
		for (const StructField& field: decl->fields) {
			const uint64_t id = field.attributes.id ? *field.attributes.id
				: static_cast<uint64_t>(lastId + 1);
			lastId = static_cast<int64_t>(id + argumentSlots(field.type, unit, depth + 1) - 1);
		}
		return static_cast<uint64_t>(lastId + 1);
	}
	return 1;
}

}

std::string Emitter::reflectionTypeJson(const Type& type) {
	std::set<std::string> activeStructs;
	std::function<std::string(const Type&)> emit = [&](const Type& current) {
		TranslationBudget::Nesting nesting("argument type reflection");
		if (!current.isPointer && !current.arrayLength && current.resource == ResourceKind::None
			&& !current.namedType.empty() && !_unit.findStruct(current.namedType)) {
			std::string name = current.namedType;
			const size_t separator = name.rfind("::");
			if (separator != std::string::npos) name.erase(0, separator + 2);
			return "{ \"kind\": \"Struct\", \"type\": " + quoted(name)
				+ ", \"size\": 0, \"alignment\": 0, \"members\": [] }";
		}
		const uint64_t size = sizeofType(current, _unit);
		const uint64_t alignment = alignofType(current, _unit);
		std::string reflectedName = typeName(current);
		if (!current.namedType.empty() && !current.isPointer && !current.arrayLength) {
			const size_t separator = reflectedName.rfind("::");
			if (separator != std::string::npos) reflectedName.erase(0, separator + 2);
		}
		std::string result = "{ \"kind\": \"" + std::string(reflectionKind(current)) + "\", \"type\": "
			+ quoted(reflectedName) + ", \"size\": " + std::to_string(size)
			+ ", \"alignment\": " + std::to_string(alignment);

		if (current.arrayLength) {
			Type element = current;
			element.dropOuterDimension();
			result += ", \"array_length\": " + std::to_string(*current.arrayLength)
				+ ", \"stride\": " + std::to_string(arrayStrides(current, &_unit).front())
				+ ", \"element\": " + emit(element);
		} else if (current.isPointer) {
			Type element = current;
			element.isPointer = false;
			if (_options.argumentBuffersTier2 && argumentBufferStructOf(element)) {
				result += ", \"argument_buffer\": true";
			}
			result += ", \"access\": \""
				+ std::string(current.isConst || current.addressSpace == AddressSpace::Constant ? "Read" : "ReadWrite")
				+ "\", \"element\": " + emit(element);
		} else if (!current.namedType.empty() && current.resource == ResourceKind::None) {
			const StructDecl* decl = _unit.findStruct(current.namedType);
			if (!decl) throw CompileError("cannot reflect the undeclared type \"" + current.namedType + "\"");
			const bool recursive = !activeStructs.insert(current.namedType).second;
			result += ", \"members\": [";
			if (!recursive) {
				const FieldPlacement placement = placeFields(*decl, [&](const StructField& field) {
					const VectorLayout layout = memberLayout(field.type, &_unit);
					return FieldExtent { layout.size, layout.alignment };
				});
				for (size_t i = 0; i < decl->fields.size(); ++i) {
					const StructField& field = decl->fields[i];
					result += std::string(i ? ", " : "") + "{ \"name\": " + quoted(field.name)
						+ ", \"offset\": " + std::to_string(placement.offsets[i]);
					if (field.attributes.id) result += ", \"argument_index\": " + std::to_string(*field.attributes.id);
					result += ", \"type_info\": " + emit(field.type) + " }";
				}
				activeStructs.erase(current.namedType);
			}
			result += "]";
		} else if (current.resource != ResourceKind::None) {
			const char* access = current.textureAccess == TextureAccess::Write ? "Write"
				: current.textureAccess == TextureAccess::ReadWrite ? "ReadWrite" : "Read";
			result += ", \"access\": \"" + std::string(access) + "\"";
		}
		TranslationBudget::currentBytes(result.size() + 2, "argument type reflection");
		return result + " }";
	};
	return emit(type);
}

std::string Emitter::reflectionArgumentBufferTypeJson(const Type& reflected) {
	std::function<std::string(const Type&, uint64_t)> emit = [&](const Type& type, uint64_t idBase) {
		TranslationBudget::Nesting nesting("argument buffer type reflection");
		const uint64_t size = sizeofType(type, _unit);
		const uint64_t alignment = alignofType(type, _unit);
		std::string result = "{ \"kind\": \"" + std::string(reflectionKind(type)) + "\", \"type\": "
			+ quoted(typeName(type)) + ", \"size\": " + std::to_string(size)
			+ ", \"alignment\": " + std::to_string(alignment);

		if (type.arrayLength) {
			Type element = type;
			element.dropOuterDimension();
			result += ", \"array_length\": " + std::to_string(*type.arrayLength)
				+ ", \"stride\": " + std::to_string(arrayStrides(type, &_unit).front())
				+ ", \"argument_index_stride\": " + std::to_string(argumentSlots(element, _unit))
				+ ", \"element\": " + emit(element, idBase);
		} else if (type.isPointer) {
			Type element = type;
			element.isPointer = false;
			if (_options.argumentBuffersTier2 && argumentBufferStructOf(element)) {
				result += ", \"argument_buffer\": true";
			}
			result += ", \"access\": \""
				+ std::string(type.isConst || type.addressSpace == AddressSpace::Constant ? "Read" : "ReadWrite")
				+ "\", \"element\": " + reflectionTypeJson(element);
		} else if (!type.namedType.empty() && type.resource == ResourceKind::None) {
			const StructDecl* decl = _unit.findStruct(type.namedType);
			if (!decl) throw CompileError("cannot reflect the undeclared type \"" + type.namedType + "\"");
			const FieldPlacement placement = placeFields(*decl, [&](const StructField& field) {
				const VectorLayout layout = memberLayout(field.type, &_unit);
				return FieldExtent { layout.size, layout.alignment };
			});
			int64_t lastId = static_cast<int64_t>(idBase) - 1;
			result += ", \"members\": [";
			for (size_t i = 0; i < decl->fields.size(); ++i) {
				const StructField& field = decl->fields[i];
				const uint64_t id = field.attributes.id ? idBase + *field.attributes.id
					: static_cast<uint64_t>(lastId + 1);
				result += std::string(i ? ", " : "") + "{ \"name\": " + quoted(field.name)
					+ ", \"offset\": " + std::to_string(placement.offsets[i])
					+ ", \"argument_index\": " + std::to_string(id)
					+ ", \"type_info\": " + emit(field.type, id) + " }";
				lastId = static_cast<int64_t>(id + argumentSlots(field.type, _unit) - 1);
			}
			result += "]";
		} else if (type.resource != ResourceKind::None) {
			const char* access = type.textureAccess == TextureAccess::Write ? "Write"
				: type.textureAccess == TextureAccess::ReadWrite ? "ReadWrite" : "Read";
			result += ", \"access\": \"" + std::string(access) + "\"";
		}
		TranslationBudget::currentBytes(result.size() + 2, "argument buffer type reflection");
		return result + " }";
	};

	Type type = reflected;
	type.isPointer = false;
	type.isPointerConst = false;
	return emit(type, 0);
}

}
