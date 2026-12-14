// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

static std::string gInputDir = ".";

struct Options {
    std::string defPath;
    std::string headerPath;
    std::string implPath;
    std::string frameworkName;
};

struct ArgInfo {
    std::string type;       // full sanitized type, e.g. "OSObject *"
    std::string name;
    std::string base;       // bare base name, e.g. "OSObject"
    bool isConst{false};
    bool isPtr{false};
    bool isPtrPtr{false};
    bool isArray{false};
    bool isBlock{false};
    bool isObject{false};
    bool isTarget{false};
    std::string typeAttr;
    std::string arraySize;

    bool in() const { return !out(); }
    bool out() const { return isPtr && !isConst && !isObject && !isBlock && !isArray; }
};

struct MethodInfo {
    std::string returnType;
    std::string name;
    std::string args;       // sanitized argument text
    std::string attrs;
    std::vector<ArgInfo> argList;
    bool isStatic{false};
    bool isVirtual{false};
    bool isOverride{false};
    bool isLocal{false};
    bool isLocalOnly{false};
    bool isReply{false};
    bool isInvokeReply{false};
    bool isKernel{false};
    bool isTarget{false};
    bool isPure{false};
    std::string typeAttr;

    bool rpc() const { return !isLocalOnly && !isOverride; }
    bool oneway() const;
};

struct ClassInfo {
    std::string name;
    std::string superName;
    std::string text;
    size_t classStart{0};
    size_t classEnd{0};
};

struct TypedefInfo {
    std::string base;
    std::string arraySize;
};

static void
usage(const char *prog)
{
    std::cerr
        << "usage: " << prog << " --def <input.iig> --header <output.h> [--impl <output.cpp|/dev/null>] [-- ...cflags]\n"
        << "       " << prog << " <input.iig> -o <output.h>\n";
}

static bool
readFile(const std::string &path, std::string &out)
{
    std::ifstream f(path);
    if (!f) {
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static bool
writeFile(const std::string &path, const std::string &content)
{
    std::ofstream f(path);
    if (!f) {
        return false;
    }
    f << content;
    return true;
}

static std::string
trim(const std::string &s)
{
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) {
        b++;
    }
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) {
        e--;
    }
    return s.substr(b, e - b);
}

static std::string
stripComments(const std::string &input)
{
    std::string s = std::regex_replace(input, std::regex(R"(/\*[\s\S]*?\*/)"), " ");
    s = std::regex_replace(s, std::regex(R"(//[^\n]*)"), "");
    return s;
}

static std::string
rewriteIncludes(const std::string &input)
{
    std::stringstream in(input);
    std::ostringstream out;
    std::string line;
    std::regex incl(R"(^\s*#\s*include\s*<([^>]+)\.iig>\s*$)");
    std::smatch m;
    while (std::getline(in, line)) {
        if (std::regex_match(line, m, incl)) {
            out << "#include <" << m[1].str() << ".h>  /* .iig include */\n";
        } else {
            out << line << "\n";
        }
    }
    return out.str();
}

static std::string
extractImplIncludes(const std::string &input)
{
    std::ostringstream out;
    std::regex block(R"(@iig\s+implementation([\s\S]*?)@iig\s+end)");
    std::smatch m;
    std::string rest = input;
    while (std::regex_search(rest, m, block)) {
        out << m[1].str();
        rest = m.suffix().str();
    }
    return out.str();
}

static std::string
removeImplIncludes(const std::string &input)
{
    std::regex block(R"([ \t]*/\*(?:(?!\*/)[\s\S])*?@iig\s+implementation[\s\S]*?@iig\s+end\s*\*/[ \t]*\n?)");
    std::string s = std::regex_replace(input, block, "");
    std::regex bare(R"(@iig\s+implementation[\s\S]*?@iig\s+end[ \t]*\n?)");
    return std::regex_replace(s, bare, "");
}

static std::string
removeExtendsClasses(const std::string &input)
{
    std::string out = input;
    size_t p = 0;
    while (true) {
        size_t start = out.find("class EXTENDS", p);
        if (start == std::string::npos) {
            break;
        }
        size_t brace = out.find('{', start);
        if (brace == std::string::npos) {
            break;
        }
        int depth = 1;
        size_t i = brace + 1;
        for (; i < out.size() && depth > 0; i++) {
            if (out[i] == '{') {
                depth++;
            } else if (out[i] == '}') {
                depth--;
            }
        }
        if (depth != 0) {
            break;
        }
        size_t semi = out.find(';', i);
        if (semi == std::string::npos) {
            break;
        }
        out.replace(start, (semi + 1) - start, "/* EXTENDS class omitted by iig */\n");
        p = start;
    }
    return out;
}

static std::string
sanitizeDocumentationText(const std::string &input)
{
    std::string out = input;
    out = std::regex_replace(out, std::regex(R"(\bLOCALONLY\b)"), "");
    out = std::regex_replace(out, std::regex(R"(\bLOCAL\b)"), "");
    out = std::regex_replace(out, std::regex(R"(\bNATIVE\b)"), "");
    out = std::regex_replace(out, std::regex(R"(\b(LOCALONLY|LOCALHOST|INVOKEREPLY|PORTMAKESEND|PORTCOPYSEND)\b)"), "");
    out = std::regex_replace(out, std::regex(R"(class\s+(?:\bKERNEL\b\s*)+)"), "class ");
    out = std::regex_replace(out, std::regex(R"(\n\s*#\s*undef\s+KERNEL\s*\n)"), "\n");
    return out;
}

static std::string
sanitizeTypeText(std::string s)
{
    s = std::regex_replace(s, std::regex(R"(\bLOCALONLY\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\bLOCAL\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\bKERNEL\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\bTARGET\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\bNATIVE\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\bREMOTE\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\bREPLY\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\bINVOKEREPLY\b)"), "");
    s = std::regex_replace(s, std::regex(R"(=\s*0\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\boverride\b)"), "");
    s = std::regex_replace(s, std::regex(R"(\s+)"), " ");
    return trim(s);
}

