#include "sema/emitter.h"

namespace mslc {

Id Emitter::constantU32(uint32_t value) {
	return _builder.emitDeclTyped(spirv::OpConstant, _uintType, { value });
}

Id Emitter::constantU64(uint64_t value) {
	return _builder.emitDeclTyped(spirv::OpConstant, _types.scalar(ScalarKind::ULong),
		{ static_cast<uint32_t>(value), static_cast<uint32_t>(value >> 32) });
}

Id Emitter::declaredTypeOf(const Type& type) {
	if (type.isMesh || type.isMeshGridProperties) {
		return _uintType;
	}
	// A pointer and an array are not one value each, and answering with the
	// base type says something narrower than the type that was asked about. A
	// *local* of one of them is then declared as a base, and its initialiser is
	// converted to that base and stored, so "float[2] v;" became one float and
	// "float *p = 0;" wrote a float 0.0 into a pointer. Both validate, and both
	// read as nonsense afterwards.
	//
	// The check is in the local path and not here, because a buffer parameter
	// is a pointer by definition: that is how every parameter reaches the
	// binding-0 block, and the base type is exactly what a member of it has to
	// point at. This function answers the value a type denotes, which for a
	// pointer is its pointee, and refusing it here would refuse every buffer.
	// An array<T, N> is a value of its array type; a T[N] has only its elements as values.
	if (type.isStdArray && type.arrayLength && !type.isPointer) {
		return arrayTypeOf(type);
	}

	// A uint holding 0 or 1 (Type::storageScalar).
	if (type.isAtomic && type.scalar == ScalarKind::Bool) {
		return _uintType;
	}
	// A threadgroup atomic_float is its bits in a uint: its add is a compare-exchange loop, which needs no
	// float atomic feature, and Workgroup storage has no pointer bitcast to reach the float as a uint.
	if (type.isAtomic && type.scalar == ScalarKind::Float && type.addressSpace == AddressSpace::Threadgroup) {
		return _uintType;
	}

	if (!type.namedType.empty()) {
		const Id id = _types.valueStruct(type.namedType);
		if (id == InvalidId) {
			throw CompileError("undeclared type \"" + type.namedType + "\"");
		}

		return id;
	}

	if (type.isMatrix()) {
		return _types.matrix(type.scalar, type.matrixColumns, type.vectorWidth);
	}

	if (type.vectorWidth > 1) {
		return _types.vector(type.scalar, type.vectorWidth);
	}

	return _types.scalar(type.scalar);
}


// The type an integer operand is promoted to: int, keeping the operand's shape.
// The caller has already established that the operand is narrower than int, so
// the only thing left to know is whether it is a vector.
Id Emitter::promotedTo(uint32_t components) const {
	return components > 1
		? _types.vector(ScalarKind::Int, components)
		: _types.scalar(ScalarKind::Int);
}

Id Emitter::loadFrom(Id pointer, Id pointeeType) {
	const Id loaded = _builder.emitTyped(spirv::OpLoad, pointeeType, { pointer });
	if (_nonUniformIds.count(pointer)) {
		markNonUniform(loaded);
	}
	return loaded;
}

// A load or store through a PhysicalStorageBuffer pointer must carry the
// Aligned memory operand; spirv-val rejects the module without it. There is
// no exemption for an aggregate: the VUID is about the access, not the type
// it accesses, and a float3 element is the first aggregate load mslc emits.
std::vector<uint32_t> Emitter::alignedOperands(Id pointer, Id pointeeType) const {
	// The bytes of an unaligned member are read and written as bytes, which is all the alignment they have.
	const auto bytes = _byteAddresses.find(pointer);
	if ((bytes != _byteAddresses.end() && !_types.hasStorageForm(bytes->second)) || _unalignedBools.count(pointer) > 0) {
		return { static_cast<uint32_t>(spirv::MemoryAccess::Aligned), 1u };
	}
	return { static_cast<uint32_t>(spirv::MemoryAccess::Aligned),
		_types.alignmentOf(pointeeType, _packedAddresses.count(pointer) > 0) };
}

bool Emitter::isByteStorage(Id type) const {
	return _types.byteSlotBytes(type) != 0 || _types.byteSlotBytes(_types.arrayElement(type)) != 0;
}

// OpBitcast between a vector of bytes and a scalar puts the lower-numbered byte in the lower-order bits, which
// is the order the buffer holds them in. Eight bytes go through two words, a vector having at most four lanes.
Id Emitter::scalarFromBytes(Id bytes, Id type) {
	const Id byteType = _types.scalar(ScalarKind::UChar);
	const uint32_t count = _types.byteSlotBytes(_builder.typeOf(bytes));
	if (count == 0 || count * 8 != _types.bitWidth(type) || _types.vectorWidth(type) != 1) {
		throw CompileError("the bytes of an unaligned member are read as a value of another size");
	}
	std::vector<uint32_t> parts;
	for (uint32_t i = 0; i < count; ++i) {
		parts.push_back(_builder.emitTyped(spirv::OpCompositeExtract, byteType, { bytes, i }));
	}
	if (count == 1) {
		return type == byteType ? parts[0] : _builder.emitTyped(spirv::OpBitcast, type, { parts[0] });
	}
	if (count == 8) {
		const Id quad = _types.vector(ScalarKind::UChar, 4);
		const Id low = _builder.emitTyped(spirv::OpCompositeConstruct, quad, { parts[0], parts[1], parts[2], parts[3] });
		const Id high = _builder.emitTyped(spirv::OpCompositeConstruct, quad, { parts[4], parts[5], parts[6], parts[7] });
		return _builder.emitTyped(spirv::OpBitcast, type, { _builder.emitTyped(spirv::OpCompositeConstruct,
			_types.vector(ScalarKind::UInt, 2), { _builder.emitTyped(spirv::OpBitcast, _uintType, { low }),
				_builder.emitTyped(spirv::OpBitcast, _uintType, { high }) }) });
	}
	return _builder.emitTyped(spirv::OpBitcast, type,
		{ _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::UChar, count), parts) });
}

