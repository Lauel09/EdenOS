#include <algorithm>
#include <set>

#include "sema/emitter.h"

#include "layout.h"

namespace mslc {

namespace {

// "seen" walks each struct once, so one that contains itself ends here and is refused where it is laid out.
bool holdsUnseen(const TranslationUnit& unit, const StructDecl& decl, unsigned what, std::set<const StructDecl*>& seen) {
	return seen.insert(&decl).second && std::any_of(decl.fields.begin(), decl.fields.end(), [&](const StructField& field) {
		const Type& type = field.type;
		if (((what & kHoldsDescriptors) && type.resource != ResourceKind::None && !type.isPointer)
			|| ((what & kHoldsPointers) && type.resource == ResourceKind::None && type.isPointer)
			|| ((what & kHoldsIds) && field.attributes.id)) {
			return true;
		}
		const StructDecl* nested = type.isPointer || type.namedType.empty() ? nullptr : unit.findStruct(type.namedType);
		return nested && holdsUnseen(unit, *nested, what, seen);
	});
}

bool containsUnseen(const TranslationUnit& unit, const StructDecl& decl, const StructDecl& member,
	std::set<const StructDecl*>& seen) {
	return seen.insert(&decl).second && std::any_of(decl.fields.begin(), decl.fields.end(), [&](const StructField& field) {
		const StructDecl* nested = field.type.isPointer || field.type.namedType.empty()
			? nullptr : unit.findStruct(field.type.namedType);
		return nested && (nested == &member || containsUnseen(unit, *nested, member, seen));
	});
}

}

bool structHolds(const TranslationUnit& unit, const StructDecl& decl, unsigned what) {
	std::set<const StructDecl*> seen;
	return holdsUnseen(unit, decl, what, seen);
}

// An argument buffer is a struct with a texture or sampler member, at any depth, or one carrying [[id]] (the MSL
// specification, 2.13). A struct of thread pointers to textures and samplers is not one: it is a set of
// names (resource_structs.cpp).
bool isArgumentBufferStruct(const TranslationUnit& unit, const StructDecl& decl) {
	return structHolds(unit, decl, kHoldsDescriptors)
		|| std::any_of(decl.fields.begin(), decl.fields.end(),
			[](const StructField& field) { return field.attributes.id.has_value(); });
}

bool nestedInArgumentBuffer(const TranslationUnit& unit, const StructDecl& decl) {
	return std::any_of(unit.structs.begin(), unit.structs.end(), [&](const StructDecl& outer) {
		std::set<const StructDecl*> seen;
		return isArgumentBufferStruct(unit, outer) && containsUnseen(unit, outer, decl, seen);
	});
}

// The struct of a helper's "constant S&" parameter, or null for any other parameter.
const StructDecl* constantReferenceStruct(const TranslationUnit& unit, const Parameter& parameter) {
	const Type& type = parameter.type;
	if (!parameter.isReference || type.isPointer || type.arrayLength || type.namedType.empty()
		|| type.addressSpace != AddressSpace::Constant) {
		return nullptr;
	}
	return unit.findStruct(type.namedType);
}

// The same where the struct holds textures or samplers, or is nested in an argument buffer and holds pointers. Such a
// parameter is not a value: each call names a part of an argument buffer, and the helper is emitted once per set of
// descriptors it is given. A struct of plain data has a value, with [[id]] members too.
const StructDecl* argumentReferenceStruct(const TranslationUnit& unit, const Parameter& parameter) {
	const StructDecl* decl = constantReferenceStruct(unit, parameter);
	return decl && (structHolds(unit, *decl, kHoldsDescriptors)
		|| (structHolds(unit, *decl, kHoldsPointers) && nestedInArgumentBuffer(unit, *decl)))
		? decl : nullptr;
}

// "b.a.c[1]" for a chain of members and literal elements on a name, as an argument buffer's members are named,
// else empty.
std::string placePath(const Expression& expression) {
	if (expression.kind == ExpressionKind::Identifier) {
		return expression.fileScope ? std::string() : expression.name;
	}
	if (!expression.left) {
		return {};
	}
	const std::string base = placePath(*expression.left);
	if (base.empty()) {
		return base;
	}
	if (expression.kind == ExpressionKind::Member) {
		return base + "." + expression.memberName;
	}
	const std::optional<int64_t> index = expression.kind == ExpressionKind::Index && expression.arguments.size() == 1
		? literalIndex(*expression.arguments[0]) : std::nullopt;
	// *p and p[0] are the argument buffer the pointer p names.
	if (index == 0 && expression.left->kind == ExpressionKind::Identifier) {
		return base;
	}
	return index ? base + "[" + std::to_string(*index) + "]" : std::string();
}

// What a call passes for such a parameter: the descriptors of the struct's textures and samplers, and its address
// when the struct has anything else.
Emitter::ArgumentReference Emitter::argumentReference(const Expression& argument, const StructDecl& decl,
	const std::string& what, Id& address) {
	const std::string refusal = what + " has to name an argument buffer's " + decl.name + " (the buffer, a member "
		"nested in it, or a parameter or reference that names one)";
	const std::string path = placePath(argument);
	ArgumentBuffer leaves;
	int64_t lastId = -1;
	addArgumentMembers(leaves, decl, "", 0, 0, lastId, what, 0);
	ArgumentReference reference;
	for (const ArgumentMember& member: leaves.members) {
		if (member.type.resource == ResourceKind::None) {
			continue;
		}
		const auto found = _bindings.find(path + "." + member.path);
		if (!_options.argumentBuffersTier2 && (path.empty() || found == _bindings.end())) {
			throw CompileError(refusal);
		}
		if (found != _bindings.end()) {
			reference.descriptors.emplace_back(member.path, found->second);
		}
	}
	if (leaves.readsMemory) {
		address = emitPlaceAddress(argument);
		reference.pointerType = _builder.typeOf(address);
		reference.pointeeType = valueTypeAt(address);
		if (_types.storageClassOf(reference.pointerType) != spirv::StorageClass::PhysicalStorageBuffer) {
			throw CompileError(refusal);
		}
	}
	return reference;
}

// The names the helper's body reaches such a parameter by: each descriptor, and the parameter itself as a
// reference to the struct at the address passed.
void Emitter::bindArgumentReference(const Parameter& parameter, const ArgumentReference& reference, Id address) {
	for (const auto& [path, binding]: reference.descriptors) {
		_bindings[parameter.name + "." + path] = binding;
	}
	if (reference.pointerType == InvalidId) {
		return;
	}
	Binding binding;
	binding.id = address;
	binding.isPointer = true;
	binding.pointeeType = reference.pointeeType;
	binding.storageClass = spirv::StorageClass::PhysicalStorageBuffer;
	binding.pointeeMsl = parameter.type;
	binding.structType = _unit.findStruct(parameter.type.namedType);
	binding.readOnly = true;
	binding.isAddress = true;
	_bindings[parameter.name] = binding;
}

void requireNoResourceMembers(const StructDecl& decl) {
	for (const StructField& field: decl.fields) {
		if (field.type.resource != ResourceKind::None && !field.type.isPointer) {
			throw CompileError("the member \"" + field.name + "\" of \"" + decl.name + "\" is a "
				+ typeName(field.type) + ", which has no memory layout; a struct of textures and samplers is "
				"lowered only as an argument buffer parameter (constant or device S& s)");
		}
		if (field.attributes.bufferIndex || field.attributes.textureIndex || field.attributes.samplerIndex) {
			throw CompileError("the member \"" + field.name + "\" of \"" + decl.name + "\" has [[buffer]], [[texture]] "
				"or [[sampler]], which mslc lowers only in a struct passed to a function by value");
		}
	}
}

namespace {

// The ids a member of plain data takes (MSL 2.13): one, or those of its array elements and struct members one
// after another.
uint64_t idsTaken(const Type& type, const TranslationUnit& unit) {
	uint64_t count = 1;
	const StructDecl* nested = type.isPointer || type.namedType.empty() ? nullptr : unit.findStruct(type.namedType);
	if (nested) {
		count = 0;
		for (const StructField& field: nested->fields) {
			count += idsTaken(field.type, unit);
		}
		if (nested->fields.empty()) {
			throw CompileError("\"" + nested->name + "\" is an empty struct, which is not lowered as a member of an "
				"argument buffer");
		}
	}
	if (type.arrayLength) {
		count *= *type.arrayLength;
		for (const uint32_t inner: type.innerArrayLengths) {
			count *= inner;
		}
	}
	return count;
}

}

const StructDecl* Emitter::argumentBufferStructOf(const Type& type) const {
	if (type.namedType.empty()) {
		return nullptr;
	}
	const StructDecl* decl = _unit.findStruct(type.namedType);
	return decl && isArgumentBufferStruct(_unit, *decl) ? decl : nullptr;
}

// A parameter that is an argument buffer. Textures and samplers are bindings of their own, declared with the
// other resources (declareArgumentBufferResources). The other members are read from the buffer's memory, so a
// buffer that has any is also an ordinary buffer parameter at the same index.
void Emitter::declareArgumentBuffer(const Parameter& parameter, size_t index, const ResourceIndex& metalIndex) {
	const StructDecl& decl = *argumentBufferStructOf(parameter.type);
	const std::string what = "argument buffer \"" + parameter.name + "\" (" + decl.name + ")";
	if (!parameter.isReference && !parameter.type.isPointer) {
		throw CompileError(what + " is taken by value; an argument buffer is taken by reference or pointer in the "
			"constant or device address space");
	}
	if (parameter.type.addressSpace != AddressSpace::Constant && parameter.type.addressSpace != AddressSpace::Device) {
		throw CompileError(what + " has to be in the constant or device address space");
	}
	const ParameterAttributes& attributes = parameter.attributes;
	if (attributes.stageIn || attributes.builtin || attributes.colorIndex || attributes.textureIndex
		|| attributes.samplerIndex || attributes.threadgroupIndex) {
		throw CompileError(what + " takes [[buffer(n)]] only");
	}

	ArgumentBuffer buffer;
	buffer.parameter = &parameter;
	buffer.index = index;
	buffer.metalIndex = metalIndex;
	const StorageLayout layout = _types.storageLayoutFor(decl);
	if (layout.size > UINT32_MAX) {
		throw CompileError("an argument buffer is larger than 4 GiB, which a buffer offset cannot hold");
	}

	int64_t lastId = -1;
	addArgumentMembers(buffer, decl, "", 0, 0, lastId, what, 0);
	const uint64_t end = layout.offsets.back() + memberLayout(decl.fields.back().type, &_unit).size;
	buffer.encodedLength = alignTo(end, buffer.alignment);
	if (buffer.readsMemory) {
		declareBufferParameter(parameter, index, metalIndex, /*reflect=*/true, /*reflectType=*/false);
	}
	_argumentBuffers.push_back(std::move(buffer));
}

// The leaves of "decl", placed at "offset" in the buffer and numbered from "idBase". A struct that holds a texture,
// sampler, pointer or [[id]] is walked into, one element after another for an array of it; a struct of plain data
// is one Data leaf.
void Emitter::addArgumentMembers(ArgumentBuffer& buffer, const StructDecl& decl, const std::string& prefix,
	uint64_t idBase, uint64_t offset, int64_t& lastId, const std::string& what, unsigned depth) {
	if (depth > 16) {
		throw CompileError(what + " nests structs more than 16 deep");
	}
	for (const StructField& field: decl.fields) {
		const std::string member = "the member \"" + prefix + field.name + "\" of " + what;
		if (field.unionId != 0) {
			throw CompileError(member + " is in a union, which an argument buffer cannot contain");
		}
	}
	const StorageLayout layout = _types.storageLayoutFor(decl);
	for (size_t i = 0; i < decl.fields.size(); ++i) {
		const StructField& field = decl.fields[i];
		const Type& type = field.type;
		const std::string path = prefix + field.name;
		const std::string member = "the member \"" + path + "\" of " + what;
		if (!field.attributes.functionConstant.empty()) {
			throw CompileError(member + " has [[function_constant]], which is not lowered in an argument buffer");
		}
		if (field.attributes.bufferIndex || field.attributes.textureIndex || field.attributes.samplerIndex) {
			throw CompileError(member + " has [[buffer]], [[texture]] or [[sampler]]; an argument buffer numbers its "
				"members with [[id(n)]]");
		}
		if (field.attributes.rasterOrderGroup && _entryPoint->stage == Stage::Fragment) {
			const bool orderedBuffer = type.isPointer && type.addressSpace == AddressSpace::Device;
			const bool orderedTexture = type.isTexture() && type.textureAccess == TextureAccess::ReadWrite;
			if (!orderedBuffer && !orderedTexture) {
				throw CompileError(member + " needs a device pointer or read_write texture for [[raster_order_group(n)]]");
			}
			_rasterOrderGroup = true;
		}
		if (type.resource != ResourceKind::None) {
			if (type.isPointer) {
				throw CompileError(member + " is a pointer to a " + typeName(type) + ", which an argument buffer "
					"does not hold; declare the texture or sampler itself");
			}
			if (!type.isTexture() && type.resource != ResourceKind::Sampler) {
				throw CompileError(member + " is a " + typeName(type) + ", which mslc does not lower in an "
					"argument buffer; it takes textures, samplers, pointers and data");
			}
		} else if (type.isPointer) {
			if (type.addressSpace != AddressSpace::Device && type.addressSpace != AddressSpace::Constant) {
				throw CompileError(member + " is a pointer that is not in the device or constant address space");
			}
			if (const StructDecl* pointee = argumentBufferStructOf(type);
				!_options.argumentBuffersTier2 && pointee && !type.namedType.empty()) {
				throw CompileError(member + " is a pointer to an argument buffer (" + pointee->name
					+ "), which is not lowered");
			}
		}
		if (type.arrayLength && (type.isPointer
				|| (type.resource != ResourceKind::None && (!type.isStdArray || !type.innerArrayLengths.empty())))) {
			throw CompileError(member + " is " + (type.isPointer
				? "an array of pointers, which is not lowered; a pointer member is one buffer"
				: "a C array of textures or samplers; write array<T, N>") + "");
		}

		const int64_t id = field.attributes.id
			? static_cast<int64_t>(idBase + *field.attributes.id) : lastId + 1;
		if (id <= lastId) {
			throw CompileError(member + " has id " + std::to_string(id) + ", which does not follow the id "
				+ std::to_string(lastId) + " before it; the ids of an argument buffer increase and none repeats");
		}
		if (id > UINT32_MAX) {
			throw CompileError(member + " has an id past the 32 bits an id has");
		}
		const VectorLayout placed = memberLayout(type, &_unit);
		// The members' alignment, not the struct's own alignas, which MTLArgumentEncoder does not report.
		buffer.alignment = std::max({ buffer.alignment, placed.alignment, field.alignment });

		const StructDecl* nested = type.isPointer || type.namedType.empty() ? nullptr : _unit.findStruct(type.namedType);
		if (nested && structHolds(_unit, *nested, kHoldsDescriptors | kHoldsPointers | kHoldsIds)) {
			std::vector<uint32_t> lengths;
			uint64_t stride = 0;
			if (type.arrayLength) {
				lengths.push_back(*type.arrayLength);
				lengths.insert(lengths.end(), type.innerArrayLengths.begin(), type.innerArrayLengths.end());
				stride = arrayStrides(type, &_unit).back();
			}
			uint64_t count = 1;
			for (const uint32_t length: lengths) {
				count = std::min<uint64_t>(count * length, kMaxArgumentMembers + 1);
			}
			// Before the first member of each element, the next free id is the element's own.
			lastId = id - 1;
			for (uint64_t element = 0; element < count; ++element) {
				std::string subscripts;
				uint64_t rest = element;
				for (size_t dimension = lengths.size(); dimension-- > 0;) {
					subscripts = "[" + std::to_string(rest % lengths[dimension]) + "]" + subscripts;
					rest /= lengths[dimension];
				}
				addArgumentMembers(buffer, *nested, path + subscripts + ".", static_cast<uint64_t>(lastId + 1),
					offset + layout.offsets[i] + element * stride, lastId, what, depth + 1);
			}
			continue;
		}

		if (buffer.members.size() >= kMaxArgumentMembers) {
			throw CompileError(what + " has more than " + std::to_string(kMaxArgumentMembers)
				+ " members, counting each element of its arrays of structs");
		}
		ArgumentMember entry;
		entry.path = path;
		entry.type = type;
		entry.length = type.arrayLength.value_or(1);
		for (const uint32_t inner: type.innerArrayLengths) {
			entry.length *= inner;
		}
		entry.isArray = type.arrayLength.has_value();
		entry.id = static_cast<uint32_t>(id);
		lastId = id + static_cast<int64_t>(idsTaken(type, _unit)) - 1;
		entry.offset = offset + layout.offsets[i];
		entry.size = placed.size;
		buffer.readsMemory = _options.argumentBuffersTier2
			|| buffer.readsMemory || type.resource == ResourceKind::None;
		buffer.members.push_back(std::move(entry));
	}
}

std::string Emitter::nestedArgumentBufferJson(const StructDecl& decl, unsigned depth) {
	if (depth > 16) {
		throw CompileError("nested argument-buffer encoder metadata is more than 16 levels deep");
	}
	ArgumentBuffer buffer;
	int64_t lastId = -1;
	addArgumentMembers(buffer, decl, "", 0, 0, lastId, "the nested argument buffer " + decl.name, depth);
	const StorageLayout placed = _types.storageLayoutFor(decl);
	const uint64_t end = placed.offsets.back() + memberLayout(decl.fields.back().type, &_unit).size;
	buffer.encodedLength = alignTo(end, buffer.alignment);
	std::string members;
	for (const ArgumentMember& member: buffer.members) {
		const Type& type = member.type;
		const std::string layout = ", \"offset\": " + std::to_string(member.offset)
			+ ", \"size\": " + std::to_string(member.size);
		std::string json;
		if (type.resource == ResourceKind::None && !type.isPointer) {
			json = "{ \"name\": \"" + member.path + "\", \"kind\": \"Data\", \"id\": "
				+ std::to_string(member.id) + ", \"array_length\": " + std::to_string(member.length) + layout + " }";
		} else if (type.isPointer) {
			const bool readOnly = type.isConst || type.addressSpace == AddressSpace::Constant;
			json = "{ \"name\": \"" + member.path + "\", \"kind\": \"Pointer\", \"id\": "
				+ std::to_string(member.id) + ", \"array_length\": " + std::to_string(member.length) + layout
				+ ", \"access\": \"" + (readOnly ? "Read" : "ReadWrite") + "\"";
			if (const StructDecl* nested = _unit.findStruct(type.namedType)) {
				json += ", \"nested\": " + nestedArgumentBufferJson(*nested, depth + 1);
			}
			json += " }";
		} else {
			json = "{ \"name\": \"" + member.path + "\", \"kind\": \""
				+ (type.resource == ResourceKind::Sampler ? "Sampler" : "Texture") + "\", \"id\": "
				+ std::to_string(member.id) + ", \"array_length\": " + std::to_string(member.length) + layout;
			if (type.isTexture()) {
				json += ", \"texture_access\": \"" + std::string(type.textureAccess == TextureAccess::Write ? "Write"
					: type.textureAccess == TextureAccess::Read ? "Read"
					: type.textureAccess == TextureAccess::ReadWrite ? "ReadWrite" : "Sample") + "\"";
			}
			json += " }";
		}
		members += (members.empty() ? "" : ", ") + json;
	}
	return "{ \"encoded_length\": " + std::to_string(buffer.encodedLength) + ", \"alignment\": "
		+ std::to_string(buffer.alignment) + ", \"members\": [ " + members + " ] }";
}

// Each texture and sampler member at the next binding, then the argument buffer's reflection entry.
void Emitter::declareArgumentBufferResources() {
	const auto reserveHeapType = [&](const Type& type) {
		Binding heap;
		heap.pointeeMsl = type;
		heap.pointeeMsl.arrayLength.reset();
		heap.pointeeMsl.innerArrayLengths.clear();
		heap.pointeeType = resourcePointee(heap.pointeeMsl);
		if (type.resource == ResourceKind::Sampler) {
			resourceHeapElement(heap, 2, 4096);
			resourceHeapElement(heap, 4, 4096);
		} else if (type.isStorageTexture()) {
			resourceHeapElement(heap, 1, 65536);
		} else {
			resourceHeapElement(heap, 0, 65536);
			resourceHeapElement(heap, 3, 65536);
		}
	};
	std::set<const StructDecl*> seen;
	std::function<void(const StructDecl&)> reserveNested = [&](const StructDecl& decl) {
		if (!seen.insert(&decl).second) {
			return;
		}
		for (const StructField& field: decl.fields) {
			if (field.type.resource != ResourceKind::None) {
				reserveHeapType(field.type);
			} else if (!field.type.namedType.empty()) {
				if (const StructDecl* nested = _unit.findStruct(field.type.namedType)) {
					reserveNested(*nested);
				}
			}
		}
	};
	for (const Parameter& parameter: _entryPoint->parameters) {
		if (!_options.argumentBuffersTier2) {
			break;
		}
		const Type& type = parameter.type;
		if ((parameter.isReference || type.isPointer)
				&& (type.addressSpace == AddressSpace::Constant || type.addressSpace == AddressSpace::Device)
				&& !type.namedType.empty()) {
			if (const StructDecl* root = _unit.findStruct(type.namedType)) {
				reserveNested(*root);
			}
		}
	}
	for (ArgumentBuffer& buffer: _argumentBuffers) {
		if (_options.argumentBuffersTier2) {
			if (const StructDecl* root = argumentBufferStructOf(buffer.parameter->type)) {
				reserveNested(*root);
			}
		}
		std::string members;
		for (ArgumentMember& member: buffer.members) {
			const std::string layout = ", \"offset\": " + std::to_string(member.offset)
				+ ", \"size\": " + std::to_string(member.size);
			const Type& type = member.type;
			const std::string name = buffer.parameter->name + "." + member.path;
			std::string json;
			if (_options.argumentBuffersTier2 && type.resource != ResourceKind::None) {
				Binding heap;
				heap.pointeeMsl = type;
				heap.pointeeMsl.arrayLength.reset();
				heap.pointeeMsl.innerArrayLengths.clear();
				heap.pointeeType = resourcePointee(heap.pointeeMsl);
				if (type.resource == ResourceKind::Sampler) {
					resourceHeapElement(heap, 2, 4096);
					resourceHeapElement(heap, 4, 4096);
				} else if (type.isStorageTexture()) {
					resourceHeapElement(heap, 1, 65536);
				} else {
					resourceHeapElement(heap, 0, 65536);
					resourceHeapElement(heap, 3, 65536);
				}
			}
			if (type.resource == ResourceKind::None && !type.isPointer) {
				Type element = type;
				element.arrayLength.reset();
				element.innerArrayLengths.clear();
				element.isConst = false;
				json = "{ \"name\": \"" + member.path + "\", \"kind\": \"Data\", \"id\": "
					+ std::to_string(member.id) + ", \"array_length\": " + std::to_string(member.length) + layout
					+ ", \"type\": \"" + typeName(element) + "\""
					+ (member.isArray ? ", \"array_stride\": " + std::to_string(arrayStrides(type, &_unit).back())
						: std::string())
					+ " }";
			} else if (type.isPointer) {
				const bool readOnly = type.isConst || type.addressSpace == AddressSpace::Constant;
				json = "{ \"name\": \"" + member.path + "\", \"kind\": \"Pointer\", \"id\": "
					+ std::to_string(member.id) + ", \"array_length\": " + std::to_string(member.length) + layout
					+ ", \"descriptor\": " + descriptorJson(0) + ", \"descriptor_type\": \"Address\""
					+ ", \"access\": \"" + (readOnly ? "Read" : "ReadWrite") + "\"";
				if (_options.argumentBuffersTier2) {
					if (const StructDecl* nested = _unit.findStruct(type.namedType)) {
						json += ", \"nested\": " + nestedArgumentBufferJson(*nested, 1);
					}
				}
				json += " }";
			} else if (type.resource == ResourceKind::Sampler) {
				member.binding = _nextBinding++;
				declareSamplerVariable(type, name, member.binding, member.isArray ? member.length : 0);
				json = "{ \"name\": \"" + member.path + "\", \"kind\": \"Sampler\", \"id\": "
					+ std::to_string(member.id) + ", \"array_length\": " + std::to_string(member.length) + layout
					+ ", \"descriptor\": " + descriptorJson(member.binding) + ", \"descriptor_type\": \"Sampler\" }";
			} else {
				member.binding = _nextBinding++;
				declareTextureVariable(type, name, member.binding, member.isArray ? member.length : 0);
				const bool texelBuffer = type.resource == ResourceKind::TextureBuffer;
				json = "{ \"name\": \"" + member.path + "\", \"kind\": \"Texture\", \"id\": "
					+ std::to_string(member.id) + ", \"array_length\": " + std::to_string(member.length) + layout
					+ ", \"descriptor\": " + descriptorJson(member.binding) + ", \"descriptor_type\": \""
					+ (texelBuffer ? (type.isStorageTexture() ? "StorageTexelBuffer" : "UniformTexelBuffer")
						: type.isStorageTexture() ? "StorageImage" : "SampledImage") + "\""
					+ ", \"texture_access\": \""
					+ (type.textureAccess == TextureAccess::Write ? "Write"
						: type.textureAccess == TextureAccess::Read ? "Read"
						: type.textureAccess == TextureAccess::ReadWrite ? "ReadWrite" : "Sample") + "\" }";
			}
			members += (members.empty() ? "" : ", ") + json;
		}
		addReflectionEntry("{ \"kind\": \"ArgumentBuffer\", " + metalIndexJson(buffer.metalIndex)
			+ ", \"param_index\": " + std::to_string(buffer.index)
			+ gateJson(buffer.parameter->attributes.functionConstant)
			+ ", \"name\": \"" + buffer.parameter->reflectedName() + "\", \"address_space\": \""
			+ addressSpaceName(buffer.parameter->type.addressSpace) + "\", \"encoded_length\": "
			+ std::to_string(buffer.encodedLength) + ", \"alignment\": " + std::to_string(buffer.alignment)
			+ (_options.argumentBuffersTier2
				? ", \"requires\": [ \"buffer_memory\", \"resource_heap\" ]"
				: buffer.readsMemory ? ", \"requires\": [ \"buffer_memory\" ]" : "")
			+ ", \"members\": [ " + members + " ] }");
		const Type& type = buffer.parameter->type;
		addArgumentTypeReflection("Buffer", buffer.index, type.isConst || type.addressSpace == AddressSpace::Constant ? "Read" : "ReadWrite",
			reflectionArgumentBufferTypeJson(buffer.parameter->type));
	}
}

// A helper is emitted once per module, whichever entry point reaches it first, so whether its resource
// parameters may be non-uniform is a property of the module: any argument buffer struct or entry point parameter
// with a descriptor array.
bool Emitter::hasResourceArrays() const {
	for (const FunctionDecl& function: _unit.functions) {
		for (const Parameter& parameter: function.parameters) {
			if (parameter.type.resource != ResourceKind::None && parameter.type.arrayLength) {
				return true;
			}
		}
	}
	return std::any_of(_unit.structs.begin(), _unit.structs.end(), [](const StructDecl& decl) {
		return std::any_of(decl.fields.begin(), decl.fields.end(), [](const StructField& field) {
			return field.type.resource != ResourceKind::None && field.type.arrayLength;
		});
	});
}

namespace {

struct Named {
	const StructDecl* decl;
	bool isPointer;
	AddressSpace space = AddressSpace::None;
	bool isConst = false;
	// The buffer's own name, which its textures and samplers are bound by.
	std::string root = {};
};

// What a buffer in device memory is called under a const reference or pointer local: the same memory, bound read
// only (rewriteArgumentBufferUses). No source name can be spelled so. Constant memory is read only as it is.
const std::string kConstView = "const ";

// A local reference or pointer bound to an argument buffer or a struct in one: the place it names.
struct Alias {
	std::shared_ptr<const Expression> target;
	bool isPointer;
};

// For each helper name, the argument positions at which it takes a reference to a struct that holds textures or
// samplers, and the parameter there.
using ArgumentCallees = std::map<std::string, std::map<size_t, const Parameter*>>;

// What "b.a.c[1].d" names in an argument buffer: its path, and, for a struct that mslc walks into or an array of
// it, the struct and the array dimensions not yet indexed.
struct Place {
	std::string path;
	const Type* type = nullptr;
	const StructDecl* decl = nullptr;
	std::vector<uint32_t> lengths;
	// An element chosen by a value that is not a literal, on the way here.
	bool dynamic = false;
};

// "a.b.c" for a chain of "." members on a name, else empty.
std::string dottedName(const Expression& expression) {
	if (expression.kind == ExpressionKind::Identifier) {
		return expression.fileScope ? std::string() : expression.name;
	}
	if (expression.kind != ExpressionKind::Member || expression.isArrow || !expression.left) {
		return {};
	}
	const std::string base = dottedName(*expression.left);
	return base.empty() ? base : base + "." + expression.memberName;
}

// The struct-of-resources parameters of one function: each parameter and nested struct by dotted name.
using ResourceStructs = std::map<std::string, const StructDecl*>;
// For each helper name, the argument positions at which it takes a struct of resources, and which.
using ResourceCallees = std::map<std::string, std::set<std::pair<size_t, const StructDecl*>>>;
// The helpers that take a struct of resources and are left as written, each with why.
using ResourceRefusals = std::map<std::string, std::string>;

// Turns uses of the members of a flattened parameter into the names of the bindings they were flattened to.
struct Rewriter {
	const TranslationUnit& unit;
	bool tier2;
	// The argument buffers, by parameter name.
	const std::map<std::string, Named>& buffers;
	const ResourceStructs& structs;
	// The dotted names of the members that are parameters of their own.
	const std::set<std::string>& paths;
	const ResourceCallees& callees;
	const ResourceRefusals& refused;
	const ArgumentCallees& byReference;
	// Null to rewrite. Otherwise nothing is changed, and the callees given something other than the struct they
	// take are named here; what the rewrite would refuse is thrown either way.
	std::set<std::string>* mismatched;
	mutable std::map<std::string, Alias> aliases = {};