static uint64_t
fnv1a64(const std::string &s)
{
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

static std::vector<std::string>
splitArgs(const std::string &args)
{
    std::vector<std::string> out;
    std::string cur;
    int angle = 0;
    int paren = 0;
    int bracket = 0;
    for (char c : args) {
        if (c == '<') {
            angle++;
        } else if (c == '>') {
            if (angle > 0) {
                angle--;
            }
        } else if (c == '(') {
            paren++;
        } else if (c == ')') {
            if (paren > 0) {
                paren--;
            }
        } else if (c == '[') {
            bracket++;
        } else if (c == ']') {
            if (bracket > 0) {
                bracket--;
            }
        }

        if (c == ',' && angle == 0 && paren == 0 && bracket == 0) {
            std::string t = trim(cur);
            if (!t.empty()) {
                out.push_back(t);
            }
            cur.clear();
            continue;
        }
        cur.push_back(c);
    }
    std::string t = trim(cur);
    if (!t.empty() && t != "void") {
        out.push_back(t);
    }
    return out;
}

// ---------------------------------------------------------------- model

static const std::set<std::string> &
objectClassNames()
{
    static const std::set<std::string> names = {
        "OSObject", "OSMetaClassBase", "OSContainer", "OSCollection", "OSData",
        "OSString", "OSNumber", "OSBoolean", "OSDictionary", "OSArray", "OSSet",
        "OSOrderedSet", "OSIterator", "OSObjectPtr", "OSDataPtr", "OSStringPtr",
        "IODispatchQueue", "IOService", "IOUserClient", "OSAction",
        "IOMemoryDescriptor", "IOMemoryMap", "IOBufferMemoryDescriptor",
        "IODMACommand", "IOUserServer", "IOInterruptDispatchSource",
        "IODataQueueDispatchSource", "IOServiceNotificationDispatchSource",
        "IODispatchSource", "IOCommand", "IOCommandPool", "IOBufferMemoryDescriptor",
    };
    return names;
}

static std::string
includeClosureText(const std::string &input, const std::string &dir, int depth = 0)
{
    if (depth > 4) {
        return input;
    }
    std::string text = input;
    std::regex inc(R"(#\s*include\s*<([^>]+)>)");
    for (std::sregex_iterator it(input.begin(), input.end(), inc), end; it != end; ++it) {
        std::string inc_name = (*it)[1].str();
        std::string base = inc_name;
        size_t slash = base.rfind('/');
        if (slash != std::string::npos) {
            base = base.substr(slash + 1);
        }
        if (base.size() < 5 || base.substr(base.size() - 4) != ".iig") {
            continue;
        }
        std::string path = dir + "/" + base;
        std::string sub;
        if (!readFile(path, sub)) {
            continue;
        }
        text += "\n" + includeClosureText(sub, dir, depth + 1);
    }
    return text;
}

static std::map<std::string, TypedefInfo>
collectTypedefs(const std::string &input)
{
    std::map<std::string, TypedefInfo> out;
    std::string text = stripComments(input);
    std::regex td(R"(typedef\s+([A-Za-z_][A-Za-z0-9_ \t\*]*?)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(\[[^\]]*\])?\s*;)");
    std::smatch m;
    std::string rest = text;
    while (std::regex_search(rest, m, td)) {
        TypedefInfo t;
        t.base = trim(m[1].str());
        t.arraySize = m[3].matched ? trim(m[3].str()).substr(1, trim(m[3].str()).size() - 2) : "";
        out[m[2].str()] = t;
        rest = m.suffix().str();
    }
    return out;
}

static std::map<std::string, std::string>
collectConstants(const std::string &input)
{
    std::map<std::string, std::string> out;
    std::regex def(R"(#\s*define\s+([A-Za-z_]\w*)\s+\(?\s*([0-9]+)\s*\)?)");
    for (std::sregex_iterator it(input.begin(), input.end(), def), end; it != end; ++it) {
        out[(*it)[1].str()] = (*it)[2].str();
    }
    std::regex en(R"(([A-Za-z_]\w*)\s*=\s*([0-9]+))");
    for (std::sregex_iterator it(input.begin(), input.end(), en), end; it != end; ++it) {
        out[(*it)[1].str()] = (*it)[2].str();
    }
    return out;
}

static std::string
resolveConstant(const std::map<std::string, std::string> &consts, const std::string &s)
{
    auto it = consts.find(trim(s));
    return it == consts.end() ? trim(s) : it->second;
}

static ArgInfo
parseArg(const std::string &raw)
{
    ArgInfo a;
    std::string s = trim(raw);
    a.isTarget = std::regex_search(s, std::regex(R"(\bTARGET\b)"));
    std::smatch tm;
    if (std::regex_search(s, tm, std::regex(R"(TYPE\(([^)]*)\))"))) {
        a.typeAttr = tm[1].str();
    }
    s = std::regex_replace(s, std::regex(R"(TYPE\([^)]*\))"), " ");
    s = std::regex_replace(s, std::regex(R"(\b(TARGET|LOCALONLY|LOCALHOST|LOCAL|KERNEL|NATIVE|REMOTE|REPLY|INVOKEREPLY|PORTMAKESEND|PORTCOPYSEND|QUEUENAME\([^)]*\))\b)"), " ");
    s = trim(std::regex_replace(s, std::regex(R"(\s+)"), " "));
    a.type = sanitizeTypeText(s);

    std::string size;
    size_t rb = s.rfind(']');
    if (rb != std::string::npos && rb + 1 == s.size()) {
        size_t lb = s.rfind('[', rb);
        if (lb != std::string::npos) {
            size = trim(s.substr(lb + 1, rb - lb - 1));
            s = trim(s.substr(0, lb));
            a.isArray = true;
            a.arraySize = size;
        }
    }

    size_t end = s.size();
    while (end > 0 && (std::isspace(static_cast<unsigned char>(s[end - 1])) || s[end - 1] == '*' || s[end - 1] == '&')) {
        end--;
    }
    size_t begin = end;
    while (begin > 0 && (std::isalnum(static_cast<unsigned char>(s[begin - 1])) || s[begin - 1] == '_')) {
        begin--;
    }
    if (begin == end) {
        a.name.clear();
        a.base.clear();
        return a;
    }
    a.name = s.substr(begin, end - begin);
    std::string t = trim(s.substr(0, begin));
    t += std::string(" ") + s.substr(end);

    std::string bare = t;
    bare = std::regex_replace(bare, std::regex(R"(\bconst\b)"), "");
    bare = std::regex_replace(bare, std::regex(R"(\bvolatile\b)"), "");
    bare = std::regex_replace(bare, std::regex(R"([\*&])"), " ");
    std::stringstream bs(bare);
    std::string tok;
    while (bs >> tok) {
        a.base = tok;
    }
    a.isConst = t.find("const") != std::string::npos;
    a.isPtrPtr = t.find("**") != std::string::npos;
    a.isPtr = a.isPtrPtr || t.find('*') != std::string::npos;
    a.type = sanitizeTypeText(t);
    if (!a.name.empty() || a.isArray) {
        a.isObject = objectClassNames().count(a.base) != 0 && a.isPtr && !a.isBlock;
    }
    std::string low = a.base;
    std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return std::tolower(c); });
    if (low.size() > 5 && low.substr(low.size() - 5) == "block") {
        a.isBlock = true;
        a.isObject = false;
    }
    if (low.size() > 7 && low.substr(low.size() - 7) == "handler") {
        a.isBlock = true;
        a.isObject = false;
    }
    if (low.size() > 8 && low.substr(low.size() - 8) == "function") {
        a.isBlock = true;
        a.isObject = false;
    }
    return a;
}

static std::vector<MethodInfo>
parseMethods(const std::string &classText, const std::string &className)
{
    std::vector<MethodInfo> methods;
    std::string body = classText;
    body = std::regex_replace(body, std::regex(R"(/\*[\s\S]*?\*/)"), "");
    body = std::regex_replace(body, std::regex(R"(//.*?$)", std::regex_constants::multiline), "");
    body = std::regex_replace(body, std::regex(R"(#pragma[^\n]*\n)"), "\n");

    std::stringstream ss(body);
    std::string line;
    std::string stmt;
    int depth = 0;
    std::vector<std::string> decls;
    while (std::getline(ss, line)) {
        std::string t = trim(line);
        if (t.empty() || t[0] == '#') {
            continue;
        }
        for (char c : line) {
            if (c == '{') {
                depth++;
            } else if (c == '}') {
                depth--;
            }
        }
        if (depth < 1) {
            continue;
        }
        if (t == "{" || t == "}") {
            continue;
        }
        if (t == "public:" || t == "private:" || t == "protected:") {
            stmt.clear();
            continue;
        }
        stmt += " " + t;
        if (t.find(';') != std::string::npos) {
            decls.push_back(stmt);
            stmt.clear();
        }
    }

    for (const std::string &raw : decls) {
        std::string d = trim(raw);
        d = d.substr(0, d.find(';'));
        if (d.empty() || d.find('(') == std::string::npos) {
            continue;
        }
        if (d.rfind("typedef", 0) == 0 || d.rfind("struct", 0) == 0 ||
            d.rfind("union", 0) == 0 || d.rfind("enum", 0) == 0 ||
            d.rfind("using", 0) == 0 || d.rfind("friend", 0) == 0) {
            continue;
        }

        size_t lp = d.find('(');
        int pdepth = 0;
        size_t rp = std::string::npos;
        for (size_t i = lp; i < d.size(); i++) {
            if (d[i] == '(') {
                pdepth++;
            } else if (d[i] == ')') {
                pdepth--;
                if (pdepth == 0) {
                    rp = i;
                    break;
                }
            }
        }
        if (rp == std::string::npos) {
            continue;
        }
        std::string left = trim(d.substr(0, lp));
        std::string args = trim(d.substr(lp + 1, rp - lp - 1));
        std::string attrs = trim(d.substr(rp + 1));

        std::smatch m;
        std::regex nameRx(R"(([~A-Za-z_][A-Za-z0-9_]*)\s*$)");
        if (!std::regex_search(left, m, nameRx)) {
            continue;
        }
        std::string name = m[1].str();
        if (name == className || name == ("~" + className)) {
            continue;
        }
        left = trim(left.substr(0, m.position(1)));

        MethodInfo mi;
        mi.name = name;
        mi.args = args;
        mi.attrs = attrs;
        mi.isStatic = left.find("static") != std::string::npos;
        mi.isVirtual = left.find("virtual") != std::string::npos;
        mi.isOverride = attrs.find("override") != std::string::npos;
        mi.isLocalOnly = attrs.find("LOCALONLY") != std::string::npos;
        mi.isLocal = !mi.isLocalOnly && std::regex_search(attrs, std::regex(R"(\bLOCAL\b)"));
        mi.isReply = std::regex_search(attrs, std::regex(R"(\bREPLY\b)"));
        mi.isInvokeReply = std::regex_search(attrs, std::regex(R"(\bINVOKEREPLY\b)"));
        mi.isKernel = std::regex_search(attrs, std::regex(R"(\bKERNEL\b)"));
        mi.isTarget = std::regex_search(attrs, std::regex(R"(\bTARGET\b)"));
        mi.isPure = std::regex_search(attrs, std::regex(R"(=\s*0\b)"));
        std::smatch tm;
        if (std::regex_search(attrs, tm, std::regex(R"(TYPE\(([^)]*)\))"))) {
            mi.typeAttr = tm[1].str();
        }
        std::string ret = left;
        ret = std::regex_replace(ret, std::regex(R"(\bstatic\b)"), "");
        ret = std::regex_replace(ret, std::regex(R"(\bvirtual\b)"), "");
        ret = std::regex_replace(ret, std::regex(R"(\binline\b)"), "");
        ret = std::regex_replace(ret, std::regex(R"(\bexplicit\b)"), "");
        mi.returnType = sanitizeTypeText(ret);
        if (mi.returnType.empty()) {
            continue;
        }
        for (const std::string &a : splitArgs(args)) {
            mi.argList.push_back(parseArg(a));
        }
        methods.push_back(mi);
    }
    return methods;
}

static bool
MethodInfo_oneway_impl(const MethodInfo &m)
{
    bool hasOut = false;
    for (const ArgInfo &a : m.argList) {
        if (a.out() || (a.isObject && a.isPtrPtr)) {
            hasOut = true;
        }
    }
    if (hasOut) {
        return false;
    }
    if (m.returnType == "void") {
        return true;
    }
    return m.isReply;
}

bool MethodInfo::oneway() const
{
    return MethodInfo_oneway_impl(*this);
}

