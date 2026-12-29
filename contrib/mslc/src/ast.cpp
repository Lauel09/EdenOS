#include "ast.h"

#include <algorithm>

namespace mslc {

namespace {
constexpr std::string_view kImageblockPrefix = "<imageblock:";
}

bool imageblockType(const Type& type, std::string* element, bool* implicit) {
	if (type.namedType.rfind(kImageblockPrefix, 0) != 0 || type.namedType.size() < kImageblockPrefix.size() + 3
		|| type.namedType.back() != '>') {
		return false;
	}
	auto separator = type.namedType.rfind(':');
	if (separator < kImageblockPrefix.size()) return false;
	auto layout = std::string_view(type.namedType).substr(separator + 1, type.namedType.size() - separator - 2);
	if (layout != "explicit" && layout != "implicit") return false;
	if (element) *element = type.namedType.substr(kImageblockPrefix.size(), separator - kImageblockPrefix.size());
	if (implicit) *implicit = layout == "implicit";
	return true;
}

std::string makeImageblockType(const std::string& element, bool implicit) {
	return std::string(kImageblockPrefix) + element + (implicit ? ":implicit>" : ":explicit>");
}

const char* scalarKindName(ScalarKind kind) {
	switch (kind) {
		case ScalarKind::Void: return "void";
		case ScalarKind::Bool: return "bool";
		case ScalarKind::Char: return "char";
		case ScalarKind::UChar: return "uchar";
		case ScalarKind::Short: return "short";
		case ScalarKind::UShort: return "ushort";
		case ScalarKind::Int: return "int";
		case ScalarKind::UInt: return "uint";
		case ScalarKind::Long: return "long";
		case ScalarKind::ULong: return "ulong";
		case ScalarKind::Half: return "half";
		case ScalarKind::Float: return "float";
		case ScalarKind::Double: return "double";
		case ScalarKind::BFloat: return "bfloat";
	}

	return "unknown";
}

const char* resourceKindName(ResourceKind kind) {
	switch (kind) {
		case ResourceKind::None: return "none";
		case ResourceKind::Texture1D: return "texture1d";
		case ResourceKind::Texture2D: return "texture2d";
		case ResourceKind::TextureCube: return "texturecube";
		case ResourceKind::Texture3D: return "texture3d";
		case ResourceKind::Texture2DArray: return "texture2d_array";
		case ResourceKind::Texture1DArray: return "texture1d_array";
		case ResourceKind::TextureCubeArray: return "texturecube_array";
		case ResourceKind::TextureBuffer: return "texture_buffer";
		case ResourceKind::Sampler: return "sampler";
	}

	return "unknown";
}

ScalarKind textureSampledKind(ScalarKind element) {
	switch (element) {
		case ScalarKind::Short: return ScalarKind::Int;
		case ScalarKind::UShort: return ScalarKind::UInt;
		case ScalarKind::Half: return ScalarKind::Float;
		default: return element;
	}
}

const char* textureAccessName(TextureAccess access) {
	switch (access) {
		case TextureAccess::Sample: return "sample";
		case TextureAccess::Write: return "write";
		case TextureAccess::Read: return "read";
		case TextureAccess::ReadWrite: return "read_write";
	}

	return "unknown";
}

std::string typeName(const Type& type) {
	std::string imageblockElement;
	bool implicitImageblock = false;
	if (imageblockType(type, &imageblockElement, &implicitImageblock)) {
		return "imageblock<" + imageblockElement
			+ (implicitImageblock ? ", imageblock_layout_implicit>" : ">");
	}

	if (type.isMeshGridProperties) {
		return "mesh_grid_properties";
	}
	if (type.isMesh) {
		const char* topology = type.meshTopology == MeshTopology::Point ? "point"
			: type.meshTopology == MeshTopology::Line ? "line" : "triangle";
		return "metal::mesh<" + type.meshVertexType + ", "
			+ (type.meshPrimitiveType.empty() ? "void" : type.meshPrimitiveType) + ", "
			+ std::to_string(type.meshMaxVertices) + ", " + std::to_string(type.meshMaxPrimitives)
			+ ", topology::" + topology + ">";
	}
	if (type.resource == ResourceKind::Sampler) {
		return "sampler";
	}
	if (type.isTexture()) {
		std::string kindName = !type.isDepth ? std::string(resourceKindName(type.resource))
			: type.resource == ResourceKind::Texture2D ? "depth2d" : type.resource == ResourceKind::Texture2DArray ? "depth2d_array"
			: type.resource == ResourceKind::TextureCube ? "depthcube" : "depthcube_array";
		if (type.isMultisampled) {
			const size_t array = kindName.find("_array");
			kindName = array == std::string::npos ? kindName + "_ms" : kindName.substr(0, array) + "_ms_array";
		}
		// A function template's parameter still to be deduced, "<T>", is spelled as its name.
		const std::string sampled = type.namedType.size() > 2 && type.namedType.front() == '<'
			? type.namedType.substr(1, type.namedType.size() - 2) : std::string(scalarKindName(type.scalar));
		const TextureAccess defaultAccess = type.isMultisampled ? TextureAccess::Read : TextureAccess::Sample;
		return kindName + "<" + sampled
			+ (type.textureAccess == defaultAccess ? std::string()
				: std::string(", access::") + textureAccessName(type.textureAccess))
			+ (type.coherent ? ", memory_coherence_device>" : ">");
	}

	std::string name = type.isAuto ? std::string("auto")
		: type.namedType.empty() ? std::string(scalarKindName(type.scalar))
		: type.namedType;

	// vec<T, N>, packed_vec<T, N> or matrix<T, C, R> of an element or a size still to deduce.
	const bool marker = type.namedType.size() > 2 && type.namedType.front() == '<' && type.namedType.back() == '>';
	if (type.hasSizeParam() || (marker && type.vectorWidth > 1)) {
		const auto size = [](const std::string& param, uint32_t count) {
			if (param.empty()) {
				return std::to_string(count);
			}
			return param.rfind("<template ", 0) == 0 && param.size() > 11 ? param.substr(10, param.size() - 11) : param;
		};
		const std::string elem = marker ? type.namedType.substr(1, type.namedType.size() - 2) : std::string(scalarKindName(type.scalar));
		name = std::string(type.isMatrix() ? "matrix<" : type.isPacked ? "packed_vec<" : "vec<") + elem + ", "
			+ (type.isMatrix() ? size(type.matrixColumnsParam, type.matrixColumns) + ", " : std::string())
			+ size(type.vectorWidthParam, type.vectorWidth) + ">";
	} else if (type.namedType.empty() && type.isMatrix()) {
		name += std::to_string(type.matrixColumns) + "x" + std::to_string(type.vectorWidth);
	} else if (type.namedType.empty() && type.vectorWidth > 1) {
		name += std::to_string(type.vectorWidth);
		if (type.isPacked) {
			name = "packed_" + name;
		}
	}
	if (type.isAtomic) {
		name = "atomic_" + name;
	}
	if (type.arrayLength) {
		name += "[" + std::to_string(*type.arrayLength) + "]";
	}
	for (const uint32_t inner: type.innerArrayLengths) {
		name += "[" + std::to_string(inner) + "]";
	}
	if (type.isPointer) {
		name += "*";
	}
	if (type.isConst) {
		name = "const " + name;
	}
	if (type.coherent) {
		name = "coherent " + name;
	}

	return name;
}

const char* samplerAddressName(SamplerAddress mode) {
	switch (mode) {
		case SamplerAddress::ClampToZero: return "ClampToZero";
		case SamplerAddress::ClampToEdge: return "ClampToEdge";
		case SamplerAddress::Repeat: return "Repeat";
		case SamplerAddress::MirroredRepeat: return "MirrorRepeat";
	}

	return "unknown";
}

const char* samplerFilterName(SamplerFilter filter) {
	return filter == SamplerFilter::Linear ? "Linear" : "Nearest";
}

const char* samplerMipFilterName(SamplerMipFilter filter) {
	switch (filter) {
		case SamplerMipFilter::None: return "None";
		case SamplerMipFilter::Nearest: return "Nearest";
		case SamplerMipFilter::Linear: return "Linear";
	}

	return "unknown";
}

const char* samplerCompareName(SamplerCompare compare) {
	switch (compare) {
		case SamplerCompare::Never: return "Never";
		case SamplerCompare::Less: return "Less";
		case SamplerCompare::LessEqual: return "LessEqual";
		case SamplerCompare::Greater: return "Greater";
		case SamplerCompare::GreaterEqual: return "GreaterEqual";
		case SamplerCompare::Equal: return "Equal";
		case SamplerCompare::NotEqual: return "NotEqual";
		case SamplerCompare::Always: return "Always";
	}

	return "unknown";
}

const char* samplerBorderName(SamplerBorder border) {
	switch (border) {
		case SamplerBorder::TransparentBlack: return "TransparentBlack";
		case SamplerBorder::OpaqueBlack: return "OpaqueBlack";
		case SamplerBorder::OpaqueWhite: return "OpaqueWhite";
	}

	return "unknown";
}

const char* addressSpaceName(AddressSpace space) {
	switch (space) {
		case AddressSpace::Device: return "device";
		case AddressSpace::Constant: return "constant";
		case AddressSpace::Threadgroup: return "threadgroup";
		case AddressSpace::Thread: return "thread";
		case AddressSpace::ObjectData: return "object_data";
		case AddressSpace::None: break;
	}

	return "none";
}

uint32_t scalarBitWidth(ScalarKind kind) {
	switch (kind) {
		case ScalarKind::Bool: return 1;
		case ScalarKind::Char:
		case ScalarKind::UChar: return 8;
		case ScalarKind::Short:
		case ScalarKind::UShort:
		case ScalarKind::Half:
		case ScalarKind::BFloat: return 16;
		case ScalarKind::Int:
		case ScalarKind::UInt:
		case ScalarKind::Float: return 32;
		case ScalarKind::Long:
		case ScalarKind::ULong:
		case ScalarKind::Double: return 64;
		case ScalarKind::Void: return 0;
	}

	return 0;
}

const FunctionDecl* TranslationUnit::findFunction(const std::string& name) const {
	for (const auto& function: functions) {
		if (function.name == name) {
			return &function;
		}
	}

	return nullptr;
}

bool TranslationUnit::defaultConstructsTrivially(const StructDecl& decl) const {
	if (decl.hasConstructors && !decl.trivialDefault) {
		return false;
	}
	return std::all_of(decl.fields.begin(), decl.fields.end(), [this](const StructField& field) {
		// A const member has no initialiser to take its value from: Apple deletes the default constructor.
		if (field.type.isConst && !field.type.isPointer) {
			return false;
		}
		const StructDecl* member = field.type.namedType.empty() || field.type.isPointer
			? nullptr : findStruct(field.type.namedType);
		return !member || defaultConstructsTrivially(*member);
	});
}

std::string interpolantName(const Type& value, bool noPerspective) {
	return "metal::interpolant<" + typeName(value) + ", interpolation::"
		+ (noPerspective ? "no_perspective>" : "perspective>");
}

const StructDecl* interpolantStruct(const std::string& name) {
	static const std::vector<StructDecl> all = [] {
		std::vector<StructDecl> made;
		for (const ScalarKind scalar: { ScalarKind::Float, ScalarKind::Half }) {
			for (const uint32_t width: { 0u, 2u, 3u, 4u }) {
				for (const bool noPerspective: { false, true }) {
					StructDecl decl;
					decl.interpolant = Type { scalar, width };
					decl.noPerspective = noPerspective;
					decl.name = interpolantName(*decl.interpolant, noPerspective);
					StructField input;
					input.type = Type { ScalarKind::UInt };
					input.name = "interpolant input";   // no source can spell it
					decl.fields.push_back(std::move(input));
					made.push_back(std::move(decl));
				}
			}
		}
		return made;
	}();
	for (const StructDecl& decl: all) {
		if (decl.name == name) {
			return &decl;
		}
	}
	return nullptr;
}

bool TranslationUnit::holdsInterpolant(const std::string& name, int depth) const {
	const StructDecl* decl = name.empty() || depth > 16 ? nullptr : findStruct(name);
	return decl && (decl->interpolant || std::any_of(decl->fields.begin(), decl->fields.end(), [&](const StructField& field) {
		return !field.type.isPointer && holdsInterpolant(field.type.namedType, depth + 1);
	}));
}

bool TranslationUnit::runsConstructor(const Type& type) const {
	const StructDecl* decl = type.namedType.empty() || type.isPointer ? nullptr : findStruct(type.namedType);
	return decl && ((decl->hasConstructors && !decl->trivialDefault)
		|| std::any_of(decl->fields.begin(), decl->fields.end(),
			[this](const StructField& field) { return runsConstructor(field.type); }));
}

// The arguments of an indirect draw or dispatch, which the Metal library declares (Metal documentation,
// "MTLDrawPrimitivesIndirectArguments" and the others).
static const StructDecl* indirectArgumentsStruct(const std::string& name) {
	static const std::vector<StructDecl> all = [] {
		const Type uint { ScalarKind::UInt };
		const Type sint { ScalarKind::Int };
		Type grid = uint;
		grid.arrayLength = 3;
		const auto made = [](const char* name, std::initializer_list<std::pair<const char*, Type>> fields) {
			StructDecl decl;
			decl.name = name;
			for (const auto& [field, type]: fields) {
				decl.fields.emplace_back();
				decl.fields.back().name = field;
				decl.fields.back().type = type;
			}
			return decl;
		};
		return std::vector<StructDecl> {
			made("MTLDrawPrimitivesIndirectArguments", { { "vertexCount", uint }, { "instanceCount", uint },
				{ "vertexStart", uint }, { "baseInstance", uint } }),
			made("MTLDrawIndexedPrimitivesIndirectArguments", { { "indexCount", uint }, { "instanceCount", uint },
				{ "indexStart", uint }, { "baseVertex", sint }, { "baseInstance", uint } }),
			made("MTLDrawPatchIndirectArguments", { { "patchCount", uint }, { "instanceCount", uint },
				{ "patchStart", uint }, { "baseInstance", uint } }),
			made("MTLDispatchThreadgroupsIndirectArguments", { { "threadgroupsPerGrid", grid } }),
		};
	}();
	const auto found = std::find_if(all.begin(), all.end(), [&](const StructDecl& decl) { return decl.name == name; });
	return found == all.end() ? nullptr : &*found;
}

const StructDecl* TranslationUnit::findStruct(const std::string& name) const {
	for (const auto& decl: structs) {
		if (decl.name == name) {
			return &decl;
		}
	}

	if (const StructDecl* pixel = findPixelStruct(name)) {
		return pixel;
	}
	if (const StructDecl* interpolant = interpolantStruct(name)) {
		return interpolant;
	}
	return indirectArgumentsStruct(name);
}

bool isCopyConstructor(const FunctionDecl& function) {
	if (!function.isConstructor || function.parameters.empty()) {
		return false;
	}
	const Type& first = function.parameters.front().type;
	return first.namedType == function.returnType.namedType && !first.isPointer && !first.arrayLength
		&& std::all_of(function.parameters.begin() + 1, function.parameters.end(),
			[](const Parameter& parameter) { return parameter.hasDefault; });
}

bool acceptsArgumentCount(const std::vector<Parameter>& parameters, size_t count, size_t atOrder) {
	if (count > parameters.size()) {
		return false;
	}
	return std::all_of(parameters.begin() + count, parameters.end(),
		[atOrder](const Parameter& parameter) { return parameter.hasDefault && parameter.defaultOrder <= atOrder; });
}

ExpressionPtr cloneExpression(const Expression& expression) {
	auto copy = std::make_unique<Expression>();
	copy->kind = expression.kind;
	copy->intValue = expression.intValue;
	copy->intKind = expression.intKind;
	copy->floatValue = expression.floatValue;
	copy->enumName = expression.enumName;
	copy->floatIsHalf = expression.floatIsHalf;
	copy->floatIsBFloat = expression.floatIsBFloat;
	copy->boolValue = expression.boolValue;
	copy->isSizeof = expression.isSizeof;
	copy->isWritten = expression.isWritten;
	copy->isAlignof = expression.isAlignof;
	copy->name = expression.name;
	copy->memberName = expression.memberName;
	copy->isDereference = expression.isDereference;
	copy->isArrow = expression.isArrow;
	copy->convertsOnly = expression.convertsOnly;
	copy->isPointerCast = expression.isPointerCast;
	copy->requireInteger = expression.requireInteger;
	copy->stdlibBeside = expression.stdlibBeside;
	copy->overloadNames = expression.overloadNames;
	copy->unqualifiedCall = expression.unqualifiedCall;
	copy->fileScope = expression.fileScope;
	copy->hasTemplateArguments = expression.hasTemplateArguments;
	copy->templateArguments = expression.templateArguments;
	copy->templateDependent = expression.templateDependent;
	copy->templateKeyword = expression.templateKeyword;
	copy->namesConcreteStruct = expression.namesConcreteStruct;
	copy->constructorCall = expression.constructorCall;
	copy->listInit = expression.listInit;
	copy->copyListInit = expression.copyListInit;
	copy->initialises = expression.initialises;
	copy->binaryOperator = expression.binaryOperator;
	copy->compoundOperator = expression.compoundOperator;
	copy->unaryOperator = expression.unaryOperator;
	copy->constructType = expression.constructType;
	copy->constantValue = expression.constantValue;
	copy->line = expression.line;
	copy->height = expression.height;
	for (const ExpressionPtr& argument: expression.arguments) {
		copy->arguments.push_back(cloneExpression(*argument));
	}
	for (const InitializerElement& element: expression.elements) {
		copy->elements.push_back({ element.fieldName, cloneExpression(*element.value) });
	}
	if (expression.left) {
		copy->left = cloneExpression(*expression.left);
	}
	if (expression.right) {
		copy->right = cloneExpression(*expression.right);
	}
	return copy;
}

bool sameParameterTypes(const FunctionDecl& a, const FunctionDecl& b) {
	if (a.parameters.size() != b.parameters.size()) {
		return false;
	}

	for (size_t i = 0; i < a.parameters.size(); ++i) {
		const Type& x = a.parameters[i].type;
		const Type& y = b.parameters[i].type;
		// array<T, N> is a class, and its length part of it.
		if (x.isStdArray != y.isStdArray || x.isPatchControlPoint != y.isPatchControlPoint
			|| (x.isStdArray && x.arrayLength != y.arrayLength)) {
			return false;
		}
		// An array parameter is a pointer to its element whatever its length, and a const
		// on a parameter passed by value is not part of the signature; on a pointer or a
		// reference, it and the address space are. An array<T, N> of textures or samplers is
		// a value of its own, and its length is part of the signature.
		const bool pointerX = x.isPointer || (x.arrayLength && !x.isStdArray && x.resource == ResourceKind::None);
		const bool pointerY = y.isPointer || (y.arrayLength && !y.isStdArray && y.resource == ResourceKind::None);
		const bool referenceX = a.parameters[i].isReference;
		if (referenceX != b.parameters[i].isReference || pointerX != pointerY
			|| a.parameters[i].atomicReference != b.parameters[i].atomicReference
			|| a.parameters[i].referencedLength != b.parameters[i].referencedLength
			|| x.innerArrayLengths != y.innerArrayLengths
			|| (x.resource != ResourceKind::None && x.arrayLength != y.arrayLength)) {
			return false;
		}
		if ((pointerX || referenceX) && (x.isConst != y.isConst || x.addressSpace != y.addressSpace)) {
			return false;
		}
		if (x.scalar != y.scalar || x.vectorWidth != y.vectorWidth || x.vectorWidthParam != y.vectorWidthParam
			|| x.matrixColumns != y.matrixColumns || x.matrixColumnsParam != y.matrixColumnsParam || x.isPacked != y.isPacked
			|| x.namedType != y.namedType || x.enumName != y.enumName || x.isAtomic != y.isAtomic
			|| x.resource != y.resource || x.textureAccess != y.textureAccess || x.coherent != y.coherent
			|| x.isDepth != y.isDepth || x.isMultisampled != y.isMultisampled) {
			return false;
		}
	}

	return true;
}

std::string parameterSignature(const Parameter& parameter) {
	Type type = parameter.type;
	// An array of textures or samplers is not a pointer to one, and its length tells overloads apart.
	const bool resourceArray = type.resource != ResourceKind::None && type.arrayLength.has_value();
	const bool arrayClass = !resourceArray && type.isStdArray && type.arrayLength && !type.isPointer;
	const bool pointer = !resourceArray && !arrayClass && (type.isPointer || type.arrayLength.has_value());
	if (pointer) {
		type.arrayLength.reset();
		type.isPointer = true;
	}
	if (!pointer && !parameter.isReference) {
		type.isConst = false;
	}
	if (!type.enumName.empty()) {
		type.namedType = type.enumName;
	}
	const bool arrayReference = parameter.referencedLength || !parameter.referencedLengthParam.empty();
	if (arrayReference) {
		type.isPointer = false;
	}
	std::string name;
	if (resourceArray) {
		const uint32_t length = *type.arrayLength;
		type.arrayLength.reset();
		type.isStdArray = false;
		name = "array<" + typeName(type) + ", " + std::to_string(length) + ">";
	} else if (type.isPatchControlPoint) {
		Type element = type;
		element.arrayLength.reset();
		element.isStdArray = false;
		element.isPatchControlPoint = false;
		name = "patch_control_point<" + typeName(element) + ">";
	} else if (arrayClass) {
		Type element = type;
		element.arrayLength.reset();
		element.innerArrayLengths.clear();
		element.isConst = false;
		name = typeName(element);
		for (auto length = type.innerArrayLengths.rbegin(); length != type.innerArrayLengths.rend(); ++length) {
			name = "array<" + name + ", " + std::to_string(*length) + ">";
		}
		name = (type.isConst ? "const array<" : "array<") + name + ", " + std::to_string(*type.arrayLength) + ">";
	} else {
		name = typeName(type);
	}
	if ((pointer || parameter.isReference) && type.addressSpace != AddressSpace::None) {
		name = std::string(addressSpaceName(type.addressSpace)) + " " + name;
	}
	if (arrayReference) {
		// The deduced length is the constant's marker, "<template N>".
		const std::string& marker = parameter.referencedLengthParam;
		return name + " (&)[" + (marker.empty() ? std::to_string(parameter.referencedLength)
			: marker.substr(10, marker.size() - 11)) + "]";
	}
	// "device atomic_uint&" is passed as a pointer and stays a different signature from "device atomic_uint*".
	return parameter.isReference || parameter.atomicReference ? name + "&" : name;
}

std::string parameterSignature(const FunctionDecl& function) {
	std::string signature;
	for (const Parameter& parameter: function.parameters) {
		signature += (signature.empty() ? "" : ",") + parameterSignature(parameter);
	}
	return signature;
}

}
