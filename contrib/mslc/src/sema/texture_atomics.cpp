#include "sema/emitter.h"

namespace mslc {

namespace {

enum class AtomicOp { Fetch, Exchange, CompareExchange, Load, Store };

struct TextureAtomic {
	const char* method;
	AtomicOp kind;
	uint16_t opcode;
	uint16_t unsignedOpcode;
};

constexpr TextureAtomic kTextureAtomics[] = {
	{ "atomic_fetch_add", AtomicOp::Fetch, spirv::OpAtomicIAdd, spirv::OpAtomicIAdd },
	{ "atomic_fetch_sub", AtomicOp::Fetch, spirv::OpAtomicISub, spirv::OpAtomicISub },
	{ "atomic_fetch_and", AtomicOp::Fetch, spirv::OpAtomicAnd, spirv::OpAtomicAnd },
	{ "atomic_fetch_or", AtomicOp::Fetch, spirv::OpAtomicOr, spirv::OpAtomicOr },
	{ "atomic_fetch_xor", AtomicOp::Fetch, spirv::OpAtomicXor, spirv::OpAtomicXor },
	{ "atomic_fetch_min", AtomicOp::Fetch, spirv::OpAtomicSMin, spirv::OpAtomicUMin },
	{ "atomic_fetch_max", AtomicOp::Fetch, spirv::OpAtomicSMax, spirv::OpAtomicUMax },
	{ "atomic_exchange", AtomicOp::Exchange, spirv::OpAtomicExchange, spirv::OpAtomicExchange },
	{ "atomic_compare_exchange_weak", AtomicOp::CompareExchange, spirv::OpAtomicCompareExchange,
		spirv::OpAtomicCompareExchange },
	{ "atomic_load", AtomicOp::Load, spirv::OpAtomicLoad, spirv::OpAtomicLoad },
	{ "atomic_store", AtomicOp::Store, spirv::OpAtomicStore, spirv::OpAtomicStore },
};

} // namespace

// Vulkan wants the image of an atomic to be R32ui or R32i, which is part of its type, so which textures need it
// is found as the flags' needs are (TextureFlagNeeds): an emission records them, and the next one declares them.
std::string Emitter::imageFormatKey(const FunctionDecl& function, size_t parameter) {
	const auto instance = _instanceOf.find(&function);
	return textureParameterKey(function, parameter)
		+ (instance == _instanceOf.end() ? std::string() : instanceKey(*instance->second->declaration, instance->second->arguments));
}

bool Emitter::needsAtomicImage(const std::string& key) const {
	return _textureFlagNeeds.count("atomic " + key) != 0;
}

void Emitter::noteAtomicImageNeed(const std::string& key) {
	_foundTextureFlagNeeds["atomic " + key];
}

// texture.atomic_*(...) on an access::read_write texture of int or uint: OpImageTexelPointer, then the
// matching OpAtomic* on the texel's first channel. The value is a vector of the texture's own element type
// or a number (put in every channel, of which only the first is used), the coordinate is an unsigned
// vector, and a texture with layers takes them as one more argument, exactly as write does. The fetches
// and the exchange return the first channel's old value with the channels a one-channel texel reads as
// (0, 0, 1) behind it.
Id Emitter::emitTextureAtomic(const Expression& call, const Binding& texture) {
	const std::string& method = call.left->memberName;
	const TextureAtomic* function = nullptr;
	for (const TextureAtomic& candidate: kTextureAtomics) {
		if (method == candidate.method) {
			function = &candidate;
		}
	}
	const Type& textureType = texture.pointeeMsl;
	const ResourceKind kind = textureType.resource;
	const ScalarKind element = textureType.scalar;
	if (!function) {
		throw CompileError("the texture method \"" + method + "\" is not a Metal texture atomic; Metal has "
			"atomic_fetch_add, sub, and, or, xor, min and max, atomic_exchange, atomic_compare_exchange_weak, "
			"atomic_load and atomic_store");
	}
	if (textureType.textureAccess != TextureAccess::ReadWrite || textureType.isDepth || textureType.isMultisampled
		|| (element != ScalarKind::Int && element != ScalarKind::UInt)) {
		throw CompileError("\"" + method + "\" is a method of an access::read_write texture of int or uint only, "
			"as Apple's library declares it");
	}
	const Expression& receiver = *call.left->left;
	if (receiver.kind == ExpressionKind::Index && receiver.left && receiver.left->kind == ExpressionKind::Identifier) {
		const Binding* array = findResourceBinding(receiver.left->name, receiver.left->fileScope);
		if (array && array->resourceArrayLength) {
			throw CompileError("an atomic on an element of \"" + receiver.left->name + "\", an array of textures, "
				"is not lowered");
		}
	}
	if (!texture.atomicImage) {
		if (texture.formatKey.empty()) {
			throw CompileError("\"" + method + "\" needs a texture parameter of the entry point, or one handed from "
				"it to a helper function: a texture an atomic reaches is declared with the format R32ui or R32i, which "
				"one reached through an argument buffer or taken by an exported helper is not");
		}
		// This emission is dropped, and the next one declares the image with its format.
		noteAtomicImageNeed(texture.formatKey);
	}

	const size_t layers = layerArguments(kind);
	const uint32_t width = storageCoordinateWidth(kind);
	const std::string suffix = width == 1 ? std::string() : std::to_string(width);
	// Cube and cube array atomics are Metal 4 (MSL 6.13 line 11303; 6.13.6 and 6.13.7, lines 12509 to 12545 and
	// 12678 to 12735). They name (coord, face [, array]), the texel write() names: layer face + 6 * array.
	const bool store = function->kind == AtomicOp::Store;
	const size_t coordinateAt = store ? 1 : 0;
	const size_t operands = function->kind == AtomicOp::Load ? 0 : function->kind == AtomicOp::CompareExchange ? 2
		: store ? 0 : 1;
	// Metal 4.1 (MSL 6.13 lines 11391 to 11399; 2D 11883 to 11952, 2D array 12120 to 12193, 3D 12320 to 12387): an
	// int coordinate and, after the layer, an int offset, required, which tells the form from the uint one.
	// A memory order in the last place is the extra argument Metal does not take, not the sign of an offset.
	const bool offsets = (kind == ResourceKind::Texture2D || kind == ResourceKind::Texture2DArray
		|| kind == ResourceKind::Texture3D) && call.arguments.size() == coordinateAt + 2 + layers + operands
		&& !(call.arguments.back()->kind == ExpressionKind::Identifier
			&& call.arguments.back()->name.find("memory_order") != std::string::npos);
	const size_t operandAt = coordinateAt + 1 + layers + (offsets ? 1 : 0);
	if (call.arguments.size() != operandAt + operands) {
		throw CompileError(method + " takes " + std::string(store ? "the value, " : "") + "a uint" + suffix + " or ushort"
			+ suffix + " coordinate" + (layers == 2 ? " and the face and array index" : kind == ResourceKind::TextureCube
				? " and the face" : layers ? " and the layer" : "")
			+ (function->kind == AtomicOp::CompareExchange ? ", &expected and the desired value"
				: function->kind == AtomicOp::Fetch || function->kind == AtomicOp::Exchange ? " and the value" : "")
			+ ", and no memory order");
	}

	const Id channel = _types.scalar(element);
	const Id texelType = _types.vector(element, 4);
	// A value is the texture's own vector or a number, as for write; only its first channel is stored.
	const auto operand = [&](const Expression& argument) {
		const Id value = emitNonComponent(argument, method);
		const Id valueType = _builder.typeOf(value);
		const bool numeric = _types.vectorWidth(valueType) == 1 && _types.bitWidth(valueType) >= 8;
		if (valueType != texelType && !numeric) {
			throw CompileError(method + " takes a " + scalarKindName(element) + "4 or a number as its value");
		}
		return valueType == texelType ? _builder.emitTyped(spirv::OpCompositeExtract, channel, { value, 0u })
			: convert(value, valueType, channel);
	};
	// atomic_store evaluates its value before the coordinate, as write does.
	const Id stored = store ? operand(*call.arguments[0]) : InvalidId;

	Id coordinate = emitExpression(*call.arguments[coordinateAt]);
	const Id coordinateType = _builder.typeOf(coordinate);
	const bool wanted = offsets ? coordinateType == _types.vector(ScalarKind::Int, width)
		: _types.vectorWidth(coordinateType) == width && !_types.isFloat(coordinateType)
			&& !_types.isSignedInt(coordinateType) && (_types.bitWidth(coordinateType) == 32 || _types.bitWidth(coordinateType) == 16);
	if (!wanted) {
		throw CompileError("the coordinate of " + method + (offsets ? " with an offset has to be an int" + suffix
			: " has to be a uint" + suffix + " or a ushort" + suffix));
	}
	coordinate = convert(coordinate, coordinateType, _types.vector(ScalarKind::UInt, width));
	coordinate = appendLayers(coordinate, kind, call.arguments, coordinateAt + 1, method);
	if (offsets) {
		// The sum is not clamped: an atomic takes no sampler, so outside the texture it is as any coordinate there.
		Id offset = texelOffset(*call.arguments[coordinateAt + 1 + layers], width, method);
		uint32_t total = width;
		if (layers) {
			offset = _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::UInt, ++total),
				{ convert(offset, _types.vector(ScalarKind::Int, width), _types.vector(ScalarKind::UInt, width)),
					constantU32(0) });
		}
		coordinate = _builder.emitTyped(spirv::OpIAdd, _types.vector(ScalarKind::UInt, total), { coordinate, offset });
	}

	const auto oneChannelTexel = [&](Id first) {
		const Id zero = _builder.emitDeclTyped(spirv::OpConstant, channel, { 0u });
		const Id one = _builder.emitDeclTyped(spirv::OpConstant, channel, { 1u });
		return _builder.emitTyped(spirv::OpCompositeConstruct, texelType, { first, zero, zero, one });
	};

	const Id pointer = _builder.emitTyped(spirv::OpImageTexelPointer,
		_types.pointer(spirv::StorageClass::Image, channel), { texture.id, coordinate, constantU32(0) });
	const Id scope = constantU32(1);  // Device
	const Id semantics = constantU32(0);  // Relaxed
	const uint16_t opcode = element == ScalarKind::Int ? function->opcode : function->unsignedOpcode;

	switch (function->kind) {
		case AtomicOp::Load:
			return oneChannelTexel(_builder.emitTyped(opcode, channel, { pointer, scope, semantics }));
		case AtomicOp::Store:
			_builder.emit(opcode, { pointer, scope, semantics, stored });
			return InvalidId;
		case AtomicOp::Fetch:
		case AtomicOp::Exchange:
			return oneChannelTexel(_builder.emitTyped(opcode, channel,
				{ pointer, scope, semantics, operand(*call.arguments[operandAt]) }));
		case AtomicOp::CompareExchange: {
			const Expression& expectedArgument = *call.arguments[operandAt];
			const Expression* expected = expectedArgument.kind == ExpressionKind::Unary
				&& expectedArgument.unaryOperator == UnaryOperator::AddressOf
				&& expectedArgument.left->kind == ExpressionKind::Identifier ? expectedArgument.left.get() : nullptr;
			const Binding* found = expected ? findBinding(*expected) : nullptr;
			if (!found || !found->isPointer || found->isBuffer || found->isAddress
				|| found->storageClass != spirv::StorageClass::Function || found->bufferPointeeType != InvalidId
				|| found->pointeeType != texelType || found->readOnly) {
				static const char* const ordinals[] = { "first", "second", "third", "fourth" };
				throw CompileError(method + " takes &expected, the address of a local " + scalarKindName(element)
					+ "4 that is not const, as its " + ordinals[operandAt] + " argument");
			}
			const Id desired = operand(*call.arguments[operandAt + 1]);
			const Id expectedValue = _builder.emitTyped(spirv::OpLoad, texelType, { found->id });
			const Id comparator = _builder.emitTyped(spirv::OpCompositeExtract, channel, { expectedValue, 0u });
			const Id old = _builder.emitTyped(opcode, channel,
				{ pointer, scope, semantics, semantics, desired, comparator });
			// The old value is what expected takes on failure, and equals it on success.
			_builder.emit(spirv::OpStore, { found->id,
				_builder.emitTyped(spirv::OpCompositeInsert, texelType, { old, expectedValue, 0u }) });
			return _builder.emitTyped(spirv::OpIEqual, _boolType, { old, comparator });
		}
	}
	return InvalidId;
}

} // namespace mslc