static bool
findMainClass(const std::string &input,
              ClassInfo &ci)
{
    std::regex cls(R"(class\s+(?:(?:KERNEL|NATIVE|LOCAL|LOCALONLY|REMOTE|LOCALHOST|INVOKEREPLY|REPLY|TARGET|PORTMAKESEND|PORTCOPYSEND)\s+)*([A-Za-z_][A-Za-z0-9_]*)\s*:\s*public\s+([A-Za-z_][A-Za-z0-9_]*))");
    std::smatch m;
    std::string work = input;
    size_t searchOffset = 0;

    while (std::regex_search(work, m, cls)) {
        size_t abs = searchOffset + static_cast<size_t>(m.position(0));
        if (input.compare(abs, 13, "class EXTENDS") == 0) {
            searchOffset = abs + 13;
            work = input.substr(searchOffset);
            continue;
        }
        ci.name = m[1].str();
        ci.superName = m[2].str();
        ci.classStart = abs;
        size_t brace = input.find('{', ci.classStart);
        if (brace == std::string::npos) {
            return false;
        }
        int depth = 1;
        size_t i = brace + 1;
        for (; i < input.size() && depth > 0; i++) {
            if (input[i] == '{') {
                depth++;
            } else if (input[i] == '}') {
                depth--;
            }
        }
        if (depth != 0) {
            return false;
        }
        size_t semi = input.find(';', i);
        if (semi == std::string::npos) {
            return false;
        }
        ci.classEnd = semi + 1;
        ci.text = input.substr(ci.classStart, ci.classEnd - ci.classStart);
        return true;
    }

    return false;
}

// ---------------------------------------------------------------- generation

static std::map<std::string, ClassInfo>
collectClasses(const std::string &input)
{
    std::map<std::string, ClassInfo> out;
    std::regex cls(R"(class\s+(?:(?:KERNEL|NATIVE|LOCAL|LOCALONLY|REMOTE|LOCALHOST|INVOKEREPLY|REPLY|TARGET|PORTMAKESEND|PORTCOPYSEND)\s+)*([A-Za-z_][A-Za-z0-9_]*)\s*:\s*public\s+([A-Za-z_][A-Za-z0-9_]*))");
    std::string work = input;
    size_t searchOffset = 0;
    std::smatch m;
    while (std::regex_search(work, m, cls)) {
        size_t abs = searchOffset + static_cast<size_t>(m.position(0));
        searchOffset = searchOffset + static_cast<size_t>(m.position(1)) + m[1].str().size();
        work = input.substr(searchOffset);
        if (input.compare(abs, 13, "class EXTENDS") == 0) {
            continue;
        }
        ClassInfo ci;
        ci.name = m[1].str();
        ci.superName = m[2].str();
        ci.classStart = abs;
        size_t brace = input.find('{', ci.classStart);
        if (brace == std::string::npos) {
            continue;
        }
        int depth = 1;
        size_t i = brace + 1;
        for (; i < input.size() && depth > 0; i++) {
            if (input[i] == '{') {
                depth++;
            } else if (input[i] == '}') {
                depth--;
            }
        }
        if (depth != 0) {
            continue;
        }
        size_t semi = input.find(';', i);
        if (semi == std::string::npos) {
            continue;
        }
        ci.classEnd = semi + 1;
        ci.text = input.substr(ci.classStart, ci.classEnd - ci.classStart);
        out[ci.name] = ci;
    }
    return out;
}

struct BaseMethod {
    bool found{false};
    std::string className;
    MethodInfo method;
};

static std::vector<std::pair<std::string, std::string>>
extendClasses(const std::string &input, const std::string &mainName)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::regex ext(R"(class\s+EXTENDS\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)\s*([A-Za-z_][A-Za-z0-9_]*))");
    std::string work = input;
    size_t offset = 0;
    std::smatch m;
    while (std::regex_search(work, m, ext)) {
        size_t abs = offset + static_cast<size_t>(m.position(0));
        offset = offset + static_cast<size_t>(m.position(0)) + static_cast<size_t>(m.length(0));
        work = input.substr(offset);
        if (m[1].str() != mainName) {
            continue;
        }
        size_t brace = input.find('{', abs);
        if (brace == std::string::npos) {
            break;
        }
        int depth = 1;
        size_t i = brace + 1;
        for (; i < input.size() && depth > 0; i++) {
            if (input[i] == '{') {
                depth++;
            } else if (input[i] == '}') {
                depth--;
            }
        }
        if (depth != 0) {
            break;
        }
        size_t semi = input.find(';', i);
        if (semi == std::string::npos) {
            break;
        }
        out.emplace_back(m[2].str(), input.substr(abs, semi + 1 - abs));
    }
    return out;
}

static std::vector<MethodInfo>
allMethods(const std::string &input, const ClassInfo &ci)
{
    std::vector<MethodInfo> methods = parseMethods(ci.text, ci.name);
    for (const auto &ext : extendClasses(input, ci.name)) {
        std::vector<MethodInfo> em = parseMethods(ext.second, ext.first);
        methods.insert(methods.end(), em.begin(), em.end());
    }
    return methods;
}

static BaseMethod
findBaseMethod(const std::map<std::string, ClassInfo> &classes, const std::string &superName, const MethodInfo &m)
{
    BaseMethod result;
    std::string cur = superName;
    for (int depth = 0; depth < 8 && !cur.empty(); depth++) {
        auto it = classes.find(cur);
        if (it == classes.end()) {
            break;
        }
        std::vector<MethodInfo> methods = parseMethods(it->second.text, cur);
        for (const MethodInfo &bm : methods) {
            if (bm.name == m.name && !bm.isOverride) {
                result.found = true;
                result.className = cur;
                result.method = bm;
                return result;
            }
        }
        cur = it->second.superName;
    }
    return result;
}

static std::string
join(const std::vector<std::string> &v, const std::string &sep)
{
    std::string out;
    for (size_t i = 0; i < v.size(); i++) {
        if (i) {
            out += sep;
        }
        out += v[i];
    }
    return out;
}

static std::string
argDecl(const ArgInfo &a)
{
    if (a.name.empty()) {
        return a.type;
    }
    if (a.isArray) {
        return a.type + " " + a.name + "[" + a.arraySize + "]";
    }
    return a.type + " " + a.name;
}

static std::string
argsText(const MethodInfo &m)
{
    std::vector<std::string> v;
    for (const ArgInfo &a : m.argList) {
        v.push_back(argDecl(a));
    }
    return join(v, ", ");
}

static std::string
resolvePointee(const std::string &type,
               const std::map<std::string, TypedefInfo> &typedefs)
{
    static const std::map<std::string, std::string> builtin = {
        {"uint64_t", "unsigned long long"}, {"uint32_t", "unsigned int"},
        {"uint16_t", "unsigned short"}, {"uint8_t", "unsigned char"},
        {"int64_t", "long long"}, {"int32_t", "int"},
        {"int16_t", "short"}, {"int8_t", "char"},
        {"size_t", "unsigned long"}, {"mach_port_t", "unsigned int"},
        {"IOReturn", "int"}, {"IOOptionBits", "unsigned int"},
        {"IOByteCount", "unsigned long long"}, {"IOAddressOffset", "unsigned long long"},
        {"uintptr_t", "unsigned long"}, {"intptr_t", "long"},
        {"boolean_t", "unsigned int"},
    };
    auto b = builtin.find(type);
    if (b != builtin.end()) {
        return b->second;
    }
    auto t = typedefs.find(type);
    if (t != typedefs.end() && t->second.arraySize.empty()) {
        std::string base = t->second.base;
        base = std::regex_replace(base, std::regex(R"(\bconst\b)"), "");
        base = trim(std::regex_replace(base, std::regex(R"([\*&])"), " "));
        auto b2 = builtin.find(base);
        return b2 != builtin.end() ? b2->second : base;
    }
    return type;
}

static bool
isCharType(const ArgInfo &a, const std::map<std::string, TypedefInfo> &typedefs)
{
    if (a.base == "char") {
        return true;
    }
    auto t = typedefs.find(a.base);
    return t != typedefs.end() && trim(t->second.base) == "char";
}

static std::string
resolvedArraySize(const ArgInfo &a, const std::map<std::string, TypedefInfo> &typedefs,
                  const std::map<std::string, std::string> &consts,
                  const std::string &fallback)
{
    std::string size = a.arraySize;
    if (size.empty()) {
        auto t = typedefs.find(a.base);
        if (t != typedefs.end()) {
            size = t->second.arraySize;
        }
    }
    if (size.empty()) {
        return fallback;
    }
    return resolveConstant(consts, size);
}

struct WireArg {
    ArgInfo arg;
    enum Kind { ScalarIn, ObjectIn, ObjectOut, ScalarOut, CharBuf, InlineArray, OutArray } kind{ScalarIn};
    std::string fieldType;
    std::string bufSize;
    std::string elemType;
    int countIndex{-1};
};