Id Emitter::scalarToBytes(Id value, Id slotType) {
	const Id byteType = _types.scalar(ScalarKind::UChar);
	const Id type = _builder.typeOf(value);
	const uint32_t count = _types.byteSlotBytes(slotType);
	if (count == 0 || count * 8 != _types.bitWidth(type) || _types.vectorWidth(type) != 1) {
		throw CompileError("a value is written to the bytes of an unaligned member of another size");
	}
	std::vector<uint32_t> parts;
	const auto split = [&](Id lanes, uint32_t width) {
		for (uint32_t i = 0; i < width; ++i) {
			parts.push_back(_builder.emitTyped(spirv::OpCompositeExtract, byteType, { lanes, i }));
		}
	};
	if (count == 1) {
		parts.push_back(type == byteType ? value : _builder.emitTyped(spirv::OpBitcast, byteType, { value }));
	} else if (count == 8) {
		const Id words = _builder.emitTyped(spirv::OpBitcast, _types.vector(ScalarKind::UInt, 2), { value });
		for (uint32_t word = 0; word < 2; ++word) {
			split(_builder.emitTyped(spirv::OpBitcast, _types.vector(ScalarKind::UChar, 4),
				{ _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { words, word }) }), 4);
		}
	} else {
		split(_builder.emitTyped(spirv::OpBitcast, _types.vector(ScalarKind::UChar, count), { value }), count);
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, slotType, parts);
}

Id Emitter::packedVectorAddress(Id storageAddress, Id vectorType) {
	// A packed bfloat vector keeps its array of ushort: there is no vector of bfloat to view it as.
	if (_types.isBFloatVector(vectorType)) {
		_packedAddresses.insert(storageAddress);
		return boolAddress(storageAddress, vectorType);
	}
	const Id address = _builder.emitTyped(spirv::OpBitcast,
		_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, vectorType), { storageAddress });
	_packedAddresses.insert(address);
	return address;
}

Id Emitter::boolAddress(Id storageAddress, Id boolType) {
	_byteAddresses.emplace(storageAddress, boolType);
	return storageAddress;
}

Id Emitter::valueTypeAt(Id address) const {
	const auto bytes = _byteAddresses.find(address);
	return bytes != _byteAddresses.end() ? bytes->second
		: _types.pointeeOf(_builder.typeOf(address));
}

// A byte, or an array of bytes, as the bool or bool vector it holds: a lane is
// true when its byte is not zero. Apple leaves a byte other than 0 or 1
// undefined; a nonzero byte is true here.
Id Emitter::boolFromStorage(Id bytes, Id boolType) {
	if (_types.isBFloat(boolType)) {
		return bfloatFromBits(bytes);
	}
	if (_types.isBFloatVector(boolType)) {
		std::vector<uint32_t> lanes;
		for (uint32_t lane = 0; lane < _types.vectorWidth(boolType); ++lane) {
			lanes.push_back(bfloatFromBits(_builder.emitTyped(spirv::OpCompositeExtract,
				_types.scalar(ScalarKind::UShort), { bytes, lane })));
		}
		return _builder.emitTyped(spirv::OpCompositeConstruct, boolType, lanes);
	}
	const uint32_t width = _types.vectorWidth(boolType);
	if (width == 1) {
		return convert(bytes, _builder.typeOf(bytes), boolType);
	}

	const Id byteType = _types.scalar(ScalarKind::UChar);
	const Id laneType = _types.scalar(ScalarKind::Bool);
	std::vector<uint32_t> lanes;
	for (uint32_t lane = 0; lane < width; ++lane) {
		const Id byte = _builder.emitTyped(spirv::OpCompositeExtract, byteType, { bytes, lane });
		lanes.push_back(convert(byte, byteType, laneType));
	}

	return _builder.emitTyped(spirv::OpCompositeConstruct, boolType, lanes);
}

