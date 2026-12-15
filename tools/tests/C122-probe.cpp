// SPDX-License-Identifier: MPL-2.0
// C122: libc++ runtime-breadth probe. One deterministic (<2s) binary built
// with the host SDK, run on the macOS host and in the guest; C122-compare.py
// classifies the outputs. No addresses, thread ids, timings or hash-order
// output: every line is stable across runs.
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <codecvt>
#include <cstdint>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <locale>
#include <memory>
#include <mutex>
#include <regex>
#include <shared_mutex>
#include <sstream>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <typeinfo>
#include <vector>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails;
static void chk(const char* name, bool ok) {
  printf("%s=%s\n", name, ok ? "ok" : "BAD");
  if (!ok)
    fails++;
}
static void val(const char* name, long long v) { printf("%s=%lld\n", name, v); }
static void str(const char* name, const std::string& s) { printf("%s=%s\n", name, s.c_str()); }
static void hx(const char* name, const std::string& s) {
  std::string o;
  static const char* d = "0123456789abcdef";
  for (unsigned char c : s) {
    o.push_back(d[c >> 4]);
    o.push_back(d[c & 15]);
  }
  printf("%s=%s\n", name, o.c_str());
}

template <class F> static void section(const char* name, F f) {
  try {
    f();
  } catch (const std::exception& e) {
    printf("%s-THREW=%s\n", name, typeid(e).name());
    fails++;
  }
}

#define EXPECT_THROW(name, expr, Ex)                                                                                    \
  do {                                                                                                                 \
    bool _t = false;                                                                                                   \
    try {                                                                                                              \
      expr;                                                                                                            \
    } catch (const Ex&) {                                                                                              \
      _t = true;                                                                                                       \
    } catch (...) {                                                                                                    \
    }                                                                                                                  \
    chk(name, _t);                                                                                                     \
  } while (0)