static std::vector<WireArg>
classifyArgs(const MethodInfo &m,
             const std::map<std::string, TypedefInfo> &typedefs,
             const std::map<std::string, std::string> &consts)
{
    std::vector<WireArg> out;
    for (size_t i = 0; i < m.argList.size(); i++) {
        const ArgInfo &a = m.argList[i];
        WireArg w;
        w.arg = a;
        auto td = typedefs.find(a.base);
        bool arrayTypedef = !a.isArray && td != typedefs.end() && !td->second.arraySize.empty();
        if (a.isArray || arrayTypedef) {
            int ci = -1;
            bool countOut = false;
            for (size_t j = 0; j < m.argList.size(); j++) {
                if (j != i && m.argList[j].name == a.name + "Count") {
                    ci = static_cast<int>(j);
                    countOut = m.argList[j].isPtr;
                    break;
                }
            }
            if (isCharType(a, typedefs)) {
                w.kind = WireArg::CharBuf;
                w.bufSize = resolvedArraySize(a, typedefs, consts, "256");
            } else if (countOut) {
                w.kind = WireArg::OutArray;
                w.countIndex = ci;
                if (arrayTypedef) {
                    std::string base = std::regex_replace(td->second.base, std::regex(R"(\bconst\b)"), "");
                    w.elemType = resolvePointee(trim(base), typedefs);
                } else {
                    w.elemType = a.type;
                }
                w.bufSize = resolvedArraySize(a, typedefs, consts, "32");
            } else {
                w.kind = WireArg::InlineArray;
                if (arrayTypedef) {
                    std::string base = std::regex_replace(td->second.base, std::regex(R"(\bconst\b)"), "");
                    w.elemType = resolvePointee(trim(base), typedefs);
                } else {
                    w.elemType = a.type;
                }
                w.bufSize = resolvedArraySize(a, typedefs, consts, "32");
                w.countIndex = ci;
            }
        } else if (a.isObject && a.isPtrPtr) {
            w.kind = WireArg::ObjectOut;
            w.fieldType = "OSObjectRef";
        } else if (a.isObject) {
            w.kind = WireArg::ObjectIn;
            w.fieldType = "OSObjectRef";
        } else if (a.isPtr && !a.isConst && a.base != "char") {
            w.kind = WireArg::ScalarOut;
            w.fieldType = resolvePointee(a.base, typedefs);
        } else if (isCharType(a, typedefs)) {
            w.kind = WireArg::CharBuf;
            w.bufSize = resolvedArraySize(a, typedefs, consts, "256");
        } else {
            w.kind = WireArg::ScalarIn;
            w.fieldType = a.type;
        }
        out.push_back(w);
    }
    return out;
}

static std::string
msgFieldDecl(const WireArg &w)
{
    std::ostringstream o;
    switch (w.kind) {
    case WireArg::CharBuf:
        o << "    const char *  " << w.arg.name << ";\n";
        o << "#if !defined(__LP64__)\n    uint32_t __" << w.arg.name << "Pad;\n#endif /* !defined(__LP64__) */\n";
        o << "    char __" << w.arg.name << "[" << w.bufSize << "];\n";
        break;
    case WireArg::InlineArray:
        o << "    const " << w.elemType << " *  " << w.arg.name << ";\n";
        o << "#if !defined(__LP64__)\n    uint32_t __" << w.arg.name << "Pad;\n#endif /* !defined(__LP64__) */\n";
        o << "    " << w.elemType << " __" << w.arg.name << "[" << w.bufSize << "];\n";
        break;
    case WireArg::OutArray:
        o << "    " << w.elemType << " *  " << w.arg.name << ";\n";
        o << "#if !defined(__LP64__)\n    uint32_t __" << w.arg.name << "Pad;\n#endif /* !defined(__LP64__) */\n";
        o << "    " << w.elemType << " __" << w.arg.name << "[" << w.bufSize << "];\n";
        break;
    default:
        o << "    " << w.fieldType << "  " << w.arg.name << ";\n";
        break;
    }
    return o.str();
}

static bool
inMsg(const WireArg &w)
{
    return w.kind == WireArg::ObjectIn || w.kind == WireArg::CharBuf ||
           w.kind == WireArg::ScalarIn || w.kind == WireArg::InlineArray;
}

static bool
inRpl(const WireArg &w)
{
    return w.kind == WireArg::ObjectOut || w.kind == WireArg::ScalarOut ||
           w.kind == WireArg::OutArray;
}

static bool
isOutArrayCount(const std::vector<WireArg> &ws, size_t i)
{
    if (ws[i].kind != WireArg::ScalarOut) {
        return false;
    }
    for (const WireArg &w : ws) {
        if (w.kind == WireArg::OutArray && w.countIndex == static_cast<int>(i)) {
            return true;
        }
    }
    return false;
}

static std::vector<std::string>
contentFields(const std::vector<WireArg> &ws, bool msg)
{
    std::vector<std::string> objects, others;
    if (msg) {
        objects.push_back("    OSObjectRef  __object;\n");
    }
    for (size_t i = 0; i < ws.size(); i++) {
        const WireArg &w = ws[i];
        bool want = msg ? inMsg(w) : inRpl(w);
        if (!want) {
            continue;
        }
        if (!msg && isOutArrayCount(ws, i)) {
            continue;
        }
        if (!msg && w.kind == WireArg::OutArray && w.countIndex >= 0) {
            others.push_back("    " + ws[w.countIndex].fieldType + "  " + ws[w.countIndex].arg.name + ";\n");
        }
        if (w.kind == WireArg::ObjectIn || w.kind == WireArg::ObjectOut) {
            objects.push_back(msgFieldDecl(w));
        } else {
            others.push_back(msgFieldDecl(w));
        }
    }
    objects.insert(objects.end(), others.begin(), others.end());
    return objects;
}

static int
descriptorCount(const std::vector<WireArg> &ws, bool msg)
{
    int n = msg ? 1 : 0;
    for (const WireArg &w : ws) {
        if ((msg && w.kind == WireArg::ObjectIn) || (!msg && w.kind == WireArg::ObjectOut)) {
            n++;
        }
    }
    return n;
}

static std::string
emitStructs(const ClassInfo &ci, const std::vector<MethodInfo> &methods,
            const std::map<std::string, TypedefInfo> &typedefs,
            const std::map<std::string, std::string> &consts)
{
    std::ostringstream o;
    for (const MethodInfo &m : methods) {
        if (!m.rpc()) {
            continue;
        }
        std::vector<WireArg> ws = classifyArgs(m, typedefs, consts);
        std::string p = ci.name + "_" + m.name;

        o << "struct " << p << "_Msg_Content\n{\n    IORPCMessage __hdr;\n";
        for (const std::string &f : contentFields(ws, true)) {
            o << f;
        }
        o << "};\n#pragma pack(4)\nstruct " << p << "_Msg\n{\n    IORPCMessageMach           mach;\n";
        o << "    mach_msg_port_descriptor_t __object__descriptor;\n";
        for (const WireArg &w : ws) {
            if (w.kind == WireArg::ObjectIn) {
                o << "    mach_msg_port_descriptor_t " << w.arg.name << "__descriptor;\n";
            }
        }
        o << "    " << p << "_Msg_Content content;\n};\n#pragma pack()\n";
        o << "#define " << p << "_Msg_ObjRefs (" << descriptorCount(ws, true) << ")\n\n";

        o << "struct " << p << "_Rpl_Content\n{\n    IORPCMessage __hdr;\n";
        for (const std::string &f : contentFields(ws, false)) {
            o << f;
        }
        o << "};\n#pragma pack(4)\nstruct " << p << "_Rpl\n{\n    IORPCMessageMach           mach;\n";
        for (const WireArg &w : ws) {
            if (w.kind == WireArg::ObjectOut) {
                o << "    mach_msg_port_descriptor_t " << w.arg.name << "__descriptor;\n";
            }
        }
        o << "    " << p << "_Rpl_Content content;\n};\n#pragma pack()\n";
        o << "#define " << p << "_Rpl_ObjRefs (" << descriptorCount(ws, false) << ")\n\n";

        o << "\ntypedef union\n{\n    const IORPC rpc;\n    struct\n    {\n";
        o << "        const struct " << p << "_Msg * message;\n";
        o << "        struct " << p << "_Rpl       * reply;\n";
        o << "        uint32_t sendSize;\n        uint32_t replySize;\n    };\n}\n";
        o << p << "_Invocation;\n";
    }
    return o.str();
}

static std::string
invokeArgExpr(const WireArg &w)
{
    const ArgInfo &a = w.arg;
    switch (w.kind) {
    case WireArg::ObjectIn:
        return a.name;
    case WireArg::ObjectOut:
        return "(" + a.base + " **)&rpc.reply->content." + a.name;
    case WireArg::ScalarOut:
        return "(" + a.type + ")&rpc.reply->content." + a.name;
    case WireArg::CharBuf:
        return "&rpc.message->content.__" + a.name + "[0]";
    case WireArg::InlineArray:
        return "&rpc.message->content.__" + a.name + "[0]";
    case WireArg::OutArray:
        return "&rpc.reply->content.__" + a.name + "[0]";
    default:
        return "rpc.message->content." + a.name;
    }
}

static std::string
castCheck(const WireArg &w)
{
    const ArgInfo &a = w.arg;
    std::ostringstream o;
    if (w.kind == WireArg::ObjectIn) {
        o << "    " << a.base << " * " << a.name << ";\n";
    }
    return o.str();
}

