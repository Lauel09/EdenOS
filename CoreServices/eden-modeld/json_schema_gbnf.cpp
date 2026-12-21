/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * json_schema_gbnf.cpp -- Minimal, deterministic JSON parser and JSON-Schema
 * to GBNF compiler for llama.cpp grammar-constrained decoding.
 */
#include "json_schema_gbnf.h"

#include <cctype>
#include <cstdio>
#include <map>
#include <sstream>
#include <vector>

namespace {

struct JVal {
    enum Type { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } type = J_NULL;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<JVal> arr;
    /* Preserve insertion order for deterministic GBNF property ordering */
    std::vector<std::pair<std::string, JVal>> obj;

    const JVal *get(const std::string &k) const {
        if (type != J_OBJ)
            return nullptr;
        for (const auto &kv : obj) {
            if (kv.first == k)
                return &kv.second;
        }
        return nullptr;
    }
};

struct Parser {
    const std::string &s;
    size_t i = 0;

    void skip_ws() {
        while (i < s.size() && std::isspace((unsigned char)s[i]))
            i++;
    }

    bool parse_string(std::string &out) {
        skip_ws();
        if (i >= s.size() || s[i] != '"')
            return false;
        i++;
        out.clear();
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"')
                return true;
            if (c == '\\') {
                if (i >= s.size())
                    return false;
                char e = s[i++];
                switch (e) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u':
                    if (i + 4 > s.size())
                        return false;
                    i += 4;
                    out.push_back('?');
                    break;
                default:
                    return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_value(JVal &v) {
        skip_ws();
        if (i >= s.size())
            return false;
        char c = s[i];
        if (c == '"') {
            v.type = JVal::J_STR;
            return parse_string(v.str);
        }
        if (c == '{') {
            i++;
            v.type = JVal::J_OBJ;
            skip_ws();
            if (i < s.size() && s[i] == '}') {
                i++;
                return true;
            }
            while (i < s.size()) {
                std::string key;
                if (!parse_string(key))
                    return false;
                skip_ws();
                if (i >= s.size() || s[i] != ':')
                    return false;
                i++;
                JVal child;
                if (!parse_value(child))
                    return false;
                v.obj.emplace_back(std::move(key), std::move(child));
                skip_ws();
                if (i < s.size() && s[i] == ',') {
                    i++;
                    continue;
                }
                if (i < s.size() && s[i] == '}') {
                    i++;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == '[') {
            i++;
            v.type = JVal::J_ARR;
            skip_ws();
            if (i < s.size() && s[i] == ']') {
                i++;
                return true;
            }
            while (i < s.size()) {
                JVal child;
                if (!parse_value(child))
                    return false;
                v.arr.push_back(std::move(child));
                skip_ws();
                if (i < s.size() && s[i] == ',') {
                    i++;
                    continue;
                }
                if (i < s.size() && s[i] == ']') {
                    i++;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (s.compare(i, 4, "true") == 0) {
            i += 4;
            v.type = JVal::J_BOOL;
            v.b = true;
            return true;
        }
        if (s.compare(i, 5, "false") == 0) {
            i += 5;
            v.type = JVal::J_BOOL;
            v.b = false;
            return true;
        }
        if (s.compare(i, 4, "null") == 0) {
            i += 4;
            v.type = JVal::J_NULL;
            return true;
        }
        if (c == '-' || std::isdigit((unsigned char)c)) {
            size_t start = i;
            if (s[i] == '-')
                i++;
            while (i < s.size() && std::isdigit((unsigned char)s[i]))
                i++;
            if (i < s.size() && s[i] == '.') {
                i++;
                while (i < s.size() && std::isdigit((unsigned char)s[i]))
                    i++;
            }
            if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
                i++;
                if (i < s.size() && (s[i] == '+' || s[i] == '-'))
                    i++;
                while (i < s.size() && std::isdigit((unsigned char)s[i]))
                    i++;
            }
            v.type = JVal::J_NUM;
            v.num = std::strtod(s.c_str() + start, nullptr);
            return true;
        }
        return false;
    }
};

static std::string gbnf_literal(const std::string &lit) {
    std::string out = "\"";
    for (unsigned char c : lit) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back((char)c);
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else {
            out.push_back((char)c);
        }
    }
    out.push_back('"');
    return out;
}

struct GbnfBuilder {
    std::ostringstream rules;
    int rule_id = 0;

    std::string fresh(const std::string &prefix) {
        return prefix + "-" + std::to_string(++rule_id);
    }

    std::string emit_schema(const JVal &schema, const std::string &name) {
        /* Handle enum if present */
        if (const JVal *en = schema.get("enum")) {
            if (en->type == JVal::J_ARR && !en->arr.empty()) {
                std::ostringstream alt;
                for (size_t i = 0; i < en->arr.size(); i++) {
                    if (i > 0)
                        alt << " | ";
                    const JVal &item = en->arr[i];
                    if (item.type == JVal::J_STR) {
                        std::string q = "\"" + eden_json_escape(item.str) + "\"";
                        alt << gbnf_literal(q);
                    } else if (item.type == JVal::J_BOOL) {
                        alt << gbnf_literal(item.b ? "true" : "false");
                    } else if (item.type == JVal::J_NULL) {
                        alt << gbnf_literal("null");
                    } else if (item.type == JVal::J_NUM) {
                        char nb[64];
                        snprintf(nb, sizeof(nb), "%.0f", item.num);
                        alt << gbnf_literal(nb);
                    }
                }
                rules << name << " ::= " << alt.str() << "\n";
                return name;
            }
        }

        std::string stype;
        if (const JVal *t = schema.get("type")) {
            if (t->type == JVal::J_STR)
                stype = t->str;
        }
        if (stype.empty() && schema.get("properties")) {
            stype = "object";
        }

        if (stype == "string") {
            /* Bounded printable JSON string so small models terminate cleanly */
            rules << name << " ::= \"\\\"\" [a-zA-Z0-9 _.-]{1,16} \"\\\"\"\n";
            return name;
        }
        if (stype == "integer") {
            rules << name << " ::= (\"0\" | [1-9] [0-9]{0,3})\n";
            return name;
        }
        if (stype == "number") {
            rules << name << " ::= (\"0\" | [1-9] [0-9]{0,3}) (\".\" [0-9]{1,2})?\n";
            return name;
        }
        if (stype == "boolean") {
            rules << name << " ::= \"true\" | \"false\"\n";
            return name;
        }
        if (stype == "null") {
            rules << name << " ::= \"null\"\n";
            return name;
        }
        if (stype == "array") {
            const JVal *items = schema.get("items");
            std::string item_rule = "jval";
            if (items && items->type == JVal::J_OBJ) {
                item_rule = emit_schema(*items, fresh("item"));
            }
            rules << name << " ::= \"[\" ws (" << item_rule << " (\",\" ws " << item_rule
                  << "){0,3})? ws \"]\"\n";
            return name;
        }
        if (stype == "object") {
            const JVal *props = schema.get("properties");
            if (!props || props->type != JVal::J_OBJ || props->obj.empty()) {
                rules << name << " ::= jobj\n";
                return name;
            }
            std::vector<std::pair<std::string, std::string>> prop_rules;
            for (const auto &kv : props->obj) {
                std::string pr = emit_schema(kv.second, fresh("prop"));
                prop_rules.emplace_back(kv.first, pr);
            }
            rules << name << " ::= \"{\" ws ";
            for (size_t i = 0; i < prop_rules.size(); i++) {
                if (i > 0)
                    rules << " \",\" ws ";
                std::string key_lit = "\"" + eden_json_escape(prop_rules[i].first) + "\"";
                rules << gbnf_literal(key_lit) << " ws \":\" ws " << prop_rules[i].second << " ws";
            }
            rules << " \"}\"\n";
            return name;
        }

        /* Generic JSON fallback */
        rules << name << " ::= jval\n";
        return name;
    }
};

} // namespace

std::string eden_json_escape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                out += buf;
            } else {
                out.push_back((char)c);
            }
        }
    }
    return out;
}

bool eden_json_schema_to_gbnf(const std::string &schema_json, std::string &out_gbnf,
                              std::string &out_error) {
    Parser p{schema_json, 0};
    JVal root;
    if (!p.parse_value(root) || root.type != JVal::J_OBJ) {
        out_error = "invalid JSON Schema object";
        return false;
    }

    GbnfBuilder b;
    b.emit_schema(root, "root");
    b.rules << "ws ::= [ ]?\n";
    b.rules << "jstr ::= \"\\\"\" [a-zA-Z0-9 _.-]{1,16} \"\\\"\"\n";
    b.rules << "jnum ::= (\"0\" | [1-9] [0-9]{0,3})\n";
    b.rules << "jval ::= jstr | jnum | \"true\" | \"false\" | \"null\"\n";
    b.rules << "jobj ::= \"{\" ws jstr ws \":\" ws jval ws \"}\"\n";

    out_gbnf = b.rules.str();
    return true;
}

bool eden_json_get_string(const std::string &json, const std::string &key, std::string &out) {
    Parser p{json, 0};
    JVal root;
    if (!p.parse_value(root) || root.type != JVal::J_OBJ)
        return false;
    const JVal *v = root.get(key);
    if (!v || v->type != JVal::J_STR)
        return false;
    out = v->str;
    return true;
}

bool eden_json_get_int(const std::string &json, const std::string &key, int &out) {
    Parser p{json, 0};
    JVal root;
    if (!p.parse_value(root) || root.type != JVal::J_OBJ)
        return false;
    const JVal *v = root.get(key);
    if (!v || v->type != JVal::J_NUM)
        return false;
    out = (int)v->num;
    return true;
}

bool eden_json_get_raw_value(const std::string &json, const std::string &key, std::string &out) {
    std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos)
        return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos)
        return false;
    pos++;
    while (pos < json.size() && std::isspace((unsigned char)json[pos]))
        pos++;
    if (pos >= json.size())
        return false;
    if (json[pos] == '{' || json[pos] == '[') {
        char open = json[pos];
        char close = (open == '{') ? '}' : ']';
        int depth = 0;
        bool in_str = false;
        size_t start = pos;
        for (; pos < json.size(); pos++) {
            char c = json[pos];
            if (in_str) {
                if (c == '\\') {
                    pos++;
                    continue;
                }
                if (c == '"')
                    in_str = false;
            } else {
                if (c == '"')
                    in_str = true;
                else if (c == open)
                    depth++;
                else if (c == close) {
                    depth--;
                    if (depth == 0) {
                        out = json.substr(start, pos - start + 1);
                        return true;
                    }
                }
            }
        }
        return false;
    }
    return false;
}
