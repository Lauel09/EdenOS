#include "sema/emitter.h"

#include <cstring>

namespace mslc {

// sample(sampler, coordinate [, array index] [, option] [, min_lod_clamp(m)] [, offset]).
// The option is level(lod), bias(b), or gradient2d, gradient3d or gradientcube
// for the texture's dimension. A fragment function with no option takes the level
// from the derivatives, which is OpImageSampleImplicitLod; a vertex or kernel
// function has none, so it samples level 0 with an explicit lod, and so does a
// sampler with pixel coordinates, which Vulkan does not allow an implicit lod on.
// In a vertex or kernel function bias(b) lowers to explicit Lod b and min_lod_clamp
// without gradients is dropped, matching Apple GPU; a constant offset is ConstOffset. The bias(b) of a
// constexpr sampler is added to the Bias operand where the derivatives give the level, and refused elsewhere.
// The comparison value of sample_compare and gather_compare, a float.
Id Emitter::compareValue(const Expression& argument, const std::string& callName) {
	const Id value = emitNonComponent(argument, callName);
	const Id type = _builder.typeOf(value);
	if (_types.vectorWidth(type) != 1 || _types.bitWidth(type) < 8) {
		throw CompileError("the comparison value of " + callName + " has to be a number");
	}
	return convert(value, type, _types.scalar(ScalarKind::Float));
}

Id Emitter::emitTextureSample(const Expression& call, const Binding& texture, bool compare) {
	const auto& arguments = call.arguments;
	const ResourceKind kind = texture.pointeeMsl.resource;
	const bool arrayed = isArrayKind(kind);
	const size_t fixed = (arrayed ? 3 : 2) + (compare ? 1 : 0);
	if (arguments.size() < fixed || arguments.size() > fixed + 3) {
		throw CompileError(std::string("sample takes a sampler, a coordinate")
			+ (arrayed ? ", an array index" : "") + " and optionally an option, min_lod_clamp(m) and an offset; "
			"this call passes " + std::to_string(arguments.size()));
	}

	const std::string callName = compare ? "sample_compare" : "sample";
	const Binding& sampler = samplerArgument(*arguments[0], kind, callName);
	const Id coordinate = samplingCoordinate(*arguments[1], kind, arrayed ? arguments[2].get() : nullptr, callName);
	const Id reference = compare ? compareValue(*arguments[fixed - 1], callName) : InvalidId;

	if (isOneDimensional(kind) && arguments.size() > fixed) {
		throw CompileError(std::string("a ") + resourceKindName(kind) + " samples with a sampler and a coordinate only; "
			"a sample option such as level(lod) is not accepted on it");
	}

	const Id floatType = _types.scalar(ScalarKind::Float);
	const auto scalarArgument = [&](const Expression& option, const std::string& what) {
		if (option.arguments.size() != 1) {
			throw CompileError(what + " takes one argument");
		}
		const Id value = emitNonComponent(*option.arguments[0], what);
		const Id valueType = _builder.typeOf(value);
		if (_types.vectorWidth(valueType) != 1 || _types.bitWidth(valueType) < 8) {
			throw CompileError(what + " takes a scalar number");
		}
		return convert(value, valueType, floatType);
	};
	const uint32_t gradientWidth = kind == ResourceKind::Texture3D || isCubeKind(kind) ? 3 : 2;
	const std::string gradientName = kind == ResourceKind::Texture3D ? "gradient3d"
		: isCubeKind(kind) ? "gradientcube" : "gradient2d";

	Id lod = InvalidId, bias = InvalidId, minLod = InvalidId, gradientX = InvalidId, gradientY = InvalidId, offset = InvalidId;
	Id variableOffset = InvalidId;  // an offset that is not a constant
	const uint32_t offsetWidth = kind == ResourceKind::Texture3D ? 3 : 2;
	bool levelZero = false;  // level(0) written as a literal
	int stage = 0;  // the option, then min_lod_clamp, then the offset, in this order
	for (size_t i = fixed; i < arguments.size(); ++i) {
		const Expression& option = *arguments[i];
		const bool isCall = option.kind == ExpressionKind::Call && option.left->kind == ExpressionKind::Identifier;
		// "metal::bias" is the library option, as builtinCalleeName reads every library name; a name another
		// namespace declares keeps its qualifier and is no option.
		const std::string name = isCall ? builtinCalleeName(option.left->name) : std::string();
		if (isCall && (name == "level" || name == "bias" || name == "gradient2d" || name == "gradient3d" || name == "gradientcube")) {
			if (stage > 0) {
				throw CompileError("the sample option " + name + "(...) has to come first, before min_lod_clamp and the offset");
			}
			stage = 1;
			if (name == "level") {
				lod = scalarArgument(option, "level");
				const Expression& written = *option.arguments[0];
				levelZero = (written.kind == ExpressionKind::IntLiteral && written.intValue == 0)
					|| (written.kind == ExpressionKind::FloatLiteral && written.floatValue == 0.0);
			} else if (name == "bias") {
				bias = scalarArgument(option, "bias");
			} else {
				if (name != gradientName) {
					throw CompileError(std::string("a ") + resourceKindName(kind) + " takes " + gradientName
						+ "(...), not " + name + "(...)");
				}
				if (option.arguments.size() != 2) {
					throw CompileError(name + " takes two gradients");
				}
				const Id vectorType = _types.vector(ScalarKind::Float, gradientWidth);
				Id* targets[2] = { &gradientX, &gradientY };
				for (size_t g = 0; g < 2; ++g) {
					*targets[g] = emitExpression(*option.arguments[g]);
					if (_builder.typeOf(*targets[g]) != vectorType) {
						throw CompileError(name + " takes two float" + std::to_string(gradientWidth) + " gradients");
					}
				}
			}
		} else if (isCall && name == "min_lod_clamp") {
			if (stage > 1 || minLod != InvalidId) {
				throw CompileError("min_lod_clamp(...) comes after the option and before the offset, once");
			}
			stage = 2;
			minLod = scalarArgument(option, "min_lod_clamp");
		} else {
			if (stage > 2 || offset != InvalidId || isCubeKind(kind)) {
				throw CompileError(isCubeKind(kind) ? "a cube sample takes no offset"
					: "the sample argument after the offset is not lowered");
			}
			stage = 3;
			offset = constantOffset(option, offsetWidth);
			if (offset == InvalidId) {
				// Vulkan takes a constant texel offset only, so an offset that is computed (a loop variable, say) moves the
				// coordinate instead, below.
				variableOffset = emitExpression(option);
				if (_builder.typeOf(variableOffset) != _types.vector(ScalarKind::Int, offsetWidth)) {
					throw CompileError("the offset of sample has to be an int" + std::to_string(offsetWidth));
				}
			}
		}
	}

	// MSL 2.10 applies a sampler's bias "before sampling". It does not say whether that moves a level or gradients given
	// at the call, or the level 0 of a function with no derivatives, so only the level the derivatives give is lowered.
	if (sampler.samplerBias != 0.0f) {
		if (sampler.unnormalizedSampler || lod != InvalidId || gradientX != InvalidId) {
			throw CompileError("a sample with level, gradients or coord::pixel through a sampler with a bias is not lowered: "
				"MSL does not say whether the bias is added there");
		}
		if (_entryPoint->stage != Stage::Fragment) {
			throw StageError("a sample through a sampler with a bias is lowered in a fragment function only: MSL does not "
				"say whether the bias is added where there are no derivatives");
		}
		uint32_t word = 0;
		std::memcpy(&word, &sampler.samplerBias, sizeof word);
		const Id samplerBias = _builder.emitDeclTyped(spirv::OpConstant, floatType, { word });
		bias = bias == InvalidId ? samplerBias
			: _builder.emitTyped(spirv::OpFAdd, floatType, { bias, samplerBias });
	}

	const bool derivatives = bias != InvalidId || (lod == InvalidId && gradientX == InvalidId);
	if (sampler.unnormalizedSampler && compare) {
		throw CompileError("sample_compare through a coord::pixel sampler is not lowered: Vulkan allows no depth "
			"comparison on an unnormalized sampler");
	}
	if (sampler.unnormalizedSampler && (bias != InvalidId || minLod != InvalidId || gradientX != InvalidId || offset != InvalidId
		|| variableOffset != InvalidId)) {
		throw CompileError("a coord::pixel sampler takes level(lod) or no option only: Vulkan fixes Lod 0 on it");
	}
	if (minLod != InvalidId && lod != InvalidId) {
		throw CompileError("min_lod_clamp(...) with level(...) is not lowered: Vulkan takes MinLod with an "
			"implicit lod or gradients only");
	}
	const bool library = _entryPoint == &_libraryScope;
	if (derivatives && !sampler.unnormalizedSampler && (bias != InvalidId || minLod != InvalidId)) {
		if (library) {
			throw StageError("bias or min_lod_clamp without gradients in a library helper: their lowering depends on "
				"the stage of the entry point that calls it, which a library does not know");
		}
		// Measured on Apple M1 Pro GPU (multi-mip textures, nearest and linear mip filters):
		// in vertex and kernel functions (and helpers called from them) there are no derivatives,
		// plain sample takes level 0, bias(b) samples level b (clamped at 0 and sampler lod bounds),
		// and min_lod_clamp without gradients is ignored (alone or with bias).
		if (_entryPoint->stage == Stage::Kernel || _entryPoint->stage == Stage::Vertex) {
			minLod = InvalidId;
			if (bias != InvalidId) {
				lod = bias;
				bias = InvalidId;
			}
		} else if (_entryPoint->stage != Stage::Fragment) {
			throw CompileError("min_lod_clamp and bias are lowered in a fragment, vertex or kernel function only");
		}
	}

	// Vulkan requires Lod 0 through an unnormalized sampler, whatever level() says, and a view of one level, which
	// the reflection asks the host for (markPixelSampledTextures()).
	if (sampler.unnormalizedSampler) {
		lod = _builder.emitDeclTyped(spirv::OpConstant, floatType, { 0u });
		_pixelSampledTextures.insert(texture.id);
	}

	const bool noOption = lod == InvalidId && bias == InvalidId && gradientX == InvalidId;
	bool implicit = (noOption && _entryPoint->stage == Stage::Fragment && !sampler.unnormalizedSampler)
		|| bias != InvalidId || (minLod != InvalidId && gradientX == InvalidId);

	const Id image = loadFrom(texture.id, texture.pointeeType);
	const Id loadedSampler = loadFrom(sampler.id, sampler.pointeeType);
	const Id combined = _builder.emitTyped(spirv::OpSampledImage,
		_types.sampledImage(texture.pointeeMsl.resource, textureSampledKind(texture.pointeeMsl.scalar), texture.pointeeMsl.isDepth, false),
		{ image, loadedSampler });
	if (_nonUniformIds.count(image) || _nonUniformIds.count(loadedSampler)) {
		markNonUniform(combined);
	}
	Id sampleCoordinate = coordinate;
	if (variableOffset != InvalidId) {
		// The offset is in texels of the level that is read, so it is divided by that level's size. An array's layer
		// is not moved: position is the coordinate without it.
		const Id floatN = _types.vector(ScalarKind::Float, offsetWidth);
		const Id position = arrayed ? _builder.emitTyped(spirv::OpVectorShuffle, floatN, { coordinate, coordinate, 0, 1 })
			: coordinate;
		const Id level = offsetMipLevel(sampler, image, combined, position, lod, bias, minLod, gradientX, gradientY,
			implicit, levelZero, offsetWidth, arrayed);
		const Id sizeAsFloat = levelSize(image, level, offsetWidth, arrayed);
		const Id offsetAsFloat = _builder.emitTyped(spirv::OpConvertSToF, floatN, { variableOffset });
		const Id shift = _builder.emitTyped(spirv::OpFDiv, floatN, { offsetAsFloat, sizeAsFloat });
		sampleCoordinate = _builder.emitTyped(spirv::OpFAdd, floatN, { position, shift });
		if (arrayed) {
			const Id layer = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { coordinate, 2 });
			sampleCoordinate = _builder.emitTyped(spirv::OpCompositeConstruct, _types.vector(ScalarKind::Float, 3),
				{ sampleCoordinate, layer });
		}
		if (implicit) {
			// The shift can differ between the pixels of a quad, so the sample takes the derivatives of the unmoved
			// coordinate. A bias scales them by 2^bias, which adds it to the lod; min_lod_clamp stays MinLod.
			gradientX = _builder.emitTyped(spirv::OpDPdx, floatN, { position });
			gradientY = _builder.emitTyped(spirv::OpDPdy, floatN, { position });
			if (bias != InvalidId) {
				// Exp2 of a huge bias is infinite, and infinity times a zero derivative is NaN.
				constexpr uint32_t kExp2 = 29;
				constexpr uint32_t kFClamp = 43;
				const Id bounded = glslInstruction(kFClamp, floatType,
					{ bias, packFloatConstant(floatType, -32.0f), packFloatConstant(floatType, 32.0f) });
				const Id scale = glslInstruction(kExp2, floatType, { bounded });
				gradientX = _builder.emitTyped(spirv::OpVectorTimesScalar, floatN, { gradientX, scale });
				gradientY = _builder.emitTyped(spirv::OpVectorTimesScalar, floatN, { gradientY, scale });
				bias = InvalidId;
			}
			implicit = false;
		}
	}