static std::string
castBody(const WireArg &w)
{
    const ArgInfo &a = w.arg;
    std::ostringstream o;
    if (w.kind == WireArg::ObjectIn) {
        o << "    " << a.name << " = OSDynamicCast(" << a.base << ", (OSObject *) rpc.message->content." << a.name << ");\n";
        o << "    if (!" << a.name << " && rpc.message->content." << a.name << ") return (kIOReturnBadArgument);\n";
    } else if (w.kind == WireArg::CharBuf) {
        o << "    if (strnlen(&rpc.message->content.__" << a.name << "[0], sizeof(rpc.message->content.__" << a.name
          << ")) >= sizeof(rpc.message->content.__" << a.name << ")) return (kIOReturnBadArgument);\n";
    }
    return o.str();
}

static std::string
flagsExpr(const MethodInfo &m)
{
    bool oneway = m.oneway();
    bool simpleReply = true;
    for (const ArgInfo &a : m.argList) {
        if (a.out() || (a.isObject && a.isPtrPtr)) {
            simpleReply = false;
        }
    }
    std::ostringstream o;
    o << (oneway ? "1" : "0") << "*kIORPCMessageOneway\n                             | "
      << (simpleReply ? "1" : "0") << "*kIORPCMessageSimpleReply\n                             | "
      << "0*kIORPCMessageLocalHost\n                             | " << (m.isReply ? "1" : "0") << "*kIORPCMessageOnqueue";
    return o.str();
}

static std::string
emitSend(const ClassInfo &ci, const MethodInfo &m, const std::vector<WireArg> &ws)
{
    std::ostringstream o;
    std::string p = ci.name + "_" + m.name;
    bool isVoid = m.returnType == "void" && !m.isReply;
    bool oneway = m.oneway();
    std::string retType = m.isReply ? "kern_return_t" : m.returnType;

    std::vector<std::string> params;
    if (m.isReply) {
        params.push_back("IORPC rpc");
    }
    for (const ArgInfo &a : m.argList) {
        params.push_back(argDecl(a));
    }
    if (!m.isStatic) {
        params.push_back("OSDispatchMethod supermethod");
    }

    o << retType << "\n" << ci.name << "::" << m.name << (m.isStatic && m.isLocal ? "_Call" : "") << "(\n        "
      << join(params, ",\n        ") << ")\n";
    o << "{\n    kern_return_t ret;\n";
    if (m.isReply) {
        o << "    struct " << p << "_Msg * msg = (typeof(msg)) rpc.reply;\n\n";
    } else if (oneway) {
        o << "    union\n    {\n        " << p << "_Msg msg;\n    } buf;\n";
        o << "    struct " << p << "_Msg * msg = &buf.msg;\n\n";
    } else {
        o << "    union\n    {\n        " << p << "_Msg msg;\n        struct\n        {\n            "
          << p << "_Rpl rpl;\n            mach_msg_max_trailer_t trailer;\n        } rpl;\n    } buf;\n";
        o << "    struct " << p << "_Msg * msg = &buf.msg;\n";
        o << "    struct " << p << "_Rpl * rpl = &buf.rpl.rpl;\n\n";
    }
    o << "    memset(msg, 0, sizeof(struct " << p << "_Msg));\n";
    o << "    msg->mach.msgh.msgh_id   = kIORPCVersion190615;\n";
    o << "    msg->mach.msgh.msgh_size = sizeof(*msg);\n";
    o << "    msg->content.__hdr.flags = " << flagsExpr(m) << ";\n";
    o << "    msg->content.__hdr.msgid = " << p << "_ID;\n";
    std::string targetName;
    for (const ArgInfo &a : m.argList) {
        if (a.isTarget) {
            targetName = a.name;
        }
    }
    if (m.isReply && !targetName.empty()) {
        o << "    msg->content.__object = (OSObjectRef) " << targetName << ";\n";
    } else if (m.isStatic) {
        o << "    msg->content.__object = (OSObjectRef) OSTypeID(" << ci.name << ");\n";
    } else {
        o << "    msg->content.__object = (OSObjectRef) this;\n";
    }
    o << "    msg->content.__hdr.objectRefs = " << p << "_Msg_ObjRefs;\n";
    o << "    msg->mach.msgh_body.msgh_descriptor_count = " << descriptorCount(ws, true) << ";\n\n";
    o << "    msg->__object__descriptor.type = MACH_MSG_PORT_DESCRIPTOR;\n\n";
    for (const WireArg &w : ws) {
        const ArgInfo &a = w.arg;
        if (!inMsg(w)) {
            continue;
        }
        switch (w.kind) {
        case WireArg::ObjectIn:
            o << "    msg->" << a.name << "__descriptor.type = MACH_MSG_PORT_DESCRIPTOR;\n";
            o << "    msg->content." << a.name << " = (OSObjectRef) " << a.name << ";\n\n";
            break;
        case WireArg::CharBuf:
            o << "    msg->content." << a.name << " = NULL;\n\n";
            o << "    strlcpy(&msg->content.__" << a.name << "[0], " << a.name
              << ", sizeof(msg->content.__" << a.name << "));\n\n";
            break;
        case WireArg::InlineArray:
            o << "    msg->content." << a.name << " = NULL;\n\n";
            if (w.countIndex >= 0) {
                const std::string &cn = m.argList[w.countIndex].name;
                o << "    if (" << cn << " > (sizeof(msg->content.__" << a.name << ") / sizeof(msg->content.__" << a.name
                  << "[0]))) return" << (isVoid ? "" : " (kIOReturnOverrun)") << ";\n";
                o << "    bcopy(" << a.name << ", &msg->content.__" << a.name << "[0], " << cn
                  << " * sizeof(msg->content.__" << a.name << "[0]));\n\n";
                o << "    msg->content." << cn << " = " << cn << ";\n\n";
            } else {
                o << "    bcopy(" << a.name << ", &msg->content.__" << a.name << "[0], sizeof(msg->content.__"
                  << a.name << "));\n\n";
            }
            break;
        default:
            o << "    msg->content." << a.name << " = " << a.name << ";\n\n";
            break;
        }
    }
    if (m.isReply) {
        o << "\n    ret = kIOReturnSuccess;\n\n    return (ret);\n}\n\n";
        return o.str();
    }
    if (oneway) {
        o << "    IORPC rpc = { .message = &buf.msg.mach, .reply = NULL, .sendSize = sizeof(*msg), .replySize = 0 };\n";
    } else {
        o << "    IORPC rpc = { .message = &buf.msg.mach, .reply = &buf.rpl.rpl.mach, .sendSize = sizeof(buf.msg), .replySize = sizeof(buf.rpl) };\n";
    }
    if (!m.isStatic) {
        o << "    if (supermethod) ret = supermethod((OSObject *)this, rpc);\n";
        o << "    else             ret = ((OSObject *)this)->Invoke(rpc);\n\n";
    } else {
        o << "    ret = OSMTypeID(" << ci.name << ")->Invoke(rpc);\n\n";
    }
    if (!oneway) {
        o << "    if (kIOReturnSuccess == ret)\n    do {\n        {\n";
        o << "            if (rpl->mach.msgh.msgh_size                  != sizeof(*rpl)) { ret = kIOReturnIPCError; break; };\n";
        o << "            if (rpl->content.__hdr.msgid                  != " << p << "_ID) { ret = kIOReturnIPCError; break; };\n";
        o << "            if (rpl->mach.msgh_body.msgh_descriptor_count != " << descriptorCount(ws, false) << ") { ret = kIOReturnIPCError; break; };\n";
        o << "            if (" << p << "_Rpl_ObjRefs   != rpl->content.__hdr.objectRefs) { ret = kIOReturnIPCError; break; };\n";
        o << "        }\n    }\n    while (false);\n";
        bool anyOut = false;
        for (const WireArg &w : ws) {
            if (w.kind == WireArg::ObjectOut || w.kind == WireArg::ScalarOut || w.kind == WireArg::OutArray) {
                anyOut = true;
            }
        }
        if (anyOut) {
            o << "    if (kIOReturnSuccess == ret)\n    {\n";
            for (const WireArg &w : ws) {
                const ArgInfo &a = w.arg;
                if (w.kind == WireArg::ObjectOut) {
                    o << "        *" << a.name << " = OSDynamicCast(" << a.base << ", (OSObject *) rpl->content." << a.name << ");\n";
                    o << "        if (rpl->content." << a.name << " && !*" << a.name << ") ret = kIOReturnBadArgument;\n";
                } else if (w.kind == WireArg::ScalarOut) {
                    if (isOutArrayCount(ws, static_cast<size_t>(&w - ws.data()))) {
                        continue;
                    }
                    o << "        *" << a.name << " = rpl->content." << a.name << ";\n";
                }
            }
            for (const WireArg &w : ws) {
                if (w.kind != WireArg::OutArray) {
                    continue;
                }
                const ArgInfo &a = w.arg;
                const std::string &cn = ws[w.countIndex].arg.name;
                o << "        if (*" << cn << " > (sizeof(rpl->content.__" << a.name << ") / sizeof(rpl->content.__" << a.name
                  << "[0]))) *" << cn << " = (sizeof(rpl->content.__" << a.name << ") / sizeof(rpl->content.__" << a.name << "[0]));\n";
                o << "        bcopy(&rpl->content.__" << a.name << "[0], " << a.name << ", *" << cn
                  << " * sizeof(rpl->content.__" << a.name << "[0]));\n";
            }
            o << "    }\n";
        }
    }
    o << "\n\n    ";
    if (!isVoid) {
        o << "return (ret)";
    }
    o << ";\n}\n\n";
    return o.str();
}

