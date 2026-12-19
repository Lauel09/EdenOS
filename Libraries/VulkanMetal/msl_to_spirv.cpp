/*
 * msl_to_spirv.cpp - Shader loader & MSL-to-GLSL450 lowering feeding Khronos glslang
 *
 * Uses Khronos glslang (Apache-2.0 / BSD-3-Clause) to produce validated Vulkan SPIR-V.
 * Supports:
 *   - Raw SPIR-V bytecode (magic 0x07230203)
 *   - MTLB / AIR container with embedded SPIR-V or source
 *   - Direct GLSL 450 source (#version ...)
 *   - Metal Shading Language (MSL) vertex, fragment, and compute kernels
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "eden_vkmetal.h"

#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

void set_err(char *buf, size_t cap, const std::string &msg) {
    if (!buf || cap == 0) return;
    std::snprintf(buf, cap, "%s", msg.c_str());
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

// Replace whole-word identifier `from` with `to` in `src`.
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
            // Do not replace member access after '.' (e.g., foo.x)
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
        if (pos > 0 && is_ident_char(src[pos - 1])) {
            pos += 6;
            continue;
        }
        if (pos + 6 < src.size() && is_ident_char(src[pos + 6])) {
            pos += 6;
            continue;
        }
        size_t i = pos + 6;
        while (i < src.size() && std::isspace((unsigned char)src[i])) ++i;
        size_t name_start = i;
        while (i < src.size() && is_ident_char(src[i])) ++i;
        std::string sname = src.substr(name_start, i - name_start);
        while (i < src.size() && std::isspace((unsigned char)src[i])) ++i;
        if (sname.empty() || i >= src.size() || src[i] != '{') {
            pos = i;
            continue;
        }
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
            // Parse "<type> <name>" (last token is name)
            size_t sp = clean.find_last_of(" \t\r\n");
            if (sp == std::string::npos) continue;
            StructField f;
            f.type = map_msl_types(trim(clean.substr(0, sp)));
            f.name = trim(clean.substr(sp + 1));
            f.is_position = (attr == "position");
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
    std::string qualifier; // vertex / fragment / kernel
    std::string ret_type;
    std::string name;
    std::string params;
    std::string body;
};

bool find_entry_function(const std::string &src, const std::string &entry_name,
                         eden_vkm_stage_t stage, EntryFunc &out) {
    const char *qual = (stage == EDEN_VKM_STAGE_VERTEX) ? "vertex"
                     : (stage == EDEN_VKM_STAGE_FRAGMENT) ? "fragment"
                                                          : "kernel";
    size_t qlen = std::strlen(qual);
    size_t pos = 0;
    while ((pos = src.find(qual, pos)) != std::string::npos) {
        if ((pos > 0 && is_ident_char(src[pos - 1])) ||
            (pos + qlen < src.size() && is_ident_char(src[pos + qlen]))) {
            pos += qlen;
            continue;
        }
        size_t i = pos + qlen;
        while (i < src.size() && std::isspace((unsigned char)src[i])) ++i;
        // Read return type and function name up to '('
        size_t lp = src.find('(', i);
        if (lp == std::string::npos) break;
        std::string sig = trim(src.substr(i, lp - i));
        size_t sp = sig.find_last_of(" \t\r\n");
        if (sp == std::string::npos) {
            pos = lp + 1;
            continue;
        }
        std::string ret = trim(sig.substr(0, sp));
        std::string fname = trim(sig.substr(sp + 1));
        if (!entry_name.empty() && fname != entry_name) {
            pos = lp + 1;
            continue;
        }
        // Find matching ')'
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
        if (j >= src.size() || src[j] != '{') {
            pos = j;
            continue;
        }
        int bdepth = 1;
        size_t bstart = j + 1;
        ++j;
        while (j < src.size() && bdepth > 0) {
            if (src[j] == '{') ++bdepth;
            else if (src[j] == '}') --bdepth;
            ++j;
        }
        if (bdepth != 0) break;
        out.qualifier = qual;
        out.ret_type = map_msl_types(ret);
        out.name = fname;
        out.params = params;
        out.body = src.substr(bstart, j - 1 - bstart);
        return true;
    }
    return false;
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

// Rewrite `texName.sample(samp, uv)` -> `texture(_texN, uv)`
std::string rewrite_texture_samples(std::string body,
                                    const std::map<std::string, std::string> &tex_map) {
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
                std::string uv_expr = trim(body.substr(first_comma + 1, (i - 1) - (first_comma + 1)));
                std::string repl = "texture(" + glsl_tex + ", " + uv_expr + ")";
                body.replace(pos, i - pos, repl);
                pos += repl.size();
            } else {
                pos += pattern.size();
            }
        }
        // Also handle tex.get_width() / tex.get_height()
        std::string wpat = msl_tex + ".get_width()";
        size_t wp = 0;
        while ((wp = body.find(wpat, wp)) != std::string::npos) {
            std::string repl = "uint(textureSize(" + glsl_tex + ", 0).x)";
            body.replace(wp, wpat.size(), repl);
            wp += repl.size();
        }
        std::string hpat = msl_tex + ".get_height()";
        size_t hp = 0;
        while ((hp = body.find(hpat, hp)) != std::string::npos) {
            std::string repl = "uint(textureSize(" + glsl_tex + ", 0).y)";
            body.replace(hp, hpat.size(), repl);
            hp += repl.size();
        }
    }
    return body;
}

// Strip `constexpr sampler ...;` statements from function body
std::string strip_constexpr_samplers(const std::string &body) {
    std::stringstream in(body);
    std::ostringstream out;
    std::string line;
    while (std::getline(in, line)) {
        std::string t = trim(line);
        if (t.find("constexpr sampler") != std::string::npos) {
            // Skip until ';'
            while (line.find(';') == std::string::npos && std::getline(in, line)) {}
            continue;
        }
        out << line << "\n";
    }
    return out.str();
}

// Lower `return <expr>;` inside vertex/fragment main()
std::string lower_returns(const std::string &body, eden_vkm_stage_t stage,
                          const std::string &ret_type,
                          const std::map<std::string, StructDef> &structs) {
    if (stage == EDEN_VKM_STAGE_COMPUTE) return body;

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
            if (stage == EDEN_VKM_STAGE_FRAGMENT) {
                out += "{ _fragColor = " + expr + "; return; }";
            } else if (stage == EDEN_VKM_STAGE_VERTEX) {
                auto it = structs.find(ret_type);
                if (it != structs.end()) {
                    out += "{ " + ret_type + " _vret = " + expr + "; ";
                    int loc = 0;
                    for (const auto &f : it->second.fields) {
                        if (f.is_position) {
                            out += "gl_Position = _vret." + f.name + "; gl_Position.y = -gl_Position.y; ";
                        } else {
                            out += "_vout_" + std::to_string(loc++) + " = _vret." + f.name + "; ";
                        }
                    }
                    out += "return; }";
                } else {
                    out += "{ gl_Position = " + expr + "; gl_Position.y = -gl_Position.y; return; }";
                }
            }
            i = semi + 1;
        } else {
            out.push_back(body[i++]);
        }
    }
    return out;
}

static std::string sanitize_glsl_ident(const std::string &name) {
    static const char *const kReserved[] = {
        "in", "out", "inout", "uniform", "buffer", "shared", "sample",
        "input", "output", "centroid", "flat", "smooth", "varying", "attribute"
    };
    for (const char *kw : kReserved) {
        if (name == kw) return "_msl_" + name;
    }
    return name;
}

bool lower_msl_to_glsl(const std::string &msl_raw, const std::string &entry_name,
                       eden_vkm_stage_t stage, std::string &out_glsl, std::string &out_err) {
    std::string src = strip_comments(msl_raw);
    std::map<std::string, StructDef> structs;
    std::vector<std::string> struct_order;
    parse_structs(src, structs, struct_order);

    EntryFunc fn;
    if (!find_entry_function(src, entry_name, stage, fn)) {
        out_err = "MSL entry function '" + entry_name + "' not found for stage";
        return false;
    }

    std::ostringstream glsl;
    glsl << "#version 450\n";
    if (stage == EDEN_VKM_STAGE_COMPUTE) {
        glsl << "layout(local_size_x_id = 0, local_size_y_id = 1, local_size_z_id = 2) in;\n";
    }

    // Emit struct definitions
    for (const auto &sname : struct_order) {
        const auto &sd = structs[sname];
        glsl << "struct " << sd.name << " {\n";
        for (const auto &f : sd.fields) {
            glsl << "    " << f.type << " " << f.name << ";\n";
        }
        glsl << "};\n";
    }

    // Emit stage outputs
    if (stage == EDEN_VKM_STAGE_VERTEX) {
        auto it = structs.find(fn.ret_type);
        if (it != structs.end()) {
            int loc = 0;
            for (const auto &f : it->second.fields) {
                if (!f.is_position) {
                    glsl << "layout(location = " << loc++ << ") out " << f.type << " _vout_" << (loc - 1) << ";\n";
                }
            }
        }
    } else if (stage == EDEN_VKM_STAGE_FRAGMENT) {
        glsl << "layout(location = 0) out vec4 _fragColor;\n";
    }

    // Parse parameters & emit descriptors + main() prologue
    std::ostringstream prologue;
    std::map<std::string, std::string> ident_rewrites;
    std::map<std::string, std::string> tex_map;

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
        if (attr == "stage_in" && stage == EDEN_VKM_STAGE_FRAGMENT) {
            size_t sp = clean.find_last_of(" \t\r\n");
            if (sp != std::string::npos) {
                std::string stype = trim(clean.substr(0, sp));
                std::string pname = trim(clean.substr(sp + 1));
                std::string safe = sanitize_glsl_ident(pname);
                if (safe != pname) ident_rewrites[pname] = safe;
                auto it = structs.find(stype);
                if (it != structs.end()) {
                    int loc = 0;
                    for (const auto &f : it->second.fields) {
                        if (!f.is_position) {
                            glsl << "layout(location = " << loc << ") in " << f.type << " _vin_" << loc << ";\n";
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
            // Strip qualifiers: device, constant, const, *, &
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

            std::string bname = "_buf" + std::to_string(buf_idx);
            int dset = (stage == EDEN_VKM_STAGE_FRAGMENT) ? 1 : 0;
            glsl << "layout(std430, set = " << dset << ", binding = " << buf_idx << ") "
                 << (is_ro ? "readonly " : "")
                 << "buffer _BufBlock" << buf_idx << " { ";
            if (is_ptr && !is_ref) {
                glsl << elem_type << " _data[]; ";
                ident_rewrites[pname] = bname + "._data";
            } else {
                glsl << elem_type << " _val; ";
                ident_rewrites[pname] = bname + "._val";
            }
            glsl << "} " << bname << ";\n";
            continue;
        }

        int tex_idx = parse_attr_index(attr, "texture");
        if (tex_idx >= 0 && tex_idx < EDEN_VKM_MAX_TEXTURES) {
            size_t sp = clean.find_last_of(" \t\r\n");
            std::string pname = (sp != std::string::npos) ? trim(clean.substr(sp + 1)) : clean;
            std::string gname = "_tex" + std::to_string(tex_idx);
            int dset = (stage == EDEN_VKM_STAGE_FRAGMENT) ? 1 : 0;
            glsl << "layout(set = " << dset << ", binding = " << (16 + tex_idx) << ") uniform sampler2D " << gname << ";\n";
            tex_map[pname] = gname;
            continue;
        }

        // [[sampler(M)]] is paired with texture(N) via combined image sampler
        if (parse_attr_index(attr, "sampler") >= 0) {
            continue;
        }
    }

    std::string body = strip_constexpr_samplers(fn.body);
    body = rewrite_texture_samples(body, tex_map);
    body = map_msl_types(body);
    for (const auto &kv : ident_rewrites) {
        body = replace_ident(body, kv.first, kv.second);
    }
    // Sanitize remaining local variable names that collide with GLSL keywords
    for (const char *kw : {"in", "out", "inout", "sample"}) {
        if (ident_rewrites.find(kw) == ident_rewrites.end()) {
            body = replace_ident(body, kw, std::string("_msl_") + kw);
        }
    }
    body = lower_returns(body, stage, fn.ret_type, structs);

    glsl << "void main() {\n";
    glsl << prologue.str();
    glsl << body << "\n";
    glsl << "}\n";

    out_glsl = glsl.str();
    return true;
}

int compile_glsl_to_spirv(const std::string &glsl_src, eden_vkm_stage_t stage,
                          uint32_t **out_words, size_t *out_word_count,
                          char *err_buf, size_t err_cap) {
    ensure_glslang_init();

    glslang_stage_t gstage = GLSLANG_STAGE_VERTEX;
    if (stage == EDEN_VKM_STAGE_FRAGMENT) gstage = GLSLANG_STAGE_FRAGMENT;
    else if (stage == EDEN_VKM_STAGE_COMPUTE) gstage = GLSLANG_STAGE_COMPUTE;

    glslang_input_t input;
    std::memset(&input, 0, sizeof(input));
    input.language = GLSLANG_SOURCE_GLSL;
    input.stage = gstage;
    input.client = GLSLANG_CLIENT_VULKAN;
    input.client_version = GLSLANG_TARGET_VULKAN_1_1;
    input.target_language = GLSLANG_TARGET_SPV;
    input.target_language_version = GLSLANG_TARGET_SPV_1_3;
    input.code = glsl_src.c_str();
    input.default_version = 450;
    input.default_profile = GLSLANG_NO_PROFILE;
    input.force_default_version_and_profile = 0;
    input.forward_compatible = 0;
    input.messages = GLSLANG_MSG_DEFAULT_BIT;
    input.resource = glslang_default_resource();

    glslang_shader_t *shader = glslang_shader_create(&input);
    if (!shader) {
        set_err(err_buf, err_cap, "glslang_shader_create failed");
        return -1;
    }

    if (!glslang_shader_preprocess(shader, &input)) {
        set_err(err_buf, err_cap, std::string("glslang preprocess failed: ") +
                (glslang_shader_get_info_log(shader) ? glslang_shader_get_info_log(shader) : ""));
        glslang_shader_delete(shader);
        return -1;
    }

    if (!glslang_shader_parse(shader, &input)) {
        set_err(err_buf, err_cap, std::string("glslang parse failed: ") +
                (glslang_shader_get_info_log(shader) ? glslang_shader_get_info_log(shader) : "") +
                "\n--- GLSL ---\n" + glsl_src);
        glslang_shader_delete(shader);
        return -1;
    }

    glslang_program_t *program = glslang_program_create();
    glslang_program_add_shader(program, shader);

    if (!glslang_program_link(program, GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT)) {
        set_err(err_buf, err_cap, std::string("glslang link failed: ") +
                (glslang_program_get_info_log(program) ? glslang_program_get_info_log(program) : ""));
        glslang_program_delete(program);
        glslang_shader_delete(shader);
        return -1;
    }

    glslang_program_SPIRV_generate(program, gstage);
    size_t word_count = glslang_program_SPIRV_get_size(program);
    if (word_count == 0) {
        set_err(err_buf, err_cap, "glslang generated empty SPIR-V");
        glslang_program_delete(program);
        glslang_shader_delete(shader);
        return -1;
    }

    uint32_t *words = (uint32_t *)std::malloc(word_count * sizeof(uint32_t));
    if (!words) {
        set_err(err_buf, err_cap, "out of memory allocating SPIR-V buffer");
        glslang_program_delete(program);
        glslang_shader_delete(shader);
        return -1;
    }
    glslang_program_SPIRV_get(program, words);

    glslang_program_delete(program);
    glslang_shader_delete(shader);

    *out_words = words;
    *out_word_count = word_count;
    return 0;
}

} // namespace

extern "C" int
eden_vkm_compile_shader(const char *source, const char *entry_name,
                        eden_vkm_stage_t stage,
                        uint32_t **out_words, size_t *out_word_count,
                        char *err_buf, size_t err_cap) {
    if (!source || !out_words || !out_word_count) {
        set_err(err_buf, err_cap, "invalid arguments to eden_vkm_compile_shader");
        return -1;
    }
    *out_words = nullptr;
    *out_word_count = 0;

    std::string src(source);
    std::string trimmed = trim(src);
    std::string glsl_src;
    if (trimmed.compare(0, 8, "#version") == 0) {
        glsl_src = src;
    } else {
        std::string err;
        if (!lower_msl_to_glsl(src, entry_name ? entry_name : "", stage, glsl_src, err)) {
            set_err(err_buf, err_cap, err);
            return -1;
        }
    }
    return compile_glsl_to_spirv(glsl_src, stage, out_words, out_word_count, err_buf, err_cap);
}

extern "C" int
eden_vkm_load_binary_shader(const void *data, size_t len, const char *entry_name,
                            eden_vkm_stage_t stage,
                            uint32_t **out_words, size_t *out_word_count,
                            char *err_buf, size_t err_cap) {
    if (!data || len < 4 || !out_words || !out_word_count) {
        set_err(err_buf, err_cap, "invalid binary shader data");
        return -1;
    }
    *out_words = nullptr;
    *out_word_count = 0;

    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t magic = 0;
    std::memcpy(&magic, bytes, 4);

    // 1. Raw SPIR-V binary (little-endian magic 0x07230203)
    if (magic == 0x07230203u && (len % 4 == 0)) {
        uint32_t *words = (uint32_t *)std::malloc(len);
        if (!words) return -1;
        std::memcpy(words, bytes, len);
        *out_words = words;
        *out_word_count = len / 4;
        return 0;
    }

    // 2. MTLB / AIR container: scan for embedded SPIR-V magic (0x07230203)
    if (bytes[0] == 'M' && bytes[1] == 'T' && bytes[2] == 'L' && bytes[3] == 'B') {
        for (size_t off = 4; off + 20 <= len; off += 4) {
            uint32_t m = 0;
            std::memcpy(&m, bytes + off, 4);
            if (m == 0x07230203u) {
                size_t spv_len = (len - off) & ~size_t(3);
                uint32_t *words = (uint32_t *)std::malloc(spv_len);
                if (!words) return -1;
                std::memcpy(words, bytes + off, spv_len);
                *out_words = words;
                *out_word_count = spv_len / 4;
                return 0;
            }
        }
        set_err(err_buf, err_cap, "MTLB/AIR binary contains no embedded SPIR-V payload");
        return -1;
    }

    // 3. Fallback: treat as UTF-8 MSL or GLSL source
    std::string text((const char *)bytes, len);
    return eden_vkm_compile_shader(text.c_str(), entry_name, stage,
                                   out_words, out_word_count, err_buf, err_cap);
}

extern "C" void
eden_vkm_free_spirv(uint32_t *words) {
    std::free(words);
}