	const Id float4 = _types.vector(textureSampledKind(texture.pointeeMsl.scalar), 4);
	if (noOption && minLod == InvalidId && library && !sampler.unnormalizedSampler) {
		throw StageError("a sample with no explicit level in a library helper: whether it is implicit "
			"depends on the stage of the entry point that calls it, which a library does not know; "
			"pass level(...)");
	}
	if (noOption && !implicit && gradientX == InvalidId) {
		lod = _builder.emitDeclTyped(spirv::OpConstant, floatType, { 0u });
	}
	uint32_t mask = 0;
	std::vector<uint32_t> words { combined, sampleCoordinate };
	if (compare) {
		words.push_back(reference);
	}
	const size_t maskAt = words.size();
	words.push_back(0);
	if (bias != InvalidId) {
		mask |= 0x1;
		words.push_back(bias);
	}
	if (lod != InvalidId) {
		mask |= kImageOperandsLod;
		words.push_back(lod);
	}
	if (gradientX != InvalidId) {
		mask |= 0x4;  // Grad
		words.push_back(gradientX);
		words.push_back(gradientY);
	}
	if (offset != InvalidId) {
		mask |= 0x8;  // ConstOffset
		words.push_back(offset);
	}
	if (minLod != InvalidId) {
		mask |= 0x80;  // MinLod
		words.push_back(minLod);
		if (!_minLodDeclared) {
			_minLodDeclared = true;
			_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::MinLod) });
		}
	}
	if (mask == 0) {
		words.pop_back();
	} else {
		words[maskAt] = mask;
	}
	if (compare) {
		return _builder.emitTyped(implicit ? spirv::OpImageSampleDrefImplicitLod : spirv::OpImageSampleDrefExplicitLod,
			_types.scalar(ScalarKind::Float), words);
	}
	const Id sampled = _builder.emitTyped(implicit ? spirv::OpImageSampleImplicitLod : spirv::OpImageSampleExplicitLod,
		float4, words);
	return textureTexel(texture, sampled);
}