static std::string
emitInvoke(const ClassInfo &ci, const MethodInfo &m, const std::vector<WireArg> &ws)
{
    std::ostringstream o;
    std::string p = ci.name + "_" + m.name;
    bool oneway = m.oneway();

    o << "kern_return_t\n" << ci.name << "::" << m.name << "_Invoke(const IORPC _rpc,\n";
    if (!m.isStatic) {
        o << "        OSMetaClassBase * target,\n";
    }
    o << "        " << m.name << "_Handler func)\n{\n";
    o << "    " << p << "_Invocation rpc = { _rpc };\n";
    o << "    kern_return_t ret;\n";
    for (const WireArg &w : ws) {
        o << castCheck(w);
    }
    o << "\n";
    o << "    if (" << p << "_Msg_ObjRefs != rpc.message->content.__hdr.objectRefs) return (kIOReturnIPCError);\n";
    for (const WireArg &w : ws) {
        o << castBody(w);
    }
    bool isVoid = m.returnType == "void";
    for (size_t i = 0; i < ws.size(); i++) {
        if (ws[i].kind == WireArg::InlineArray && ws[i].countIndex >= 0) {
            const ArgInfo &ca = m.argList[ws[i].countIndex];
            o << "    " << ca.type << " " << ca.name << " = rpc.message->content." << ca.name << ";\n";
            o << "    if (" << ca.name << " > " << ws[i].bufSize << ") " << ca.name << " = " << ws[i].bufSize << ";\n";
        }
    }
    o << "\n    " << (isVoid ? "" : "ret = ") << "(*func)(";
    std::vector<std::string> exprs;
    if (!m.isStatic) {
        exprs.push_back("target");
    }
    if (m.isInvokeReply) {
        exprs.push_back("rpc.rpc");
    }
    for (size_t i = 0; i < ws.size(); i++) {
        bool isCount = false;
        for (const WireArg &a : ws) {
            if (a.kind == WireArg::InlineArray && a.countIndex == static_cast<int>(i)) {
                isCount = true;
            }
        }
        exprs.push_back(isCount ? ws[i].arg.name : invokeArgExpr(ws[i]));
    }
    o << join(exprs, ",\n        ") << ");\n\n";
    if (!oneway) {
        if (!isVoid) {
            o << "    if (kIOReturnSuccess != ret) return (ret);\n\n";
        }
        o << "    rpc.reply->content.__hdr.msgid = " << p << "_ID;\n";
        o << "    rpc.reply->content.__hdr.flags = kIORPCMessageOneway;\n";
        o << "    rpc.reply->mach.msgh.msgh_id   = kIORPCVersion190615Reply;\n";
        o << "    rpc.reply->mach.msgh.msgh_size = sizeof(*rpc.reply);\n";
        o << "    rpc.reply->mach.msgh_body.msgh_descriptor_count = " << descriptorCount(ws, false) << ";\n";
        o << "    rpc.reply->content.__hdr.objectRefs = " << p << "_Rpl_ObjRefs;\n";
        for (const WireArg &w : ws) {
            if (w.kind == WireArg::ObjectOut) {
                o << "    rpc.reply->" << w.arg.name << "__descriptor.type = MACH_MSG_PORT_DESCRIPTOR;\n";
            }
        }
    }
    if (isVoid) {
        o << "\n    return (kIOReturnSuccess);\n}\n\n";
    } else {
        o << "\n    return (ret);\n}\n\n";
    }
    return o.str();
}

static std::string
emitDispatch(const ClassInfo &ci, const std::vector<MethodInfo> &methods,
             const std::map<std::string, ClassInfo> &classes)
{
    std::ostringstream o;
    o << "kern_return_t\n" << ci.name << "::Dispatch(const IORPC rpc)\n{\n    return _Dispatch(this, rpc);\n}\n\n";
    o << "kern_return_t\n" << ci.name << "::_Dispatch(" << ci.name << " * self, const IORPC rpc)\n{\n";
    o << "    kern_return_t ret = kIOReturnUnsupported;\n";
    o << "    IORPCMessage * msg = IORPCMessageFromMach(rpc.message, false);\n\n";
    o << "    switch (msg->msgid)\n    {\n";
    for (const MethodInfo &m : methods) {
        if (!m.rpc() || m.isStatic || m.isPure || m.isOverride) {
            continue;
        }
        std::string p = ci.name + "_" + m.name;
        o << "        case " << p << "_ID:\n        {\n";
        o << "            ret = " << ci.name << "::" << m.name
          << "_Invoke(rpc, self, SimpleMemberFunctionCast(" << ci.name << "::" << m.name
          << "_Handler, *self, &" << ci.name << "::" << m.name << "_Impl));\n";
        o << "            break;\n        }\n";
    }
    for (const MethodInfo &m : methods) {
        if (!m.isOverride || m.isStatic) {
            continue;
        }
        BaseMethod bm = findBaseMethod(classes, ci.superName, m);
        if (!bm.found || bm.method.isLocalOnly || bm.method.isStatic) {
            continue;
        }
        o << "        case " << bm.className << "_" << m.name << "_ID:\n        {\n";
        o << "            ret = " << bm.className << "::" << m.name
          << "_Invoke(rpc, self, SimpleMemberFunctionCast(" << bm.className << "::" << m.name
          << "_Handler, *self, &" << ci.name << "::" << m.name << "_Impl));\n";
        o << "            break;\n        }\n";
    }
    o << "\n        default:\n            ret = self->" << ci.superName << "::Dispatch(rpc);\n            break;\n";
    o << "    }\n\n    return (ret);\n}\n\n";

    o << "#if KERNEL\nkern_return_t\n" << ci.name << "::MetaClass::Dispatch(const IORPC rpc)\n";
    o << "#else /* KERNEL */\nkern_return_t\n" << ci.name << "MetaClass::Dispatch(const IORPC rpc)\n#endif /* !KERNEL */\n{\n";
    o << "    kern_return_t ret = kIOReturnUnsupported;\n";
    o << "    IORPCMessage * msg = IORPCMessageFromMach(rpc.message, false);\n\n";
    o << "    switch (msg->msgid)\n    {\n";
    for (const MethodInfo &m : methods) {
        if (!m.rpc() || !m.isStatic || m.isPure) {
            continue;
        }
        std::string p = ci.name + "_" + m.name;
        o << "#if KERNEL\n        case " << p << "_ID:\n            ret = " << ci.name << "::" << m.name
          << "_Invoke(rpc, &" << ci.name << "::" << m.name << "_Impl);\n            break;\n#endif /* !KERNEL */\n";
    }
    o << "\n        default:\n            ret = OSMetaClassBase::Dispatch(rpc);\n            break;\n";
    o << "    }\n\n    return (ret);\n}\n\n";
    return o.str();
}

static std::string
emitUserClassDefs(const ClassInfo &ci)
{
    std::ostringstream o;
    o << "#if !KERNEL\n";
    o << "OSMetaClass * g" << ci.name << "MetaClass;\n";
    o << "static kern_return_t " << ci.name << "_New(OSMetaClass * instance);\n\n";
    o << "const OSClassLoadInformation\n" << ci.name << "_Class = \n{\n";
    o << "    .description       = NULL,\n";
    o << "    .metaPointer       = &g" << ci.name << "MetaClass,\n";
    o << "    .version           = 1,\n";
    o << "    .instanceSize      = sizeof(" << ci.name << "),\n\n";
    o << "    .New               = &" << ci.name << "_New,\n};\n\n";
    o << "extern const void * const\ng" << ci.name << "_Declaration;\n";
    o << "const void * const\ng" << ci.name << "_Declaration\n";
    o << "__attribute__((visibility(\"hidden\"),section(\"__DATA_CONST,__osclassinfo,regular,no_dead_strip\"),no_sanitize(\"address\")))\n";
    o << "    = &" << ci.name << "_Class;\n\n";
    o << "static kern_return_t\n" << ci.name << "_New(OSMetaClass * instance)\n{\n";
    o << "    if (!new(instance) " << ci.name << "MetaClass) return (kIOReturnNoMemory);\n";
    o << "    return (kIOReturnSuccess);\n}\n\n";
    o << "kern_return_t\n" << ci.name << "MetaClass::New(OSObject * instance)\n{\n";
    o << "    if (!new(instance) " << ci.name << ") return (kIOReturnNoMemory);\n";
    o << "    return (kIOReturnSuccess);\n}\n\n";
    o << "#endif /* !KERNEL */\n\n";

    return o.str();
}