// ------------------------------------------------------------------- locale
static void check_locale() {
  const std::locale cl = std::locale::classic();
  chk("loc.classic_name", std::string(cl.name()) == "C");
  const auto& np = std::use_facet<std::numpunct<char>>(cl);
  val("loc.numpunct_thousands", np.thousands_sep());
  val("loc.numpunct_decimal", np.decimal_point());
  hx("loc.numpunct_grouping", np.grouping());
  chk("loc.numpunct_tf", np.truename() == "true" && np.falsename() == "false");
  const auto& mp = std::use_facet<std::moneypunct<char, false>>(cl);
  val("loc.money_fracdigits", mp.frac_digits());
  hx("loc.money_curr", mp.curr_symbol());
  hx("loc.money_decimal", std::string(1, mp.decimal_point()));
  const auto& ct = std::use_facet<std::ctype<char>>(cl);
  chk("loc.ctype_alpha", ct.is(std::ctype_base::alpha, 'A') && !ct.is(std::ctype_base::alpha, '1'));
  val("loc.ctype_toupper", ct.toupper('q'));
  val("loc.ctype_tolower", ct.tolower('Q'));
  {
    const char c1[] = "abc", c2[] = "abd";
    chk("loc.ctype_collate", std::use_facet<std::collate<char>>(cl).compare(c1, c1 + 3, c2, c2 + 3) < 0);
  }
  chk("loc.has_codecvt_wchar", std::has_facet<std::codecvt<wchar_t, char, std::mbstate_t>>(cl));
  chk("loc.has_codecvt_utf8", std::has_facet<std::codecvt_utf8<wchar_t>>(cl));

  {
    std::ostringstream os;
    os.imbue(cl);
    os << 1234567 << ' ' << std::showbase << std::hex << 255 << ' ' << std::oct << 64 << std::dec << ' '
       << std::showpos << 42;
    str("loc.num_put_int", os.str());
  }
  {
    std::ostringstream os;
    os.imbue(cl);
    os << std::setprecision(6) << 3.141592653589793 << ' ' << std::scientific << 12345.678 << ' ' << std::hexfloat
       << 1.5 << ' ' << std::defaultfloat << 0.1 << ' ' << 1e300 << ' ' << -0.0;
    str("loc.num_put_double", os.str());
  }
  {
    std::ostringstream os;
    os.imbue(cl);
    os << (long double)1.1L << ' ' << std::setprecision(18) << (long double)1.0L / 3.0L;
    str("loc.num_put_ldouble", os.str());
  }
  {
    std::istringstream is("42");
    is.imbue(cl);
    long v = 0;
    is >> v;
    val("loc.num_get_int", is.fail() ? -999999 : v);
  }
  {
    std::istringstream is("0x1f");
    is.imbue(cl);
    is >> std::hex;
    long v = 0;
    is >> v;
    val("loc.num_get_hex", is.fail() ? -999999 : v);
  }
  {
    std::istringstream is("12abc");
    is.imbue(cl);
    long v = 0;
    is >> v;
    chk("loc.num_get_stop", v == 12 && !is.fail());
    int c = is.peek();
    val("loc.num_get_stop_next", c);
  }
  {
    std::istringstream is("3.5e2");
    is.imbue(cl);
    double v = 0;
    is >> v;
    chk("loc.num_get_double", !is.fail() && v == 350.0);
  }
  {
    std::istringstream is("1e999");
    is.imbue(cl);
    double v = 0;
    is >> v;
    chk("loc.num_get_overflow", is.fail());
  }
  {
    std::istringstream is("2024-02-29 13:45:07");
    is.imbue(cl);
    std::tm tm{};
    is >> std::get_time(&tm, "%Y-%m-%d %H:%M:%S");
    chk("loc.time_get_ok", !is.fail());
    val("loc.time_get_year", tm.tm_year + 1900);
    val("loc.time_get_mon", tm.tm_mon + 1);
    val("loc.time_get_mday", tm.tm_mday);
    val("loc.time_get_hour", tm.tm_hour);
    val("loc.time_get_min", tm.tm_min);
    val("loc.time_get_sec", tm.tm_sec);
  }
  {
    std::tm tm{};
    tm.tm_year = 2024 - 1900;
    tm.tm_mon = 1;
    tm.tm_mday = 29;
    tm.tm_hour = 13;
    tm.tm_min = 45;
    tm.tm_sec = 7;
    std::ostringstream os;
    os.imbue(cl);
    os << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
    str("loc.time_put", os.str());
  }
  {
    std::istringstream is("2024-02-30");
    is.imbue(cl);
    std::tm tm{};
    is >> std::get_time(&tm, "%Y-%m-%d");
    val("loc.time_get_overflow", is.fail() ? 1 : 0);
    val("loc.time_get_overflow_mday", tm.tm_mday);
  }
  {
    std::codecvt_utf8<wchar_t> cvt;
    std::mbstate_t st{};
    const wchar_t* from = L"h\u00e9!";
    const wchar_t* fnext = nullptr;
    char buf[32]{};
    char* tnext = nullptr;
    auto r = cvt.out(st, from, from + 4, fnext, buf, buf + sizeof buf, tnext);
    chk("loc.codecvt_out_ok", r == std::codecvt_base::ok);
    val("loc.codecvt_out_used", (long long)(tnext - buf));
    hx("loc.codecvt_out_bytes", std::string(buf, tnext - buf));
    chk("loc.codecvt_out_consumed", fnext == from + 4);
  }
  {
    std::codecvt_utf8<wchar_t> cvt;
    std::mbstate_t st{};
    const char* from = "a\xc3\xa9z";
    const char* fnext = nullptr;
    wchar_t buf[8]{};
    wchar_t* tnext = nullptr;
    auto r = cvt.in(st, from, from + 4, fnext, buf, buf + 8, tnext);
    chk("loc.codecvt_char_ok", r == std::codecvt_base::ok);
    val("loc.codecvt_char_units", (long long)(tnext - buf));
    val("loc.codecvt_char_2", (long long)buf[1]);
    chk("loc.codecvt_char_consumed", fnext == from + 4);
  }
  {
    std::codecvt_utf8<wchar_t> cvt;
    std::mbstate_t st{};
    const char* from = "a\xff";
    const char* fnext = nullptr;
    wchar_t buf[4]{};
    wchar_t* tnext = nullptr;
    auto r = cvt.in(st, from, from + 2, fnext, buf, buf + 4, tnext);
    chk("loc.codecvt_bad", r == std::codecvt_base::error);
  }
}

// ----------------------------------------------------------------- iostream
struct MemBuf : std::streambuf {
  std::string out;
  int overflows = 0, xsputs = 0, syncs = 0, seeks = 0;
  int_type overflow(int_type c) override {
    overflows++;
    if (!traits_type::eq_int_type(c, traits_type::eof()))
      out.push_back(traits_type::to_char_type(c));
    return c;
  }
  std::streamsize xsputn(const char* s, std::streamsize n) override {
    xsputs++;
    out.append(s, (size_t)n);
    return n;
  }
  int sync() override {
    syncs++;
    return 0;
  }
  pos_type seekoff(off_type, std::ios_base::seekdir, std::ios_base::openmode) override {
    seeks++;
    return pos_type(off_type(-1));
  }
};

