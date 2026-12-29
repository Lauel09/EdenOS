#pragma once

#include "ast.h"
#include "layout.h"
#include "spirv.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace mslc {

// A SPIR-V type the emitter has already declared, tracked so that a repeated
// type is declared once. Metal and SPIR-V spell types differently often enough
// that the emitter needs this cache rather than re-deriving per use.
class TypeTable {
	spirv::Builder& _builder;
	const TranslationUnit& _unit;
	bool _argumentBuffersTier2;

	std::map<uint32_t, spirv::Id> _scalars;
	std::map<spirv::Id, uint32_t> _widthOfScalar;
	std::map<std::pair<uint32_t, uint32_t>, spirv::Id> _vectors;
	std::map<spirv::Id, uint32_t> _widthOfVector;

public:
	struct MatrixInfo {
		ScalarKind scalar;
		uint32_t columns;
		uint32_t rows;
		// The column vector type, which is what indexing a matrix yields.
		spirv::Id column;
	};

private:
	std::map<std::tuple<uint32_t, uint32_t, uint32_t>, spirv::Id> _matrices;
	std::map<spirv::Id, MatrixInfo> _matrixInfo;
	std::map<std::pair<spirv::Id, uint32_t>, spirv::Id> _arrays;
	std::map<spirv::Id, spirv::Id> _arrayElement;
	std::map<spirv::Id, uint32_t> _arrayLengths;
	std::map<std::tuple<spirv::Id, uint32_t, uint32_t>, spirv::Id> _laidOutArrays;
	std::map<std::pair<spirv::StorageClassValue, spirv::Id>, spirv::Id> _pointers;
	std::map<std::string, spirv::Id> _structs;
	std::map<std::string, spirv::Id> _valueStructs;
	// Value structs, and arrays of them, that hold a pointer into a buffer.
	std::set<spirv::Id> _holdingPointers;
	std::map<std::string, spirv::Id> _elementStructs;
	std::map<std::string, spirv::Id> _allBytesStructs;
	// The size in bytes of each array-element struct, which is the stride an
	// array of that struct steps by.
	std::map<spirv::Id, uint32_t> _structSizes;
	std::map<std::pair<spirv::Id, bool>, spirv::Id> _blockStructs;
	// The stride each block struct's runtime array was decorated with, in bytes:
	// the Metal size of the element, which pointer arithmetic scales by.
	std::map<std::pair<spirv::Id, bool>, uint32_t> _blockStrides;
	std::map<spirv::Id, spirv::Id> _matrixReferenceStructs;
	std::map<spirv::Id, spirv::Id> _bufferPointers;

	std::map<std::pair<uint32_t, uint32_t>, spirv::Id> _packedStorage;
	bool _storage8Declared = false;
	std::map<uint32_t, spirv::Id> _byteSlots;
	std::map<spirv::Id, uint32_t> _byteSlotBytes;
	mutable std::map<std::string, uint32_t> _storageAlignments;

	spirv::Id _voidType = spirv::InvalidId;
	std::map<std::tuple<ResourceKind, ScalarKind, bool, bool>, spirv::Id> _images;
	std::map<std::tuple<ResourceKind, ScalarKind, bool, bool>, spirv::Id> _sampledImages;
	spirv::Id _samplerType = spirv::InvalidId;
	std::map<std::tuple<ResourceKind, ScalarKind, bool>, spirv::Id> _storageImages;
	std::map<ScalarKind, spirv::Id> _subpassImages;
	bool _storageReadDeclared = false;
	bool _storageWriteDeclared = false;
	std::set<uint32_t> _capabilities;

	// A matrix member of a laid-out struct needs ColMajor and MatrixStride, which
	// SPIR-V only allows on a struct member, so every struct with an Offset on a
	// matrix member goes through this. Does nothing for any other member type.
	void decorateMatrixMember(spirv::Id structure, uint32_t member, spirv::Id type);

