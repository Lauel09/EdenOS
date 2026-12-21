/*
 * msl_to_indium.hpp - Internal C++ interface for runtime MSL -> Indium SPIR-V lowering
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#include <indium/library.hpp>
#include <cstdint>
#include <string>
#include <vector>

struct EdenCompiledMslFunction {
    std::string name;
    Indium::FunctionType stage = Indium::FunctionType::Invalid;
    std::vector<uint32_t> spirv;
    Indium::LibraryReflection reflection;
};

/*
 * Parse all vertex / fragment / kernel entry functions from an MSL source
 * string, lower each to Indium-compatible Vulkan 1.3 GLSL 450 (using
 * GL_EXT_buffer_reference address block at binding 0 and separate
 * texture2D/sampler bindings), compile via Khronos glslang to SPIR-V, and
 * populate Indium::LibraryReflection (keyed by "main").
 */
bool eden_msl_compile_source_to_indium(const std::string &source,
                                       std::vector<EdenCompiledMslFunction> &out_funcs,
                                       std::string &out_err);
