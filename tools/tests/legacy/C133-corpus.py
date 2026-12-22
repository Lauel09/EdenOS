# SPDX-License-Identifier: MPL-2.0
# generate C133-plists.h, the XML-plist corpus of the C133 differential probe
# (xpc_create_from_plist, the XML half; C125 covered bplist00)

cases = []

def add(name, text):
    cases.append((name, text.encode("utf-8") if isinstance(text, str) else text))

def plist(body):
    return '<plist version="1.0">' + body + '</plist>'

def d(body):
    return plist("<dict>" + body + "</dict>")

def a(body):
    return plist("<array>" + body + "</array>")

# --- wrapper / framing
add("dict_empty", plist("<dict/>"))
add("array_empty", plist("<array/>"))
add("plist_selfclose", "<plist/>")
add("no_plist_wrapper", "<dict/>")
add("plist_with_xmldecl", '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
    '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
    + plist("<string>x</string>"))
add("trailing_ws", plist("<string>x</string>") + " \n\t ")
add("trailing_garbage", plist("<string>x</string>") + "<junk/>")
add("leading_ws", " \n " + plist("<string>x</string>"))
add("utf8_bom", b"\xef\xbb\xbf" + plist("<string>x</string>").encode())
add("empty_input", b"")
add("comment_before_plist", "<!-- c -->" + plist("<true/>"))
add("comment_in_dict", d("<!-- c --><key>k</key><true/>"))
add("plist_ws", "<plist> </plist>")
add("trailing_comment", plist("<true/>") + "<!--c-->")
add("trailing_comment_ws", plist("<true/>") + " <!--c--> ")

# --- strings
add("string_empty", plist("<string></string>"))
add("string_selfclose", plist("<string/>"))
add("string_text", plist("<string>hello</string>"))
add("string_ws", plist("<string>  hi  </string>"))
add("string_newline", plist("<string>a\nb</string>"))
add("string_entities", plist("<string>&amp;&lt;&gt;&quot;&apos;</string>"))
add("string_num_dec", plist("<string>&#65;&#233;&#9731;</string>"))
add("string_num_hex", plist("<string>&#x41;&#xe9;&#x2603;</string>"))
add("string_emoji_pair", plist("<string>&#xD83D;&#xDE00;</string>"))
add("string_emoji_literal", plist("<string>a\U0001F600b</string>"))
add("string_bad_entity", plist("<string>&foo;</string>"))
add("string_bare_amp", plist("<string>a & b</string>"))
add("string_cdata", plist("<string><![CDATA[a<b&c]]></string>"))
add("string_cdata_mixed", plist("<string>a<![CDATA[b<c]]>d</string>"))
add("string_nested_tag", plist("<string><b>x</b></string>"))
add("string_nul_ref", plist("<string>a&#0;b</string>"))
add("string_invalid_utf8", b'<plist><string>a\xffb</string></plist>')
add("string_long", plist("<string>" + "x" * 4096 + "</string>"))
add("string_amp_end", plist("<string>a&</string>"))
add("string_numref_no_semicolon", plist("<string>&#65</string>"))
add("string_surrogate_dec", plist("<string>&#55357;</string>"))
add("string_hex_letters", plist("<string>&#xABCDEF;</string>"))
add("string_hex_invalid", plist("<string>&#x1G;</string>"))
add("key_entities", d("<key>a&amp;b</key><integer>1</integer>"))

# --- integers
for name, body in [
    ("int_zero", "0"), ("int_pos", "42"), ("int_neg", "-42"),
    ("int_plus", "+42"), ("int_hex", "0x1f"), ("int_leading_zero", "007"),
    ("int_ws", " 42 "), ("int_empty", ""), ("int_bad", "4x"),
    ("int_max", "9223372036854775807"),
    ("int_over", "9223372036854775808"),
    ("int_huge", "99999999999999999999999999"),
    ("int_neg_min", "-9223372036854775808"),
    ("int_neg_over", "-9223372036854775809"),
]:
    add(name, plist("<integer>" + body + "</integer>"))

# --- reals
for name, body in [
    ("real_plain", "3.5"), ("real_neg", "-0.25"), ("real_exp", "1e3"),
    ("real_huge", "1e999"), ("real_ws", " 1.5 "), ("real_empty", ""),
    ("real_bad", "x"), ("real_dot5", ".5"),
]:
    add(name, plist("<real>" + body + "</real>"))