static std::string
emitImpl(const ClassInfo &ci, const std::vector<MethodInfo> &methods,
         const std::map<std::string, TypedefInfo> &typedefs,
         const std::map<std::string, std::string> &consts,
         const std::map<std::string, ClassInfo> &classes,
         const std::string &basename,
         const std::string &implIncludes,
         bool native)
{
    std::ostringstream o;
    o << "/* iig(iig-linux) generated from " << basename << " */\n\n";
    o << "#undef\tIIG_IMPLEMENTATION\n#define\tIIG_IMPLEMENTATION \t" << basename << "\n\n";
    o << "#if KERNEL\n#include <libkern/c++/OSString.h>\n#else\n#include <DriverKit/DriverKit.h>\n#endif /* KERNEL */\n";
    o << "#include <DriverKit/IOReturn.h>\n";
    o << "#include <DriverKit/" << ci.name << ".h>\n\n";
    if (!implIncludes.empty()) {
        o << "/* @iig implementation */" << implIncludes << "/* @iig end */\n\n";
    }
    o << "\n#if __has_builtin(__builtin_load_member_function_pointer)\n";
    o << "#define SimpleMemberFunctionCast(cfnty, self, func) (cfnty)__builtin_load_member_function_pointer(self, func)\n";
    o << "#else\n";
    o << "#define SimpleMemberFunctionCast(cfnty, self, func) ({ union { typeof(func) memfun; cfnty cfun; } pair; pair.memfun = func; pair.cfun; })\n";
    o << "#endif\n\n\n";

    o << emitStructs(ci, methods, typedefs, consts) << "\n";

    if (native) {
        o << "#if KERNEL\n";
        o << "OSDefineMetaClassAndStructors(" << ci.name << ", " << ci.superName << ");\n";
        o << "#endif /* KERNEL */\n\n";
    }

    o << emitUserClassDefs(ci);

    o << emitDispatch(ci, methods, classes);

    for (const MethodInfo &m : methods) {
        if (!m.rpc()) {
            continue;
        }
        std::vector<WireArg> ws = classifyArgs(m, typedefs, consts);
        o << emitSend(ci, m, ws);
        o << emitInvoke(ci, m, ws);
    }
    return o.str();
}

struct TypeMethod {
    const MethodInfo *method;
    std::string target;
    std::string actionClass;
};

static std::vector<TypeMethod>
typeMethods(const ClassInfo &ci, const std::vector<MethodInfo> &methods)
{
    std::vector<TypeMethod> out;
    for (const MethodInfo &m : methods) {
        if (m.typeAttr.empty()) {
            continue;
        }
        std::string ta = m.typeAttr;
        size_t pos = ta.rfind("::");
        if (pos == std::string::npos) {
            continue;
        }
        std::string owner = ta.substr(0, pos);
        std::string target = ta.substr(pos + 2);
        size_t sep = owner.rfind("::");
        std::string simple = sep == std::string::npos ? owner : owner.substr(sep + 2);
        if (simple != ci.name) {
            continue;
        }
        out.push_back({ &m, target, "OSAction_" + ci.name + "_" + m.name });
    }
    return out;
}

static std::string
emitTypeActionImpl(const ClassInfo &ci, const TypeMethod &tm,
                   const std::map<std::string, ClassInfo> &classes)
{
    std::ostringstream o;
    ClassInfo sub;
    sub.name = tm.actionClass;
    sub.superName = "OSAction";
    o << "kern_return_t\n" << ci.name << "::CreateAction" << tm.method->name
      << "(size_t referenceSize, OSAction ** action)\n{\n";
    o << "    return " << sub.name << "::Create(this, " << ci.name << "_" << tm.method->name
      << "_ID, " << ci.name << "_" << tm.target
      << "_ID, referenceSize, action);\n}\n\n";
    o << "#if KERNEL\nOSDefineMetaClassAndStructors(" << sub.name << ", OSAction);\n#endif /* KERNEL */\n\n";
    o << emitUserClassDefs(sub);
    o << emitDispatch(sub, {}, classes);
    return o.str();
}

static std::string
emitArgsMacro(const ClassInfo &ci, const MethodInfo &m)
{
    std::ostringstream o;
    o << "#define " << ci.name << "_" << m.name << "_Args \\\n";
    std::vector<std::string> parts;
    if (m.isInvokeReply) {
        parts.push_back("const IORPC rpc");
    }
    for (const ArgInfo &a : m.argList) {
        parts.push_back(argDecl(a));
    }
    for (size_t i = 0; i < parts.size(); i++) {
        o << "        " << parts[i];
        if (i + 1 < parts.size()) {
            o << ", \\\n";
        } else {
            o << "\n";
        }
    }
    return o.str();
}

static bool
isVirtualList(const MethodInfo &m, const std::map<std::string, ClassInfo> &classes, const ClassInfo &ci)
{
    if (m.isOverride) {
        if (m.isLocal) {
            return false;
        }
        BaseMethod bm = findBaseMethod(classes, ci.superName, m);
        return !bm.found || bm.method.isLocalOnly;
    }
    return m.isVirtual && m.isLocalOnly;
}

static std::string
emitClassDecl(const ClassInfo &ci, bool native, bool kernelClass);

static std::string
emitHeaderMacros(const ClassInfo &ci, const std::vector<MethodInfo> &methods,
                 bool native, const std::map<std::string, ClassInfo> &classes)
{
    std::ostringstream o;
    std::vector<std::string> ids, args;
    for (const MethodInfo &m : methods) {
        bool wantArgs = m.rpc();
        if (m.isOverride) {
            BaseMethod bm = findBaseMethod(classes, ci.superName, m);
            wantArgs = bm.found && !bm.method.isLocalOnly;
        }
        if (!wantArgs) {
            continue;
        }
        std::string p = ci.name + "_" + m.name;
        std::ostringstream sig;
        sig << ci.name << "::" << m.name << "(" << m.args << ")";
        std::ostringstream id;
        id << "#define " << p << "_ID            0x" << std::hex << std::nouppercase
            << fnv1a64(sig.str()) << "ULL" << std::dec;
        ids.push_back(id.str());
        MethodInfo am = m;
        if (m.isOverride) {
            BaseMethod bm = findBaseMethod(classes, ci.superName, m);
            if (bm.found) {
                am.isInvokeReply = bm.method.isInvokeReply;
            }
        }
        args.push_back(emitArgsMacro(ci, am));
    }
    o << join(ids, "\n") << "\n\n";
    o << join(args, "\n") << "\n";

    o << "#define " << ci.name << "_Methods \\\n\\\npublic:\\\n\\\n";
    o << "    virtual kern_return_t\\\n    Dispatch(const IORPC rpc) APPLE_KEXT_OVERRIDE;\\\n\\\n";
    o << "    static kern_return_t\\\n    _Dispatch(" << ci.name << " * self, const IORPC rpc);\\\n";
    for (const MethodInfo &m : methods) {
        if (isVirtualList(m, classes, ci) || m.isOverride) {
            continue;
        }
        std::string decl;
        if (m.isStatic) {
            decl = "static " + m.returnType + " " + m.name + "(" + argsText(m) + ")";
        } else if (m.isReply) {
            decl = "kern_return_t " + m.name + "(IORPC rpc" + (m.argList.empty() ? "" : ", ") + argsText(m) + ", OSDispatchMethod supermethod = NULL)";
        } else if (m.rpc() && !m.isLocalOnly) {
            decl = m.returnType + " " + m.name + "(" + argsText(m) + (m.argList.empty() ? "" : ", ") + "OSDispatchMethod supermethod = NULL)";
        } else {
            decl = m.returnType + " " + m.name + "(" + argsText(m) + ")";
        }
        o << "    \\\n    " << decl << ";\\\n";
    }
    for (const TypeMethod &tm : typeMethods(ci, methods)) {
        o << "    \\\n    kern_return_t CreateAction" << tm.method->name << "(size_t referenceSize, OSAction ** action);\\\n";
    }
    o << "\\\nprotected:\\\n    /* _Impl methods */\\\n";
    for (const MethodInfo &m : methods) {
        if (!m.rpc() || m.isPure) {
            continue;
        }
        if (m.isStatic && m.isLocal) {
            o << "\\\n    static " << m.returnType << "\\\n    " << m.name << "_Call(" << ci.name << "_" << m.name << "_Args);\\\n";
        } else if (m.isLocal) {
            o << "\\\n    " << m.returnType << "\\\n    " << m.name << "_Impl(" << ci.name << "_" << m.name << "_Args);\\\n";
        }
    }
    o << "\\\npublic:\\\n    /* _Invoke methods */\\\n";
    for (const MethodInfo &m : methods) {
        if (!m.rpc()) {
            continue;
        }
        o << "\\\n    typedef " << m.returnType << " (*" << m.name << "_Handler)(";
        if (!m.isStatic) {
            o << "OSMetaClassBase * target";
            if (!m.argList.empty()) {
                o << ", ";
            }
        }
        if (!m.argList.empty()) {
            o << ci.name << "_" << m.name << "_Args";
        }
        o << ");\\\n    static kern_return_t\\\n    " << m.name << "_Invoke(const IORPC rpc";
        if (!m.isStatic) {
            o << ",\\\n        OSMetaClassBase * target";
        }
        o << ",\\\n        " << m.name << "_Handler func);\\\n";
    }
    o << "\\\n";

    o << "\n#define " << ci.name << "_KernelMethods \\\n\\\nprotected:\\\n    /* _Impl methods */\\\n";
    for (const MethodInfo &m : methods) {
        if (!m.rpc() || m.isPure) {
            continue;
        }
        if (!m.isStatic && m.isLocal) {
            continue;
        }
        if (!m.isStatic) {
            o << "\\\n    " << m.returnType << "\\\n    " << m.name << "_Impl(" << ci.name << "_" << m.name << "_Args);\\\n";
        } else {
            o << "\\\n    static " << m.returnType << "\\\n    " << m.name << "_Impl(" << ci.name << "_" << m.name << "_Args);\\\n";
        }
    }
    for (const MethodInfo &m : methods) {
        if (!m.isOverride) {
            continue;
        }
        BaseMethod bm = findBaseMethod(classes, ci.superName, m);
        if (!bm.found || bm.method.isLocalOnly) {
            continue;
        }
        o << "\\\n    " << m.returnType << "\\\n    " << m.name << "_Impl(" << bm.className << "_" << m.name << "_Args);\\\n";
    }
    o << "\\\n";

    o << "\n#define " << ci.name << "_VirtualMethods \\\n\\\npublic:\\\n";
    for (const MethodInfo &m : methods) {
        if (!isVirtualList(m, classes, ci)) {
            continue;
        }
        o << "\\\n    virtual " << m.returnType << "\\\n    " << m.name << "(" << argsText(m) << ") APPLE_KEXT_OVERRIDE;\\\n";
    }
    o << "\\\n";
    for (const TypeMethod &tm : typeMethods(ci, methods)) {
        ClassInfo sub;
        sub.name = tm.actionClass;
        sub.superName = "OSAction";
        o << "\n" << emitHeaderMacros(sub, {}, true, classes);
        o << "\n" << emitClassDecl(sub, true, false);
    }
    return o.str();
}