	// Puts the place a reference or pointer local names where the local is, at the root of a chain of members and
	// elements.
	void substitute(ExpressionPtr& node) const {
		if (!node || aliases.empty()) {
			return;
		}
		const auto pointer = [&](const Expression* name) -> const Alias* {
			if (!name || name->kind != ExpressionKind::Identifier || name->fileScope) {
				return nullptr;
			}
			const auto found = aliases.find(name->name);
			return found != aliases.end() && found->second.isPointer ? &found->second : nullptr;
		};
		// p[0] and *p.
		const auto element = [&](const Expression& index) -> const Alias* {
			return index.kind == ExpressionKind::Index && index.arguments.size() == 1
				&& literalIndex(*index.arguments[0]) == 0 ? pointer(index.left.get()) : nullptr;
		};
		if (node->kind == ExpressionKind::Member && node->left) {
			const Alias* named = node->isArrow ? pointer(node->left.get()) : element(*node->left);
			if (named) {
				node->left = cloneExpression(*named->target);
				node->isArrow = false;
			} else {
				substitute(node->left);
			}
		} else if (node->kind == ExpressionKind::Index && node->left) {
			if (const Alias* named = element(*node)) {
				node = cloneExpression(*named->target);
			} else {
				substitute(node->left);
			}
		} else if (node->kind == ExpressionKind::Identifier && !node->fileScope) {
			const auto found = aliases.find(node->name);
			if (found == aliases.end()) {
				return;
			}
			if (found->second.isPointer) {
				throw CompileError("the pointer \"" + node->name + "\" to an argument buffer struct is used as a value, "
					"assigned or indexed; only its members (" + node->name + "->member) are lowered");
			}
			node = cloneExpression(*found->second.target);
		}
	}