static void check_iostream() {
  chk("io.cout_good", std::cout.good());
  chk("io.cin_tied", std::cin.tie() == &std::cout);
  chk("io.cerr_unitbuf", (std::cerr.flags() & std::ios_base::unitbuf) != 0);
  chk("io.cout_exceptions", std::cout.exceptions() == std::ios_base::goodbit);
  chk("io.wcout_ratio", std::wcout.width() == 0);
  {
    std::ostringstream os;
    os << std::left << std::setw(6) << std::setfill('.') << -42;
    os << '|' << std::right << std::setw(6) << std::setfill(' ') << 42;
    os << '|' << std::internal << std::showpos << std::setw(8) << -7;
    os << '|' << std::setbase(16) << std::uppercase << std::noshowpos << 0xbeef;
    os << '|' << std::setbase(8) << 64;
    os << '|' << std::noboolalpha << true << std::boolalpha << true;
    str("io.manips", os.str());
  }
  {
    std::ostringstream os;
    for (int p = 0; p <= 17; p += 1)
      os << std::setprecision(p) << 1.0 / 3.0 << ',';
    str("io.float_precision", os.str());
  }
  {
    std::ostringstream os;
    os << std::showpoint << std::setprecision(4) << 2.0 << ' ' << std::noshowpoint << 2.0;
    os << ' ' << std::fixed << std::setprecision(0) << 2.5 << ' ' << 2.4;
    os << ' ' << std::scientific << std::setprecision(2) << -0.0;
    str("io.float_flags", os.str());
  }
  {
    std::ostringstream os;
    os << 1.0 / 0.0 << ' ' << -1.0 / 0.0 << ' ' << 0.0 / 0.0;
    str("io.float_special", os.str());
  }
  {
    std::ostringstream os;
    os << (long double)1.25L << ' ' << std::hexfloat << (long double)0.5L;
    str("io.ldouble", os.str());
  }
  {
    std::istringstream is("a");
    std::string s;
    is >> s;
    int v = 0;
    is >> v;
    chk("io.eof_fail", is.eof() && is.fail() && !is.bad());
    val("io.rdstate_eof", (int)is.rdstate());
    is.clear();
    is >> v;
    chk("io.clear_retry", is.fail());
  }
  {
    std::istringstream is("x");
    is.exceptions(std::ios_base::failbit);
    int v = 0;
    bool thrown = false;
    try {
      is >> v;
    } catch (const std::ios_base::failure& f) {
      thrown = true;
      val("io.failure_code", f.code().value());
    }
    chk("io.exceptions_failbit", thrown);
  }
  {
    std::istringstream is("one\ntwo\n\nthree");
    std::string l, all;
    int n = 0;
    while (std::getline(is, l)) {
      all += "[" + l + "]";
      n++;
    }
    str("io.getline", all);
    val("io.getline_count", n);
  }
  {
    std::istringstream is("a;b;c");
    std::string l;
    std::getline(is, l, ';');
    str("io.getline_delim", l);
  }
  {
    std::stringstream ss("0123456789");
    ss.seekg(4);
    val("io.tellg", (long long)ss.tellg());
    ss.seekg(-2, std::ios_base::end);
    val("io.tellg_end", (long long)ss.tellg());
    char c = 0;
    ss.get(c);
    chk("io.get_after_seek", c == '8');
    ss.unget();
    ss.get(c);
    chk("io.unget", c == '8');
    ss.peek();
    ss.putback('8');
    ss.get(c);
    chk("io.putback", c == '8');
    ss.seekp(0);
    ss << "AB";
    str("io.seekp", ss.str());
  }
  {
    std::stringstream ss;
    ss.write("ab\0cd", 5);
    chk("io.write_size", ss.str().size() == 5);
    ss.seekg(0);
    char buf[8]{};
    ss.read(buf, 3);
    chk("io.read", ss.gcount() == 3 && buf[2] == 0 && buf[0] == 'a');
    ss.read(buf, 100);
    chk("io.read_eof", ss.eof() && ss.fail() && ss.gcount() == 2);
  }
  {
    std::istringstream is("abc");
    char b[4]{};
    is.getline(b, 3);
    chk("io.istream_getline_short", std::strcmp(b, "ab") == 0 && is.fail());
  }
  {
    std::istringstream is("  \n\t42");
    int v = 0;
    is >> std::ws >> v;
    chk("io.ws", v == 42);
    is >> std::ws;
    chk("io.ws_eof", is.eof());
  }
  {
    MemBuf mb;
    std::ostream os(&mb);
    os << "hello" << std::flush;
    val("io.membuf_overflows", mb.overflows);
    val("io.membuf_xsputn", mb.xsputs);
    val("io.membuf_syncs", mb.syncs);
    os.seekp(3);
    val("io.membuf_seeks", mb.seeks);
    val("io.membuf_seek_fail", os.fail() ? 1 : 0);
    str("io.membuf_out", mb.out);
  }
  {
    std::wostringstream wos;
    wos << L"w" << 42 << L'!' << std::setw(4) << 7;
    chk("io.wide_out", wos.str() == L"w42!   7");
    std::wistringstream wis(L"12 34");
    int a = 0, b = 0;
    wis >> a >> b;
    chk("io.wide_in", a == 12 && b == 34);
  }
  {
    std::ostringstream os;
    os.put('a').put('b');
    os.write("cdef", 4);
    str("io.put_write", os.str());
  }
  {
    std::ostringstream os;
    os << std::ends;
    chk("io.ends", os.str().size() == 1 && os.str()[0] == '\0');
    std::ostringstream os2;
    os2 << "x" << std::endl;
    chk("io.endl", os2.str() == "x\n");
  }
}

