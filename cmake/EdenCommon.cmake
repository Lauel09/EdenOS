# SPDX-License-Identifier: MPL-2.0
# Common EdenOS build paths, compiler/linker defaults, and staging helpers.

if(NOT DEFINED EDEN_BUILD_DIR)
    # Resolve the shared parent (e.g. /Users/ariya/Documents/eden-os) whether
    # CMAKE_SOURCE_DIR is EdenOS/ or wt/<LANE>/.
    get_filename_component(_eden_parent_1 "${CMAKE_SOURCE_DIR}/.." ABSOLUTE)
    get_filename_component(_eden_parent_name "${_eden_parent_1}" NAME)
    if(_eden_parent_name STREQUAL "wt")
        get_filename_component(_eden_parent "${_eden_parent_1}/.." ABSOLUTE)
    else()
        set(_eden_parent "${_eden_parent_1}")
    endif()
    set(EDEN_BUILD_DIR "${_eden_parent}/build")
endif()

set(EDEN_TOOLCHAIN_BIN "${EDEN_TOOLCHAIN}/usr/bin")
set(EDEN_MIG "${EDEN_TOOLCHAIN_BIN}/mig")
set(EDEN_MIGCOM "${EDEN_TOOLCHAIN}/usr/libexec/migcom")
set(EDEN_XCRUN "${EDEN_TOOLCHAIN_BIN}/xcrun")
set(EDEN_TOOLS_DIR "${CMAKE_SOURCE_DIR}/tools")

# Shared ccache directory across all fleet worktrees.
# CCACHE_BASEDIR MUST be the common ancestor of EdenOS/, wt/*, and build/
# (e.g. /Users/ariya/Documents/eden-os), and CCACHE_NOHASHDIR=1 must be set
# so out-of-tree worktree builds (wt/B34 vs wt/F40) share .o cache hits.
set(EDEN_CCACHE_DIR "${EDEN_BUILD_DIR}/ccache" CACHE PATH "Shared ccache directory")
get_filename_component(EDEN_CCACHE_BASEDIR "${EDEN_BUILD_DIR}/.." ABSOLUTE)
set(EDEN_CCACHE_SLOPPINESS "time_macros,include_file_mtime,pch_defines,file_stat_matches")
set(EDEN_CCACHE_MAXSIZE "20G")

set(EDEN_WRAP_DIR "${CMAKE_BINARY_DIR}/tools")
file(MAKE_DIRECTORY "${EDEN_WRAP_DIR}")