	// "constant S& r = buffer.member;" or "constant S* p = &buffer.member;": true, and the local is then another
	// name for that place. The declaration emits nothing.
	bool alias(VariableDeclaration& declaration) const {
		const Type& type = declaration.type;
		if (!declaration.initializer || declaration.isReference == type.isPointer
			|| (type.addressSpace != AddressSpace::Constant && type.addressSpace != AddressSpace::Device)) {
			return false;
		}
		ExpressionPtr* source = &declaration.initializer;
		const auto copied = (*source)->kind == ExpressionKind::Identifier ? aliases.find((*source)->name) : aliases.end();
		ExpressionPtr target;
		if (type.isPointer && copied != aliases.end() && copied->second.isPointer) {
			target = cloneExpression(*copied->second.target);
		} else {
			if (type.isPointer) {
				if ((*source)->kind != ExpressionKind::Unary || (*source)->unaryOperator != UnaryOperator::AddressOf) {
					return false;
				}
				source = &(*source)->left;
			}
			substitute(*source);
		}
		const Expression& named = target ? *target : **source;
		const std::optional<Place> found = place(named);
		if (!found || !found->decl || !found->lengths.empty()) {
			return false;
		}
		const std::string quoted = "\"" + declaration.name + "\"";
		if (found->dynamic) {
			throw CompileError(quoted + " is bound to an element of an array of structs chosen by a value that is not "
				"a literal (\"" + found->path + "\"), which is not lowered");
		}
		const std::string root = found->path.substr(0, found->path.find_first_of(".["));
		if ((!type.isAuto && type.namedType != found->decl->name) || type.addressSpace != buffers.at(root).space) {
			throw CompileError(quoted + " is not the type and address space of \"" + found->path + "\"");
		}
		if (buffers.count(declaration.name) || structs.count(declaration.name) || aliases.count(declaration.name)) {
			throw CompileError(quoted + " is declared here and already names an argument buffer or a part of one; "
				"mslc resolves its members by name, so it cannot be shadowed");
		}
		if (!target) {
			target = cloneExpression(**source);
		}
		Expression* from = target.get();
		while (from->left) {
			from = from->left.get();
		}
		const Named& buffer = buffers.at(from->name);
		if (buffer.space == AddressSpace::Device) {
			if (buffer.isConst && !type.isConst && !type.isAuto) {
				throw CompileError(quoted + " is not const, and \"" + found->path + "\" is const");
			}
			if (!buffer.isConst && type.isConst) {
				from->name = kConstView + from->name;
			}
		}
		aliases[declaration.name] = { std::shared_ptr<const Expression>(std::move(target)), type.isPointer };
		return true;
	}

