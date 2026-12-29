#include "layout.h"

#include "lexer.h"

#include <algorithm>

namespace mslc {

// How many bytes a scalar takes in a buffer. A bool is one byte there, though
// SPIR-V gives OpTypeBool no size of its own.
uint32_t storageBytesOf(ScalarKind kind) {
	return kind == ScalarKind::Bool ? 1u : scalarBitWidth(kind) / 8;
}

VectorLayout vectorLayoutFor(uint32_t scalarBytes, uint32_t components) {
	return { (components == 3 ? 4u : components) * scalarBytes,
		(components >= 3 ? 4u : components) * scalarBytes };
}

// A packed vector is its components back to back, aligned as a component is: a
// packed_float3 is 12 bytes at any multiple of 4, where a float3 is 16 at a
// multiple of 16.
VectorLayout packedVectorLayoutFor(uint32_t scalarBytes, uint32_t components) {
	return { components * scalarBytes, scalarBytes };
}

// A matrix is its columns laid out as an array of column vectors, so a
// float3x3 is three 16-byte columns, 48 bytes, and not nine packed floats.
// The column's own size is the MatrixStride.
VectorLayout matrixLayoutFor(uint32_t scalarBytes, uint32_t columns, uint32_t rows) {
	const VectorLayout column = vectorLayoutFor(scalarBytes, rows);
	return { columns * column.size, column.alignment };
}

// The next multiple of the alignment at or after the offset, which is where
// a member of that alignment starts in a struct.
uint64_t alignTo(uint64_t offset, uint32_t alignment) {
	return (offset + alignment - 1) / alignment * alignment;
}

// The element a member is made of, before any array dimension: what Metal
// lays out for one scalar, vector or matrix of its type, or for a pointer or a
// texture or sampler handle. A struct element (given the unit that declares it) is the struct laid out whole.
VectorLayout elementLayout(const Type& type, const TranslationUnit* unit) {
	if (type.isPointer || type.resource != ResourceKind::None) {
		return { 8, 8 };
	}
	if (!type.namedType.empty() && unit) {
		return structElementLayout(type.namedType, *unit);
	}
	const uint32_t components = type.vectorWidth > 1 ? type.vectorWidth : 1;
	const uint32_t scalarBytes = storageBytesOf(type.storageScalar());
	return type.isMatrix() ? matrixLayoutFor(scalarBytes, type.matrixColumns, components)
		: type.isPacked ? packedVectorLayoutFor(scalarBytes, components)
		: vectorLayoutFor(scalarBytes, components);
}

// The byte step of each array dimension of a member, outermost first. An array
// steps by its element's size, which Metal has already rounded up to the
// element's alignment, so a float3[4] steps 16 and a float[4] steps 4.
std::vector<uint32_t> arrayStrides(const Type& type, const TranslationUnit* unit) {
	std::vector<uint32_t> lengths;
	if (type.arrayLength) {
		lengths.push_back(*type.arrayLength);
		lengths.insert(lengths.end(), type.innerArrayLengths.begin(), type.innerArrayLengths.end());
	}

	const VectorLayout element = elementLayout(type, unit);
	uint64_t stride = alignTo(element.size, element.alignment);
	if (stride > UINT32_MAX) {
		throw CompileError("an array member is larger than 4 GiB, which a buffer offset cannot hold");
	}
	std::vector<uint32_t> strides(lengths.size());
	for (size_t dimension = lengths.size(); dimension-- > 0;) {
		strides[dimension] = static_cast<uint32_t>(stride);
		stride *= lengths[dimension];
		if (stride > UINT32_MAX) {
			throw CompileError("an array member is larger than 4 GiB, which a buffer offset cannot hold");
		}
	}

	return strides;
}

// A member's size and alignment in a laid-out struct: its element's alignment,
// and the element's step times every dimension for an array.
VectorLayout memberLayout(const Type& type, const TranslationUnit* unit) {
	VectorLayout layout = elementLayout(type, unit);
	if (type.arrayLength) {
		const std::vector<uint32_t> strides = arrayStrides(type, unit);
		const uint64_t size = uint64_t(strides.front()) * *type.arrayLength;
		if (size > UINT32_MAX) {
			throw CompileError("an array member is larger than 4 GiB, which a buffer offset cannot hold");
		}
		layout.size = static_cast<uint32_t>(size);
	}

	return layout;
}

uint32_t fieldAlignment(const StructDecl& decl, const StructField& field, uint32_t typeAlignment) {
	return std::max(decl.isPacked || field.isPacked ? 1u : typeAlignment, field.alignment);
}

FieldPlacement placeFields(const StructDecl& decl, const std::function<FieldExtent(const StructField&)>& memberOf) {
	FieldPlacement placement;
	placement.offsets.resize(decl.fields.size());
	uint64_t offset = 0;
	for (size_t i = 0; i < decl.fields.size();) {
		const StructField& first = decl.fields[i];
		if (first.unionId == 0) {
			const FieldExtent member = memberOf(first);
			// A field's alignas raises where it starts and the struct's alignment, not an array's stride.
			const uint32_t alignment = fieldAlignment(decl, first, member.alignment);
			offset = alignTo(offset, alignment);
			placement.offsets[i++] = offset;
			offset += member.size;
			placement.alignment = std::max(placement.alignment, alignment);
			continue;
		}

		size_t end = i;
		uint32_t unionAlignment = 1;
		while (end < decl.fields.size() && decl.fields[end].unionId == first.unionId) {
			const StructField& member = decl.fields[end++];
			unionAlignment = std::max({ unionAlignment, fieldAlignment(decl, member, memberOf(member).alignment),
				member.alternativeAlignment, member.unionAlignment });
		}
		const uint64_t start = alignTo(offset, unionAlignment);
		uint64_t unionEnd = start;
		for (size_t alternative = i; alternative < end;) {
			uint64_t cursor = start;
			for (; alternative < end && decl.fields[alternative].alternative == decl.fields[i].alternative; ++alternative) {
				const StructField& field = decl.fields[alternative];
				const FieldExtent member = memberOf(field);
				const uint32_t memberAlignment = fieldAlignment(decl, field, member.alignment);
				cursor = alignTo(cursor, memberAlignment);
				placement.offsets[alternative] = cursor;
				cursor += member.size;
			}
			unionEnd = std::max(unionEnd, cursor);
			i = alternative;
		}
		offset = alignTo(unionEnd, unionAlignment);
		placement.alignment = std::max(placement.alignment, unionAlignment);
	}
	placement.alignment = std::max(placement.alignment, decl.alignment);
	// An empty struct is one byte, so two distinct objects have distinct addresses.
	placement.size = alignTo(std::max<uint64_t>(1, offset), placement.alignment);
	return placement;
}

StorageLayout storageLayoutOf(const StructDecl& decl, const std::function<FieldExtent(const StructField&)>& memberOf) {
	const FieldPlacement placed = placeFields(decl, memberOf);
	StorageLayout layout;
	layout.size = placed.size;
	layout.alignment = placed.alignment;
	layout.memberOf.resize(decl.fields.size());
	layout.inSlot.assign(decl.fields.size(), 0);
	for (size_t i = 0; i < decl.fields.size();) {
		const StructField& field = decl.fields[i];
		if (field.unionId == 0) {
			layout.memberOf[i] = layout.members.size();
			layout.members.push_back(field);
			layout.offsets.push_back(placed.offsets[i++]);
			continue;
		}

		size_t end = i;
		uint64_t start = placed.offsets[i];
		uint64_t finish = start;
		for (; end < decl.fields.size() && decl.fields[end].unionId == field.unionId; ++end) {
			start = std::min(start, placed.offsets[end]);
			finish = std::max(finish, placed.offsets[end] + memberOf(decl.fields[end]).size);
		}
		if (finish - start > UINT32_MAX) {
			throw CompileError("an anonymous union is larger than 4 GiB, which a buffer offset cannot hold");
		}
		StructField slot;
		slot.type.scalar = ScalarKind::UChar;
		slot.type.arrayLength = static_cast<uint32_t>(finish - start);
		slot.name = "";
		for (; i < end; ++i) {
			layout.memberOf[i] = layout.members.size();
			layout.inSlot[i] = placed.offsets[i] - start;
		}
		layout.members.push_back(std::move(slot));
		layout.offsets.push_back(start);
	}
	return layout;
}

namespace {

// A struct's size and alignment, which a nested member and an array of it both take whole.
struct TypeLayout {
	uint64_t size;
	uint32_t alignment;
};

TypeLayout layoutOf(const Type& type, const TranslationUnit& unit, unsigned depth);

TypeLayout structLayoutOf(const std::string& name, const TranslationUnit& unit, unsigned depth) {
	const StructDecl* decl = unit.findStruct(name);
	if (!decl) {
		throw CompileError("sizeof of \"" + name + "\", which is not a struct this source has declared "
			"in full");
	}
	if (depth > 32) {
		throw CompileError("sizeof of \"" + name + "\" nests structs too deeply");
	}

	const FieldPlacement placed = placeFields(*decl, [&](const StructField& field) {
		const TypeLayout member = layoutOf(field.type, unit, depth + 1);
		return FieldExtent{ member.size, member.alignment };
	});
	return { placed.size, placed.alignment };
}

TypeLayout layoutOf(const Type& type, const TranslationUnit& unit, unsigned depth) {
	TypeLayout element{ 0, 1 };
	if (type.isPointer || type.resource != ResourceKind::None) {
		// A texture or a sampler is a handle of one pointer's size (Apple: 8).
		element = { 8, 8 };
	} else if (!type.namedType.empty()) {
		element = structLayoutOf(type.namedType, unit, depth);
	} else if (type.scalar == ScalarKind::Void) {
		throw CompileError("sizeof of void");
	} else {
		const VectorLayout vector = elementLayout(type);
		element = { vector.size, vector.alignment };
	}

	// An aligned typedef or enum keeps its size, so an array of it does not end on its alignment: Apple pads each
	// dimension to it (float aligned to 16: sizeof(f16[5]) is 32, sizeof(f16[2][3]) is 32).
	const uint32_t aligned = type.isPointer ? 0 : type.aligned;
	if (aligned) {
		element.alignment = aligned;
	}

	// An array steps by its element's size, which otherwise already ends on its alignment.
	uint64_t size = element.size;
	if (type.arrayLength) {
		std::vector<uint32_t> lengths{ *type.arrayLength };
		lengths.insert(lengths.end(), type.innerArrayLengths.begin(), type.innerArrayLengths.end());
		for (auto length = lengths.rbegin(); length != lengths.rend(); ++length) {
			if (*length != 0 && size > (uint64_t(1) << 61) / *length) {
				throw CompileError("sizeof of an array too large to count");
			}
			size *= *length;
			if (aligned) {
				size = (size + aligned - 1) / aligned * aligned;
			}
		}
	}
	return { size, element.alignment };
}

}

void requireSizeGiven(const Type& type, const TranslationUnit& unit) {
	if (!type.isPointer && unit.holdsInterpolant(type.namedType)) {
		throw CompileError("sizeof and alignof of " + typeName(type) + " are not lowered: it is or holds an "
			"interpolant, which has no specified size");
	}
}

uint64_t alignofType(const Type& type, const TranslationUnit& unit) {
	return layoutOf(type, unit, 0).alignment;
}

uint64_t sizeofType(const Type& type, const TranslationUnit& unit) {
	return layoutOf(type, unit, 0).size;
}

VectorLayout structElementLayout(const std::string& name, const TranslationUnit& unit) {
	const TypeLayout layout = structLayoutOf(name, unit, 0);
	if (layout.size > UINT32_MAX) {
		throw CompileError("struct \"" + name + "\" is larger than 4 GiB, which a buffer offset cannot hold");
	}
	return { static_cast<uint32_t>(layout.size), layout.alignment };
}

}
