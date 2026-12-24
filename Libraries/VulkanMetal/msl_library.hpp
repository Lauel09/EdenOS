// SPDX-License-Identifier: MPL-2.0
// Metal source text -> SPIR-V and the description Indium needs to run it.
#pragma once

#include <indium/library.hpp>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct EdenMslLibrary {
    std::vector<uint8_t> spirv;  // empty for a source with no functions
    Indium::LibraryReflection reflection;
};

// False, with the reason in `error`, for a source that is wrong or uses something that is not supported.
bool eden_msl_compile(const std::string &source, const std::vector<std::pair<std::string, std::string>> &macros,
                      EdenMslLibrary &out, std::string &error);