// A bool or bool vector as the byte or bytes a buffer holds: 1 for true, 0
// for false, never the bool's own bits.
Id Emitter::boolToStorage(Id value) {
	const Id boolType = _builder.typeOf(value);
	if (_types.isBFloat(boolType)) {
		return bfloatBits(value);
	}
	if (_types.isBFloatVector(boolType)) {
		std::vector<uint32_t> lanes;
		for (uint32_t lane = 0; lane < _types.vectorWidth(boolType); ++lane) {
			lanes.push_back(bfloatBits(_builder.emitTyped(spirv::OpCompositeExtract,
				_types.scalar(ScalarKind::BFloat), { value, lane })));
		}
		return _builder.emitTyped(spirv::OpCompositeConstruct, _types.boolStorage(boolType), lanes);
	}
	const uint32_t width = _types.vectorWidth(boolType);
	const Id byteType = _types.scalar(ScalarKind::UChar);
	if (width == 1) {
		return convert(value, boolType, byteType);
	}

	const Id laneType = _types.scalar(ScalarKind::Bool);
	std::vector<uint32_t> lanes;
	for (uint32_t lane = 0; lane < width; ++lane) {
		const Id flag = _builder.emitTyped(spirv::OpCompositeExtract, laneType, { value, lane });
		lanes.push_back(convert(flag, laneType, byteType));
	}

	return _builder.emitTyped(spirv::OpCompositeConstruct,
		_types.boolStorage(boolType), lanes);
}

Id Emitter::loadFromBuffer(Id pointer, Id pointeeType) {
	const auto bytes = _byteAddresses.find(pointer);
	const Id alignedType = bytes == _byteAddresses.end() ? pointeeType : bytes->second;
	const Id loadedType = bytes == _byteAddresses.end()
		? pointeeType : _types.pointeeOf(_builder.typeOf(pointer));
	std::vector<uint32_t> operands = alignedOperands(pointer, alignedType);
	operands.insert(operands.begin(), pointer);
	const Id loaded = _builder.emitTyped(spirv::OpLoad, loadedType, operands);
	return bytes == _byteAddresses.end() ? loaded
		: _types.hasStorageForm(bytes->second) ? boolFromStorage(loaded, bytes->second) : convert(loaded, loadedType, bytes->second);
}

void Emitter::storeIntoBuffer(Id pointer, Id value) {
	const Id pointeeType = valueTypeAt(pointer);
	if (_byteAddresses.count(pointer) > 0) {
		value = _types.hasStorageForm(pointeeType) ? boolToStorage(value)
			: convert(value, _builder.typeOf(value), _types.pointeeOf(_builder.typeOf(pointer)));
	}

	// Inserted one at a time: insert(pos, a, b) with two integers is the
	// count-and-value overload, which would insert a copies of b.
	std::vector<uint32_t> operands = alignedOperands(pointer, pointeeType);
	operands.insert(operands.begin(), pointer);
	operands.insert(operands.begin() + 1, value);
	_builder.emit(spirv::OpStore, operands);
}

// The buffer's own pointer, loaded from its member of the binding-0 block.
// Loaded once per parameter: the load is what turns the address indium wrote
// into a pointer the access chain can walk.
Id Emitter::bufferBase(const Binding& binding) {
	// A helper's device or constant pointer parameter holds the pointer as
	// its own parameter value; there is no address-block member to load.
	if (binding.ownAddress) {
		return binding.id;
	}
	const auto cached = _bufferBases.find(binding.memberIndex);
	if (cached == _bufferBases.end()) {
		throw CompileError("no address was loaded for this buffer, so it cannot be used");
	}

	return cached->second;
}

// The laid-out element type of a device or constant pointer's pointee, and the
// { T runtime_array[] } struct the pointer is to. A named struct element is the
// laid-out array-element form, not the value struct, exactly as an entry
// point's own buffer parameter is bound.
std::pair<Id, Id> Emitter::bufferParamTypes(const Type& type) {
	// A cast, local or helper parameter could copy an argument buffer's struct whole, which would move its data and
	// not its textures and samplers.
	if (const StructDecl* decl = type.namedType.empty() ? nullptr : _unit.findStruct(type.namedType)) {
		if (!_options.argumentBuffersTier2 || !isArgumentBufferStruct(_unit, *decl)) {
			requireNoResourceMembers(*decl);
		}
	}
	const Id pointee = type.namedType.empty()
		? declaredTypeOf(type)
		: _types.arrayElementStruct(type.namedType);
	if (pointee == InvalidId) {
		throw CompileError("undeclared type \"" + type.namedType + "\"");
	}
	return { pointee, _types.blockStructFor(pointee, type.isPacked) };
}