	// allBytes: the form a struct has as an unaligned member of a packed one, with every member that needs an
	// alignment stored as bytes.
	std::vector<spirv::Id> storageTypesFor(const std::string& name, bool allBytes,
		const std::vector<spirv::Id>& valueTypes);

public:
	TypeTable(spirv::Builder& builder, const TranslationUnit& unit, bool argumentBuffersTier2):
		_builder(builder), _unit(unit), _argumentBuffersTier2(argumentBuffersTier2) {}

	spirv::Id voidType();
	spirv::Id scalar(ScalarKind kind);
	std::optional<ScalarKind> scalarKindOf(spirv::Id type) const;
	spirv::Id vector(ScalarKind kind, uint32_t width);
	spirv::Id pointer(spirv::StorageClassValue storageClass, spirv::Id pointee);
	spirv::Id matrix(ScalarKind kind, uint32_t columns, uint32_t rows);
	// A fixed-length array of element, in Function storage, so it carries no stride.
	spirv::Id array(spirv::Id element, uint32_t length);
	// An array of element whose length is the given constant id, which may be a specialization
	// constant. Not cached, and arrayLength() answers 0 for it.
	spirv::Id arrayOfLengthId(spirv::Id element, spirv::Id lengthId);
	// The element type of an array this table made, or InvalidId for anything else.
	spirv::Id arrayElement(spirv::Id type) const;
	// The length of an array this table made, or 0 for anything else.
	uint32_t arrayLength(spirv::Id type) const;
	// An array of element with the given byte stride, as a laid-out struct holds one.
	spirv::Id laidOutArray(spirv::Id element, uint32_t length, uint32_t stride);

	// The image a texture2d, texturecube, texture3d or texture2d_array of float or
	// half is declared as: a float sampled type, sampled by a sampler (Sampled 1),
	// format Unknown and depth unspecified, in Dim 2D, Cube or 3D (2D Arrayed for
	// texture2d_array), which is what Iridium declares (indium
	// src/iridium/air.cpp:771-785). The component type is not in the image type;
	// a half texture's samples are narrowed after the lookup.
	spirv::Id image(ResourceKind kind, ScalarKind sampledType, bool depth, bool multisampled);
	// Declares a capability once, whichever image type first needs it.
	void requireCapability(spirv::CapabilityValue capability);
	spirv::Id imageOf(ResourceKind kind, ScalarKind sampledType, uint32_t sampled, bool depth, bool multisampled,
		spirv::ImageFormatValue format = spirv::ImageFormat::Unknown);
	// The storage image (Sampled 2, format Unknown) a texture of any access but
	// sample is declared as, with a uint or a float sampled type; a half texture
	// is a float image narrowed after the read, as for a sampled one. Iridium
	// declares every non-sample texture this way (indium src/iridium/air.cpp:772).
	// With atomic, the image has the one-channel 32-bit format (R32ui or R32i) Vulkan requires of an image an
	// atomic reaches, so the view bound to it has to have that format.
	spirv::Id storageImage(ResourceKind kind, TextureAccess access, ScalarKind element, bool atomic = false);
	// An input attachment of the given sampled scalar, which is how Vulkan reads the
	// framebuffer at the fragment's own pixel.
	spirv::Id subpassImage(ScalarKind element);
	spirv::Id samplerType();
	spirv::Id sampledImage(ResourceKind kind, ScalarKind sampledType, bool depth, bool multisampled);

	// How a packed vector of the given type is stored in a laid-out struct or
	// buffer: an array of its components, strided by the component's size.
	spirv::Id packedStorage(ScalarKind kind, uint32_t width);
	// The component type and count of what packedStorage made; false for any other type.
	bool storedVector(spirv::Id type, spirv::Id& component, uint32_t& width);

	// How a bool or a bool vector is held in a buffer: a byte, or an array of
	// bytes, one per lane. Declares the 8-bit storage capability the first time.
	spirv::Id boolStorage(spirv::Id boolType);
	void requireByteStorage();