if(EDEN_CCACHE_PROGRAM)
    file(MAKE_DIRECTORY "${EDEN_CCACHE_DIR}")
    file(WRITE "${EDEN_WRAP_DIR}/ccache-launch"
        "#!/bin/sh\n"
        "set -e\n"
        "export CCACHE_DIR=\"\${CCACHE_DIR:-${EDEN_CCACHE_DIR}}\"\n"
        "export CCACHE_BASEDIR=\"\${CCACHE_BASEDIR:-${EDEN_CCACHE_BASEDIR}}\"\n"
        "export CCACHE_NOHASHDIR=\"\${CCACHE_NOHASHDIR:-1}\"\n"
        "export CCACHE_SLOPPINESS=\"\${CCACHE_SLOPPINESS:-${EDEN_CCACHE_SLOPPINESS}}\"\n"
        "export CCACHE_MAXSIZE=\"\${CCACHE_MAXSIZE:-${EDEN_CCACHE_MAXSIZE}}\"\n"
        "# Normalize CWD to the worktree source root so ccache relativizes\n"
        "# worktree source/include paths identically across wt/F40, wt/B34, and EdenOS/.\n"
        "# Only activate when an argument references _src (leaves try_compile untouched).\n"
        "_src=\"${CMAKE_SOURCE_DIR}\"\n"
        "_orig=\"\$(pwd)\"\n"
        "_use_src=0\n"
        "if [ -d \"\$_src\" ] && [ \"\$_orig\" != \"\$_src\" ]; then\n"
        "    for _a in \"\$@\"; do\n"
        "        case \"\$_a\" in\n"
        "            \"\$_src\"/*|-I\"\$_src\"*|-isystem\"\$_src\"*|-iquote\"\$_src\"*) _use_src=1; break ;;\n"
        "        esac\n"
        "    done\n"
        "fi\n"
        "if [ \"\$_use_src\" = 0 ]; then\n"
        "    exec \"${EDEN_CCACHE_PROGRAM}\" \"\$@\"\n"
        "fi\n"
        "_argc=\$#; _i=0; _next=\"\"; _mf=\"\"\n"
        "while [ \"\$_i\" -lt \"\$_argc\" ]; do\n"
        "    _a=\"\$1\"; shift; _i=\$((_i + 1))\n"
        "    if [ -n \"\$_next\" ]; then\n"
        "        _mode=\"\$_next\"; _next=\"\"\n"
        "        case \"\$_mode\" in\n"
        "            keep) set -- \"\$@\" \"\$_a\" ;;\n"
        "            mf)\n"
        "                case \"\$_a\" in /*) _mf=\"\$_a\" ;; *) _mf=\"\$_orig/\$_a\" ;; esac\n"
        "                set -- \"\$@\" \"\$_mf\"\n"
        "                ;;\n"
        "            path)\n"
        "                case \"\$_a\" in /*|-*) set -- \"\$@\" \"\$_a\" ;; *) set -- \"\$@\" \"\$_orig/\$_a\" ;; esac\n"
        "                ;;\n"
        "        esac\n"
        "        continue\n"
        "    fi\n"
        "    case \"\$_a\" in\n"
        "        -MT|-MQ) _next=keep; set -- \"\$@\" \"\$_a\" ;;\n"
        "        -MF)     _next=mf;   set -- \"\$@\" \"\$_a\" ;;\n"
        "        -MF*)\n"
        "            _v=\"\${_a#-MF}\"\n"
        "            case \"\$_v\" in /*) _mf=\"\$_v\" ;; *) _mf=\"\$_orig/\$_v\" ;; esac\n"
        "            set -- \"\$@\" \"-MF\$_mf\"\n"
        "            ;;\n"
        "        -o|-I|-isystem|-iquote|-idirafter|-F|-include|-imacros|-isysroot|--sysroot|-c)\n"
        "            _next=path; set -- \"\$@\" \"\$_a\" ;;\n"
        "        -I*|-F*|-o*)\n"
        "            _p=\"\${_a%\"\${_a#??}\"}\"; _v=\"\${_a#??}\"\n"
        "            case \"\$_v\" in /*|\"\") set -- \"\$@\" \"\$_a\" ;; *) set -- \"\$@\" \"\$_p\$_orig/\$_v\" ;; esac\n"
        "            ;;\n"
        "        --sysroot=*)\n"
        "            _v=\"\${_a#--sysroot=}\"\n"
        "            case \"\$_v\" in /*) set -- \"\$@\" \"\$_a\" ;; *) set -- \"\$@\" \"--sysroot=\$_orig/\$_v\" ;; esac\n"
        "            ;;\n"
        "        -*)\n"
        "            set -- \"\$@\" \"\$_a\" ;;\n"
        "        *)\n"
        "            if [ -e \"\$_orig/\$_a\" ]; then set -- \"\$@\" \"\$_orig/\$_a\"; else set -- \"\$@\" \"\$_a\"; fi ;;\n"
        "    esac\n"
        "done\n"
        "cd \"\$_src\"\n"
        "_rc=0\n"
        "\"${EDEN_CCACHE_PROGRAM}\" \"\$@\" || _rc=\$?\n"
        "# Rewrite relative depfile paths from _src-relative to absolute so Ninja\n"
        "# (running in CMAKE_BINARY_DIR) resolves every dependency cleanly.\n"
        "if [ \"\$_rc\" = 0 ] && [ -n \"\$_mf\" ] && [ -f \"\$_mf\" ]; then\n"
        "    awk -v src=\"\$_src/\" '\n"
        "    function fixdeps(s,    out, i, n, ch, tok, in_tok) {\n"
        "        out = \"\"; tok = \"\"; n = length(s)\n"
        "        for (i = 1; i <= n; i++) {\n"
        "            ch = substr(s, i, 1)\n"
        "            if (ch == \"\\\\\" && i < n && substr(s, i+1, 1) == \" \") {\n"
        "                tok = tok \"\\\\ \"; i++\n"
        "            } else if (ch == \" \" || ch == \"\\t\") {\n"
        "                if (tok != \"\") {\n"
        "                    if (tok != \"\\\\\" && substr(tok, 1, 1) != \"/\") tok = src tok\n"
        "                    out = out tok; tok = \"\"\n"
        "                }\n"
        "                out = out ch\n"
        "            } else {\n"
        "                tok = tok ch\n"
        "            }\n"
        "        }\n"
        "        if (tok != \"\") {\n"
        "            if (tok != \"\\\\\" && substr(tok, 1, 1) != \"/\") tok = src tok\n"
        "            out = out tok\n"
        "        }\n"
        "        return out\n"
        "    }\n"
        "    NR == 1 {\n"
        "        c = index(\$0, \":\")\n"
        "        if (c > 0) { print substr(\$0, 1, c) fixdeps(substr(\$0, c + 1)); next }\n"
        "    }\n"
        "    { print fixdeps(\$0) }\n"
        "    ' \"\$_mf\" > \"\$_mf.tmp.\$\$\" && mv -f \"\$_mf.tmp.\$\$\" \"\$_mf\"\n"
        "fi\n"
        "exit \$_rc\n")
    file(CHMOD "${EDEN_WRAP_DIR}/ccache-launch"
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    set(CMAKE_C_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(CMAKE_OBJC_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(CMAKE_OBJCXX_COMPILER_LAUNCHER "${EDEN_WRAP_DIR}/ccache-launch")
    set(_cc_prefix "\"${EDEN_WRAP_DIR}/ccache-launch\" ")
else()
    set(_cc_prefix "")
endif()

# Common target flags shared by all native CMake targets.
add_compile_options(
    -Wno-incompatible-sysroot
    -Wno-nullability-completeness
)
add_link_options(
    "--ld-path=${CMAKE_LINKER}"
    "-F${EDEN_SYSROOT}/System/Library/Frameworks"
    "-F${EDEN_SDKROOT}/System/Library/Frameworks"
)

find_program(EDEN_BMAKE bmake REQUIRED)
find_program(EDEN_GMAKE gmake REQUIRED)
find_program(EDEN_PYTHON3 python3 REQUIRED)

include(ProcessorCount)
ProcessorCount(EDEN_JOBS)
if(NOT EDEN_JOBS OR EDEN_JOBS EQUAL 0)
    set(EDEN_JOBS 4)
endif()

# Parse LLVM version once from the source tree so bmake never runs relative grep from objdir.
set(_llvm_cmake "${CMAKE_SOURCE_DIR}/Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt")
if(EXISTS "${_llvm_cmake}")
    file(STRINGS "${_llvm_cmake}" _lv_lines REGEX "set\\(LLVM_VERSION_(MAJOR|MINOR|PATCH)")
    foreach(_line IN LISTS _lv_lines)
        if(_line MATCHES "LLVM_VERSION_MAJOR ([0-9]+)")
            set(EDEN_LLVM_MAJOR "${CMAKE_MATCH_1}")
        elseif(_line MATCHES "LLVM_VERSION_MINOR ([0-9]+)")
            set(EDEN_LLVM_MINOR "${CMAKE_MATCH_1}")
        elseif(_line MATCHES "LLVM_VERSION_PATCH ([0-9]+)")
            set(EDEN_LLVM_PATCH "${CMAKE_MATCH_1}")
        endif()
    endforeach()
    set(EDEN_LLVM_VERSION "${EDEN_LLVM_MAJOR}.${EDEN_LLVM_MINOR}.${EDEN_LLVM_PATCH}")
endif()

# Stamp directory for wrapped Apple/BSD legacy subtrees.
set(EDEN_STAMP_DIR "${CMAKE_BINARY_DIR}/stamps")
file(MAKE_DIRECTORY "${EDEN_STAMP_DIR}")

# Helper: build an arm64/x86_64 compiler wrapper dir for legacy sub-builds
# that invoke bmake/gmake and expect a single-token CC/CXX with ccache.
file(WRITE "${EDEN_WRAP_DIR}/cc"
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec ${_cc_prefix}\"${EDEN_TOOLCHAIN_BIN}/clang\" --target=${EDEN_CPU_ARCH}-apple-darwin \"$@\"\n")
file(WRITE "${EDEN_WRAP_DIR}/cxx"
    "#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec ${_cc_prefix}\"${EDEN_TOOLCHAIN_BIN}/clang++\" --target=${EDEN_CPU_ARCH}-apple-darwin \"$@\"\n")
file(CHMOD "${EDEN_WRAP_DIR}/cc" "${EDEN_WRAP_DIR}/cxx"
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