	void rename(ExpressionPtr& node, const std::string& name) const {
		if (mismatched) {
			return;
		}
		auto named = std::make_unique<Expression>();
		named->kind = ExpressionKind::Identifier;
		named->name = name;
		named->line = node->line;
		node = std::move(named);
	}

	[[noreturn]] void asValue(const std::string& name) const {
		if (buffers.at(name).isPointer) {
			throw CompileError("the argument buffer \"" + name + "\" is passed as a pointer and used as a value or "
				"indexed past element 0, which would index an array of argument buffers or copy one; only its "
				"members (" + name + "->member) can be named");
		}
		throw CompileError("the argument buffer \"" + name + "\" is used as a value; its textures and samplers are "
			"bound one by one, so only its members (" + name + ".member) can be named");
	}

	// The buffer whose member is named by r.m, or for a pointer by p->m, (*p).m or p[0].m.
	const std::pair<const std::string, Named>* bufferOf(const Expression& base, bool isArrow) const {
		const bool element = !isArrow && base.kind == ExpressionKind::Index && base.left && base.arguments.size() == 1
			&& (tier2 || literalIndex(*base.arguments[0]) == 0);
		const Expression& name = element ? *base.left : base;
		if (name.kind != ExpressionKind::Identifier || name.fileScope) {
			return nullptr;
		}
		const auto found = buffers.find(name.name);
		if (found == buffers.end() || (element && !found->second.isPointer)) {
			return nullptr;
		}
		if (!element && isArrow != found->second.isPointer) {
			throw CompileError("\"" + name.name + "\" is a " + (found->second.isPointer ? "pointer" : "reference")
				+ " to an argument buffer; its members are reached with \"" + (found->second.isPointer ? "->" : ".")
				+ "\"");
		}
		return &*found;
	}