	// The shape of a matrix, or null when the id is not a matrix this table
	// created.
	const MatrixInfo* matrixInfo(spirv::Id type) const;

	// What kind of type an id is. The table knows these because it created
	// them, which is why they are asked here rather than inferred at each use
	// site from an AST that does not carry resolved types.
	// The type a pointer type points at, or InvalidId when the id is not a
	// pointer this table created. An assignment needs this to know what type a
	// store's value must have.
	spirv::Id pointeeOf(spirv::Id pointerType) const;

	// The storage class of a pointer type, or InvalidId when the id is not a
	// pointer this table created. Asking is not the same as building a pointer
	// type to compare against, which would declare one as a side effect.
	std::optional<spirv::StorageClassValue> storageClassOf(spirv::Id pointerType) const;

	bool isFloat(spirv::Id type) const;
	// Whether a half has been declared, which is when the module needs Float16 behaviour pinned.
	bool declaresHalf() const { return _scalars.count(static_cast<uint32_t>(ScalarKind::Half)) != 0; }
	bool isBool(spirv::Id type) const;
	bool isBFloat(spirv::Id type) const {
		const auto found = _scalars.find(static_cast<uint32_t>(ScalarKind::BFloat));
		return found != _scalars.end() && found->second == type;
	}
	bool isBFloatVector(spirv::Id type) const;
	bool holdsBFloat(spirv::Id type) const { return isBFloat(type) || isBFloatVector(type); }
	// Whether a buffer holds this type as another one (boolStorage).
	bool hasStorageForm(spirv::Id type) const { return isBool(type) || holdsBFloat(type); }
	bool isSignedInt(spirv::Id type) const;
	uint32_t vectorWidth(spirv::Id type) const;

	// Bit width of a scalar or of a vector's component. 0 for a type that is
	// neither, so a caller comparing two widths can tell them apart.
	uint32_t bitWidth(spirv::Id type) const;

	// The component of a vector, or InvalidId when the id is not a vector this
	// table created. A broadcast needs it: the value has to be converted to the
	// component's own type before it goes in every component, or a float would be
	// reinterpreted as an int.
	spirv::Id componentOf(spirv::Id vectorType);

	// The vector of the given width with the same component, or that component
	// for a width of 1. InvalidId when the id is not a vector this table created.
	spirv::Id withWidth(spirv::Id vectorType, uint32_t width);

	// What a struct type id is: which declared struct it is a form of, the member
	// types that form has, and the member types of the plain value form. They
	// differ for a packed vector, which a laid-out form holds as an array of its
	// components. False when the id is not a struct this table created.
	struct StructForm {
		std::string name;
		std::vector<spirv::Id> declared;
		std::vector<spirv::Id> value;
	};
	bool structForm(spirv::Id type, StructForm& out);
	// The declared struct's name a type id is a form of, or null; laidOut says
	// whether it is a buffer's form.
	const std::string* structNameOf(spirv::Id type, bool* laidOut) const;

	// True when the type is a vector or a struct, which a single scalar value
	// cannot stand in for.
	bool isAggregate(spirv::Id type) const;

	// The zero value of a type, for a local declared without an initialiser. Each
	// scalar kind needs its own form: a bool has separate opcodes, and
	// OpConstant's literal count follows the width, so a 64-bit value needs two
	// words. A vector, a matrix or a struct is OpConstantNull.
	spirv::Id zero(spirv::Id type);
	bool holdsPointer(spirv::Id type) const { return _holdingPointers.count(type) != 0; }

	// One in a numeric scalar or vector type, in every component. A bool
	// converts to this where it is true.
	spirv::Id one(spirv::Id type);

	// A struct by name. Returns InvalidId when the name is not declared in the
	// unit.
	spirv::Id namedStruct(const std::string& name);

	// The same struct as a value rather than as a buffer's block: the same
	// members, with no Block decoration and no member offsets, since a struct
	// used as a constant or an interface member is laid out by whatever holds
	// it. InvalidId when the name is not declared.
	spirv::Id valueStruct(const std::string& name);
	spirv::Id pointerMember(const Type& type);

