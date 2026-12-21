/*
 * msl_to_spirv.cpp - Runtime MSL-to-Indium SPIR-V lowering via Khronos glslang
 *
 * Lowers Metal Shading Language (MSL) vertex, fragment, and compute shaders to
 * Indium-compatible Vulkan 1.3 GLSL 450:
 *   - Buffer bindings via GL_EXT_buffer_reference + address block at binding 0
 *   - Separate texture2D + sampler bindings (external [[sampler(N)]] or embedded)
 *   - Vertex [[stage_in]] with [[attribute(A)]] inputs
 *   - Fragment [[stage_in]] varyings and [[position]]
 *   - Compute [[thread_position_in_grid]], [[thread_position_in_threadgroup]],
 *     [[threadgroup_position_in_grid]]
 *   - Produces Indium::LibraryReflection + validated Vulkan 1.3 / SPIR-V 1.5+
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "msl_to_indium.hpp"
#include "eden_vkmetal.h"

#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::once_flag g_glslang_init_once;

void ensure_glslang_init() {
    std::call_once(g_glslang_init_once, []() {
        glslang_initialize_process();
    });
}

std::string trim(const std::string &s) {
    size_t a = 0;
    while (a < s.size() && std::isspace((unsigned char)s[a])) ++a;
    size_t b = s.size();
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

bool is_ident_char(char c) {
    return std::isalnum((unsigned char)c) || c == '_';
}

std::string replace_ident(const std::string &src, const std::string &from, const std::string &to) {
    if (from.empty()) return src;
    std::string out;
    out.reserve(src.size() + 32);
    size_t i = 0;
    while (i < src.size()) {
        if (i + from.size() <= src.size() &&
            src.compare(i, from.size(), from) == 0 &&
            (i == 0 || !is_ident_char(src[i - 1])) &&
            (i + from.size() == src.size() || !is_ident_char(src[i + from.size()]))) {
            if (i > 0 && src[i - 1] == '.') {
                out.push_back(src[i++]);
                continue;
            }
            out += to;
            i += from.size();
        } else {
            out.push_back(src[i++]);
        }
    }
    return out;
}

std::string strip_comments(const std::string &src) {
    std::string out;
    out.reserve(src.size());
    size_t i = 0;
    while (i < src.size()) {
        if (i + 1 < src.size() && src[i] == '/' && src[i + 1] == '/') {
            while (i < src.size() && src[i] != '\n') ++i;
        } else if (i + 1 < src.size() && src[i] == '/' && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < src.size() && !(src[i] == '*' && src[i + 1] == '/')) ++i;
            if (i + 1 < src.size()) i += 2;
        } else {
            out.push_back(src[i++]);
        }
    }
    return out;
}

std::string map_msl_types(std::string s) {
    static const std::pair<const char *, const char *> kTypes[] = {
        {"packed_float4", "vec4"},
        {"packed_float3", "vec3"},
        {"packed_float2", "vec2"},
        {"float4x4", "mat4"},
        {"float3x3", "mat3"},
        {"float2x2", "mat2"},
        {"float4", "vec4"},
        {"float3", "vec3"},
        {"float2", "vec2"},
        {"half4", "vec4"},
        {"half3", "vec3"},
        {"half2", "vec2"},
        {"half", "float"},
        {"uint4", "uvec4"},
        {"uint3", "uvec3"},
        {"uint2", "uvec2"},
        {"int4", "ivec4"},
        {"int3", "ivec3"},
        {"int2", "ivec2"},
        {"ushort", "uint"},
        {"uchar", "uint"},
        {"uint32_t", "uint"},
        {"int32_t", "int"},
        {"static_cast<float>", "float"},
        {"static_cast<uint>", "uint"},
        {"static_cast<int>", "int"},
    };
    for (const auto &kv : kTypes) {
        s = replace_ident(s, kv.first, kv.second);
    }
    return s;
}

struct StructField {
    std::string type;
    std::string name;
    bool is_position = false;
    int attribute_idx = -1; // [[attribute(N)]] for vertex [[stage_in]]
};

struct StructDef {
    std::string name;
    std::vector<StructField> fields;
};

std::string strip_attributes(const std::string &s) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (i + 1 < s.size() && s[i] == '[' && s[i + 1] == '[') {
            i += 2;
            while (i + 1 < s.size() && !(s[i] == ']' && s[i + 1] == ']')) ++i;
            if (i + 1 < s.size()) i += 2;
        } else {
            out.push_back(s[i++]);
        }
    }
    return out;
}

std::string extract_attribute(const std::string &s) {
    size_t p = s.find("[[");
    if (p == std::string::npos) return "";
    size_t q = s.find("]]", p + 2);
    if (q == std::string::npos) return "";
    return trim(s.substr(p + 2, q - (p + 2)));
}

int parse_attr_index(const std::string &attr, const char *prefix) {
    size_t plen = std::strlen(prefix);
    if (attr.compare(0, plen, prefix) != 0) return -1;
    size_t lp = attr.find('(', plen);
    size_t rp = attr.find(')', lp == std::string::npos ? plen : lp);
    if (lp == std::string::npos || rp == std::string::npos) return -1;
    return std::atoi(attr.substr(lp + 1, rp - lp - 1).c_str());
}

void parse_structs(const std::string &src,
                   std::map<std::string, StructDef> &structs,
                   std::vector<std::string> &struct_order) {
    size_t pos = 0;
    while ((pos = src.find("struct", pos)) != std::string::npos) {
        if (pos > 0 && is_ident_char(src[pos - 1])) { pos += 6; continue; }
        if (pos + 6 < src.size() && is_ident_char(src[pos + 6])) { pos += 6; continue; }
        size_t i = pos + 6;
        while (i < src.size() && std::isspace((unsigned char)src[i])) ++i;
        size_t name_start = i;
        while (i < src.size() && is_ident_char(src[i])) ++i;
        std::string sname = src.substr(name_start, i - name_start);
        while (i < src.size() && std::isspace((unsigned char)src[i])) ++i;
        if (sname.empty() || i >= src.size() || src[i] != '{') { pos = i; continue; }
        size_t body_start = i + 1;
        int depth = 1;
        ++i;
        while (i < src.size() && depth > 0) {
            if (src[i] == '{') ++depth;
            else if (src[i] == '}') --depth;
            ++i;
        }
        if (depth != 0) break;
        std::string body = src.substr(body_start, i - 1 - body_start);

        StructDef def;
        def.name = sname;
        std::stringstream ss(body);
        std::string stmt;
        while (std::getline(ss, stmt, ';')) {
            stmt = trim(stmt);
            if (stmt.empty()) continue;
            std::string attr = extract_attribute(stmt);
            std::string clean = trim(strip_attributes(stmt));
            size_t sp = clean.find_last_of(" \t\r\n");
            if (sp == std::string::npos) continue;
            StructField f;
            f.type = map_msl_types(trim(clean.substr(0, sp)));
            f.name = trim(clean.substr(sp + 1));
            f.is_position = (attr == "position");
            f.attribute_idx = parse_attr_index(attr, "attribute");
            def.fields.push_back(f);
        }
        if (!def.fields.empty()) {
            structs[sname] = def;
            struct_order.push_back(sname);
        }
        pos = i;
    }
}

struct EntryFunc {
    Indium::FunctionType stage = Indium::FunctionType::Invalid;
    std::string ret_type;
    std::string name;
    std::string params;
    std::string body;
};

void find_all_entry_functions(const std::string &src, std::vector<EntryFunc> &out) {
    struct StageSpec { const char *kw; Indium::FunctionType ft; };
    static const StageSpec kSpecs[] = {
        {"vertex",   Indium::FunctionType::Vertex},
        {"fragment", Indium::FunctionType::Fragment},
        {"kernel",   Indium::FunctionType::Kernel},
    };
    struct Match { size_t pos; EntryFunc fn; };
    std::vector<Match> matches;

    for (const auto &spec : kSpecs) {
        size_t qlen = std::strlen(spec.kw);
        size_t pos = 0;
        while ((pos = src.find(spec.kw, pos)) != std::string::npos) {
            if ((pos > 0 && is_ident_char(src[pos - 1])) ||
                (pos + qlen < src.size() && is_ident_char(src[pos + qlen]))) {
                pos += qlen;
                continue;
            }
            size_t i = pos + qlen;
            while (i < src.size() && std::isspace((unsigned char)src[i])) ++i;
            size_t lp = src.find('(', i);
            if (lp == std::string::npos) break;
            std::string sig = trim(src.substr(i, lp - i));
            // Reject if sig contains ';' or '{' or '}'
            if (sig.find(';') != std::string::npos || sig.find('{') != std::string::npos ||
                sig.find('}') != std::string::npos) {
                pos += qlen;
                continue;
            }
            size_t sp = sig.find_last_of(" \t\r\n");
            if (sp == std::string::npos) { pos = lp + 1; continue; }
            std::string ret = trim(sig.substr(0, sp));
            std::string fname = trim(sig.substr(sp + 1));

            int pdepth = 1;
            size_t j = lp + 1;
            while (j < src.size() && pdepth > 0) {
                if (src[j] == '(') ++pdepth;
                else if (src[j] == ')') --pdepth;
                ++j;
            }
            if (pdepth != 0) break;
            std::string params = src.substr(lp + 1, j - 1 - (lp + 1));
            while (j < src.size() && std::isspace((unsigned char)src[j])) ++j;
            if (j >= src.size() || src[j] != '{') { pos = j; continue; }
            int bdepth = 1;
            size_t bstart = j + 1;
            ++j;
            while (j < src.size() && bdepth > 0) {
                if (src[j] == '{') ++bdepth;
                else if (src[j] == '}') --bdepth;
                ++j;
            }
            if (bdepth != 0) break;

            EntryFunc fn;
            fn.stage = spec.ft;
            fn.ret_type = map_msl_types(ret);
            fn.name = fname;
            fn.params = params;
            fn.body = src.substr(bstart, j - 1 - bstart);
            matches.push_back({pos, std::move(fn)});
            pos = j;
        }
    }

    std::sort(matches.begin(), matches.end(),
              [](const Match &a, const Match &b) { return a.pos < b.pos; });
    for (auto &m : matches) out.push_back(std::move(m.fn));
}

std::vector<std::string> split_params(const std::string &params) {
    std::vector<std::string> res;
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i < params.size(); ++i) {
        char c = params[i];
        if (c == '(' || c == '<' || c == '[') ++depth;
        else if (c == ')' || c == '>' || c == ']') --depth;
        else if (c == ',' && depth == 0) {
            std::string item = trim(params.substr(start, i - start));
            if (!item.empty()) res.push_back(item);
            start = i + 1;
        }
    }
    std::string tail = trim(params.substr(start));
    if (!tail.empty()) res.push_back(tail);
    return res;
}

std::string sanitize_glsl_ident(const std::string &name) {
    static const char *const kReserved[] = {
        "in", "out", "inout", "uniform", "buffer", "shared", "sample",
        "input", "output", "centroid", "flat", "smooth", "varying", "attribute"
    };
    for (const char *kw : kReserved) {
        if (name == kw) return "_msl_" + name;
    }
    return name;
}

// Parse `constexpr sampler name(...);` declarations from body, stripping them
// and returning embedded sampler info keyed by variable name.
struct ConstexprSampler {
    std::string var_name;
    Indium::EmbeddedSamplerDescriptor desc;
};

std::string extract_constexpr_samplers(const std::string &body,
                                       std::vector<ConstexprSampler> &out_samplers) {
    std::stringstream in(body);
    std::ostringstream out;
    std::string line;
    while (std::getline(in, line)) {
        std::string t = trim(line);
        size_t pos = t.find("constexpr sampler");
        if (pos != std::string::npos) {
            std::string stmt = t;
            while (stmt.find(';') == std::string::npos && std::getline(in, line)) {
                stmt += " " + trim(line);
            }
            // Extract variable name after "constexpr sampler"
            size_t after = stmt.find("constexpr sampler") + 17;
            while (after < stmt.size() && std::isspace((unsigned char)stmt[after])) ++after;
            size_t vstart = after;
            while (after < stmt.size() && is_ident_char(stmt[after])) ++after;
            std::string vname = stmt.substr(vstart, after - vstart);

            ConstexprSampler cs;
            cs.var_name = vname;
            if (stmt.find("filter::linear") != std::string::npos ||
                stmt.find("mag_filter::linear") != std::string::npos) {
                cs.desc.magnificationFilter = Indium::EmbeddedSamplerDescriptor::Filter::Linear;
            }
            if (stmt.find("filter::linear") != std::string::npos ||
                stmt.find("min_filter::linear") != std::string::npos) {
                cs.desc.minificationFilter = Indium::EmbeddedSamplerDescriptor::Filter::Linear;
            }
            if (stmt.find("address::repeat") != std::string::npos) {
                cs.desc.widthAddressMode = Indium::EmbeddedSamplerDescriptor::AddressMode::Repeat;
                cs.desc.heightAddressMode = Indium::EmbeddedSamplerDescriptor::AddressMode::Repeat;
            }
            if (stmt.find("coord::pixel") != std::string::npos) {
                cs.desc.usesNormalizedCoordinates = false;
            }
            if (!vname.empty()) out_samplers.push_back(cs);
            continue;
        }
        out << line << "\n";
    }
    return out.str();
}

// Rewrite `texName.sample(sampName, uv)` -> `texture(sampler2D(_texN, _sampM), uv)`
std::string rewrite_texture_samples(std::string body,
                                    const std::map<std::string, std::string> &tex_map,
                                    const std::map<std::string, std::string> &samp_map,
                                    const std::string &default_samp) {
    for (const auto &kv : tex_map) {
        const std::string &msl_tex = kv.first;
        const std::string &glsl_tex = kv.second;
        std::string pattern = msl_tex + ".sample(";
        size_t pos = 0;
        while ((pos = body.find(pattern, pos)) != std::string::npos) {
            size_t arg_start = pos + pattern.size();
            int depth = 1;
            size_t i = arg_start;
            size_t first_comma = std::string::npos;
            while (i < body.size() && depth > 0) {
                if (body[i] == '(') ++depth;
                else if (body[i] == ')') --depth;
                else if (body[i] == ',' && depth == 1 && first_comma == std::string::npos)
                    first_comma = i;
                ++i;
            }
            if (depth == 0 && first_comma != std::string::npos) {
                std::string samp_expr = trim(body.substr(arg_start, first_comma - arg_start));
                std::string uv_expr = trim(body.substr(first_comma + 1, (i - 1) - (first_comma + 1)));
                std::string glsl_samp = default_samp;
                auto sit = samp_map.find(samp_expr);
                if (sit != samp_map.end()) glsl_samp = sit->second;
                std::string repl = "texture(sampler2D(" + glsl_tex + ", " + glsl_samp + "), " + uv_expr + ")";
                body.replace(pos, i - pos, repl);
                pos += repl.size();
            } else {
                pos += pattern.size();
            }
        }
        // tex.get_width() / tex.get_height()
        std::string wpat = msl_tex + ".get_width()";
        size_t wp = 0;
        while ((wp = body.find(wpat, wp)) != std::string::npos) {
            std::string repl = "uint(textureSize(sampler2D(" + glsl_tex + ", " + default_samp + "), 0).x)";
            body.replace(wp, wpat.size(), repl);
            wp += repl.size();
        }
        std::string hpat = msl_tex + ".get_height()";
        size_t hp = 0;
        while ((hp = body.find(hpat, hp)) != std::string::npos) {
            std::string repl = "uint(textureSize(sampler2D(" + glsl_tex + ", " + default_samp + "), 0).y)";
            body.replace(hp, hpat.size(), repl);
            hp += repl.size();
        }
    }
    return body;
}

// Lower `return <expr>;` inside vertex/fragment main().
// Note: Indium's PrivateRenderCommandEncoder::setViewports already flips viewport Y
// (vkViewport.height = -viewport.height), so gl_Position.y must NOT be negated.
std::string lower_returns(const std::string &body, Indium::FunctionType stage,
                          const std::string &ret_type,
                          const std::map<std::string, StructDef> &structs) {
    if (stage == Indium::FunctionType::Kernel) return body;

    std::string out;
    size_t i = 0;
    while (i < body.size()) {
        if (i + 6 <= body.size() && body.compare(i, 6, "return") == 0 &&
            (i == 0 || !is_ident_char(body[i - 1])) &&
            (i + 6 == body.size() || !is_ident_char(body[i + 6]))) {
            size_t semi = body.find(';', i + 6);
            if (semi == std::string::npos) {
                out += body.substr(i);
                break;
            }
            std::string expr = trim(body.substr(i + 6, semi - (i + 6)));
            if (stage == Indium::FunctionType::Fragment) {
                out += "{ _fragColor = " + expr + "; return; }";
            } else if (stage == Indium::FunctionType::Vertex) {
                auto it = structs.find(ret_type);
                if (it != structs.end()) {
                    out += "{ " + ret_type + " _vret = " + expr + "; ";
                    int loc = 0;
                    for (const auto &f : it->second.fields) {
                        if (f.is_position) {
                            out += "gl_Position = _vret." + f.name + "; ";
                        } else {
                            out += "_vout_" + std::to_string(loc++) + " = _vret." + f.name + "; ";
                        }
                    }
                    out += "return; }";
                } else {
                    out += "{ gl_Position = " + expr + "; return; }";
                }
            }
            i = semi + 1;
        } else {
            out.push_back(body[i++]);
        }
    }
    return out;
}

bool lower_entry_to_indium_glsl(const EntryFunc &fn,
                                const std::map<std::string, StructDef> &structs,
                                const std::vector<std::string> &struct_order,
                                std::string &out_glsl,
                                Indium::FunctionReflection &out_refl,
                                std::string &out_err) {
    out_refl = Indium::FunctionReflection{};
    out_refl.functionType = fn.stage;

    const int dset = (fn.stage == Indium::FunctionType::Fragment) ? 1 : 0;

    std::ostringstream glsl;
    glsl << "#version 450\n";
    glsl << "#extension GL_EXT_buffer_reference : require\n";
    glsl << "#extension GL_EXT_buffer_reference2 : require\n";
    glsl << "#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require\n";
    if (fn.stage == Indium::FunctionType::Kernel) {
        glsl << "layout(local_size_x_id = 0, local_size_y_id = 1, local_size_z_id = 2) in;\n";
    }

    // Emit struct definitions
    for (const auto &sname : struct_order) {
        const auto &sd = structs.at(sname);
        glsl << "struct " << sd.name << " {\n";
        for (const auto &f : sd.fields) {
            glsl << "    " << f.type << " " << f.name << ";\n";
        }
        glsl << "};\n";
    }

    // Emit stage outputs
    if (fn.stage == Indium::FunctionType::Vertex) {
        auto it = structs.find(fn.ret_type);
        if (it != structs.end()) {
            uint32_t loc = 0;
            for (const auto &f : it->second.fields) {
                if (!f.is_position) {
                    glsl << "layout(location = " << loc << ") out " << f.type
                         << " _vout_" << loc << ";\n";
                    Indium::StageInterfaceField sif;
                    sif.name = f.name;
                    sif.type = f.type;
                    sif.location = loc;
                    out_refl.stageInterface.push_back(sif);
                    ++loc;
                }
            }
        }
    } else if (fn.stage == Indium::FunctionType::Fragment) {
        glsl << "layout(location = 0) out vec4 _fragColor;\n";
    }

    // Extract constexpr samplers from body before emitting descriptors
    std::vector<ConstexprSampler> embedded_samplers;
    std::string body = extract_constexpr_samplers(fn.body, embedded_samplers);

    struct BufBindingSpec {
        size_t metal_index;
        size_t member_index;
        std::string elem_type;
        std::string pname;
        bool is_array;
        bool is_ro;
    };
    std::vector<BufBindingSpec> buf_specs;

    std::ostringstream prologue;
    std::map<std::string, std::string> ident_rewrites;
    std::map<std::string, std::string> tex_map;
    std::map<std::string, std::string> samp_map;
    std::string default_samp;

    size_t next_internal_binding = 1; // binding 0 is reserved for Indium's uniform address block

    auto params = split_params(fn.params);
    for (const auto &p : params) {
        std::string attr = extract_attribute(p);
        std::string clean = trim(strip_attributes(p));

        if (attr == "vertex_id") {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string pname = (sp != std::string::npos) ? trim(clean.substr(sp + 1)) : clean;
            std::string safe = sanitize_glsl_ident(pname);
            if (safe != pname) ident_rewrites[pname] = safe;
            prologue << "    uint " << safe << " = uint(gl_VertexIndex);\n";
            continue;
        }
        if (attr == "instance_id") {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string pname = (sp != std::string::npos) ? trim(clean.substr(sp + 1)) : clean;
            std::string safe = sanitize_glsl_ident(pname);
            if (safe != pname) ident_rewrites[pname] = safe;
            prologue << "    uint " << safe << " = uint(gl_InstanceIndex);\n";
            continue;
        }
        if (attr == "thread_position_in_grid") {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string ptype = map_msl_types(trim(clean.substr(0, sp)));
            std::string pname = trim(clean.substr(sp + 1));
            std::string safe = sanitize_glsl_ident(pname);
            if (safe != pname) ident_rewrites[pname] = safe;
            if (ptype == "uvec3")
                prologue << "    uvec3 " << safe << " = gl_GlobalInvocationID;\n";
            else if (ptype == "uvec2")
                prologue << "    uvec2 " << safe << " = gl_GlobalInvocationID.xy;\n";
            else
                prologue << "    uint " << safe << " = gl_GlobalInvocationID.x;\n";
            continue;
        }
        if (attr == "thread_position_in_threadgroup") {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string ptype = map_msl_types(trim(clean.substr(0, sp)));
            std::string pname = trim(clean.substr(sp + 1));
            std::string safe = sanitize_glsl_ident(pname);
            if (safe != pname) ident_rewrites[pname] = safe;
            if (ptype == "uvec3")
                prologue << "    uvec3 " << safe << " = gl_LocalInvocationID;\n";
            else if (ptype == "uvec2")
                prologue << "    uvec2 " << safe << " = gl_LocalInvocationID.xy;\n";
            else
                prologue << "    uint " << safe << " = gl_LocalInvocationID.x;\n";
            continue;
        }
        if (attr == "threadgroup_position_in_grid") {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string ptype = map_msl_types(trim(clean.substr(0, sp)));
            std::string pname = trim(clean.substr(sp + 1));
            std::string safe = sanitize_glsl_ident(pname);
            if (safe != pname) ident_rewrites[pname] = safe;
            if (ptype == "uvec3")
                prologue << "    uvec3 " << safe << " = gl_WorkGroupID;\n";
            else if (ptype == "uvec2")
                prologue << "    uvec2 " << safe << " = gl_WorkGroupID.xy;\n";
            else
                prologue << "    uint " << safe << " = gl_WorkGroupID.x;\n";
            continue;
        }
        if (attr == "stage_in" && fn.stage == Indium::FunctionType::Vertex) {
            size_t sp = clean.find_last_of(" \t\r\n");
            if (sp != std::string::npos) {
                std::string stype = trim(clean.substr(0, sp));
                std::string pname = trim(clean.substr(sp + 1));
                std::string safe = sanitize_glsl_ident(pname);
                if (safe != pname) ident_rewrites[pname] = safe;
                auto it = structs.find(stype);
                if (it != structs.end()) {
                    prologue << "    " << stype << " " << safe << ";\n";
                    int fallback_loc = 0;
                    for (const auto &f : it->second.fields) {
                        int loc = (f.attribute_idx >= 0) ? f.attribute_idx : fallback_loc++;
                        glsl << "layout(location = " << loc << ") in " << f.type
                             << " _vattr_" << loc << ";\n";
                        prologue << "    " << safe << "." << f.name
                                 << " = _vattr_" << loc << ";\n";
                        Indium::BindingDescriptor bd;
                        bd.index = static_cast<size_t>(loc);
                        bd.type = Indium::BindingType::VertexInput;
                        out_refl.bindings.push_back(bd);
                    }
                }
            }
            continue;
        }
        if (attr == "stage_in" && fn.stage == Indium::FunctionType::Fragment) {
            size_t sp = clean.find_last_of(" \t\r\n");
            if (sp != std::string::npos) {
                std::string stype = trim(clean.substr(0, sp));
                std::string pname = trim(clean.substr(sp + 1));
                std::string safe = sanitize_glsl_ident(pname);
                if (safe != pname) ident_rewrites[pname] = safe;
                auto it = structs.find(stype);
                if (it != structs.end()) {
                    uint32_t loc = 0;
                    for (const auto &f : it->second.fields) {
                        if (!f.is_position) {
                            glsl << "layout(location = " << loc << ") in " << f.type
                                 << " _vin_" << loc << ";\n";
                            Indium::StageInterfaceField sif;
                            sif.name = f.name;
                            sif.type = f.type;
                            sif.location = loc;
                            out_refl.stageInterface.push_back(sif);
                            ++loc;
                        }
                    }
                    prologue << "    " << stype << " " << safe << ";\n";
                    loc = 0;
                    for (const auto &f : it->second.fields) {
                        if (f.is_position) {
                            prologue << "    " << safe << "." << f.name << " = gl_FragCoord;\n";
                        } else {
                            prologue << "    " << safe << "." << f.name << " = _vin_" << loc++ << ";\n";
                        }
                    }
                }
            }
            continue;
        }

        int buf_idx = parse_attr_index(attr, "buffer");
        if (buf_idx >= 0 && buf_idx < EDEN_VKM_MAX_BUFFERS) {
            bool is_ptr = (clean.find('*') != std::string::npos);
            bool is_ref = (clean.find('&') != std::string::npos);
            bool is_ro  = (clean.find("const ") != std::string::npos ||
                           clean.find("constant ") != std::string::npos);
            std::string stripped = clean;
            for (const char *kw : {"device", "constant", "const"}) {
                stripped = replace_ident(stripped, kw, "");
            }
            for (char &c : stripped) {
                if (c == '*' || c == '&') c = ' ';
            }
            stripped = trim(stripped);
            size_t sp = stripped.find_last_of(" \t\r\n");
            if (sp == std::string::npos) continue;
            std::string elem_type = map_msl_types(trim(stripped.substr(0, sp)));
            std::string pname = trim(stripped.substr(sp + 1));

            BufBindingSpec bs;
            bs.metal_index = static_cast<size_t>(buf_idx);
            bs.member_index = buf_specs.size();
            bs.elem_type = elem_type;
            bs.pname = pname;
            bs.is_array = (is_ptr && !is_ref);
            bs.is_ro = is_ro;
            buf_specs.push_back(bs);
            continue;
        }

        int tex_idx = parse_attr_index(attr, "texture");
        if (tex_idx >= 0 && tex_idx < EDEN_VKM_MAX_TEXTURES) {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string pname = (sp != std::string::npos) ? trim(clean.substr(sp + 1)) : clean;
            size_t b = next_internal_binding++;
            std::string gname = "_tex" + std::to_string(tex_idx);
            glsl << "layout(set = " << dset << ", binding = " << b << ") uniform texture2D " << gname << ";\n";
            tex_map[pname] = gname;

            Indium::BindingDescriptor bd;
            bd.index = static_cast<size_t>(tex_idx);
            bd.internalIndex = b;
            bd.type = Indium::BindingType::Texture;
            bd.textureAccessType = Indium::TextureAccessType::Sample;
            out_refl.bindings.push_back(bd);
            continue;
        }

        int samp_idx = parse_attr_index(attr, "sampler");
        if (samp_idx >= 0 && samp_idx < EDEN_VKM_MAX_SAMPLERS) {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string pname = (sp != std::string::npos) ? trim(clean.substr(sp + 1)) : clean;
            size_t b = next_internal_binding++;
            std::string gname = "_samp" + std::to_string(samp_idx);
            glsl << "layout(set = " << dset << ", binding = " << b << ") uniform sampler " << gname << ";\n";
            samp_map[pname] = gname;
            if (default_samp.empty()) default_samp = gname;

            Indium::BindingDescriptor bd;
            bd.index = static_cast<size_t>(samp_idx);
            bd.internalIndex = b;
            bd.type = Indium::BindingType::Sampler;
            out_refl.bindings.push_back(bd);
            continue;
        }
    }

    // Emit embedded constexpr samplers (or a fallback embedded sampler if textures exist with no sampler)
    for (size_t i = 0; i < embedded_samplers.size(); ++i) {
        size_t b = next_internal_binding++;
        std::string gname = "_esamp" + std::to_string(i);
        glsl << "layout(set = " << dset << ", binding = " << b << ") uniform sampler " << gname << ";\n";
        samp_map[embedded_samplers[i].var_name] = gname;
        if (default_samp.empty()) default_samp = gname;

        out_refl.embeddedSamplers.push_back(embedded_samplers[i].desc);
        Indium::BindingDescriptor bd;
        bd.index = std::numeric_limits<size_t>::max();
        bd.internalIndex = b;
        bd.embeddedSamplerIndex = out_refl.embeddedSamplers.size() - 1;
        bd.type = Indium::BindingType::Sampler;
        out_refl.bindings.push_back(bd);
    }
    if (!tex_map.empty() && default_samp.empty()) {
        size_t b = next_internal_binding++;
        std::string gname = "_esamp_default";
        glsl << "layout(set = " << dset << ", binding = " << b << ") uniform sampler " << gname << ";\n";
        default_samp = gname;
        out_refl.embeddedSamplers.push_back(Indium::EmbeddedSamplerDescriptor{});
        Indium::BindingDescriptor bd;
        bd.index = std::numeric_limits<size_t>::max();
        bd.internalIndex = b;
        bd.embeddedSamplerIndex = out_refl.embeddedSamplers.size() - 1;
        bd.type = Indium::BindingType::Sampler;
        out_refl.bindings.push_back(bd);
    }

    // Emit GL_EXT_buffer_reference types and Indium's address block at binding 0
    if (!buf_specs.empty()) {
        for (const auto &bs : buf_specs) {
            glsl << "layout(buffer_reference, std430, buffer_reference_align = 4) "
                 << (bs.is_ro ? "readonly " : "")
                 << "buffer _BufRef_" << bs.member_index << " {\n";
            if (bs.is_array) {
                glsl << "    " << bs.elem_type << " _data[];\n";
                ident_rewrites[bs.pname] = "_addrBlock._ptr" + std::to_string(bs.member_index) + "._data";
            } else {
                glsl << "    " << bs.elem_type << " _val;\n";
                ident_rewrites[bs.pname] = "_addrBlock._ptr" + std::to_string(bs.member_index) + "._val";
            }
            glsl << "};\n";
        }
        glsl << "layout(std140, set = " << dset << ", binding = 0) uniform _IndiumAddrBlock {\n";
        for (const auto &bs : buf_specs) {
            glsl << "    _BufRef_" << bs.member_index << " _ptr" << bs.member_index << ";\n";
            Indium::BindingDescriptor bd;
            bd.index = bs.metal_index;
            bd.internalIndex = 0;
            bd.type = Indium::BindingType::Buffer;
            bd.addressBlockMember = bs.member_index;
            out_refl.bindings.push_back(bd);
        }
        glsl << "} _addrBlock;\n";
    }

    body = rewrite_texture_samples(body, tex_map, samp_map, default_samp);
    body = map_msl_types(body);
    for (const auto &kv : ident_rewrites) {
        body = replace_ident(body, kv.first, kv.second);
    }
    for (const char *kw : {"in", "out", "inout", "sample"}) {
        if (ident_rewrites.find(kw) == ident_rewrites.end()) {
            body = replace_ident(body, kw, std::string("_msl_") + kw);
        }
    }
    body = lower_returns(body, fn.stage, fn.ret_type, structs);

    glsl << "void main() {\n";
    glsl << prologue.str();
    glsl << body << "\n";
    glsl << "}\n";

    out_glsl = glsl.str();
    (void)out_err;
    return true;
}

bool compile_glsl_to_spirv(const std::string &glsl_src, Indium::FunctionType stage,
                           std::vector<uint32_t> &out_words, std::string &out_err) {
    ensure_glslang_init();

    glslang_stage_t gstage = GLSLANG_STAGE_VERTEX;
    if (stage == Indium::FunctionType::Fragment) gstage = GLSLANG_STAGE_FRAGMENT;
    else if (stage == Indium::FunctionType::Kernel) gstage = GLSLANG_STAGE_COMPUTE;

    glslang_input_t input;
    std::memset(&input, 0, sizeof(input));
    input.language = GLSLANG_SOURCE_GLSL;
    input.stage = gstage;
    input.client = GLSLANG_CLIENT_VULKAN;
    input.client_version = GLSLANG_TARGET_VULKAN_1_3;
    input.target_language = GLSLANG_TARGET_SPV;
    input.target_language_version = GLSLANG_TARGET_SPV_1_6;
    input.code = glsl_src.c_str();
    input.default_version = 450;
    input.default_profile = GLSLANG_NO_PROFILE;
    input.force_default_version_and_profile = 0;
    input.forward_compatible = 0;
    input.messages = GLSLANG_MSG_DEFAULT_BIT;
    input.resource = glslang_default_resource();

    glslang_shader_t *shader = glslang_shader_create(&input);
    if (!shader) {
        out_err = "glslang_shader_create failed";
        return false;
    }

    if (!glslang_shader_preprocess(shader, &input)) {
        out_err = std::string("glslang preprocess failed: ") +
                  (glslang_shader_get_info_log(shader) ? glslang_shader_get_info_log(shader) : "");
        glslang_shader_delete(shader);
        return false;
    }

    if (!glslang_shader_parse(shader, &input)) {
        out_err = std::string("glslang parse failed: ") +
                  (glslang_shader_get_info_log(shader) ? glslang_shader_get_info_log(shader) : "") +
                  "\n--- GLSL ---\n" + glsl_src;
        glslang_shader_delete(shader);
        return false;
    }

    glslang_program_t *program = glslang_program_create();
    glslang_program_add_shader(program, shader);

    if (!glslang_program_link(program, GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT)) {
        out_err = std::string("glslang link failed: ") +
                  (glslang_program_get_info_log(program) ? glslang_program_get_info_log(program) : "");
        glslang_program_delete(program);
        glslang_shader_delete(shader);
        return false;
    }

    glslang_program_SPIRV_generate(program, gstage);
    size_t word_count = glslang_program_SPIRV_get_size(program);
    if (word_count == 0) {
        out_err = "glslang generated empty SPIR-V";
        glslang_program_delete(program);
        glslang_shader_delete(shader);
        return false;
    }

    out_words.resize(word_count);
    glslang_program_SPIRV_get(program, out_words.data());

    glslang_program_delete(program);
    glslang_shader_delete(shader);
    return true;
}

} // namespace

bool eden_msl_compile_source_to_indium(const std::string &source,
                                       std::vector<EdenCompiledMslFunction> &out_funcs,
                                       std::string &out_err) {
    out_funcs.clear();
    std::string src = strip_comments(source);
    std::map<std::string, StructDef> structs;
    std::vector<std::string> struct_order;
    parse_structs(src, structs, struct_order);

    std::vector<EntryFunc> entries;
    find_all_entry_functions(src, entries);
    if (entries.empty()) {
        out_err = "no vertex, fragment, or kernel entry functions found in MSL source";
        return false;
    }

    for (const auto &fn : entries) {
        std::string glsl_src;
        Indium::FunctionReflection frefl;
        if (!lower_entry_to_indium_glsl(fn, structs, struct_order, glsl_src, frefl, out_err)) {
            return false;
        }
        std::vector<uint32_t> spv;
        if (!compile_glsl_to_spirv(glsl_src, fn.stage, spv, out_err)) {
            out_err = "in function '" + fn.name + "': " + out_err;
            return false;
        }
        EdenCompiledMslFunction compiled;
        compiled.name = fn.name;
        compiled.stage = fn.stage;
        compiled.spirv = std::move(spv);
        compiled.reflection.functions["main"] = std::move(frefl);
        out_funcs.push_back(std::move(compiled));
    }
    return true;
}