// One element step of a pointer into a buffer: the address in bytes, plus the
// index times the element's Metal size, back into a pointer of the same
// pointee. The index is widened to 64 bits signed, so p - n walks backwards
// the way two's-complement address arithmetic does.
Id Emitter::elementStep(Id pointer, const Expression& index, Id pointeeType, uint32_t stride,
	bool negateOffset) {
	const Id u64 = _types.scalar(ScalarKind::ULong);
	const Id i64 = _types.scalar(ScalarKind::Long);
	const Id raw = emitExpression(index);
	if (_types.isFloat(_builder.typeOf(raw))) {
		throw CompileError("pointer arithmetic takes an integer, not a floating-point value");
	}
	Id widened = convert(raw, _builder.typeOf(raw), u64);
	if (negateOffset) {
		// A subtracted step is a negated one: sign the value, negate it, and
		// add it as the same 64-bit pattern, so address - n is the wraparound
		// addition a 64-bit address space makes correct.
		const Id signedValue = _builder.emitTyped(spirv::OpBitcast, i64, { widened });
		widened = _builder.emitTyped(spirv::OpBitcast, u64,
			{ _builder.emitTyped(spirv::OpSNegate, i64, { signedValue }) });
	}
	const Id bytes = _builder.emitTyped(spirv::OpIMul, u64, { widened, constantU64(stride) });
	const Id address = _builder.emitTyped(spirv::OpConvertPtrToU, u64, { pointer });
	const Id moved = _builder.emitTyped(spirv::OpIAdd, u64, { address, bytes });
	return _builder.emitTyped(spirv::OpConvertUToPtr,
		_types.pointer(spirv::StorageClass::PhysicalStorageBuffer, pointeeType), { moved });
}

// A struct is declared once as a value and once as a buffer's laid-out
// element, so a copy between a local and a buffer is two types for one struct.
// OpBitcast takes no struct, so the copy is member by member: the members are
// pulled out of the source and the target is built from them, with a packed
// vector turned between the array of components a laid-out struct stores and
// the vector a local holds.
// An array of one form as the same array of the other: the elements are the
// same type, and only the array types differ, by the stride a laid-out one has.
Id Emitter::convertArray(Id value, Id fromType, Id toType) {
	const Id fromElement = _types.arrayElement(fromType);
	const Id toElement = _types.arrayElement(toType);
	std::vector<uint32_t> elements;
	for (uint32_t i = 0; i < _types.arrayLength(fromType); ++i) {
		Id element = _builder.emitTyped(spirv::OpCompositeExtract, fromElement, { value, i });
		if (fromElement != toElement) {
			element = convertElement(element, fromElement, toElement);
		}
		elements.push_back(element);
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, toType, elements);
}

// An element of an array, where a packed vector or a bool vector is stored as an array of its components and held
// as a vector.
Id Emitter::convertElement(Id value, Id fromType, Id toType) {
	Id stored = InvalidId;
	uint32_t width = 0;
	const bool fromStored = _types.storedVector(fromType, stored, width) && _types.vectorWidth(toType) == width;
	const bool toStored = !fromStored && _types.storedVector(toType, stored, width)
		&& _types.vectorWidth(fromType) == width;
	if (!fromStored && !toStored) {
		return convert(value, fromType, toType);
	}
	const Id fromLane = fromStored ? stored : _types.componentOf(fromType);
	const Id toLane = toStored ? stored : _types.componentOf(toType);
	std::vector<uint32_t> lanes;
	for (uint32_t lane = 0; lane < width; ++lane) {
		const Id part = _builder.emitTyped(spirv::OpCompositeExtract, fromLane, { value, lane });
		lanes.push_back(convert(part, fromLane, toLane));
	}
	return _builder.emitTyped(spirv::OpCompositeConstruct, toType, lanes);
}

Id Emitter::convertStruct(Id value, const TypeTable::StructForm& from,
	const TypeTable::StructForm& to, Id toType) {
	if (from.name != to.name) {
		throw CompileError("the struct " + from.name + " is used where the struct " + to.name
			+ " is expected, and mslc converts no struct to another");
	}

	std::vector<uint32_t> members;
	for (size_t i = 0; i < from.declared.size(); ++i) {
		Id member = _builder.emitTyped(spirv::OpCompositeExtract, from.declared[i],
			{ value, static_cast<uint32_t>(i) });
		TypeTable::StructForm memberForm;

		if (from.declared[i] != to.declared[i]
			&& (_types.arrayElement(from.declared[i]) != InvalidId || isByteStorage(from.declared[i]) || isByteStorage(to.declared[i]))) {
			member = convert(member, from.declared[i], to.declared[i]);
		} else if (from.declared[i] != to.declared[i] && _types.structForm(from.declared[i], memberForm)) {
			member = convert(member, from.declared[i], to.declared[i]);
		} else if (from.declared[i] != to.declared[i] && _types.hasStorageForm(from.value[i])) {
			// A bool member is bytes in the laid-out form and a bool in the value
			// form, whichever way the copy goes.
			member = from.declared[i] == from.value[i]
				? boolToStorage(member) : boolFromStorage(member, from.value[i]);
		} else if (from.declared[i] != to.declared[i]) {
			const Id vector = from.value[i];
			const Id component = _types.componentOf(vector);
			const uint32_t width = _types.vectorWidth(vector);
			std::vector<uint32_t> parts;
			for (uint32_t lane = 0; lane < width; ++lane) {
				parts.push_back(_builder.emitTyped(spirv::OpCompositeExtract, component,
					{ member, lane }));
			}
			member = _builder.emitTyped(spirv::OpCompositeConstruct, to.declared[i], parts);
		}

		members.push_back(member);
	}

	return composeStruct(toType, members);
}