	// The members a struct has in a buffer (see StorageLayout), laid out the way Metal lays it out.
	StorageLayout storageLayoutFor(const StructDecl& decl) const;
	uint32_t storageAlignmentOf(const Type& type) const;
	// The byte array a member packed has left unaligned is stored as (StorageLayout::unaligned): one byte per
	// byte of its components. byteSlotBytes is its length, or 0 for any other type.
	spirv::Id byteSlot(uint32_t bytes);
	uint32_t byteSlotBytes(spirv::Id type) const;
	spirv::Id byteSlotFor(const Type& type, const std::string& what);

	// The member types of a struct, where each one starts in a buffer, and the
	// struct's own size, laid out the way Metal lays it out. False when the name
	// is not declared.
	bool structMembersFor(const std::string& name, std::vector<spirv::Id>& outTypes,
		std::vector<uint32_t>& outOffsets, uint32_t& outSize);

	// The same struct as the element of an array of it: the members with their
	// offsets, and no Block decoration, since Vulkan requires a struct nested in
	// a Block to be laid out and rejects a Block-decorated one inside an array.
	spirv::Id arrayElementStruct(const std::string& name, bool allBytes = false);
	bool isAllBytesStruct(spirv::Id type) const;
	// A struct with a union, or with a field that has one: it exists laid out in a buffer only, with no value form.
	bool hasUnion(const StructDecl& decl) const;

	// The Block-decorated struct that wraps a buffer's elements, as
	// { T runtime_array[] }. It has to be a struct rather than a bare T because
	// OpAccessChain rejects a non-composite base, and a PhysicalStorageBuffer
	// pointer therefore cannot point straight at an element. Idempotent per
	// element type and layout. A packed vector element steps by its components'
	// total size, and an unpacked one by Metal's rule, which rounds a 3-vector up.
	spirv::Id blockStructFor(spirv::Id elementType, bool packed);
	uint32_t blockStride(spirv::Id elementType, bool packed);
	// { matrix m; } as a Block: a matrix reached by reference, since its layout
	// decorations belong to a struct member.
	spirv::Id matrixReferenceStruct(spirv::Id matrixType);

	// A pointer to a pointee in a buffer's own address space, which is what the
	// binding-0 address block hands the shader. Idempotent per pointee.
	spirv::Id bufferPointer(spirv::Id pointee);

	// The binding-0 block: a Block-decorated struct whose members are the buffer
	// pointers, one per buffer parameter in declaration order, each at offset
	// 8 * k, and the Uniform variable that holds it. The shader loads a member to
	// get a buffer's address, which is what indium fills in.
	struct AddressBlock {
		spirv::Id blockType = spirv::InvalidId;
		spirv::Id variable = spirv::InvalidId;
		spirv::Id memberPointer = spirv::InvalidId;
		// What its members point at, in order.
		std::vector<spirv::Id> pointeeTypes;
	};
	// Builds the binding-0 address block for one descriptor set and member list
	// on the first call for that pair, and returns it unchanged afterwards. Keyed
	// by set because indium splits the sets by stage, and by member list because
	// two entry points of one stage with different buffers cannot share one typed
	// block; each gets its own variable at the same set and binding, and only the
	// entry point a pipeline is created from uses it.
	AddressBlock addressBlock(const std::vector<spirv::Id>& pointeeTypes,
		uint32_t descriptorSet);

	std::map<std::pair<uint32_t, std::vector<spirv::Id>>, AddressBlock> _addressBlocks;

	// The address a buffer's own storage class guarantees for one access, which
	// is what the Aligned memory operand has to say. A buffer element sits at a
	// multiple of its own size, so that is the whole guarantee, and claiming more
	// is what lets a compiler read past a buffer. A packed vector is only as
	// aligned as its component.
	uint32_t alignmentOf(spirv::Id type, bool packed) const;

