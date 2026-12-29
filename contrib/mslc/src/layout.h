#pragma once

#include "ast.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace mslc {

// How Metal lays types out in memory, shared by the buffer layout in sema and the sizeof
// the parser folds, so the two cannot disagree.

// Where a member sits in a Metal struct, and how far an array of the struct
// steps. Metal puts a float3 at the next multiple of 16 even though it holds
// 12, and steps 16 too, so a float after it starts at 16 rather than 12.
// indium's own lighting test relies on that: the host side declares
// normalMatrix as "float normalMatrix[3][4]", a 176-byte struct whose matrix
// has 16-byte columns.
struct VectorLayout {
	uint32_t size;
	uint32_t alignment;
};

uint32_t storageBytesOf(ScalarKind kind);
VectorLayout vectorLayoutFor(uint32_t scalarBytes, uint32_t components);
VectorLayout packedVectorLayoutFor(uint32_t scalarBytes, uint32_t components);
VectorLayout matrixLayoutFor(uint32_t scalarBytes, uint32_t columns, uint32_t rows);
uint64_t alignTo(uint64_t offset, uint32_t alignment);
// A struct-typed member is laid out whole when the unit that declares it is given, and has no layout
// of its own here without it.
VectorLayout elementLayout(const Type& type, const TranslationUnit* unit = nullptr);
std::vector<uint32_t> arrayStrides(const Type& type, const TranslationUnit* unit = nullptr);
VectorLayout memberLayout(const Type& type, const TranslationUnit* unit = nullptr);

// Where the fields of a struct sit: each one's offset, the struct's size rounded up to its alignment, and that
// alignment. memberOf gives a field's own size and alignment. The members of an anonymous union all start at its
// offset, and it is as big as its largest alternative.
struct FieldPlacement {
	std::vector<uint64_t> offsets;
	uint64_t size = 0;
	uint32_t alignment = 1;
};
struct FieldExtent {
	uint64_t size;
	uint32_t alignment;
};
// The alignment a field starts at: its type's, raised by its alignas; packed (on it or on its struct) leaves the alignas alone.
uint32_t fieldAlignment(const StructDecl& decl, const StructField& field, uint32_t typeAlignment);
FieldPlacement placeFields(const StructDecl& decl, const std::function<FieldExtent(const StructField&)>& memberOf);

// The members a struct has in a buffer: its fields, with each anonymous union's members replaced by one byte array
// the size of the union, which they are read and written through at their byte offset in it (inSlot). The fields of a
// struct without a union are its members, in order.
struct StorageLayout {
	std::vector<StructField> members;
	std::vector<uint64_t> offsets;
	uint64_t size = 0;
	uint32_t alignment = 1;
	// By field of the declaration: its member, and where it starts inside that member.
	std::vector<size_t> memberOf;
	std::vector<uint64_t> inSlot;
	// By field: packed put it where a SPIR-V member of its type cannot be (an offset or a struct alignment that
	// is not a multiple of the type's), so it is stored as bytes and read through a pointer aligned to 1.
	std::vector<bool> unaligned;
};
StorageLayout storageLayoutOf(const StructDecl& decl, const std::function<FieldExtent(const StructField&)>& memberOf);

// A struct's size, rounded up to its alignment, and that alignment: how it sits as a member of another
// struct or as an array element.
VectorLayout structElementLayout(const std::string& name, const TranslationUnit& unit);

// What sizeof gives a type: its size with Metal's alignment and tail padding, a struct as
// big as its members laid out in order rounded up to its own alignment, a pointer 8 bytes.
// Throws a CompileError for a type with no size here (a texture or sampler, an empty or
// undeclared struct, void), so a refusal stands in for a guess.
uint64_t sizeofType(const Type& type, const TranslationUnit& unit);

// What alignof gives a type: the alignment sizeofType pads to, so a float3 is 16 and a struct its widest member's.
uint64_t alignofType(const Type& type, const TranslationUnit& unit);

// The specification gives an interpolant no size, so sizeof and alignof of one, or of a struct that holds one,
// are refused: the layout mslc would fold is that of its own hidden member.
void requireSizeGiven(const Type& type, const TranslationUnit& unit);

}