	// The struct a walk goes into for a member of this type, or null for a leaf.
	const StructDecl* walked(const Type& type) const {
		const StructDecl* nested = type.isPointer || type.namedType.empty() ? nullptr : unit.findStruct(type.namedType);
		return nested && structHolds(unit, *nested, kHoldsDescriptors | kHoldsPointers | kHoldsIds) ? nested : nullptr;
	}

	std::optional<Place> place(const Expression& node) const {
		if (node.kind == ExpressionKind::Identifier) {
			const auto found = node.fileScope ? buffers.end() : buffers.find(node.name);
			if (found == buffers.end() || found->second.isPointer) {
				return std::nullopt;
			}
			return Place{ found->second.root, nullptr, found->second.decl, {}, false };
		}
		if (node.kind == ExpressionKind::Index && node.left && node.arguments.size() == 1) {
			// An element of a pointer to an argument buffer.
			if (node.left->kind == ExpressionKind::Identifier && !node.left->fileScope
					&& (tier2 || literalIndex(*node.arguments[0]) == 0)) {
				const auto found = buffers.find(node.left->name);
				if (found != buffers.end() && found->second.isPointer) {
					return Place{ found->second.root, nullptr, found->second.decl, {},
						!literalIndex(*node.arguments[0]).has_value() };
				}
			}
			std::optional<Place> base = place(*node.left);
			if (!base || base->lengths.empty()) {
				return std::nullopt;
			}
			const std::optional<int64_t> index = literalIndex(*node.arguments[0]);
			if (index && (*index < 0 || *index >= static_cast<int64_t>(base->lengths.front()))) {
				throw CompileError("the index " + std::to_string(*index) + " is outside the array member \""
					+ base->path + "\" of " + std::to_string(base->lengths.front()));
			}
			base->path += "[" + (index ? std::to_string(*index) : std::string()) + "]";
			base->dynamic = base->dynamic || !index;
			base->lengths.erase(base->lengths.begin());
			return base;
		}
		if (node.kind != ExpressionKind::Member || !node.left) {
			return std::nullopt;
		}
		std::optional<Place> base;
		if (const auto* found = bufferOf(*node.left, node.isArrow)) {
			base = Place{ found->second.root, nullptr, found->second.decl, {}, false };
		} else if (!node.isArrow) {
			base = place(*node.left);
		}
		if (!base || !base->decl || !base->lengths.empty()) {
			return std::nullopt;
		}
		const std::vector<StructField>& fields = base->decl->fields;
		const auto field = std::find_if(fields.begin(), fields.end(),
			[&](const StructField& candidate) { return candidate.name == node.memberName; });
		if (field == fields.end()) {
			if (std::any_of(unit.helpers.begin(), unit.helpers.end(), [&](const FunctionDecl& helper) {
					return !helper.parameters.empty() && helper.parameters[0].name == "this"
						&& unqualifiedName(helper.name) == node.memberName;
				})) {
				throw CompileError("\"" + node.memberName + "\" is called on \"" + base->path + "\" (" + base->decl->name
					+ "), and member functions of a struct in an argument buffer that holds textures, samplers, "
					"pointers or [[id]] members are not lowered");
			}
			throw CompileError("the argument buffer member \"" + base->path + "\" (" + base->decl->name
				+ ") has no member \"" + node.memberName + "\"");
		}
		base->path += "." + node.memberName;
		base->type = &field->type;
		base->decl = walked(field->type);
		if (base->decl && field->type.arrayLength) {
			base->lengths.push_back(*field->type.arrayLength);
			base->lengths.insert(base->lengths.end(), field->type.innerArrayLengths.begin(),
				field->type.innerArrayLengths.end());
		}
		return base;
	}