	// True when the type needs a capability beyond Shader, and emits it.
	void requireCapabilitiesFor(const Type& type);
};

// Which SPIR-V storage class a parameter's Metal address space maps onto.
std::optional<spirv::StorageClassValue> storageClassForAddressSpace(AddressSpace space);

// What the emitter needs to know about one resolved entry-point parameter.
struct ResolvedParameter {
	const Parameter* parameter = nullptr;
	spirv::Id valueId = spirv::InvalidId;   // the id standing for the parameter
	spirv::Id valueType = spirv::InvalidId;
	spirv::Id pointeeType = spirv::InvalidId; // element type, for pointer parameters
	uint32_t binding = UINT32_MAX;
	spirv::StorageClassValue storageClass = spirv::StorageClass::StorageBuffer;
	bool isBuiltin = false;
	bool isImage = false;
	bool isSampler = false;
};

// The emitter's view of one entry point, produced by analysing the AST.
struct ResolvedEntryPoint {
	const FunctionDecl* function = nullptr;
	Stage stage = Stage::None;
	std::vector<ResolvedParameter> parameters;
	spirv::Id returnType = spirv::InvalidId;
};

// The entry points to compile, in declaration order. A requested stage selects
// every function of that stage, and an unspecified stage selects every entry
// point in the unit. Throws CompileError when the source declares none of the
// requested stage, or none at all, rather than emitting a module with no entry
// point, which no pipeline can be created from.
std::vector<const FunctionDecl*> selectEntryPoints(const TranslationUnit& unit, Stage requested);

// Options that affect code generation rather than parsing.
struct ModuleOptions {
	uint32_t localSizeX = 1;
	uint32_t localSizeY = 1;
	uint32_t localSizeZ = 1;
	bool separateImageSet = false;
	// Kernels without a barrier skip the threads outside a grid size given through specialization constants
	bool maskGridSize = false;
	// get_num_mip_levels() on a write or read_write texture reads a push constant instead of giving 1
	bool storageMipCounts = false;
	// Argument-buffer resource IDs index the device-wide heap instead of one descriptor per member.
	bool argumentBuffersTier2 = false;
	// A Linkage object rather than a Vulkan executable: it may have no entry point,
	// exports the helpers it defines, and may call a helper it only declares.
	bool linkageObject = false;
	// With linkageObject: the defined helpers to export. Set by emitModule once it knows
	// which ones lower without a stage.
	std::optional<std::set<std::string>> exportOnly;
};