// The size of a level in texels, as a float vector of the texture's dimensions, without an array's layer count.
Id Emitter::levelSize(Id image, Id level, uint32_t dimensions, bool arrayed) {
	const uint32_t components = dimensions + (arrayed ? 1 : 0);
	Id size = _builder.emitTyped(spirv::OpImageQuerySizeLod, _types.vector(ScalarKind::UInt, components), { image, level });
	if (arrayed) {
		size = _builder.emitTyped(spirv::OpVectorShuffle, _types.vector(ScalarKind::UInt, dimensions), { size, size, 0, 1 });
	}
	return _builder.emitTyped(spirv::OpConvertUToF, _types.vector(ScalarKind::Float, dimensions), { size });
}

// The mip level a sample reads, as the uint OpImageQuerySizeLod takes, to scale a computed offset by. It is
// the nearest level to the lod, clamped to the image's levels: exact for a nearest mip filter, while a linear one
// blends two levels and gets the offset of the nearer. The lod_clamp of a sampler is applied only by
// OpImageQueryLod, that is, to implicit derivatives without a bias.
Id Emitter::offsetMipLevel(const Binding& sampler, Id image, Id combined, Id coordinate, Id lod, Id bias, Id minLod,
	Id gradientX, Id gradientY, bool implicit, bool levelZero, uint32_t dimensions, bool arrayed) {
	// An embedded sampler with no mip filter reads level 0, whatever the lod.
	const bool noMips = std::any_of(_embeddedSamplers.begin(), _embeddedSamplers.end(), [&](const EmbeddedSampler& other) {
		return other.variable == sampler.id && other.state.mipFilter == SamplerMipFilter::None;
	});
	if (!_imageQueryDeclared) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::ImageQuery) });
		_imageQueryDeclared = true;
	}
	if (noMips || levelZero || (!implicit && lod == InvalidId && gradientX == InvalidId)) {
		return constantU32(0);
	}

	constexpr uint32_t kCeil = 9;
	constexpr uint32_t kLog2 = 30;
	constexpr uint32_t kFMax = 40;
	constexpr uint32_t kFClamp = 43;
	constexpr uint32_t kLength = 66;
	const Id floatType = _types.scalar(ScalarKind::Float);
	const Id float2 = _types.vector(ScalarKind::Float, 2);
	Id lambda = lod;
	if (gradientX != InvalidId) {
		// log2 of the longer of the two gradients in texels of level 0.
		const Id texels = levelSize(image, constantU32(0), dimensions, arrayed);
		const Id floatN = _types.vector(ScalarKind::Float, dimensions);
		const auto length = [&](Id gradient) {
			return glslInstruction(kLength, floatType, { _builder.emitTyped(spirv::OpFMul, floatN, { gradient, texels }) });
		};
		// At least one texel, which is level 0: Log2 is undefined at zero.
		const Id longer = glslInstruction(kFMax, floatType, { length(gradientX), length(gradientY) });
		lambda = glslInstruction(kLog2, floatType,
			{ glslInstruction(kFMax, floatType, { longer, packFloatConstant(floatType, 1.0f) }) });
	} else if (implicit) {
		// x is the level that is accessed, y the lod before any clamp, which a bias is added to.
		const Id query = _builder.emitTyped(spirv::OpImageQueryLod, float2, { combined, coordinate });
		lambda = _builder.emitTyped(spirv::OpCompositeExtract, floatType, { query, bias != InvalidId ? 1u : 0u });
		if (bias != InvalidId) {
			lambda = _builder.emitTyped(spirv::OpFAdd, floatType, { lambda, bias });
		}
	}
	if (minLod != InvalidId) {
		lambda = glslInstruction(kFMax, floatType, { lambda, minLod });
	}

	const Id levels = _builder.emitTyped(spirv::OpImageQueryLevels, _uintType, { image });
	const Id top = _builder.emitTyped(spirv::OpConvertUToF, floatType,
		{ _builder.emitTyped(spirv::OpISub, _uintType, { levels, constantU32(1) }) });
	const Id clamped = glslInstruction(kFClamp, floatType, { lambda, packFloatConstant(floatType, 0.0f), top });
	// Ceil of the lod less a half rounds to the nearest level, halves down, as Vulkan's nearest mip mode does.
	const Id nearest = glslInstruction(kCeil, floatType,
		{ _builder.emitTyped(spirv::OpFSub, floatType, { clamped, packFloatConstant(floatType, 0.5f) }) });
	return _builder.emitTyped(spirv::OpConvertFToU, _uintType, { nearest });
}