// --------------------------------------------------------------- filesystem
namespace fs = std::filesystem;

static void check_filesystem() {
  std::error_code ec;
  fs::path base = fs::temp_directory_path(ec) / "C122-probe";
  chk("fs.temp_ok", !ec && base.is_absolute());
  fs::remove_all(base, ec);
  chk("fs.create_dirs", fs::create_directories(base / "a" / "b", ec) && !ec);
  chk("fs.create_dirs_again", !fs::create_directories(base / "a" / "b", ec) && !ec);
  chk("fs.create_dir_existing", !fs::create_directory(base / "a", ec) && !ec);
  {
    std::ofstream f(base / "a" / "b" / "f1.txt");
    f << "hello";
  }
  {
    std::ofstream f(base / "a" / "f2.bin", std::ios::binary);
    f << "xy";
  }
  chk("fs.is_regular", fs::is_regular_file(base / "a" / "b" / "f1.txt"));
  chk("fs.is_dir", fs::is_directory(base / "a"));
  chk("fs.exists_missing", !fs::exists(base / "nope"));
  val("fs.file_size", (long long)fs::file_size(base / "a" / "b" / "f1.txt"));
  fs::file_size(base / "nope", ec);
  chk("fs.file_size_enoent", ec == std::errc::no_such_file_or_directory);
  val("fs.file_size_ec", ec.value());
  {
    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(base / "a"))
      names.push_back(e.path().filename().string());
    std::sort(names.begin(), names.end());
    std::string all;
    for (auto& n : names)
      all += n + ",";
    str("fs.dir_iter", all);
  }
  {
    std::vector<std::string> names;
    for (const auto& e : fs::recursive_directory_iterator(base))
      names.push_back(e.path().lexically_relative(base).generic_string());
    std::sort(names.begin(), names.end());
    std::string all;
    for (auto& n : names)
      all += n + ",";
    str("fs.rec_iter", all);
  }
  {
    std::vector<std::string> names;
    for (auto it = fs::recursive_directory_iterator(base); it != fs::recursive_directory_iterator(); ++it) {
      if (it->path().filename() == "b")
        it.disable_recursion_pending();
      names.push_back(it->path().filename().string());
    }
    std::sort(names.begin(), names.end());
    std::string all;
    for (auto& n : names)
      all += n + ",";
    str("fs.rec_disable", all);
  }
  {
    fs::directory_iterator it(base / "nope", ec);
    chk("fs.dir_iter_enoent", ec == std::errc::no_such_file_or_directory);
  }
  chk("fs.rename", (fs::rename(base / "a" / "f2.bin", base / "a" / "f3.bin", ec), !ec && fs::exists(base / "a" / "f3.bin")));
  chk("fs.rename_enoent", (fs::rename(base / "nope", base / "x", ec), ec == std::errc::no_such_file_or_directory));
  chk("fs.copy_file", (fs::copy_file(base / "a" / "f3.bin", base / "a" / "f4.bin", ec), !ec));
  chk("fs.copy_file_exists", (fs::copy_file(base / "a" / "f3.bin", base / "a" / "f4.bin", ec), ec == std::errc::file_exists));
  chk("fs.copy_file_overwrite",
      (fs::copy_file(base / "a" / "f3.bin", base / "a" / "f4.bin", fs::copy_options::overwrite_existing, ec), !ec));
  chk("fs.resize_file", (fs::resize_file(base / "a" / "f4.bin", 1, ec), !ec && fs::file_size(base / "a" / "f4.bin") == 1));
  chk("fs.create_symlink", (fs::create_symlink("a", base / "lnk", ec), !ec));
  chk("fs.is_symlink", fs::is_symlink(base / "lnk"));
  chk("fs.read_symlink", fs::read_symlink(base / "lnk") == fs::path("a"));
  chk("fs.symlink_target", fs::is_directory(base / "lnk"));
  chk("fs.canonical_eq", fs::canonical(base / "lnk", ec) == fs::canonical(base / "a", ec) && !ec);
  chk("fs.weakly_canonical", fs::weakly_canonical(base / "nope" / "x") == fs::canonical(base, ec) / "nope" / "x");
  chk("fs.equivalent", fs::equivalent(base / "lnk", base / "a", ec) && !ec);
  chk("fs.relative", fs::relative(base / "a" / "b", base).generic_string() == "a/b");
  chk("fs.absolute", fs::absolute("x").is_absolute());
  chk("fs.current_path_abs", fs::current_path().is_absolute());
  {
    fs::space_info si = fs::space(base, ec);
    chk("fs.space", !ec && si.capacity > 0 && si.free <= si.capacity);
  }
  {
    fs::permissions(base / "a" / "f3.bin", fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace,
                    ec);
    auto p = fs::status(base / "a" / "f3.bin").permissions();
    chk("fs.permissions", !ec && p == (fs::perms::owner_read | fs::perms::owner_write));
  }
  {
    fs::path p = "/tmp/x/./y/../z.txt";
    str("fs.path_root_name", p.root_name().string());
    str("fs.path_root_dir", p.root_directory().string());
    str("fs.path_relative", p.relative_path().string());
    str("fs.path_parent", p.parent_path().string());
    str("fs.path_filename", p.filename().string());
    str("fs.path_stem", p.stem().string());
    str("fs.path_ext", p.extension().string());
    str("fs.path_normal", p.lexically_normal().string());
    hx("fs.path_generic", p.generic_string());
  }
  {
    fs::path p("caf\xc3\xa9");
    hx("fs.path_u8", std::string(reinterpret_cast<const char*>(p.u8string().c_str()), p.u8string().size()));
    hx("fs.path_native", p.native());
    fs::path q = fs::path("d") / "e";
    str("fs.path_join", q.generic_string());
    chk("fs.path_empty", fs::path().empty() && fs::path().filename().empty());
  }
  {
    fs::last_write_time(base / "a" / "f3.bin", fs::file_time_type(std::chrono::seconds(1000000000)), ec);
    chk("fs.lwt_set", !ec);
    auto t = fs::last_write_time(base / "a" / "f3.bin", ec);
    chk("fs.lwt_roundtrip", !ec && t.time_since_epoch() == std::chrono::seconds(1000000000));
  }
  val("fs.remove_all", (long long)fs::remove_all(base, ec));
  chk("fs.remove_all_ec", !ec && !fs::exists(base));
}