// The reflection's embedded_samplers entries carry the whole of indium's
// EmbeddedSampler. compare_function is the compare_func option (Never when unset,
// the names Never, Less, LessEqual, Greater, GreaterEqual, Equal, NotEqual and
// Always). The options that set anisotropy,
// border_color and the lod clamp are refused, so those fields hold Apple's
// defaults for a sampler that does not set them: anisotropy 1, border_color TransparentBlack,
// lod_min 0 and lod_max 65504 (the largest half). A consumer must not zero-fill
// them: lod_max 0 would restrict the sampler to mip level 0.
//
// A vertex function's [[stage_in]] struct adds one binding per field, in
// declaration order: { "kind": "VertexInput", "metal_index": n, "location": n,
// "name": field }. n is the field's [[attribute(n)]], the key of indium's vertex
// descriptor attribute, and is also the Location of the Input variable. On this
// entry metal_index is an attribute index, never a [[buffer(n)]] index.
//
// "function_constant": "c" says the argument or field is gated by [[function_constant(c)]]. It is on a
// gated "Buffer", "ArgumentBuffer", "Texture", "TextureBuffer", "Sampler" or "VertexInput" entry. c is the
// program-scope constant's resolved name, "n::g" for one in namespace n, as "function_constants" spells it.
// - A gate listed in the entry point's "function_constants" can be evaluated: it is on when the value the
//   host gives it is nonzero, and off when it is zero or none is given.
// - Any other gate (a constant computed from function constants or from is_function_constant_defined, or a plain
//   constant) cannot be evaluated from the reflection and counts as "may be on".
// An entry without the field is on.
//
// A "Buffer", "ArgumentBuffer", "Texture", "TextureBuffer" or "Sampler" entry whose [[buffer]], [[texture]]
// or [[sampler]] index comes from a function constant has no "metal_index". It has
// "metal_index_constant": { "spec_id": s, "offset": n }: s is the "spec_id" of the constant in
// "function_constants", and the index is (the value the host gives that constant + n) modulo 2^32. n may be
// negative or above 2^31, so a sum in 64 bits has to be cut to its low 32. The module does not depend on the
// index. The host resolves it when it makes the pipeline:
// - An index constant without a value fails the pipeline for an entry known to be on. Any other entry is then
//   unbound: a shader may gate it by is_function_constant_defined of that very constant.
// - An index out of range for its kind fails the pipeline, except for an entry known to be off.
// - Several entries can end up at one index ("Buffer" and "ArgumentBuffer" share the buffer indices, "Texture" and
//   "TextureBuffer" the texture ones). The resource is bound to each of them, which is harmless: each has its own
//   descriptor or address block member.
// - An entry that is off or unbound stays in the module. Its descriptor is a null or a dummy one, its address 0.
// A host that does not know the field finds no metal_index and has to fail.
//
// A gated "VertexInput" also has "type": the field's MSL type, "float4" or "ushort2" say. Its Input variable
// stays in the module and Vulkan wants an attribute for every input, so whenever the app's vertex descriptor
// lacks attribute n the host supplies a dummy at Location n, with a format of that component type (float
// and half are floating point, a u type unsigned integer, the other integers signed). The gate's value is
// not needed for this.
// A fragment function's [[color(n)]] parameter or [[stage_in]] field is framebuffer fetch,
// one binding per attachment, in colour order, after the textures and samplers:
// { "kind": "InputAttachment", "metal_index": n, "descriptor": { "set": 1, "binding": b },
// "input_attachment_index": n, "scalar": "float"|"int"|"uint", "name": ... }. metal_index and
// input_attachment_index are deliberately equal: both are the colour attachment's index n, the
// first as Metal numbers it (Apple's render_target index) and the second as the subpass's
// pInputAttachments slot. The binding comes after every texture, sampler and constexpr sampler.
// The image is always single-sample (MS 0): a multisampled colour attachment would need a
// different image type, which mslc does not emit.
// The variable is an OpTypeImage SubpassData with InputAttachmentIndex n, read at the
// fragment's own pixel. A consumer binds the colour attachment's view as an input
// attachment descriptor at that binding and maps pInputAttachments[n] to colour attachment n
// in the subpass. A half4 is a float image; the module converts.
// A "Texture" entry's "texture_access" says how the host binds it. "Sample" and "Read" are sampled
// images (VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE) of every level of the texture: an access::read texture is
// fetched from by integer coordinate and lod, and an access::read cube or cube array is declared as the
// 2D array of its faces (layer * 6 + face), so the host binds a 2D array view of it. "Write" and
// "ReadWrite" are storage images (VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) of one level.
// A texture_buffer<T, access> parameter is its own kind, never "Texture":
// { "kind": "TextureBuffer", "metal_index": n, "descriptor": { "set": s, "binding": b },
// "descriptor_type": "UniformTexelBuffer"|"StorageTexelBuffer", "texture_access": "Read"|"Write"|"ReadWrite",
// "param_index": i, "name": ... }. The host binds a VkBufferView at that binding, not an image view.
// access::read is a sampled texel buffer (descriptor VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, buffer
// usage UNIFORM_TEXEL_BUFFER, format feature UNIFORM_TEXEL_BUFFER), access::write and
// access::read_write are storage texel buffers (VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, usage and
// format feature STORAGE_TEXEL_BUFFER, and shaderStorageImage{Read,Write}WithoutFormat as for any
// storage texture). The shader indexes it with a scalar uint texel index; the texel size comes from
// the view's format. A consumer that does not know the kind skips the entry, as for any new kind.
// A kernel's threadgroup memory argument (`threadgroup T *p [[threadgroup(n)]]`) adds
// { "kind": "ThreadgroupMemory", "metal_index": n, "spec_id": s, "element_size": e,
// "param_index": i, "name": ... }, in parameter order with the buffers. The variable is a Workgroup
// array of T whose length is the OpSpecConstant s, which defaults to 1. Metal sets the byte length at
// encode time (setThreadgroupMemoryLength:atIndex:) and Vulkan fixes it at pipeline creation, so the host
// writes constantID s = max(1, bytes / e) into VkSpecializationInfo when it creates the pipeline, where e
// is Metal's element size (a float3 is 16). SpecIds 0 to 2 are the workgroup size; the arguments take
// 3 upward in declaration order across the module, so two kernels never share one. There is no descriptor.
// A vertex function's returned struct adds one { "kind": "StageOutput", "location": n, "name": user,
// "type": "float4" } per field that is not [[position]] or [[point_size]], and a fragment function's
// [[stage_in]] struct one { "kind": "StageInput", ... } the same way. name is the field's [[user(name)]],
// or the field's own name without one, and location is the Location of the variable. Apple pairs a
// vertex output with a fragment input by name and type when it builds the pipeline, whatever the fields'
// positions, but each function is compiled on its own and gets its Locations from its own struct. A host
// that builds the pipeline has to give a fragment input the Location its partner output has.
// An entry point's argument buffer parameter adds { "kind": "ArgumentBuffer", "metal_index": n,
// "param_index": i, "name": ..., "address_space": ..., "encoded_length": bytes, "alignment": a,
// "requires": [ ... ], "members": [ ... ] } (docs/argument-buffers.md). Members are of kind Texture,
// Sampler, Pointer or Data. "requires", absent when empty, names what the host has to support beyond their
// descriptors: "buffer_memory" is that the shader reads the buffer's memory, bound as the Buffer entry
// of the same metal_index. A host must refuse an ArgumentBuffer entry it does not support (the kind, a
// member kind or a requirement): binding the Buffer entry alone would run with unbound textures.
// An entry has "user_annotation": "..." when its function, instantiation or template has
// [[user_annotation("...")]] (MSL 5.1.12), and no such field otherwise. An entry's "name" is the function's
// [[host_name]] where it has one (MSL 5.1.10).
// A kernel with [[required_threads_per_threadgroup]] (MSL 5.1.3) has that size in "local_size" and in
// "required_threads_per_threadgroup": [x, y, z]. It is a literal LocalSize, so specialization constants 0 to 2 do
// not change it. Metal fails pipeline creation when the descriptor's required size differs, which is the host's to do.
// reflection_version stays 2 because bindings and entry fields are additive: a consumer switches
// on "kind" and ignores kinds it does not know, except ArgumentBuffer, as above.
//
// Emits the module for every given entry point: one OpEntryPoint and one
// function each, with the descriptor set, the execution modes and the interface
// chosen per entry point's stage. Returns the reflection document, one entry per
// entry point, in the same order. Throws CompileError for anything the subset
// cannot represent, naming the construct.
std::string emitModule(spirv::Builder& builder, const TranslationUnit& unit,
	const std::vector<const FunctionDecl*>& entryPoints, const ModuleOptions& options);

// Takes apart each thread variable of a struct that holds textures, samplers or thread pointers, which has no
// SPIR-V value. Run once on the parsed unit, before expandResourceParameters.
void splitOpaqueMembers(TranslationUnit& unit);

// Rewrites each by-value struct-of-resources parameter of an entry point or helper into one parameter per
// member, and the arguments of calls passing one. Run once on the parsed unit, before emitModule.
void expandResourceParameters(TranslationUnit& unit);

}