	// Rewrites the indices of a chain of members and elements that stays as written.
	void indices(Expression& node) const {
		if (node.kind != ExpressionKind::Member && node.kind != ExpressionKind::Index) {
			return;
		}
		for (ExpressionPtr& argument: node.arguments) {
			expression(argument);
		}
		if (node.left) {
			indices(*node.left);
		}
	}

	void declaration(const std::optional<VariableDeclaration>& declared, ExpressionPtr VariableDeclaration::* slot) const {
		if (!declared) {
			return;
		}
		if (buffers.count(declared->name) || structs.count(declared->name) || aliases.count(declared->name)) {
			throw CompileError("\"" + declared->name + "\" is declared here and is also an argument buffer or "
				"struct-of-resources parameter; mslc resolves its members by name, so it cannot be shadowed");
		}
		auto& mutableDeclared = const_cast<VariableDeclaration&>(*declared);
		expression(mutableDeclared.*slot);
		for (ExpressionPtr& length: mutableDeclared.deferredLengths) {
			expression(length);
		}
	}

	void expression(ExpressionPtr& node) const {
		if (!node) {
			return;
		}
		substitute(node);
		if (const std::optional<Place> named = place(*node); named && node->kind != ExpressionKind::Identifier) {
			const Type* type = named->type;
			if (type && type->resource != ResourceKind::None) {
				if (!tier2) {
					if (named->dynamic) {
						throw CompileError("the member \"" + named->path + "\" of an argument buffer is in an array of "
							"structs indexed by a value that is not a literal, which would choose its descriptor at run "
							"time; index such an array with a literal");
					}
					rename(node, named->path);
				} else if (type->arrayLength && node->kind == ExpressionKind::Member) {
					rename(node, named->path);
				} else {
					indices(*node);
				}
			} else if (named->decl) {
				if (buffers.count(named->path)) {
					asValue(named->path);
				}
				throw CompileError("the member \"" + named->path + "\" of an argument buffer is a struct (or an array "
					"of structs) that holds textures, samplers, pointers or [[id]] members; it is not copied or used "
					"as a value, only its members are named");
			} else {
				// Data or a pointer: an ordinary access to the buffer's memory.
				indices(*node);
			}
			return;
		}
		if (node->kind == ExpressionKind::Call && node->left && node->left->kind == ExpressionKind::Identifier) {
			call(*node);
			return;
		}
		if (node->kind == ExpressionKind::Member) {
			const std::string path = dottedName(*node);
			if (paths.count(path)) {
				rename(node, path);
				return;
			}
		}
		if (node->kind == ExpressionKind::Identifier && !node->fileScope && structs.count(node->name)) {
			throw CompileError("the struct of resources \"" + node->name + "\" is used as a whole; mslc passes it, or a "
				"struct in it, only to a function (not a template or member function) that takes it by value, and "
				"otherwise takes its members (" + node->name + ".member), so it is not copied or bound to a reference");
		}
		if (node->kind == ExpressionKind::Identifier && !node->fileScope && buffers.count(node->name)) {
			asValue(node->name);
		}
		expression(node->left);
		expression(node->right);
		for (ExpressionPtr& argument: node->arguments) {
			expression(argument);
		}
		for (InitializerElement& element: node->elements) {
			expression(element.value);
		}
	}

	// The members of the struct "path" names, one argument each, in the order the parameters were made.
	void members(const std::string& path, const StructDecl& decl, size_t line, std::vector<ExpressionPtr>& out) const {
		for (const StructField& field: decl.fields) {
			const std::string name = path + "." + field.name;
			const auto nested = structs.find(name);
			if (nested != structs.end()) {
				members(name, *nested->second, line, out);
				continue;
			}
			auto named = std::make_unique<Expression>();
			named->kind = ExpressionKind::Identifier;
			named->name = name;
			named->line = line;
			out.push_back(std::move(named));
		}
	}

	// The names a call can denote: the parser's, and those argument-dependent lookup adds for a struct argument.
	std::vector<std::string> namesOf(const Expression& node) const {
		std::vector<std::string> names = node.left->overloadNames;
		if (names.empty()) {
			names.push_back(node.left->name);
		}
		const std::string last = unqualifiedName(node.left->name);
		for (const ExpressionPtr& argument: node.arguments) {
			const auto found = structs.find(dottedName(*argument));
			if (!node.left->unqualifiedCall || found == structs.end()) {
				continue;
			}
			const size_t scope = found->second->name.rfind("::");
			if (scope != std::string::npos) {
				names.push_back(found->second->name.substr(0, scope + 2) + last);
			}
		}
		return names;
	}

	// Whether this argument names an argument buffer struct the function called takes by reference there. It stays
	// as written, for the call to find its descriptors and address by.
	bool passedByReference(const std::vector<std::string>& names, size_t position, const Expression& argument) const {
		for (const std::string& name: names) {
			const auto callee = byReference.find(name);
			if (callee == byReference.end() || !callee->second.count(position)) {
				continue;
			}
			const std::optional<Place> named = place(argument);
			if (!named || !named->decl || !named->lengths.empty()) {
				return false;
			}
			const Parameter& parameter = *callee->second.at(position);
			const std::string what = "argument " + std::to_string(position + 1) + " of the call to \"" + name
				+ "\" (\"" + named->path + "\")";
			if (named->dynamic) {
				throw CompileError(what + " is an element of an array of structs chosen by a value that is not a "
					"literal, which is not lowered");
			}
			const std::string root = named->path.substr(0, named->path.find_first_of(".["));
			if (parameter.type.namedType != named->decl->name || parameter.type.addressSpace != buffers.at(root).space) {
				throw CompileError(what + " is not the type and address space of parameter \"" + parameter.name + "\"");
			}
			return true;
		}
		return false;
	}

	// An argument that names a struct the function called takes there becomes its members.
	void call(Expression& node) const {
		const std::vector<std::string> names = namesOf(node);
		std::vector<ExpressionPtr> expanded;
		for (size_t i = 0; i < node.arguments.size(); ++i) {
			substitute(node.arguments[i]);
			const auto found = structs.find(dottedName(*node.arguments[i]));
			bool taken = false;
			const bool referred = passedByReference(names, i, *node.arguments[i]);
			for (const std::string& name: names) {
				if (const auto callee = callees.find(name); callee != callees.end()) {
					for (const auto& [position, decl]: callee->second) {
						if (position != i) {
							continue;
						}
						if (found != structs.end() && found->second == decl) {
							taken = true;
							// Found through its argument's namespace: the members would not be, so name it.
							if (!mismatched && node.left->overloadNames.empty()) {
								node.left->name = name;
							}
						} else if (mismatched) {
							mismatched->insert(name);
						}
					}
				} else if (const auto why = refused.find(name); why != refused.end() && found != structs.end()) {
					throw CompileError("\"" + name + "\" is passed the struct of resources \"" + found->first
						+ "\", which mslc does not lower for it: " + why->second);
				}
			}
			if (!taken && !referred) {
				expression(node.arguments[i]);
			}
			if (mismatched) {
				continue;
			}
			if (taken) {
				members(found->first, *found->second, node.arguments[i]->line, expanded);
			} else {
				expanded.push_back(std::move(node.arguments[i]));
			}
		}
		if (!mismatched) {
			node.arguments = std::move(expanded);
		}
		expression(node.left);
	}

