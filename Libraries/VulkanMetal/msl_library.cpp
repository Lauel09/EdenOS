// SPDX-License-Identifier: MPL-2.0
// Runs mslc (contrib/mslc) and turns its reflection document into Indium's. Anything in the document that is
// not known here is an error, never skipped: a skipped binding is a shader that reads nothing.
#include "msl_library.hpp"

#include <llvm/Support/JSON.h>
#include <mslc/mslc.h>

#include <atomic>
#include <cstdio>
#include <memory>
#include <stdexcept>

using namespace Indium;
namespace json = llvm::json;

namespace {

[[noreturn]] void fail(const std::string &what) { throw std::runtime_error("shader reflection: " + what); }

size_t number(const json::Object &o, const char *key) {
    auto v = o.getInteger(key);
    if (!v || *v < 0) fail(std::string("no number '") + key + "'");
    return static_cast<size_t>(*v);
}

std::string text(const json::Object &o, const char *key) {
    auto v = o.getString(key);
    if (!v) fail(std::string("no string '") + key + "'");
    return v->str();
}

const json::Array &list(const json::Object &o, const char *key) {
    auto v = o.getArray(key);
    if (!v) fail(std::string("no list '") + key + "'");
    return *v;
}

const json::Object &object(const json::Value &v) {
    auto o = v.getAsObject();
    if (!o) fail("an entry is not an object");
    return *o;
}

size_t descriptorBinding(const json::Object &o) {
    auto d = o.getObject("descriptor");
    if (!d) fail("a resource without a descriptor");
    return number(*d, "binding");
}

size_t metalIndex(const json::Object &o) {
    if (o.get("metal_index_constant")) fail("'" + text(o, "name") + "' takes its index from a function constant, which is not supported");
    return number(o, "metal_index");
}

template <typename T>
T pick(const std::string &name, std::initializer_list<std::pair<const char *, T>> values) {
    for (const auto &[key, value] : values)
        if (name == key) return value;
    fail("unknown value '" + name + "'");
}

// `sampled`: the module declares a sampled image or a uniform texel buffer, which a read goes through as a fetch.
TextureAccessType access(const json::Object &o, bool sampled) {
    auto a = pick<TextureAccessType>(text(o, "texture_access"), {
        { "Sample", TextureAccessType::Sample }, { "Read", TextureAccessType::Read },
        { "Write", TextureAccessType::Write }, { "ReadWrite", TextureAccessType::ReadWrite } });
    return sampled && a == TextureAccessType::Read ? TextureAccessType::Fetch : a;
}

EmbeddedSamplerDescriptor sampler(const json::Object &o) {
    using S = EmbeddedSamplerDescriptor;
    auto address = [&](const char *key) {
        return pick<S::AddressMode>(text(o, key), {
            { "ClampToZero", S::AddressMode::ClampToZero }, { "ClampToEdge", S::AddressMode::ClampToEdge },
            { "Repeat", S::AddressMode::Repeat }, { "MirrorRepeat", S::AddressMode::MirrorRepeat } });
    };
    auto filter = [&](const char *key) {
        return pick<S::Filter>(text(o, key), { { "Nearest", S::Filter::Nearest }, { "Linear", S::Filter::Linear } });
    };
    auto real = [&](const char *key) {
        auto v = o.getNumber(key);
        if (!v) fail(std::string("no number '") + key + "'");
        return static_cast<float>(*v);
    };
    S s;
    s.widthAddressMode = address("s_address");
    s.heightAddressMode = address("t_address");
    s.depthAddressMode = address("r_address");
    s.magnificationFilter = filter("mag_filter");
    s.minificationFilter = filter("min_filter");
    s.mipmapFilter = pick<S::MipFilter>(text(o, "mip_filter"), {
        { "None", S::MipFilter::None }, { "Nearest", S::MipFilter::Nearest }, { "Linear", S::MipFilter::Linear } });
    s.usesNormalizedCoordinates = o.getBoolean("normalized_coordinates").value_or(true);
    // Never is what a sampler that compares nothing has.
    s.compareFunction = pick<S::CompareFunction>(text(o, "compare_function"), {
        { "Never", S::CompareFunction::None }, { "Less", S::CompareFunction::Less },
        { "LessEqual", S::CompareFunction::LessEqual }, { "Greater", S::CompareFunction::Greater },
        { "GreaterEqual", S::CompareFunction::GreaterEqual }, { "Equal", S::CompareFunction::Equal },
        { "NotEqual", S::CompareFunction::NotEqual }, { "Always", S::CompareFunction::Always } });
    s.anisotropyLevel = static_cast<uint8_t>(number(o, "anisotropy"));
    s.borderColor = pick<S::BorderColor>(text(o, "border_color"), {
        { "TransparentBlack", S::BorderColor::TransparentBlack }, { "OpaqueBlack", S::BorderColor::OpaqueBlack },
        { "OpaqueWhite", S::BorderColor::OpaqueWhite } });
    s.lodMin = real("lod_min");
    s.lodMax = real("lod_max");
    return s;
}

ArgumentBufferInfo argumentBuffer(const json::Object &o) {
    ArgumentBufferInfo info;
    info.index = metalIndex(o);
    info.name = text(o, "name");
    info.encodedLength = number(o, "encoded_length");
    info.alignment = number(o, "alignment");
    for (const auto &value : list(o, "members")) {
        const auto &m = object(value);
        ArgumentBufferMember member;
        member.name = text(m, "name");
        member.id = number(m, "id");
        member.arrayLength = number(m, "array_length");
        member.offset = number(m, "offset");
        const auto kind = text(m, "kind");
        if (kind == "Texture") {
            const auto type = text(m, "descriptor_type");
            member.texelBuffer = type == "UniformTexelBuffer" || type == "StorageTexelBuffer";
            member.textureAccessType = access(m, type == "UniformTexelBuffer" || type == "SampledImage");
            member.internalIndex = descriptorBinding(m);
        } else if (kind == "Sampler") {
            member.kind = ArgumentBufferMemberKind::Sampler;
            member.internalIndex = descriptorBinding(m);
        } else if (kind == "Pointer") {
            member.kind = ArgumentBufferMemberKind::Pointer;
            member.addressBlockMember = std::nullopt;
            member.writable = text(m, "access") == "ReadWrite";
            info.readsMemory = true;
        } else {
            fail("argument buffer member '" + member.name + "' of kind " + kind + " is not supported");
        }
        info.members.push_back(std::move(member));
    }
    return info;
}

FunctionConstantInfo functionConstant(const json::Object &o) {
    using T = FunctionConstantType;
    FunctionConstantInfo info;
    info.name = text(o, "name");
    auto type = text(o, "type");
    if (type.empty()) fail("function constant '" + info.name + "' has empty type");
    if (type.back() >= '2' && type.back() <= '4') type.pop_back();
    info.type = pick<T>(type, {
        { "bool", T::Bool }, { "int", T::Int }, { "uint", T::UInt }, { "float", T::Float }, { "char", T::Char },
        { "uchar", T::UChar }, { "short", T::Short }, { "ushort", T::UShort }, { "half", T::Half },
        { "long", T::Long }, { "ulong", T::ULong } });
    info.index = number(o, "index");
    info.specializationID = static_cast<uint32_t>(number(o, "spec_id"));
    info.definedSpecializationID = static_cast<uint32_t>(number(o, "defined_spec_id"));
    if (auto ids = o.getArray("component_spec_ids")) {
        for (size_t i = 1; i < ids->size(); ++i)
            info.componentSpecializationIDs.push_back(static_cast<uint32_t>((*ids)[i].getAsInteger().value()));
    }
    return info;
}

FunctionReflection function(const json::Object &entry) {
    FunctionReflection f;
    f.functionType = pick<FunctionType>(text(entry, "stage"), {
        { "vertex", FunctionType::Vertex }, { "fragment", FunctionType::Fragment }, { "compute", FunctionType::Kernel } });

    for (const auto &value : list(entry, "bindings")) {
        const auto &o = object(value);
        const auto kind = text(o, "kind");
        BindingDescriptor b;
        if (kind == "Buffer") {
            b.index = metalIndex(o);
            b.addressBlockMember = number(o, "member");
        } else if (kind == "Texture" || kind == "TextureBuffer") {
            b.type = BindingType::Texture;
            b.index = metalIndex(o);
            b.internalIndex = descriptorBinding(o);
            b.texelBuffer = kind == "TextureBuffer";
            b.textureAccessType = access(o, !b.texelBuffer || text(o, "descriptor_type") == "UniformTexelBuffer");
        } else if (kind == "Sampler") {
            b.type = BindingType::Sampler;
            b.internalIndex = descriptorBinding(o);
            if (o.get("embedded_sampler")) {
                b.index = SIZE_MAX;
                b.embeddedSamplerIndex = number(o, "embedded_sampler");
            } else {
                b.index = metalIndex(o);
            }
        } else if (kind == "InputAttachment") {
            b.type = BindingType::InputAttachment;
            b.index = metalIndex(o);
            b.internalIndex = descriptorBinding(o);
        } else if (kind == "VertexInput") {
            b.type = BindingType::VertexInput;
            b.index = metalIndex(o);
            b.internalIndex = number(o, "location");
        } else if (kind == "StageInput" || kind == "StageOutput") {
            f.stageInterface.push_back({ text(o, "name"), text(o, "type"), static_cast<uint32_t>(number(o, "location")) });
            continue;
        } else if (kind == "ThreadgroupMemory") {
            f.threadgroupArguments.push_back({ metalIndex(o), static_cast<uint32_t>(number(o, "spec_id")), number(o, "element_size") });
            continue;
        } else if (kind == "ArgumentBuffer") {
            f.argumentBuffers.push_back(argumentBuffer(o));
            continue;
        } else {
            fail("'" + text(o, "name") + "' of kind " + kind + " is not supported");
        }
        f.bindings.push_back(b);
    }
    for (const auto &value : list(entry, "embedded_samplers")) f.embeddedSamplers.push_back(sampler(object(value)));
    if (auto constants = entry.getArray("function_constants"))
        for (const auto &value : *constants) f.functionConstants.push_back(functionConstant(object(value)));
    if (auto optIndices = entry.getArray("optional_function_constant_indices")) {
        for (const auto &value : *optIndices) {
            auto idx = value.getAsInteger();
            if (!idx || *idx < 0) fail("invalid entry in optional_function_constant_indices");
            for (auto &fc : f.functionConstants) {
                if (fc.index == static_cast<size_t>(*idx)) fc.required = false;
            }
        }
    }
    if (auto ids = entry.getArray("grid_size_spec_ids")) {
        std::array<uint32_t, 3> grid {};
        if (ids->size() != grid.size()) fail("grid_size_spec_ids does not have 3 ids");
        for (size_t i = 0; i < grid.size(); ++i) grid[i] = static_cast<uint32_t>((*ids)[i].getAsInteger().value());
        f.gridSizeSpecializationIDs = grid;
    }
    if (entry.get("num_samples_spec_id")) f.numSamplesSpecializationID = static_cast<uint32_t>(number(entry, "num_samples_spec_id"));
    if (entry.get("max_total_threads_per_threadgroup"))
        f.maxTotalThreadsPerThreadgroup = number(entry, "max_total_threads_per_threadgroup");
    if (entry.get("max_total_threadgroups_per_mesh_grid"))
        f.maxTotalThreadgroupsPerMeshGrid = number(entry, "max_total_threadgroups_per_mesh_grid");
    if (entry.get("payload_memory_length"))
        f.payloadMemoryLength = number(entry, "payload_memory_length");
    if (entry.get("payload_memory_alignment"))
        f.payloadMemoryAlignment = number(entry, "payload_memory_alignment");
    if (entry.get("mesh_shared_memory_length"))
        f.meshSharedMemoryLength = number(entry, "mesh_shared_memory_length");
    if (entry.get("static_threadgroup_memory_length"))
        f.staticThreadgroupMemoryLength = number(entry, "static_threadgroup_memory_length");
    if (auto pt = entry.getString("patch_type")) {
        f.patchType = pick<PatchType>(pt->str(), {
            { "triangle", PatchType::Triangle }, { "quad", PatchType::Quad } });
        if (f.functionType == FunctionType::Vertex) {
            f.functionType = FunctionType::PostTessellationVertex;
        }
    }
    if (entry.get("patch_control_point_count"))
        f.patchControlPointCount = static_cast<uint32_t>(number(entry, "patch_control_point_count"));
    if (auto fi = entry.getBoolean("fragment_imageblock"))
        f.fragmentImageblock = *fi;
    if (auto flags = entry.getObject("texture_flags")) {
        f.textureFlags = FunctionReflection::TextureFlags {
            static_cast<uint32_t>(number(*flags, "push_constant_offset")), static_cast<uint32_t>(number(*flags, "push_constant_size")),
            static_cast<uint32_t>(number(*flags, "null_mask_offset")), static_cast<uint32_t>(number(*flags, "srgb_write_mask_offset")) };
    }
    if (auto mips = entry.getArray("storage_mip_counts")) {
        for (const auto &value : *mips) {
            const auto &m = object(value);
            f.storageMipCounts.push_back({
                number(m, "metal_index"),
                static_cast<uint32_t>(number(m, "push_constant_offset"))
            });
        }
    }
    for (const auto &kv : entry) {
        const llvm::StringRef k = kv.first;
        if (k == "name" || k == "stage" || k == "user_annotation" || k == "local_size" ||
            k == "bindings" || k == "embedded_samplers" || k == "function_constants" ||
            k == "optional_function_constant_indices" || k == "grid_size_spec_ids" ||
            k == "num_samples_spec_id" || k == "max_total_threads_per_threadgroup" ||
            k == "max_total_threadgroups_per_mesh_grid" || k == "payload_memory_length" ||
            k == "payload_memory_alignment" || k == "mesh_shared_memory_length" ||
            k == "static_threadgroup_memory_length" || k == "patch_type" ||
            k == "patch_control_point_count" || k == "fragment_imageblock" ||
            k == "texture_flags" || k == "storage_mip_counts" || k == "argument_types") {
            continue;
        }
        fail("entry point '" + text(entry, "name") + "' uses unsupported reflection field '" + k.str() + "'");
    }
    return f;
}

} // namespace

