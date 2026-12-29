// The pixel data types of MSL 2.7 (table 2.6) as structs of their stored bits.
#include "ast.h"

#include <map>

namespace mslc {

namespace {

constexpr PixelFormat kPixelFormats[] = {
	{ "r8unorm", PixelEncoding::Unorm, 1, 8, true, true },
	{ "r8snorm", PixelEncoding::Snorm, 1, 8, true, true },
	{ "r16unorm", PixelEncoding::Unorm, 1, 16, false, true },
	{ "r16snorm", PixelEncoding::Snorm, 1, 16, false, true },
	{ "rg8unorm", PixelEncoding::Unorm, 2, 8, true, true },
	{ "rg8snorm", PixelEncoding::Snorm, 2, 8, true, true },
	{ "rg16unorm", PixelEncoding::Unorm, 2, 16, false, true },
	{ "rg16snorm", PixelEncoding::Snorm, 2, 16, false, true },
	{ "rgba8unorm", PixelEncoding::Unorm, 4, 8, true, true },
	{ "srgba8unorm", PixelEncoding::Srgb, 4, 8, true, true },
	{ "rgba8snorm", PixelEncoding::Snorm, 4, 8, true, true },
	{ "rgba16unorm", PixelEncoding::Unorm, 4, 16, false, true },
	{ "rgba16snorm", PixelEncoding::Snorm, 4, 16, false, true },
	{ "rgb10a2", PixelEncoding::Rgb10a2, 4, 0, true, true },
	{ "rg11b10f", PixelEncoding::Rg11b10f, 3, 0, true, true },
	{ "rgb9e5", PixelEncoding::Rgb9e5, 3, 0, true, true },
};

// The one member has a name no source can spell. Its type gives table 2.6's size and alignment: packed
// vectors of the channels, or a uint.
StructDecl makePixelStruct(const PixelFormat& format, ScalarKind alu) {
	StructField bits;
	bits.name = "<bits>";
	bits.type.scalar = format.bits == 8 ? ScalarKind::UChar : format.bits == 16 ? ScalarKind::UShort : ScalarKind::UInt;
	if (format.bits != 0 && format.channels > 1) {
		bits.type.vectorWidth = format.channels;
		bits.type.isPacked = true;
	}
	StructDecl decl;
	decl.name = pixelTypeName(format, alu);
	decl.fields.push_back(std::move(bits));
	decl.pixel = &format;
	decl.pixelScalar = alu;
	return decl;
}

}

const PixelFormat* findPixelFormat(std::string_view name) {
	for (const PixelFormat& format: kPixelFormats) {
		if (name == format.name) {
			return &format;
		}
	}
	return nullptr;
}

// Qualified, so that no user struct or class template instance has the same name.
std::string pixelTypeName(const PixelFormat& format, ScalarKind alu) {
	return "metal::" + std::string(format.name) + (alu == ScalarKind::Half ? "<half" : "<float")
		+ (format.channels > 1 ? std::to_string(format.channels) : "") + ">";
}

const StructDecl* findPixelStruct(const std::string& name) {
	static const std::map<std::string, StructDecl> structs = [] {
		std::map<std::string, StructDecl> made;
		for (const PixelFormat& format: kPixelFormats) {
			for (const ScalarKind alu: { ScalarKind::Half, ScalarKind::Float }) {
				if (alu == ScalarKind::Half ? format.takesHalf : format.takesFloat) {
					made.emplace(pixelTypeName(format, alu), makePixelStruct(format, alu));
				}
			}
		}
		return made;
	}();
	const auto found = structs.find(name);
	return found == structs.end() ? nullptr : &found->second;
}

}