// -------------------------------------------------------------------- regex
static void check_regex() {
  std::regex re("(\\w+)-(\\d+)");
  std::string s = "abc-123 def-456";
  std::smatch m;
  chk("re.search", std::regex_search(s, m, re) && m.size() == 3 && m[1] == "abc" && m[2] == "123");
  chk("re.match_full", !std::regex_match(s, re));
  chk("re.match_ok", std::regex_match(std::string("x-9"), re));
  val("re.iter_count", (long long)std::distance(std::sregex_iterator(s.begin(), s.end(), re), std::sregex_iterator()));
  str("re.replace_groups", std::regex_replace(s, re, "$2:$1"));
  str("re.replace_copy", std::regex_replace(s, re, "[$&]", std::regex_constants::format_no_copy));
  str("re.replace_first", std::regex_replace(s, re, "X", std::regex_constants::format_first_only));
  {
    std::regex ic("ABC", std::regex::icase);
    chk("re.icase", std::regex_search(s, ic) && std::regex_search(std::string("xAbCx"), ic) && !std::regex_search(std::string("xyz"), ic));
  }
  {
    std::regex ml("^b", std::regex::multiline);
    chk("re.multiline", std::regex_search(std::string("a\nb"), ml) && !std::regex_search(std::string("a\nb"), std::regex("^b")));
  }
  {
    std::regex ext("a+", std::regex::extended);
    chk("re.extended", std::regex_match(std::string("aaa"), ext) && !std::regex_match(std::string("b"), ext));
  }
  {
    std::wregex wre(L"(\\d+)");
    std::wsmatch wm;
    std::wstring ws = L"a 12 b 345";
    chk("re.wide_search", std::regex_search(ws, wm, wre) && wm[1] == L"12");
    val("re.wide_tokens",
        (long long)std::distance(std::wsregex_iterator(ws.begin(), ws.end(), wre), std::wsregex_iterator()));
  }
  {
    std::regex re2("(a)?b");
    std::smatch m2;
    std::string t = "b";
    chk("re.optional_capture", std::regex_match(t, m2, re2) && m2[1].matched == false);
  }
  {
    bool caught = false;
    try {
      std::regex bad("(");
    } catch (const std::regex_error& e) {
      caught = true;
      val("re.error_code", (long long)e.code());
      chk("re.error_paren", e.code() == std::regex_constants::error_paren);
    }
    chk("re.bad_pattern_throws", caught);
  }
  {
    bool threw = false;
    try {
      std::regex es("a{2,1}");
      (void)es;
    } catch (const std::regex_error&) {
      threw = true;
    }
    chk("re.bad_repeat_throws", threw);
  }
}