// The constant form of composeStruct.
Id Emitter::constantStruct(Id type, const std::vector<uint32_t>& parts) {
	return parts.empty() ? _builder.emitDeclTyped(spirv::OpConstantNull, type, { })
		: _builder.emitDeclTyped(spirv::OpConstantComposite, type, parts);
}

// An empty struct has no constituents to construct from, so it is its null value.
Id Emitter::composeStruct(Id type, const std::vector<uint32_t>& parts) {
	return parts.empty() ? _builder.emitDeclTyped(spirv::OpConstantNull, type, { })
		: _builder.emitTyped(spirv::OpCompositeConstruct, type, parts);
}

// For a use that takes a pixel data type neither as its ALU value nor as itself. convertImplicit is what
// stores a value into one.
void Emitter::refusePixel(Id type) {
	if (const StructDecl* decl = pixelOf(type)) {
		throw CompileError("this use of " + decl->name + " is not lowered");
	}
}

Id Emitter::convert(Id value, Id fromType, Id toType) {
	if (fromType == toType) {
		return value;
	}

	// The bytes of an unaligned member and its value: a scalar is one slot, a vector an array of one per component.
	if (_types.byteSlotBytes(fromType) != 0) {
		return scalarFromBytes(value, toType);
	}
	if (_types.byteSlotBytes(toType) != 0) {
		return scalarToBytes(value, toType);
	}
	if (const Id slot = _types.arrayElement(fromType); _types.byteSlotBytes(slot) != 0 && _types.vectorWidth(toType) > 1) {
		std::vector<uint32_t> lanes;
		for (uint32_t lane = 0; lane < _types.vectorWidth(toType); ++lane) {
			lanes.push_back(scalarFromBytes(_builder.emitTyped(spirv::OpCompositeExtract, slot, { value, lane }),
				_types.componentOf(toType)));
		}
		return _builder.emitTyped(spirv::OpCompositeConstruct, toType, lanes);
	}
	if (const Id slot = _types.arrayElement(toType); _types.byteSlotBytes(slot) != 0 && _types.vectorWidth(fromType) > 1) {
		std::vector<uint32_t> lanes;
		for (uint32_t lane = 0; lane < _types.vectorWidth(fromType); ++lane) {
			lanes.push_back(scalarToBytes(_builder.emitTyped(spirv::OpCompositeExtract, _types.componentOf(fromType),
				{ value, lane }), slot));
		}
		return _builder.emitTyped(spirv::OpCompositeConstruct, toType, lanes);
	}

	if (_types.holdsBFloat(fromType) || _types.holdsBFloat(toType)) {
		return convertBFloat(value, fromType, toType);
	}

	// An array of one layout as the same array of another (a stride differs between a buffer's
	// and a local's); a different length or element is no conversion.
	if (_types.arrayElement(fromType) != InvalidId || _types.arrayElement(toType) != InvalidId) {
		if (_types.arrayElement(fromType) == InvalidId || _types.arrayElement(toType) == InvalidId
			|| _types.arrayLength(fromType) != _types.arrayLength(toType)) {
			throw CompileError("an array is used where an array of another length or element type is expected");
		}
		return convertArray(value, fromType, toType);
	}

	TypeTable::StructForm fromForm;
	TypeTable::StructForm toForm;
	const bool fromStruct = _types.structForm(fromType, fromForm);
	const bool toStruct = _types.structForm(toType, toForm);
	if (fromStruct && toStruct) {
		return convertStruct(value, fromForm, toForm, toType);
	}
	// A pixel data type is used as its ALU value; only convertImplicit stores one.
	if (const StructDecl* from = pixelOf(fromType)) {
		return convert(pixelLoad(value, *from), pixelAluType(*from), toType);
	}
	refusePixel(toType);

	// A struct converts to another form of itself and to nothing else. A bool
	// keeps its own diagnostic below.
	if ((_types.structForm(fromType, fromForm) && !_types.isBool(toType))
		|| (_types.structForm(toType, toForm) && !_types.isBool(fromType))) {
		throw CompileError("a struct converts to another form of itself only");
	}

	// Every convert opcode takes a scalar or a vector, so a matrix of another
	// shape or component type, or a matrix where a scalar or vector belongs, has
	// no instruction to lower to.
	if (_types.matrixInfo(fromType) || _types.matrixInfo(toType)) {
		throw CompileError("a matrix is used where a value of another type is expected, "
			"and mslc converts no matrix to or from another type");
	}

	// A scalar is not a value of a vector type, and neither vector is a value
	// of the other's width, so there is no conversion between them:
	// OpFConvert and OpBitcast both reject a change of component count, and
	// OpCompositeConstruct would be a broadcast, which is what the arithmetic
	// path asks for explicitly and what an initialiser or a store does not
	// mean.
	const uint32_t fromWidth = _types.vectorWidth(fromType);
	const uint32_t toWidth = _types.vectorWidth(toType);
	if (fromWidth != toWidth && (fromWidth > 1 || toWidth > 1)) {
		throw CompileError(fromWidth == 1 || toWidth == 1
			? "a scalar cannot be converted to a vector"
			: "a vector of " + std::to_string(fromWidth) + " components cannot be "
				"converted to one of " + std::to_string(toWidth));
	}

	// No convert opcode takes a bool, scalar or vector. To a bool, C++ says
	// "not equal to zero", and a NaN is not equal to anything, so it is true:
	// the float compare is the unordered one. From a bool, true is one.
	const bool toBool = _types.isBool(toType);
	if (toBool || _types.isBool(fromType)) {
		if (_types.bitWidth(toBool ? fromType : toType) == 0) {
			throw CompileError("a bool converts to and from a numeric scalar or vector only");
		}

		return toBool
			? _builder.emitTyped(comparisonOpcode(BinaryOperator::NotEqual,
					_types.isFloat(fromType), false),
				toType, { value, _types.zero(fromType) })
			: _builder.emitTyped(spirv::OpSelect, toType,
				{ value, _types.one(toType), _types.zero(toType) });
	}

	// Integer and float conversions each have their own opcodes. OpBitcast is
	// a reinterpretation, which the spec permits only between operands of
	// equal width, so anything that changes a width is a convert instead.
	const bool fromFloat = _types.isFloat(fromType);
	const bool toFloat = _types.isFloat(toType);

	if (fromFloat && !toFloat) {
		const bool toSigned = _types.isSignedInt(toType);
		// MSL 8.6: a NaN converts to 0, where SPIR-V leaves the result undefined, so a NaN is replaced first
		// unless the value is a constant that is not one. The entry point's SignedZeroInfNanPreserve keeps the test.
		const bool half = _types.bitWidth(fromType) == 16;
		const auto literal = _builder.literalOf(value);
		if (!literal || (*literal & (half ? 0x7FFFu : 0x7FFFFFFFu)) > (half ? 0x7C00u : 0x7F800000u)) {
			const Id isNan = _builder.emitTyped(spirv::OpIsNan, _types.vector(ScalarKind::Bool, fromWidth), { value });
			value = _builder.emitTyped(spirv::OpSelect, fromType, { isNan, _types.zero(fromType), value });
		}
		return _builder.emitTyped(toSigned ? spirv::OpConvertFToS : spirv::OpConvertFToU, toType, { value });
	}

	if (!fromFloat && toFloat) {
		// The source's signedness picks the opcode: OpConvertUToF zero-extends
		// and OpConvertSToF sign-extends, so the wrong one turns every negative
		// int into a large positive float.
		return _builder.emitTyped(_types.isSignedInt(fromType)
				? spirv::OpConvertSToF : spirv::OpConvertUToF,
			toType, { value });
	}

	if (fromFloat) {
		if (_types.bitWidth(fromType) == 32 && _types.bitWidth(toType) == 16) {
			value = roundedForHalf(value, fromType);
		}
		return _builder.emitTyped(spirv::OpFConvert, toType, { value });
	}

	// An integer to an integer. OpBitcast is a reinterpretation, which is what
	// a change of signedness at the same width is, and the spec permits it only
	// at equal width. Across widths the opcode is the extension itself:
	// OpSConvert sign extends or truncates, OpUConvert zero extends or
	// truncates, and spirv-val requires the opcode to match the result type's
	// signedness.
	const uint32_t fromBits = _types.bitWidth(fromType);
	const uint32_t toBits = _types.bitWidth(toType);
	if (fromBits == toBits) {
		return _builder.emitTyped(spirv::OpBitcast, toType, { value });
	}

	const bool fromSigned = _types.isSignedInt(fromType);
	const bool toSigned = _types.isSignedInt(toType);

	// Truncation keeps the low bits whatever the signedness, so the result's
	// own signedness picks the opcode and the value survives.
	if (toBits < fromBits) {
		return _builder.emitTyped(toSigned ? spirv::OpSConvert : spirv::OpUConvert,
			toType, { value });
	}

	if (fromSigned == toSigned) {
		return _builder.emitTyped(fromSigned ? spirv::OpSConvert : spirv::OpUConvert,
			toType, { value });
	}

	// Widening across a change of signedness. The extension has to follow the
	// value being extended, not the type it ends up in, so the value goes to
	// a temporary of the source's signedness at the target width and is then
	// reinterpreted. Extending straight to the result type would zero extend
	// a negative short into a small positive ulong, or sign extend 65535u into
	// a negative int.
	const auto temporary = integerKind(toBits, fromSigned);
	if (!temporary) {
		throw CompileError("converting between integer widths mslc does not know "
			"is not lowered yet");
	}

	const Id widened = _builder.emitTyped(
		fromSigned ? spirv::OpSConvert : spirv::OpUConvert,
		_types.vector(*temporary, fromWidth), { value });
	return _builder.emitTyped(spirv::OpBitcast, toType, { widened });
}