// read(uint2 coordinate [, lod]), a uint3 coordinate on a texture3d, or a uint2
// coordinate and a uint layer on a texture2d_array: a texel by integer
// coordinate, with no sampler, at the lod given. A storage image takes no lod. Metal
// takes uint and ushort vectors and rejects int and float ones.
Id Emitter::emitTextureRead(const Expression& call, const Binding& texture) {
	const auto& arguments = call.arguments;
	const ResourceKind kind = texture.pointeeMsl.resource;
	const bool storage = texture.pointeeMsl.isStorageTexture();
	if (!arguments.empty() && arguments[0]->kind == ExpressionKind::Identifier) {
		const std::optional<ResolvedResource> first = resourceOf(*arguments[0]);
		if (first && first->binding.pointeeMsl.resource == ResourceKind::Sampler) {
			return emitClampedRead(call, texture, first->binding);
		}
	}
	if (kind == ResourceKind::TextureBuffer && arguments.size() != 1) {
		throw CompileError("read on a texture_buffer takes one coordinate: a texture_buffer has no mip levels");
	}
	// A storage image or a fetched cube takes a cube's face (and layer) as a layer of its own.
	const bool faces = storage || texture.pointeeMsl.isFetchedCube();
	const size_t layers = faces ? layerArguments(kind) : isArrayKind(kind) ? 1 : 0;
	const bool arrayed = layers > 0;
	const size_t fixed = 1 + layers;
	if (storage && arguments.size() == fixed + 1) {
		requireStorageLevelZero(*arguments[fixed], "read", texture.pointeeMsl.textureAccess);
	}
	if (arguments.size() < fixed || arguments.size() > fixed + 1) {
		throw CompileError(std::string("read takes a coordinate")
			+ (arrayed ? ", an array index" : "") + " and optionally a lod; this call passes "
			+ std::to_string(arguments.size()));
	}

	const uint32_t width = faces ? storageCoordinateWidth(kind) : textureCoordinateWidth(kind);
	Id coordinate = emitExpression(*arguments[0]);
	const Id coordinateType = _builder.typeOf(coordinate);
	const bool unsignedVector = _types.vectorWidth(coordinateType) == width
		&& !_types.isFloat(coordinateType) && !_types.isSignedInt(coordinateType)
		&& (_types.bitWidth(coordinateType) == 32 || _types.bitWidth(coordinateType) == 16);
	if (!unsignedVector) {
		const std::string suffix = width == 1 ? std::string() : std::to_string(width);
		throw CompileError("the coordinate of read has to be a uint" + suffix + " or a ushort" + suffix);
	}
	coordinate = convert(coordinate, coordinateType, _types.vector(ScalarKind::UInt, width));
	coordinate = appendLayers(coordinate, faces ? kind : arrayed ? ResourceKind::Texture2DArray : ResourceKind::Texture2D,
		arguments, 1, "read");

	Id lod = InvalidId;
	if (!storage && kind != ResourceKind::TextureBuffer) {
		if (isOneDimensional(kind) && arguments.size() == fixed + 1) {
			requireTexture1DLevelZero(*arguments[fixed], "read");
		}
		lod = arguments.size() == fixed + 1 && !isOneDimensional(kind)
			? emitLod(*arguments[fixed], "read") : constantU32(0);
	}
	return emitTexelFetch(texture, coordinate, lod);
}