// ------------------------------------------------------------------- chrono
static void check_chrono() {
  using namespace std::chrono;
  auto d = milliseconds(1500);
  val("chrono.ms_to_s", duration_cast<seconds>(d).count());
  val("chrono.ms_rem", (d - duration_cast<seconds>(d)).count());
  val("chrono.floor_s", floor<seconds>(milliseconds(2500)).count());
  val("chrono.ceil_s", ceil<seconds>(milliseconds(2500)).count());
  val("chrono.round_s", round<seconds>(milliseconds(2500)).count());
  val("chrono.round_35", round<seconds>(milliseconds(3500)).count());
  val("chrono.round_25", round<seconds>(milliseconds(2500)).count());
  sys_days sd = year{2024} / February / 29;
  year_month_day ymd{sd};
  chk("chrono.ymd_ok", ymd.ok() && ymd.year() == year{2024} && ymd.month() == February && ymd.day() == day{29});
  val("chrono.weekday", weekday{sd}.c_encoding());
  val("chrono.days_epoch", sd.time_since_epoch().count());
  year_month_day invalid{year{2023}, February, day{29}};
  chk("chrono.invalid", !invalid.ok());
  year_month_day_last ymdl{year{2024}, month_day_last{February}};
  chk("chrono.ymdl", ymdl.day() == day{29});
  auto hms = hh_mm_ss(seconds(3723 + 3600));
  val("chrono.hms", (long long)hms.hours().count() * 10000 + (long long)hms.minutes().count() * 100 +
                        (long long)hms.seconds().count());
  val("chrono.hms_sub", (long long)hms.subseconds().count());
  chk("chrono.steady", steady_clock::is_steady);
  val("chrono.system_period_num", (long long)system_clock::period::num);
  val("chrono.system_period_den", (long long)system_clock::period::den);
  val("chrono.to_time_t", (long long)system_clock::to_time_t(system_clock::time_point(seconds(1709200000))));
  chk("chrono.from_time_t", system_clock::from_time_t(1709200000) == system_clock::time_point(seconds(1709200000)));
  try {
    str("chrono.fmt_date", std::format("{:%Y-%m-%d %H:%M:%S}", sys_seconds{seconds(1709200000)}));
  } catch (const std::exception& e) {
    str("chrono.fmt_date", std::string("throw:") + typeid(e).name());
  }
  try {
    str("chrono.fmt_hms", std::format("{:%T}", seconds(3723)));
  } catch (const std::exception& e) {
    str("chrono.fmt_hms", std::string("throw:") + typeid(e).name());
  }
}