// The conversion an initialiser or an assignment makes without a cast. Apple
// takes a scalar there and fills every component with it, and rejects a
// vector of another component type, so int2 does not become float2 or bool2
// until it is written as one.
Id Emitter::convertImplicit(Id value, Id toType) {
	const Id fromType = _builder.typeOf(value);
	// Where a value of another type is expected, a pixel data type is its ALU type T, and where a pixel
	// data type is expected the value converts to T and is stored (MSL 2.7, chapter 8).
	const StructDecl* from = pixelOf(fromType);
	const StructDecl* to = pixelOf(toType);
	if (to && from != to && (!from || pixelAluType(*from) == pixelAluType(*to))) {
		const Id given = pixelValue(value);
		const Id alu = pixelAluType(*to);
		if (_types.vectorWidth(_builder.typeOf(given)) > 1 && _builder.typeOf(given) != alu) {
			throw CompileError(to->name + " converts from its ALU type, not from another vector type");
		}
		return pixelStore(convertImplicit(given, alu), *to, toType);
	}
	TypeTable::StructForm form;
	if (from && !to && !_types.structForm(toType, form)) {
		if (_types.vectorWidth(toType) > 1 && toType != pixelAluType(*from)) {
			throw CompileError(from->name + " converts to its ALU type, not to another vector type");
		}
		return convertImplicit(pixelLoad(value, *from), toType);
	}
	if (_types.vectorWidth(fromType) == 1 && _types.vectorWidth(toType) > 1
		&& (_types.bitWidth(fromType) != 0 || _types.isBFloat(fromType))) {
		return broadcast(value, toType);
	}

	if (fromType != toType && _types.vectorWidth(fromType) > 1 && _types.vectorWidth(toType) > 1
		&& _types.vectorWidth(fromType) == _types.vectorWidth(toType)) {
		throw CompileError("a vector is not implicitly converted to a vector of another "
			"component type; write the conversion as a constructor");
	}

	return convert(value, fromType, toType);
}

