/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * json_schema_gbnf.h -- JSON-Schema to GBNF grammar compiler and JSON helpers
 * for eden-modeld constrained generation.
 */
#ifndef EDEN_JSON_SCHEMA_GBNF_H
#define EDEN_JSON_SCHEMA_GBNF_H

#include <string>

/* Compile a JSON Schema string into a llama.cpp-compatible GBNF grammar
 * whose start symbol is "root". Returns true on success. */
bool eden_json_schema_to_gbnf(const std::string &schema_json, std::string &out_gbnf,
                              std::string &out_error);

/* Escape a UTF-8 string for inclusion inside a JSON double-quoted literal. */
std::string eden_json_escape(const std::string &s);

/* Lightweight extraction of a top-level string/int/object field from JSON. */
bool eden_json_get_string(const std::string &json, const std::string &key, std::string &out);
bool eden_json_get_int(const std::string &json, const std::string &key, int &out);
bool eden_json_get_raw_value(const std::string &json, const std::string &key, std::string &out);

#endif /* EDEN_JSON_SCHEMA_GBNF_H */
