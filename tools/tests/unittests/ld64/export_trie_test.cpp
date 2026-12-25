/* SPDX-License-Identifier: MPL-2.0 */
#include <mach-o/loader.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#include <sanitizer/allocator_interface.h>
#define EDEN_HAVE_ASAN_ALLOC_BYTES 1
#endif
#endif

#ifndef EDEN_HAVE_ASAN_ALLOC_BYTES
#define EDEN_HAVE_ASAN_ALLOC_BYTES 0
#endif

#define __MACH_O_FILE_ABSTRACTION__
#include "MachOTrie.hpp"

static int g_fails = 0;

static void check(bool cond, const char *label) {
    if (cond) {
        printf("PASS %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        ++g_fails;
    }
    fflush(stdout);
}

static void free_parsed_entries(std::vector<mach_o::trie::Entry> &parsed) {
    for (size_t i = 0; i < parsed.size(); ++i) {
        free((void *)parsed[i].name);
    }
    parsed.clear();
}

static void test_roundtrip_alias(size_t import_len, const char *tag) {
    std::vector<std::string> names;
    std::vector<mach_o::trie::Entry> in_entries;
    names.reserve(48);
    for (int i = 0; i < 40; ++i) {
        char buf[64];
        snprintf(buf, sizeof(buf), "_small_sym_%02d", i);
        names.push_back(buf);
    }
    std::string target_name = "_renamed_alias_sym";
    std::string import_sym(import_len, 'x');
    if (import_len >= 1) {
        import_sym[0] = '_';
    }

    for (size_t i = 0; i < names.size(); ++i) {
        mach_o::trie::Entry e;
        e.name = names[i].c_str();
        e.address = 0x1000 + i * 0x10;
        e.flags = EXPORT_SYMBOL_FLAGS_KIND_REGULAR;
        e.other = 0;
        e.importName = NULL;
        in_entries.push_back(e);
    }

    mach_o::trie::Entry reexp;
    reexp.name = target_name.c_str();
    reexp.address = 0;
    reexp.flags = EXPORT_SYMBOL_FLAGS_REEXPORT;
    reexp.other = 1;
    reexp.importName = import_sym.c_str();
    in_entries.push_back(reexp);

    mach_o::trie::Entry reexp_same;
    reexp_same.name = "_same_name_reexport";
    reexp_same.address = 0;
    reexp_same.flags = EXPORT_SYMBOL_FLAGS_REEXPORT;
    reexp_same.other = 2;
    reexp_same.importName = "_same_name_reexport";
    in_entries.push_back(reexp_same);

    mach_o::trie::Entry stub_res;
    stub_res.name = "_stub_resolver_sym";
    stub_res.address = 0x2000;
    stub_res.flags = EXPORT_SYMBOL_FLAGS_STUB_AND_RESOLVER;
    stub_res.other = 0x2040;
    stub_res.importName = NULL;
    in_entries.push_back(stub_res);

    std::vector<uint8_t> trie_bytes;
    mach_o::trie::makeTrie(in_entries, trie_bytes);

    std::vector<mach_o::trie::Entry> out_entries;
    bool threw = false;
    const char *err = NULL;
    try {
        mach_o::trie::parseTrie(&trie_bytes[0], &trie_bytes[0] + trie_bytes.size(), out_entries);
    } catch (const char *msg) {
        threw = true;
        err = msg;
    }

    char label[128];
    snprintf(label, sizeof(label), "roundtrip_%s_len_%zu", tag, import_len);
    if (threw) {
        printf("FAIL %s: unexpected throw: %s\n", label, err ? err : "(null)");
        ++g_fails;
        free_parsed_entries(out_entries);
        return;
    }

    bool ok = (out_entries.size() == in_entries.size());
    bool found_alias = false;
    bool found_same = false;
    bool found_stub = false;
    for (size_t i = 0; i < out_entries.size(); ++i) {
        if (strcmp(out_entries[i].name, target_name.c_str()) == 0) {
            found_alias = (out_entries[i].flags == EXPORT_SYMBOL_FLAGS_REEXPORT) &&
                          (out_entries[i].other == 1) && (out_entries[i].importName != NULL) &&
                          (strcmp(out_entries[i].importName, import_sym.c_str()) == 0);
        } else if (strcmp(out_entries[i].name, "_same_name_reexport") == 0) {
            found_same = (out_entries[i].flags == EXPORT_SYMBOL_FLAGS_REEXPORT) &&
                         (out_entries[i].other == 2) && (out_entries[i].importName != NULL) &&
                         (out_entries[i].importName[0] == '\0');
        } else if (strcmp(out_entries[i].name, "_stub_resolver_sym") == 0) {
            found_stub = (out_entries[i].flags == EXPORT_SYMBOL_FLAGS_STUB_AND_RESOLVER) &&
                         (out_entries[i].address == 0x2000) && (out_entries[i].other == 0x2040);
        }
    }
    check(ok && found_alias && found_same && found_stub, label);
    free_parsed_entries(out_entries);
}

static void expect_reject(const std::vector<uint8_t> &buf, const char *name) {
    std::vector<mach_o::trie::Entry> out;
    bool threw = false;
    const char *msg = NULL;
    try {
        mach_o::trie::parseTrie(&buf[0], &buf[0] + buf.size(), out);
    } catch (const char *e) {
        threw = true;
        msg = e;
    }
    char label[160];
    snprintf(label, sizeof(label), "reject_%s (%s)", name, threw && msg ? msg : "ACCEPTED");
    check(threw, label);
    free_parsed_entries(out);
}

static void test_malformed_matrix() {
    expect_reject({0x7f, 0x00}, "terminalSize_oob");
    expect_reject({0x00}, "child_count_oob");
    expect_reject({0x00, 0x01, '_', 'a', 'b'}, "edge_string_oob");
    expect_reject({0x00, 0x01, '_', 'a', 0x00, 0x00}, "child_offset_zero");
    expect_reject({0x00, 0x01, '_', 'a', 0x00, 0x40}, "child_offset_oob");
    expect_reject({0x00, 0x01, '_', 'a', 0x00, 0x06, 0x00, 0x01, 'b', 0x00, 0x06}, "cycle_self");
    expect_reject({0x00, 0x02, 'a', 0x00, 0x08, 'b', 0x00, 0x08, 0x02, 0x00, 0x10, 0x00},
                  "dag_shared_node");
    expect_reject({0x00, 0x01, '_', 'r', 0x00, 0x06, 0x01, EXPORT_SYMBOL_FLAGS_REEXPORT, 0x00},
                  "terminal_reexport_other_past_children");
    expect_reject({0x00, 0x01, '_', 'r', 0x00, 0x06, 0x01, 0x00, 0x00},
                  "terminal_regular_addr_past_children");
    expect_reject(
        {0x00, 0x01, '_', 'r', 0x00, 0x06, 0x02, EXPORT_SYMBOL_FLAGS_STUB_AND_RESOLVER, 0x10, 0x00},
        "terminal_stub_other_past_children");
    expect_reject({0x00, 0x01, '_', 'r', 0x00, 0x06, 0x05, EXPORT_SYMBOL_FLAGS_REEXPORT, 0x01, 'a',
                   'b', 'c', 0x00},
                  "reexport_importname_no_nul_before_terminal_end");
}

static void test_throw_mid_parse_no_leak() {
    std::vector<uint8_t> trie = {0x00, 0x02, '_',  'o',  'k',  '_',  's',  'y', 'm', 'b',
                                 'o',  'l',  '_',  '1',  0x00, 24,   '_',  'b', 'a', 'd',
                                 0x00, 0x7f, 0x00, 0x00, 0x02, 0x00, 0x42, 0x00};

    for (int warm = 0; warm < 2; ++warm) {
        std::vector<mach_o::trie::Entry> out;
        try {
            mach_o::trie::parseTrie(&trie[0], &trie[0] + trie.size(), out);
        } catch (const char *) {
        }
        free_parsed_entries(out);
    }

#if EDEN_HAVE_ASAN_ALLOC_BYTES
    size_t before_bytes = __sanitizer_get_current_allocated_bytes();
#endif
    int caught = 0;
    for (int iter = 0; iter < 100; ++iter) {
        std::vector<mach_o::trie::Entry> out;
        try {
            mach_o::trie::parseTrie(&trie[0], &trie[0] + trie.size(), out);
        } catch (const char *) {
            ++caught;
        }
        free_parsed_entries(out);
    }
#if EDEN_HAVE_ASAN_ALLOC_BYTES
    size_t after_bytes = __sanitizer_get_current_allocated_bytes();
    ssize_t delta = (ssize_t)after_bytes - (ssize_t)before_bytes;
    printf("INFO throw_mid_parse_asan_bytes before=%zu after=%zu delta=%zd\n", before_bytes,
           after_bytes, delta);
    check(caught == 100 && delta == 0, "throw_mid_parse_zero_leak");
#else
    check(caught == 100, "throw_mid_parse_caught");
#endif
}

static void test_root_terminal_empty_name() {
    std::vector<uint8_t> trie = {0x02, 0x00, 0x2a, 0x00};
    std::vector<mach_o::trie::Entry> out;
    bool threw = false;
    try {
        mach_o::trie::parseTrie(&trie[0], &trie[0] + trie.size(), out);
    } catch (const char *) {
        threw = true;
    }
    bool ok = (!threw && out.size() == 1 && out[0].name != NULL && out[0].name[0] == '\0' &&
               out[0].address == 0x2a);
    check(ok, "root_terminal_empty_name_initialized");
    free_parsed_entries(out);
}

int main() {
    const size_t boundary_lens[] = {124, 125, 16380, 16381};
    for (size_t i = 0; i < sizeof(boundary_lens) / sizeof(boundary_lens[0]); ++i) {
        test_roundtrip_alias(boundary_lens[i], "uleb_boundary");
    }
    const size_t alias_lens[] = {100, 125, 127, 128, 140, 300, 3000};
    for (size_t i = 0; i < sizeof(alias_lens) / sizeof(alias_lens[0]); ++i) {
        test_roundtrip_alias(alias_lens[i], "alias");
    }
    test_malformed_matrix();
    test_throw_mid_parse_no_leak();
    test_root_terminal_empty_name();

    printf("LD64-EXPORT-TRIE-UNIT FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