bool eden_msl_compile(const std::string &source, const std::vector<std::pair<std::string, std::string>> &macros,
                      EdenMslLibrary &out, std::string &error) {
    std::vector<const char *> names, values;
    for (const auto &[name, value] : macros) {
        names.push_back(name.c_str());
        values.push_back(value.c_str());
    }
    MslcOptions options;
    mslc_default_options(&options);
    options.macroNames = names.data();
    options.macroValues = values.data();
    options.macroCount = macros.size();
    options.maskGridSize = 1;  // dispatchThreads: of a grid that is not a multiple of the threadgroup
    options.storageMipCounts = 1;

    uint8_t *spirv = nullptr;
    size_t size = 0;
    char *reflection = nullptr, *message = nullptr;
    const int rc = mslc_translate(source.data(), source.size(), &options, &spirv, &size, &reflection, &message);
    std::unique_ptr<void, decltype(&mslc_free)> a(spirv, mslc_free), b(reflection, mslc_free), c(message, mslc_free);
    if (rc != 0) {
        error = message ? message : "Metal compiler failed";
        return false;
    }
    auto document = json::parse(reflection);
    if (!document) {
        error = "shader reflection: " + llvm::toString(document.takeError());
        return false;
    }
    try {
        const auto &root = object(*document);
        if (number(root, "reflection_version") != 2) fail("unknown version");
        for (const auto &value : list(root, "entry_points")) {
            const auto &entry = object(value);
            out.reflection.functions.emplace(text(entry, "name"), function(entry));
        }
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
    out.spirv.assign(spirv, spirv + size);
    return true;
}