// The fetch of one texel at an integer coordinate. A storage image and a texel buffer take no lod.
Id Emitter::emitTexelFetch(const Binding& texture, Id coordinate, Id lod) {
	const Id texel = _types.vector(textureSampledKind(texture.pointeeMsl.scalar), 4);
	const Id image = loadFrom(texture.id, texture.pointeeType);
	if (texture.pointeeMsl.isStorageTexture()) {
		return texturePixels(texture, _builder.emitTyped(spirv::OpImageRead, texel, { image, coordinate }));
	}
	if (texture.pointeeMsl.resource == ResourceKind::TextureBuffer) {
		// Dim Buffer takes no Lod operand.
		return texturePixels(texture, _builder.emitTyped(spirv::OpImageFetch, texel, { image, coordinate }));
	}
	return textureTexel(texture, _builder.emitTyped(spirv::OpImageFetch, texel,
		{ image, coordinate, kImageOperandsLod, lod }));
}

// Metal 4.1's read(sampler, int coord [, array or face [, array]] [, int offset] [, lod]) (MSL 6.13 lines 11391
// to 11399): coord + offset is clamped to the edge; the face, the array index and the lod are not. Only a
// constexpr sampler that clamps to the edge is taken: the text does not say what another address mode does.
Id Emitter::emitClampedRead(const Expression& call, const Binding& texture, const Binding& sampler) {
	const auto& arguments = call.arguments;
	const ResourceKind kind = texture.pointeeMsl.resource;
	const bool clamps = std::any_of(_embeddedSamplers.begin(), _embeddedSamplers.end(), [&](const EmbeddedSampler& other) {
		return other.variable == sampler.id && other.state.sAddress == SamplerAddress::ClampToEdge
			&& other.state.tAddress == SamplerAddress::ClampToEdge && other.state.rAddress == SamplerAddress::ClampToEdge;
	});
	if (!sampler.embeddedSampler || !clamps) {
		throw CompileError("read with a sampler is lowered with a constexpr sampler whose address modes are all "
			"clamp_to_edge only");
	}
	const bool storage = texture.pointeeMsl.isStorageTexture();
	const bool buffer = kind == ResourceKind::TextureBuffer;
	// As in read without a sampler: a storage image or a fetched cube takes its face as a layer.
	const bool faces = storage || texture.pointeeMsl.isFetchedCube();
	const size_t layers = faces ? layerArguments(kind) : isArrayKind(kind) ? 1 : 0;
	const bool offsets = kind == ResourceKind::Texture2D || kind == ResourceKind::Texture2DArray
		|| kind == ResourceKind::Texture3D;
	const size_t fixed = 2 + layers;
	const size_t lodAt = fixed + (offsets ? 1 : 0);
	if (arguments.size() < fixed || arguments.size() > lodAt + (buffer ? 0 : 1)) {
		throw CompileError("read with a sampler takes the sampler, a coordinate, the face or array index of the kind, "
			"and then only the offset and lod it has; this call passes " + std::to_string(arguments.size()));
	}

	// The components that are clamped, and all of them with the layer.
	const uint32_t width = storageCoordinateWidth(kind);
	const uint32_t total = width + (layers ? 1 : 0);
	Id coordinate = emitExpression(*arguments[1]);
	const Id given = _builder.typeOf(coordinate);
	// A scalar converts to the int the signature names, so a uint one is taken too (1D and texture_buffer).
	const bool scalar = width == 1 && _types.vectorWidth(given) == 1 && !_types.isFloat(given) && _types.bitWidth(given) >= 16;
	if (!scalar && given != _types.vector(ScalarKind::Int, width)) {
		throw CompileError("the coordinate of read with a sampler has to be an int"
			+ (width == 1 ? std::string() : std::to_string(width)));
	}
	coordinate = convert(coordinate, given, _types.vector(ScalarKind::UInt, width));
	coordinate = appendLayers(coordinate, faces ? kind : layers ? ResourceKind::Texture2DArray : ResourceKind::Texture2D,
		arguments, 2, "read");
	const Id intVector = _types.vector(ScalarKind::Int, total);
	coordinate = _builder.emitTyped(spirv::OpBitcast, intVector, { coordinate });

	const auto constant = [&](int32_t value) {
		return _builder.emitDeclTyped(spirv::OpConstant, _intType, { static_cast<uint32_t>(value) });
	};
	if (offsets && arguments.size() > fixed) {
		Id offset = texelOffset(*arguments[fixed], width, "read");
		if (layers) {
			offset = _builder.emitTyped(spirv::OpCompositeConstruct, intVector, { offset, constant(0) });
		}
		coordinate = _builder.emitTyped(spirv::OpIAdd, intVector, { coordinate, offset });
	}
	Id lod = storage || buffer ? InvalidId : constantU32(0);
	if (arguments.size() > lodAt) {
		if (storage) {
			requireStorageLevelZero(*arguments[lodAt], "read", texture.pointeeMsl.textureAccess);
		} else if (isOneDimensional(kind)) {
			requireTexture1DLevelZero(*arguments[lodAt], "read");
		} else {
			lod = emitLod(*arguments[lodAt], "read");
		}
	}

	if (!_imageQueryDeclared) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::ImageQuery) });
		_imageQueryDeclared = true;
	}
	// A fetched cube's size has its face count as a third component.
	const uint32_t sizeWidth = texture.pointeeMsl.isFetchedCube() ? 3 : textureSizeWidth(kind);
	const Id image = loadFrom(texture.id, texture.pointeeType);
	const Id size = _builder.emitTyped(storage || buffer ? spirv::OpImageQuerySize : spirv::OpImageQuerySizeLod,
		_types.vector(ScalarKind::UInt, sizeWidth),
		storage || buffer ? std::vector<uint32_t>{ image } : std::vector<uint32_t>{ image, lod });
	std::vector<uint32_t> low(width, constant(0));
	std::vector<uint32_t> high;
	for (uint32_t i = 0; i < width; ++i) {
		const Id length = sizeWidth == 1 ? size
			: _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { size, i });
		high.push_back(_builder.emitTyped(spirv::OpISub, _intType, { length, constant(1) }));
	}
	if (layers) {
		low.push_back(constant(INT32_MIN));
		high.push_back(constant(INT32_MAX));
	}
	const Id lowest = total == 1 ? low[0] : _builder.emitTyped(spirv::OpCompositeConstruct, intVector, low);
	const Id highest = total == 1 ? high[0] : _builder.emitTyped(spirv::OpCompositeConstruct, intVector, high);
	constexpr uint32_t kSClamp = 45;
	coordinate = glslInstruction(kSClamp, intVector, { coordinate, lowest, highest });
	return emitTexelFetch(texture, coordinate, lod);
}