// ------------------------------------------------------------------- string
static void check_string() {
  for (int n : {0, 1, 15, 16, 22, 23, 24, 100}) {
    std::string s((size_t)n, 'x');
    printf("str.cap.%d=%zu\n", n, s.capacity());
  }
  std::string a = "hello";
  a.append(30, 'z');
  a.erase(0, 5);
  chk("str.grow", a.size() == 30 && a[0] == 'z');
  a.resize(3);
  chk("str.resize_small", a == "zzz" && a.capacity() >= 3);
  a.shrink_to_fit();
  chk("str.shrink", a == "zzz");
  std::string b = a + "tail";
  chk("str.plus", b == "zzztail");
  b.replace(2, 2, "XY");
  chk("str.replace", b == "zzXYail");
  b.insert(0, 3, '-');
  chk("str.insert", b == "---zzXYail");
  b.erase(2, 5);
  chk("str.erase", b == "--ail");
  val("str.find_npos", (long long)(b.find("nope") == std::string::npos));
  val("str.find", (long long)b.find("tail"));
  val("str.rfind", (long long)b.rfind('a'));
  chk("str.compare", std::string("abc").compare(1, 2, "bc") == 0);
  std::string nul("ab\0cd", 5);
  chk("str.nul_size", nul.size() == 5 && nul.c_str()[2] == '\0');
  chk("str.nul_cmp", nul == std::string("ab\0cd", 5));
  EXPECT_THROW("str.at_throws", (void)nul.at(5), std::out_of_range);
  EXPECT_THROW("str.substr_throws", (void)nul.substr(6), std::out_of_range);
  str("str.to_string_i", std::to_string(-42));
  str("str.to_string_u", std::to_string(42u));
  str("str.to_string_l", std::to_string(-42L));
  str("str.to_string_d", std::to_string(3.25));
  str("str.to_string_ld", std::to_string(1.5L));
  val("str.stoi", std::stoi("  -123xyz"));
  val("str.stol_hex", std::stol("ff", nullptr, 16));
  chk("str.stod", std::stod("2.5e3") == 2500.0);
  {
    std::size_t pos = 0;
    auto v = std::stoi("77abc", &pos);
    val("str.stoi_pos", (long long)pos);
    val("str.stoi_val", v);
  }
  EXPECT_THROW("str.stoi_invalid", (void)std::stoi("nope"), std::invalid_argument);
  EXPECT_THROW("str.stoi_range", (void)std::stoi("99999999999999999999"), std::out_of_range);
  {
    std::string s;
    s.resize_and_overwrite(8, [](char* p, size_t n) {
      for (size_t i = 0; i < n; i++)
        p[i] = char('a' + i);
      return n - 1;
    });
    str("str.resize_overwrite", s);
  }
  {
    std::string_view sv("abcdef");
    chk("sv.basic", sv.size() == 6 && sv.substr(2, 3) == "cde" && sv.substr(4) == "ef" && sv.substr(6).empty());
    bool svthrew = false;
    try {
      (void)sv.substr(9);
    } catch (const std::out_of_range&) {
      svthrew = true;
    }
    chk("sv.substr_past_throws", svthrew);
    sv.remove_prefix(2);
    chk("sv.prefix", sv == "cdef");
    sv.remove_suffix(2);
    chk("sv.suffix", sv == "cd");
    chk("sv.starts_ends", std::string_view("hello").starts_with("he") && std::string_view("hello").ends_with("lo") &&
                             std::string_view("hello").contains("ell"));
    chk("sv.compare", std::string_view("abc").compare("abd") < 0);
    val("sv.hash_nonzero", (long long)(std::hash<std::string_view>{}("abc") != 0));
    chk("sv.to_string", std::string(sv) == "cd");
    std::string sn("a\0b", 3);
    std::string_view svn(sn);
    chk("sv.nul", svn.size() == 3 && svn[1] == '\0');
    val("sv.npos", (long long)(std::string_view::npos == std::string::npos));
  }
  {
    std::string s = "x";
    s.reserve(1000);
    size_t cap = s.capacity();
    printf("str.reserve_cap=%zu\n", cap);
    char* p = s.data();
    s += std::string(999, 'y');
    chk("str.reserve_stable", s.data() == p && s.size() == 1000);
  }
}

// ------------------------------------------------------- thread/exception
static std::exception_ptr g_eptr;
static std::mutex g_mu;