	void statement(Statement& node) const {
		if (node.declaration && alias(*node.declaration)) {
			node.declaration.reset();
			node.kind = StatementKind::Compound;
			return;
		}
		// A reference or pointer local lasts to the end of the statement that holds it.
		const std::map<std::string, Alias> outer = aliases;
		const bool declares = node.declaration.has_value();
		expression(node.expression);
		expression(node.assertCondition);
		expression(node.forCondition);
		expression(node.forIncrement);
		expression(node.whileCondition);
		declaration(node.declaration, &VariableDeclaration::initializer);
		declaration(node.forInitializer, &VariableDeclaration::initializer);
		for (StatementPtr& child: node.children) {
			statement(*child);
		}
		for (StatementPtr* nested: { &node.thenBranch, &node.elseBranch, &node.forBody, &node.whileBody }) {
			if (*nested) {
				statement(**nested);
			}
		}
		for (SwitchCase& kase: node.switchCases) {
			expression(kase.value);
			for (StatementPtr& child: kase.body) {
				statement(*child);
			}
		}
		for (StatementPtr& child: node.switchPreamble) {
			statement(*child);
		}
		if (!declares) {
			aliases = outer;
		}
	}
};

ArgumentCallees findArgumentCallees(const TranslationUnit& unit);

void rewriteBufferNames(const TranslationUnit& unit, Statement& body,
	const std::map<std::string, Named>& buffers, bool tier2) {
	const ResourceStructs noStructs;
	const std::set<std::string> noPaths;
	const ResourceCallees noCallees;
	const ResourceRefusals noRefusals;
	const ArgumentCallees byReference = findArgumentCallees(unit);
	std::map<std::string, Named> named;
	for (const auto& [name, buffer]: buffers) {
		named[name] = buffer;
		named[name].root = name;
		if (!buffer.isConst && buffer.space == AddressSpace::Device) {
			named[kConstView + name] = { buffer.decl, buffer.isPointer, buffer.space, true, name };
		}
	}
	Rewriter{ unit, tier2, named, noStructs, noPaths, noCallees, noRefusals, byReference, nullptr }.statement(body);
}

}

// Names every use of a texture or sampler member as the binding "buffer.member", so the body reaches it as it
// would a parameter of that name; other members are left to the ordinary buffer access. The body belongs to
// this entry point alone (an argument buffer is not passed to a helper), and the rewrite is the same each time
// the entry point is emitted. A use of the buffer that is not a member access is refused.
void Emitter::rewriteArgumentBufferUses() {
	if (_argumentBuffers.empty()) {
		return;
	}
	std::map<std::string, Named> buffers;
	for (const ArgumentBuffer& buffer: _argumentBuffers) {
		buffers[buffer.parameter->name] = { argumentBufferStructOf(buffer.parameter->type),
			buffer.parameter->type.isPointer, buffer.parameter->type.addressSpace, buffer.parameter->type.isConst };
	}
	rewriteBufferNames(_unit, const_cast<Statement&>(*_entryPoint->body), buffers,
		_options.argumentBuffersTier2);
	for (const auto& [name, buffer]: buffers) {
		if (const auto bound = _bindings.find(name); bound != _bindings.end()) {
			Binding view = bound->second;
			view.readOnly = true;
			view.pointeeMsl.isConst = true;
			_bindings[kConstView + name] = view;
		}
	}
}

// The same for a helper's parameters that are references to argument buffer structs: each call binds the names
// to the descriptors of what it passes (bindArgumentReference).
void Emitter::rewriteArgumentReferences(const FunctionDecl& helper) {
	std::map<std::string, Named> buffers;
	for (const Parameter& parameter: helper.parameters) {
		if (const StructDecl* decl = argumentReferenceStruct(_unit, parameter)) {
			buffers[parameter.name] = { decl, false, parameter.type.addressSpace };
		}
	}
	if (!buffers.empty() && helper.body) {
		rewriteBufferNames(_unit, const_cast<Statement&>(*helper.body), buffers,
			_options.argumentBuffersTier2);
	}
}

namespace {

bool isResourceValue(const Type& type) {
	return (type.isTexture() || type.resource == ResourceKind::Sampler) && !type.isPointer && !type.arrayLength;
}

bool isBufferPointer(const Type& type) {
	return type.resource == ResourceKind::None && type.isPointer && !type.arrayLength
		&& (type.addressSpace == AddressSpace::Device || type.addressSpace == AddressSpace::Constant);
}

const StructDecl* nestedStruct(const TranslationUnit& unit, const Type& type) {
	return type.namedType.empty() || type.isPointer || type.arrayLength ? nullptr : unit.findStruct(type.namedType);
}

// "seen" keeps a struct that contains itself from being walked again.
bool holdsResources(const TranslationUnit& unit, const StructDecl& decl, std::set<const StructDecl*>& seen) {
	return seen.insert(&decl).second && std::any_of(decl.fields.begin(), decl.fields.end(), [&](const StructField& field) {
		const StructDecl* nested = nestedStruct(unit, field.type);
		return field.type.resource != ResourceKind::None || isBufferPointer(field.type)
			|| (nested && holdsResources(unit, *nested, seen));
	});
}

// Whether every member of "decl" can be a parameter of its own.
bool isResourceStruct(const TranslationUnit& unit, const StructDecl& decl, unsigned depth = 0) {
	return depth <= 16 && !decl.fields.empty()
		&& std::all_of(decl.fields.begin(), decl.fields.end(), [&](const StructField& field) {
			const StructDecl* nested = nestedStruct(unit, field.type);
			return field.unionId == 0 && !field.attributes.id && (isResourceValue(field.type)
				|| isBufferPointer(field.type) || (nested && isResourceStruct(unit, *nested, depth + 1)));
		});
}

// The struct of resources a parameter takes by value, or null. An entry point's is one that holds any resource, so
// that a member that is none is reported; a helper's is one of nothing else, since other structs are values.
const StructDecl* resourceParameterStruct(const TranslationUnit& unit, const Parameter& parameter, bool entry) {
	const Type& type = parameter.type;
	const StructDecl* decl = nestedStruct(unit, type);
	if (!decl || parameter.isReference || parameter.hasDefault || parameter.attributes.stageIn
		|| (type.addressSpace != AddressSpace::None && type.addressSpace != AddressSpace::Thread)
		|| std::any_of(decl->fields.begin(), decl->fields.end(),
			[](const StructField& field) { return field.attributes.id.has_value(); })) {
		return nullptr;
	}
	std::set<const StructDecl*> seen;
	return (entry ? holdsResources(unit, *decl, seen) : isResourceStruct(unit, *decl)) ? decl : nullptr;
}

// One parameter per leaf member of "decl", in declaration order, named by its dotted path (MSL 2.12.2).
void flattenResources(const TranslationUnit& unit, const FunctionDecl& function, const std::string& path,
	const StructDecl& decl, std::vector<Parameter>& out, ResourceStructs& structs, std::set<std::string>& paths,
	unsigned depth) {
	if (depth > 16) {
		throw CompileError("\"" + path + "\" nests structs of resources more than 16 deep");
	}
	if (!path.empty()) {
		structs[path] = &decl;
	}
	for (const StructField& field: decl.fields) {
		// An unnamed parameter's members are unnamed too: no expression names them.
		const std::string name = path.empty() ? path : path + "." + field.name;
		if (field.attributes.id) {
			throw CompileError("the member \"" + field.name + "\" of \"" + decl.name + "\" has [[id]], which numbers a "
				"member of an argument buffer, not of a struct passed by value");
		}
		if (field.unionId == 0 && (isResourceValue(field.type) || isBufferPointer(field.type))) {
			Parameter leaf;
			leaf.type = field.type;
			leaf.name = name;
			leaf.attributes.bufferIndex = field.attributes.bufferIndex;
			leaf.attributes.textureIndex = field.attributes.textureIndex;
			leaf.attributes.samplerIndex = field.attributes.samplerIndex;
			out.push_back(std::move(leaf));
			if (!name.empty()) {
				paths.insert(name);
			}
		} else if (const StructDecl* nested = nestedStruct(unit, field.type); nested && field.unionId == 0) {
			flattenResources(unit, function, name, *nested, out, structs, paths, depth + 1);
		} else {
			throw CompileError("the member \"" + name + "\" of a struct passed to \"" + function.name + "\" is not a "
				"buffer, a texture or a sampler; a struct of resources holds only those and structs of them, and "
				"mslc does not lower an array of them there");
		}
	}
}

// Flattens the struct-of-resources parameters of one function and rewrites its body. With "mismatched" the
// function is only checked (Rewriter::mismatched).
void expandFunction(const TranslationUnit& unit, FunctionDecl& function, const ResourceCallees& callees,
	const ResourceRefusals& refused, std::set<std::string>* mismatched) {
	const bool entry = !function.isHelper();
	std::vector<Parameter> expanded;
	ResourceStructs structs;
	std::set<std::string> paths;
	bool changed = false;
	for (const Parameter& parameter: function.parameters) {
		const StructDecl* decl = entry || callees.count(function.name)
			? resourceParameterStruct(unit, parameter, entry) : nullptr;
		if (!decl) {
			expanded.push_back(parameter);
			continue;
		}
		const ParameterAttributes& attributes = parameter.attributes;
		if (entry && (attributes.bufferIndex || attributes.textureIndex || attributes.samplerIndex
			|| attributes.threadgroupIndex || attributes.builtin || attributes.colorIndex
			|| !attributes.functionConstant.empty())) {
			throw CompileError("parameter \"" + parameter.name + "\" is a struct of resources taken by value, "
				"which takes no attribute of its own; its members carry them");
		}
		changed = true;
		flattenResources(unit, function, parameter.name, *decl, expanded, structs, paths, 0);
	}
	if (function.body) {
		const std::map<std::string, Named> noBuffers;
		const ArgumentCallees noReferences;
		Rewriter{ unit, false, noBuffers, structs, paths, callees, refused, noReferences, mismatched }.statement(*function.body);
	}
	if (changed && !mismatched) {
		function.parameters = std::move(expanded);
		if (entry) {
			checkUniqueResourceSlots(function);
		}
	}
}

bool isMemberFunction(const FunctionDecl& function) {
	return !function.parameters.empty() && function.parameters[0].name == "this";
}

bool isOverloaded(const TranslationUnit& unit, const FunctionDecl& helper) {
	const std::string last = unqualifiedName(helper.name);
	return std::any_of(unit.helpers.begin(), unit.helpers.end(), [&](const FunctionDecl& other) {
			return !isMemberFunction(other) && unqualifiedName(other.name) == last
				&& (other.name != helper.name || !sameParameterTypes(other, helper));
		}) || std::any_of(unit.templates.begin(), unit.templates.end(), [&](const FunctionTemplate& declaration) {
			return declaration.memberOf.empty() && unqualifiedName(declaration.name) == last;
		});
}

// The helpers that take a struct of resources: those to expand, which have one definition, and the rest.
void findResourceCallees(const TranslationUnit& unit, ResourceCallees& callees, ResourceRefusals& refused) {
	for (const FunctionDecl& helper: unit.helpers) {
		std::set<std::pair<size_t, const StructDecl*>> positions;
		for (size_t i = 0; !isMemberFunction(helper) && i < helper.parameters.size(); ++i) {
			if (const StructDecl* decl = resourceParameterStruct(unit, helper.parameters[i], false)) {
				positions.insert({ i, decl });
			}
		}
		if (positions.empty()) {
			continue;
		}
		const std::string last = unqualifiedName(helper.name);
		// An expanded operator would take its members' operands, "pointer + int" among them.
		if (last.compare(0, 8, "operator") == 0) {
			refused[helper.name] = "it is an operator";
		} else if (isOverloaded(unit, helper)) {
			refused[helper.name] = "it is overloaded";
		} else {
			callees[helper.name] = std::move(positions);
		}
	}
}

// The helpers that take an argument buffer struct by reference, or one of data with [[id]] members, and have one
// definition.
ArgumentCallees findArgumentCallees(const TranslationUnit& unit) {
	ArgumentCallees callees;
	for (const FunctionDecl& helper: unit.helpers) {
		for (size_t i = 0; !isMemberFunction(helper) && i < helper.parameters.size(); ++i) {
			const StructDecl* decl = constantReferenceStruct(unit, helper.parameters[i]);
			if (decl && (argumentReferenceStruct(unit, helper.parameters[i]) || structHolds(unit, *decl, kHoldsIds))
				&& !isOverloaded(unit, helper)) {
				callees[helper.name][i] = &helper.parameters[i];
			}
		}
	}
	return callees;
}

// Leaves as written each helper whose body cannot be rewritten, or that some call passes something other than a
// struct it can be given the members of; the refusal is thrown only where such a struct is passed to it.
void refuseUnexpandable(TranslationUnit& unit, ResourceCallees& callees, ResourceRefusals& refused) {
	for (bool again = true; again;) {
		again = false;
		const auto mismatch = [](const FunctionDecl& caller) {
			return "a call in \"" + caller.name + "\" passes it something other than a by-value struct parameter";
		};
		const auto refuse = [&](const std::string& name, const std::string& why) {
			if (callees.erase(name)) {
				refused[name] = why;
				again = true;
			}
		};
		for (FunctionDecl& helper: unit.helpers) {
			std::set<std::string> mismatched;
			try {
				expandFunction(unit, helper, callees, refused, &mismatched);
			} catch (const CompileError& error) {
				refuse(helper.name, error.what());
			}
			for (const std::string& name: mismatched) {
				refuse(name, mismatch(helper));
			}
		}
		for (FunctionDecl& function: unit.functions) {
			if (!function.expansionError.empty()) {
				// An earlier pass gave up on it and left its body in pieces.
				continue;
			}
			std::set<std::string> mismatched;
			try {
				expandFunction(unit, function, callees, refused, &mismatched);
			} catch (const CompileError&) {
				// The rewrite proper throws it.
			}
			for (const std::string& name: mismatched) {
				refuse(name, mismatch(function));
			}
		}
	}
}

}

// Replaces each parameter that is a struct of resources taken by value by its members, so that numbering,
// reflection and SPIR-V are those of separate parameters. A struct with [[id]] is an argument buffer.
void expandResourceParameters(TranslationUnit& unit) {
	ResourceCallees callees;
	ResourceRefusals refused;
	findResourceCallees(unit, callees, refused);
	refuseUnexpandable(unit, callees, refused);
	for (FunctionDecl& function: unit.functions) {
		if (!function.expansionError.empty()) {
			continue;
		}
		try {
			expandFunction(unit, function, callees, refused, nullptr);
		} catch (const CompileError& error) {
			// An entry point --stage leaves out must not fail the module.
			function.expansionError = error.what();
		}
	}
	for (FunctionDecl& helper: unit.helpers) {
		// One left as written is not rewritten: what it cannot do is reported where it is reached.
		if (callees.count(helper.name)) {
			expandFunction(unit, helper, callees, refused, nullptr);
		}
	}
}

}