// The methods of a multisampled texture: read(coordinate [, array index], sample) is
// OpImageFetch with the Sample operand and no lod, get_num_samples is
// OpImageQuerySamples, and the size queries take no argument.
Id Emitter::emitMultisampledCall(const Expression& call, const Binding& texture) {
	const std::string& method = call.left->memberName;
	const auto& arguments = call.arguments;
	const ResourceKind kind = texture.pointeeMsl.resource;
	const bool arrayed = isArrayKind(kind);
	if (method == "get_width" || method == "get_height") {
		return emitTextureSize(call, texture, method == "get_width" ? SizeComponent::Width : SizeComponent::Height);
	}
	if (method == "get_array_size" && arrayed) {
		return emitTextureSize(call, texture, SizeComponent::ArraySize);
	}
	if (method == "get_num_samples") {
		if (!arguments.empty()) {
			throw CompileError("get_num_samples takes no arguments");
		}
		if (!_imageQueryDeclared) {
			_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::ImageQuery) });
			_imageQueryDeclared = true;
		}
		return _builder.emitTyped(spirv::OpImageQuerySamples, _uintType, { loadFrom(texture.id, texture.pointeeType) });
	}
	if (method != "read") {
		throw CompileError("the " + typeName(texture.pointeeMsl) + " method \"" + method + "\" is not lowered yet; mslc lowers "
			"read, get_num_samples, get_width, get_height and get_array_size on a multisampled texture");
	}
	const size_t fixed = arrayed ? 3 : 2;
	if (arguments.size() != fixed) {
		throw CompileError(std::string("read on a multisampled texture takes a coordinate")
			+ (arrayed ? ", an array index" : "") + " and a sample index");
	}
	Id coordinate = emitExpression(*arguments[0]);
	const Id coordinateType = _builder.typeOf(coordinate);
	const bool unsignedPair = _types.vectorWidth(coordinateType) == 2 && !_types.isFloat(coordinateType)
		&& !_types.isSignedInt(coordinateType) && (_types.bitWidth(coordinateType) == 32 || _types.bitWidth(coordinateType) == 16);
	if (!unsignedPair) {
		throw CompileError("the coordinate of read has to be a uint2 or a ushort2");
	}
	coordinate = convert(coordinate, coordinateType, _types.vector(ScalarKind::UInt, 2));
	if (arrayed) {
		coordinate = appendArrayLayer(coordinate, ScalarKind::UInt, *arguments[1], "read");
	}
	const Id sampleIndex = layerIndex(*arguments[fixed - 1], "read", "sample index");
	const Id image = loadFrom(texture.id, texture.pointeeType);
	return textureTexel(texture, _builder.emitTyped(spirv::OpImageFetch,
		_types.vector(textureSampledKind(texture.pointeeMsl.scalar), 4),
		{ image, coordinate, 0x40 /* Sample */, sampleIndex }));
}