// A condition, !, && and || take a numeric scalar and compare it with zero, as
// C++ does. A vector is no condition: Apple rejects one.
Id Emitter::asCondition(Id value) {
	if (_types.isBFloat(_builder.typeOf(value))) {
		value = bfloatToFloat(value);
	}
	const Id type = _builder.typeOf(value);
	if (type == _boolType) {
		return value;
	}

	if (_types.vectorWidth(type) > 1) {
		throw CompileError("a condition has to be a bool or a numeric scalar");
	}

	return convert(value, type, _boolType);
}

Id Emitter::emitCondition(const Expression& expression) {
	if (const std::optional<Id> truth = emitPointerTruth(expression)) {
		return *truth;
	}
	if (const Expression* lowered = lowerArrayPointers(expression)) {
		return emitCondition(*lowered);
	}
	return asCondition(emitNonComponent(expression, "a condition"));
}

Id Emitter::emitIdentifier(const Expression& expression) {
	// The entry point's own names first, then the module's: a constant declared
	// at file scope is not a parameter of the entry point that reads it.
	const Binding* found = findResourceBinding(expression.name, expression.fileScope);
	if (found && found->resourceStruct) {
		throw CompileError("\"" + expression.name + "\" is a " + found->resourceStruct->name + ", a struct of texture "
			"and sampler pointers, which is a set of names resolved while compiling and not a value: mslc takes "
			"its members, and passes it to a function by reference");
	}
	if (!found) {
		if (_functionConstants.count(expression.name)) {
			return functionConstantValue(expression.name, false);
		}
		const auto alias = _functionConstantDefinedAliases.find(expression.name);
		if (alias != _functionConstantDefinedAliases.end()) {
			_functionConstantDefinedReads[_helper ? _helper : _entryPoint].insert(alias->second);
			return functionConstantValue(alias->second, true);
		}
		if (_derivedFunctionConstants.count(expression.name)) {
			return derivedFunctionConstantValue(expression.name);
		}
		const auto constant = _constants.find(expression.name);
		if (constant != _constants.end()) {
			return constant->second.id;
		}

		// A parameter is free to be named after an MSL builtin: Blender's
		// compute_buffer_clear names one "position". Reporting the collision
		// here rather than in the parser is what lets the declaration win.
		if (isMSLBuiltinName(expression.name)) {
			throw CompileError("builtin function \"" + expression.name
				+ "\" is not supported yet");
		}

		if (isNullptr(expression)) {
			throw CompileError("nullptr is used as a value in a form mslc does not lower; a device or constant "
				"pointer takes it, and a condition or a comparison with a pointer");
		}

		throw CompileError("\"" + expression.name + "\" is not a parameter, local, constant "
			"or builtin mslc knows about");
	}

	const Binding& binding = *found;
	if (binding.pointeeMsl.isAtomic) {
		throw CompileError("the atomic \"" + expression.name + "\" cannot be read as an ordinary value; "
			"use atomic_load_explicit");
	}

	if (binding.elementPointer) {
		throw CompileError("the pointer \"" + expression.name + "\" is used as a value (a copy, a "
			"comparison or an arithmetic result kept in a local); mslc does not lower pointer "
			"values yet; index it, as " + expression.name + "[i]");
	}

	if (binding.pointeeMsl.isStdArray && binding.pointeeMsl.arrayLength && binding.isPointer && !binding.isBuffer
		&& binding.bufferPointeeType == InvalidId && isLocalStorage(binding.storageClass)) {
		return loadFrom(binding.id, binding.pointeeType);
	}

	// A reference to an array<T, N> in a buffer, used as a value: the whole array is copied out.
	if (binding.isBufferArrayReference()) {
		return convert(loadFromBuffer(binding.id, binding.pointeeType), binding.pointeeType,
			arrayTypeOf(binding.pointeeMsl));
	}

	if (binding.pointeeMsl.arrayLength && !binding.isBuffer && binding.bufferPointeeType == InvalidId) {
		throw CompileError("\"" + expression.name + "\" is an array, which is not a value: index it, as "
			+ expression.name + "[i]");
	}

	if (binding.pointeeMsl.resource != ResourceKind::None) {
		throw CompileError("\"" + expression.name + "\" is a " + typeName(binding.pointeeMsl)
			+ ", which mslc uses as the receiver of a texture call or as sample's sampler "
				"argument only");
	}

	// A buffer is reached through the address block, so the binding has no id
	// of its own to load, and loading it wrote an OpLoad of id 0.
	if (binding.bufferPointeeType != InvalidId) {
		if (binding.isBuffer) {
			throw CompileError("the buffer \"" + expression.name + "\" is used as a value (a comparison, a conversion "
				"to bool or a copy); mslc does not lower pointer values yet");
		}

		// A reference parameter names the one value its buffer holds, so its
		// use as a value reads the whole of it.
		const Id loaded = loadFromBuffer(bufferBase(binding), binding.pointeeType);
		const Id declared = declaredTypeOf(binding.pointeeMsl);
		return _builder.typeOf(loaded) == declared ? loaded : convertImplicit(loaded, declared);
	}

	if (!binding.isPointer) {
		return binding.id;
	}

	// A name bound to a pointer is an lvalue here: the expression's value
	// is what the pointer addresses, so load it. Index and member
	// expressions ask for the address itself, and go through the address
	// path instead.
	if (binding.storageClass == spirv::StorageClass::PhysicalStorageBuffer) {
		const Id inBuffer = loadFromBuffer(binding.id, binding.pointeeType);
		const Id declared = declaredTypeOf(binding.pointeeMsl);
		return _builder.typeOf(inBuffer) == declared ? inBuffer : convertImplicit(inBuffer, declared);
	}

	const Id loaded = loadFrom(binding.id, binding.pointeeType);

	if (binding.firstArrayElement) {
		return _builder.emitTyped(spirv::OpCompositeExtract, _types.scalar(ScalarKind::UInt), { loaded, 0u });
	}

	// A compute id is the leading lanes of its uvec3, in the declared
	// element type: "uint index [[thread_position_in_grid]]" is
	// GlobalInvocationId.x, and a ushort2 is its .xy narrowed.
	if (binding.leadingLanes > 0) {
		const Id narrowed = binding.leadingLanes == 1
			? _builder.emitTyped(spirv::OpCompositeExtract, _types.scalar(ScalarKind::UInt), { loaded, 0u })
			: binding.leadingLanes == 2
			? _builder.emitTyped(spirv::OpVectorShuffle,
				_types.vector(ScalarKind::UInt, 2), { loaded, loaded, 0u, 1u })
			: loaded;
		return convert(narrowed, _builder.typeOf(narrowed), declaredTypeOf(binding.pointeeMsl));
	}

	return loaded;
}

// A float about to be narrowed to half, already rounded where OpQuantizeToF16 is exact. NVIDIA's driver
// folds a narrowing and a widening into nothing, NoContraction and RoundingModeRTE notwithstanding, so
// float(half(x)) would be x. Outside the range of normal halves the value is kept: the quantize flushes
// denormals, and may round past the largest half to infinity.
Id Emitter::roundedForHalf(Id value, Id type) {
	const uint32_t width = _types.vectorWidth(type);
	const Id bools = width > 1 ? _types.vector(ScalarKind::Bool, width) : _boolType;
	constexpr uint32_t kFAbs = 4;
	const Id magnitude = glslInstruction(kFAbs, type, { value });
	const auto pick = [&](spirv::Opcode compare, float bound, Id inside) {
		const Id holds = _builder.emitTyped(compare, bools, { magnitude, packFloatConstant(type, bound) });
		return _builder.emitTyped(spirv::OpSelect, type, { holds, inside, value });
	};
	const Id quantized = _builder.emitTyped(spirv::OpQuantizeToF16, type, { value });
	return pick(spirv::OpFOrdGreaterThanEqual, 0x1p-14f, pick(spirv::OpFOrdLessThanEqual, 65504.0f, quantized));
}

} // namespace mslc