static void check_thread() {
  val("thr.hw_ge1", (long long)(std::thread::hardware_concurrency() >= 1));
  auto main_id = std::this_thread::get_id();
  std::thread t([] {});
  chk("thr.id_differs", t.get_id() != main_id);
  t.join();
  chk("thr.joinable_false", !t.joinable());
  {
    std::thread e([] {
      try {
        throw std::runtime_error("from-thread");
      } catch (...) {
        std::lock_guard<std::mutex> l(g_mu);
        g_eptr = std::current_exception();
      }
    });
    e.join();
    bool caught = false;
    try {
      std::rethrow_exception(g_eptr);
    } catch (const std::runtime_error& ex) {
      caught = std::strcmp(ex.what(), "from-thread") == 0;
    }
    chk("thr.eptr_across", caught);
  }
  {
    bool nested = false;
    try {
      try {
        throw std::runtime_error("outer");
      } catch (...) {
        std::throw_with_nested(std::logic_error("inner"));
      }
    } catch (const std::logic_error& le) {
      try {
        std::rethrow_if_nested(le);
      } catch (const std::runtime_error& re) {
        nested = std::strcmp(re.what(), "outer") == 0;
      }
    }
    chk("thr.nested", nested);
  }
  {
    val("thr.uncaught_outside", std::uncaught_exceptions());
    struct Probe {
      int* out;
      ~Probe() { *out = std::uncaught_exceptions(); }
    };
    int during = 0;
    try {
      Probe p{&during};
      throw 1;
    } catch (int) {
    }
    val("thr.uncaught_during", during);
    int normal = 0;
    {
      Probe p{&normal};
    }
    val("thr.uncaught_normal", normal);
  }
  {
    std::shared_mutex sm;
    std::shared_lock sl(sm);
    std::atomic<int> got{-1};
    std::thread u([&] {
      std::unique_lock lk(sm, std::try_to_lock);
      got = lk.owns_lock() ? 1 : 0;
    });
    u.join();
    chk("thr.shared_blocks_unique", got.load() == 0);
    sl.unlock();
    std::thread u2([&] {
      std::unique_lock lk(sm, std::try_to_lock);
      got = lk.owns_lock() ? 1 : 0;
    });
    u2.join();
    chk("thr.shared_released", got.load() == 1);
  }
  {
    std::recursive_mutex rm;
    std::lock_guard<std::recursive_mutex> l1(rm);
    std::lock_guard<std::recursive_mutex> l2(rm);
    chk("thr.recursive", true);
  }
  {
    std::timed_mutex tm;
    std::unique_lock<std::timed_mutex> tl(tm);
    std::atomic<int> tres{-1};
    std::thread th([&] {
      std::unique_lock<std::timed_mutex> l(tm, std::defer_lock);
      tres = l.try_lock_for(std::chrono::milliseconds(0)) ? 1 : 0;
    });
    th.join();
    chk("thr.timed_zero", tres.load() == 0);
  }
  {
    std::atomic<int> cb{0};
    {
      std::jthread jt([&](std::stop_token st) {
        std::stop_callback cbk(st, [&] { cb++; });
        while (!st.stop_requested())
          std::this_thread::yield();
      });
      jt.request_stop();
    }
    chk("thr.jthread_stop", cb.load() == 1);
  }
  {
    std::stop_source src;
    std::stop_token st = src.get_token();
    bool before = !st.stop_requested();
    bool req = src.request_stop();
    bool after = st.stop_requested();
    chk("thr.stop_token", before && req && after);
  }
  {
    static std::once_flag of;
    static std::atomic<int> calls{0};
    try {
      std::call_once(of, [] {
        calls++;
        throw std::runtime_error("once");
      });
    } catch (...) {
    }
    std::call_once(of, [] { calls++; });
    chk("thr.once_retry", calls.load() == 2);
  }
  {
    static std::atomic<int> tld{0};
    struct TL {
      ~TL() { tld++; }
    };
    std::thread([&] {
      thread_local TL tl;
      (void)tl;
    }).join();
    chk("thr.tls_dtor", tld.load() == 1);
  }
  {
    std::promise<std::string> p;
    auto sf = p.get_future().share();
    std::thread pv([&] { p.set_value("shared"); });
    pv.join();
    chk("thr.shared_future", sf.get() == "shared" && sf.get() == "shared");
  }
  {
    std::packaged_task<int()> task([] {
      throw std::logic_error("task");
      return 1;
    });
    auto tf = task.get_future();
    std::thread tt(std::move(task));
    tt.join();
    EXPECT_THROW("thr.packaged_exc", (void)tf.get(), std::logic_error);
  }
  {
    auto df = std::async(std::launch::deferred, [] { return 9; });
    chk("thr.async_deferred",
        df.wait_for(std::chrono::milliseconds(0)) == std::future_status::deferred && df.get() == 9);
  }
  {
    pid_t pid = fork();
    if (pid == 0) {
      std::set_terminate([] { _exit(99); });
      struct T {
        ~T() noexcept(false) { throw 2; }
      };
      try {
        T t;
        throw 1;
      } catch (...) {
      }
      _exit(0);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    chk("exc.terminate_on_dtor", WIFEXITED(status) && WEXITSTATUS(status) == 99);
  }
  {
    int depth = 0;
    try {
      try {
        throw std::runtime_error("r");
      } catch (...) {
        depth++;
        throw;
      }
    } catch (const std::runtime_error&) {
      depth++;
    }
    val("exc.rethrow_depth", depth);
  }
  chk("exc.current_outside_null", !std::current_exception());
  {
    auto ep = std::make_exception_ptr(std::range_error("range"));
    bool ok = false;
    try {
      std::rethrow_exception(ep);
    } catch (const std::range_error& e) {
      ok = std::strcmp(e.what(), "range") == 0;
    }
    chk("exc.make_ptr", ok);
  }
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  setenv("TZ", "UTC", 1);
  tzset();
  setenv("LC_ALL", "C", 1);
  setenv("LANG", "C", 1);
  printf("C122-BEGIN\n");
  section("locale", check_locale);
  section("iostream", check_iostream);
  section("filesystem", check_filesystem);
  section("regex", check_regex);
  section("chrono", check_chrono);
  section("string", check_string);
  section("thread", check_thread);
  printf("C122-END fails=%d\n", fails);
  return fails ? 1 : 0;
}