// get_width(), get_height() and get_depth() or get_array_size() (component 0,
// 1 and 2 of the size), of level 0 or of the lod given.
Id Emitter::emitTextureSize(const Expression& call, const Binding& texture, SizeComponent component) {
	const std::string& name = call.left->memberName;
	const bool buffer = texture.pointeeMsl.resource == ResourceKind::TextureBuffer;
	const bool storage = texture.pointeeMsl.isStorageTexture() || texture.pointeeMsl.isMultisampled || buffer;
	if (storage && !call.arguments.empty()) {
		if (buffer || texture.pointeeMsl.isMultisampled) {
			throw CompileError(buffer ? name + " takes no arguments: a texture_buffer has no mip levels"
				: name + " takes no arguments: a multisampled texture has no mip levels");
		}
		if (call.arguments.size() == 1 && texture.pointeeMsl.isStorageTexture()) {
			requireStorageLevelZero(*call.arguments[0], name, texture.pointeeMsl.textureAccess);
		}
	}
	if (call.arguments.size() > 1) {
		throw CompileError(name + " takes an optional lod; this call passes "
			+ std::to_string(call.arguments.size()));
	}

	const bool oneLevel = isOneDimensional(texture.pointeeMsl.resource);
	if (oneLevel && !call.arguments.empty()) {
		requireTexture1DLevelZero(*call.arguments[0], name);
	}
	const Id lod = storage ? InvalidId
		: call.arguments.empty() || oneLevel ? constantU32(0) : emitLod(*call.arguments[0], name);

	if (!_imageQueryDeclared) {
		_builder.emit(spirv::OpCapability, { static_cast<uint32_t>(spirv::Capability::ImageQuery) });
		_imageQueryDeclared = true;
	}

	const Id image = loadFrom(texture.id, texture.pointeeType);
	// A fetched cube is the 2D array of its faces, so its size has their count as a third component.
	const bool cubeFaces = texture.pointeeMsl.isFetchedCube();
	const Id size = _builder.emitTyped(storage ? spirv::OpImageQuerySize : spirv::OpImageQuerySizeLod,
		_types.vector(ScalarKind::UInt, cubeFaces ? 3 : textureSizeWidth(texture.pointeeMsl.resource)),
		storage ? std::vector<uint32_t>{ image } : std::vector<uint32_t>{ image, lod });
	if (cubeFaces && component == SizeComponent::ArraySize) {
		return _builder.emitTyped(spirv::OpUDiv, _uintType,
			{ _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { size, 2u }), constantU32(6) });
	}
	if (texture.pointeeMsl.resource == ResourceKind::Texture1D || buffer) {
		return size;
	}
	const uint32_t index = component == SizeComponent::ArraySize && texture.pointeeMsl.resource == ResourceKind::Texture1DArray
		? 1u : static_cast<uint32_t>(component);
	return _builder.emitTyped(spirv::OpCompositeExtract, _uintType, { size, index });
}

// A mip level argument: any number, converted to the uint the instruction takes.
Id Emitter::emitLod(const Expression& expression, const std::string& callName) {
	const Id value = emitNonComponent(expression, callName);
	const Id type = _builder.typeOf(value);
	if (_types.vectorWidth(type) != 1 || _types.bitWidth(type) < 8) {
		throw CompileError("the lod of " + callName + " has to be a number");
	}

	return convert(value, type, _uintType);
}

} // namespace mslc