static std::string
emitClassDecl(const ClassInfo &ci, bool native, bool kernelClass)
{
    std::ostringstream o;
    bool emitBoth = native;
    if (!emitBoth) {
        o << "#if !KERNEL\n\n";
    }

    if (!native) {
        o << "extern OSMetaClass          * g" << ci.name << "MetaClass;\n";
        o << "extern const OSClassLoadInformation " << ci.name << "_Class;\n\n";
        o << "class " << ci.name << "MetaClass : public OSMetaClass\n{\npublic:\n";
        o << "    virtual kern_return_t\n    New(OSObject * instance) override;\n";
        o << "    virtual kern_return_t\n    Dispatch(const IORPC rpc) override;\n};\n\n";
        o << "class " << ci.name << "Interface : public OSInterface\n{\npublic:\n};\n\n";
    }
    o << "struct " << ci.name << "_IVars;\nstruct " << ci.name << "_LocalIVars;\n\n";

    o << "class " << ci.name << " : public " << ci.superName;
    if (!native) {
        o << ", public " << ci.name << "Interface";
    }
    o << "\n{\n";
    if (native) {
        o << "#if KERNEL\n    OSDeclareDefaultStructorsWithDispatch(" << ci.name << ");\n#endif /* KERNEL */\n\n";
        o << "#if !KERNEL\n    friend class " << ci.name << "MetaClass;\n#endif /* !KERNEL */\n\n";
        o << "public:\n    union\n    {\n        " << ci.name << "_IVars * ivars;\n        " << ci.name << "_LocalIVars * lvars;\n    };\n";
        o << "#if !KERNEL\n    static OSMetaClass *\n    sGetMetaClass() { return g" << ci.name << "MetaClass; };\n";
        o << "    virtual const OSMetaClass *\n    getMetaClass() const APPLE_KEXT_OVERRIDE { return g" << ci.name << "MetaClass; };\n#endif\n\n";
    }
    o << "    using super = " << ci.superName << ";\n\n";
    o << "#if !KERNEL\n    " << ci.name << "_Methods\n#endif /* !KERNEL */\n";
    o << "    " << ci.name << "_VirtualMethods\n};\n";

    if (!emitBoth) {
        o << "\n#endif /* !KERNEL */\n";
    }
    return o.str();
}

static std::string
buildHeader(const std::string &input, const std::string &basename)
{
    std::string transformed = rewriteIncludes(removeImplIncludes(input));
    transformed = removeExtendsClasses(transformed);

    ClassInfo ci;
    if (!findMainClass(transformed, ci)) {
        return "/* iig(iig-linux) generated from " + basename + " */\n\n" + transformed;
    }

    std::string prologue = transformed.substr(0, ci.classStart);
    std::string classText = transformed.substr(ci.classStart, ci.classEnd - ci.classStart);
    std::string epilogue = transformed.substr(ci.classEnd);

    std::string classTextDoc = sanitizeDocumentationText(classText);
    std::vector<MethodInfo> methods = allMethods(input, ci);
    std::map<std::string, TypedefInfo> typedefs = collectTypedefs(includeClosureText(input, gInputDir));
    std::map<std::string, std::string> consts = collectConstants(includeClosureText(input, gInputDir));

    bool native = false;
    bool kernelClass = false;
    {
        size_t brace = transformed.find('{', ci.classStart);
        std::string cls = transformed.substr(ci.classStart, brace - ci.classStart);
        native = cls.find("NATIVE") != std::string::npos;
        kernelClass = std::regex_search(cls, std::regex(R"(\bKERNEL\b)"));
    }

    std::ostringstream out;
    out << "/* iig(iig-linux) generated from " << basename << " */\n\n";
    out << prologue;
    out << "\n/* source class " << ci.name << " " << basename << " */\n\n";
    out << "#if __DOCUMENTATION__\n\n";
    out << classTextDoc << "\n\n";
    out << "#else /* __DOCUMENTATION__ */\n\n";
    out << emitHeaderMacros(ci, methods, native, collectClasses(includeClosureText(input, gInputDir))) << "\n";
    out << emitClassDecl(ci, native, kernelClass) << "\n";
    out << "#endif /* !__DOCUMENTATION__ */\n\n";
    out << epilogue;
    return out.str();
}

static std::string
buildImpl(const std::string &input, const std::string &basename)
{
    ClassInfo ci;
    std::string text = stripComments(input);
    if (!findMainClass(rewriteIncludes(removeExtendsClasses(input)), ci)) {
        return "/* iig(iig-linux) generated from " + basename + " */\n";
    }
    std::string classTextDoc = sanitizeDocumentationText(ci.text);
    std::vector<MethodInfo> methods = allMethods(input, ci);
    if (std::getenv("IIG_DEBUG_METHODS")) {
        for (const MethodInfo &m : methods) {
            std::cerr << "iig: method " << m.name << " static=" << m.isStatic
                      << " local=" << m.isLocal << " localonly=" << m.isLocalOnly
                      << " override=" << m.isOverride << " pure=" << m.isPure
                      << " rpc=" << m.rpc() << " args=[" << m.args << "] attrs=[" << m.attrs << "]\n";
        }
    }
    size_t clsBrace = ci.text.find('{');
    std::string cls = ci.text.substr(0, clsBrace);
    bool native = cls.find("NATIVE") != std::string::npos;
    std::map<std::string, ClassInfo> classes = collectClasses(includeClosureText(input, gInputDir));
    std::string impl = emitImpl(ci, methods, collectTypedefs(includeClosureText(input, gInputDir)),
                                collectConstants(includeClosureText(input, gInputDir)), classes, basename,
                                extractImplIncludes(input), native);
    for (const TypeMethod &tm : typeMethods(ci, methods)) {
        impl += emitTypeActionImpl(ci, tm, classes);
    }
    return impl;
}

static bool
parseArgs(int argc, const char **argv, Options &opts)
{
    bool sawDoubleDash = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--") {
            sawDoubleDash = true;
            continue;
        }
        if (sawDoubleDash) {
            continue;
        }
        if ((a == "--def") && (i + 1 < argc)) {
            opts.defPath = argv[++i];
            continue;
        }
        if ((a == "--header") && (i + 1 < argc)) {
            opts.headerPath = argv[++i];
            continue;
        }
        if ((a == "--impl") && (i + 1 < argc)) {
            opts.implPath = argv[++i];
            continue;
        }
        if ((a == "-o") && (i + 1 < argc)) {
            opts.headerPath = argv[++i];
            continue;
        }
        if ((a == "--framework-name") && (i + 1 < argc)) {
            opts.frameworkName = argv[++i];
            continue;
        }
        if ((a == "--xnu-root") && (i + 1 < argc)) {
            i++;
            continue;
        }
        if (a == "-h" || a == "--help") {
            return false;
        }
        if (!a.empty() && a[0] != '-' && opts.defPath.empty()) {
            opts.defPath = a;
            continue;
        }
    }

    return !opts.defPath.empty() && !opts.headerPath.empty();
}

} // namespace

int
main(int argc, const char **argv)
{
    Options opts;
    if (!parseArgs(argc, argv, opts)) {
        usage(argv[0]);
        return 1;
    }

    std::string input;
    if (!readFile(opts.defPath, input)) {
        std::cerr << "iig: failed to read input: " << opts.defPath << "\n";
        return 1;
    }

    std::string base = std::filesystem::path(opts.defPath).filename().string();
    gInputDir = std::filesystem::path(opts.defPath).parent_path().string();
    if (gInputDir.empty()) {
        gInputDir = ".";
    }
    std::string header = buildHeader(input, base);

    if (!writeFile(opts.headerPath, header)) {
        std::cerr << "iig: failed to write header: " << opts.headerPath << "\n";
        return 1;
    }

    if (!opts.implPath.empty() && opts.implPath != "/dev/null") {
        std::string impl = buildImpl(input, base);
        if (!writeFile(opts.implPath, impl)) {
            std::cerr << "iig: failed to write impl: " << opts.implPath << "\n";
            return 1;
        }
    }

    return 0;
}