# --- booleans
add("true_selfclose", plist("<true/>"))
add("true_body", plist("<true></true>"))
add("true_with_text", plist("<true>x</true>"))
add("false_selfclose", plist("<false/>"))
add("false_body", plist("<false></false>"))
add("integer_selfclose", plist("<integer/>"))
add("real_selfclose", plist("<real/>"))
add("date_selfclose", plist("<date/>"))

# --- data
add("data_selfclose", plist("<data/>"))
add("data_empty", plist("<data></data>"))
add("data_hello", plist("<data>aGVsbG8=</data>"))
add("data_ws", plist("<data>aGVs\n bG8=</data>"))
add("data_bad", plist("<data>!!!!</data>"))
add("data_nopad", plist("<data>aGVsbG8</data>"))
add("data_incomplete", plist("<data>YQ</data>"))
add("data_one", plist("<data>YQ==</data>"))
add("data_two", plist("<data>YWI=</data>"))
add("data_three", plist("<data>YWJj</data>"))
add("data_four", plist("<data>YWJjZA==</data>"))
add("data_spaced", plist("<data>Y W J j</data>"))

# --- dates
for name, body in [
    ("date_ok", "2020-01-02T03:04:05Z"),
    ("date_frac", "2020-01-02T03:04:05.5Z"),
    ("date_no_z", "2020-01-02T03:04:05"),
    ("date_short", "2020-1-2T3:4:5Z"),
    ("date_bad_month", "2020-13-02T03:04:05Z"),
    ("date_leap", "2020-02-29T00:00:00Z"),
    ("date_offset", "2020-01-02T03:04:05+01:00"),
    ("date_epoch", "1970-01-01T00:00:00Z"),
    ("date_pre1970", "1969-12-31T23:59:59Z"),
    ("date_int64min_edge", "1677-09-21T00:12:43Z"),
    ("date_int64min_ok", "1677-09-21T00:12:44Z"),
    ("date_year_9999", "9999-12-31T23:59:59Z"),
    ("date_5digit_year", "10000-01-01T00:00:00Z"),
    ("date_day0", "2020-01-00T00:00:00Z"),
    ("date_month0", "2020-00-01T00:00:00Z"),
    ("date_sec60", "2020-01-02T03:04:60Z"),
    ("date_sec61", "2020-01-02T03:04:61Z"),
    ("date_hour24", "2020-01-02T24:00:00Z"),
]:
    add(name, plist("<date>" + body + "</date>"))

# --- containers
add("array_mixed", a("<string>a</string><integer>1</integer><true/>"
    "<dict><key>k</key><data>YQ==</data></dict>"))
add("array_text_between", a("x<string>a</string>"))
add("dict_dup_key", d("<key>k</key><integer>1</integer>"
    "<key>k</key><integer>2</integer>"))
add("dict_nonstring_key", d("<integer>1</integer><string>v</string>"))
add("dict_key_no_value", d("<key>k</key>"))
add("dict_selfclose_key", d("<key/><integer>1</integer>"))
add("dict_value_first", d("<string>v</string><key>k</key>"))
add("deep_nest", plist("<array>" * 70 + "</array>" * 70))
add("top_string", plist("<string>top</string>"))
add("top_integer", plist("<integer>7</integer>"))
add("top_data", plist("<data>YWI=</data>"))

# --- encodings
xml = plist("<dict><key>k</key><string>v\u00e9</string></dict>")
add("utf16le_bom", b"\xff\xfe" + xml.encode("utf-16-le"))
add("utf16be_bom", b"\xfe\xff" + xml.encode("utf-16-be"))
add("utf16le_emoji", b"\xff\xfe" + plist("<string>a\U0001F600b</string>").encode("utf-16-le"))


def emit():
    print("/* generated by C133-corpus.py: do not edit */")
    print("#include <stdint.h>")
    print("struct xp_case { const char *name; const uint8_t *bytes; unsigned long len; };")
    names = []
    for name, data in cases:
        ident = "xp_" + name
        names.append((name, ident, len(data)))
        print("static const uint8_t %s[] = {" % ident)
        for i in range(0, len(data), 12):
            print("    " + " ".join("0x%02x," % b for b in data[i:i+12]))
        print("};")
    print("static const struct xp_case xp_cases[] = {")
    for name, ident, n in names:
        print('    {"%s", %s, %d},' % (name, ident, n))
    print("};")
    print("#define XP_CASE_COUNT %d" % len(names))

emit()
