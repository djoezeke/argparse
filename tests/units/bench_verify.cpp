// bench_verify.cpp - standalone verification + benchmark harness for argparse.hpp
//
// Build against any version of the header with -I<dir>. Modes:
//   bench_verify test                 behaviour transcript + assertions
//   bench_verify fuzz SEED COUNT      one hash per randomized parser/argv case
//   bench_verify case SEED INDEX      full transcript of one fuzz case
//   bench_verify bench [WORKLOAD]     latency, allocations, footprint
// Diff `test` and `fuzz` output between two header versions to show equivalence.
// Written in C++11 so the same file checks every language standard.
//
//   g++ -std=c++17 -O3 -DNDEBUG -I<dir> bench_verify.cpp -o bench_verify
//   g++ -std=c++17 -O1 -g -fsanitize=address,undefined -I<dir> bench_verify.cpp -o checked
//
// Checks of features the original header does not have are compiled only when
// the header defines ARGPARSE_HAS_CONVERTER.

#include "argparse.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <sstream>
#include <string>
#include <vector>

#if defined(ARGPARSE_CPLUSPLUS) && ARGPARSE_CPLUSPLUS < 201703L
using argparse::nullopt;
using argparse::optional;
using argparse::string_view;
#else
#include <optional>
#include <string_view>
using std::nullopt;
using std::optional;
using std::string_view;
#endif

#if defined(_WIN32)
static void setenv(const char *name, const char *value, int) { _putenv_s(name, value); }
static void unsetenv(const char *name) { _putenv_s(name, ""); }
#endif

// ---------------------------------------------------------------- alloc hook
static std::size_t g_allocs = 0, g_live = 0, g_peak = 0;
// AddressSanitizer brings its own allocator; counting is for benchmarks only.
#if defined(__SANITIZE_ADDRESS__) || defined(_LIBCPP_VERSION) // libc++.so frees with its own pairing
#define NO_ALLOC_HOOK
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define NO_ALLOC_HOOK
#endif
#endif
#ifndef NO_ALLOC_HOOK
static void *hooked_alloc(std::size_t n)
{
    void *p = std::malloc(n + 16);
    if (!p)
        throw std::bad_alloc();
    *static_cast<std::size_t *>(p) = n;
    ++g_allocs;
    g_live += n;
    if (g_live > g_peak)
        g_peak = g_live;
    return static_cast<char *>(p) + 16;
}
static void hooked_free(void *p) noexcept
{
    if (!p)
        return;
    char *base = static_cast<char *>(p) - 16;
    g_live -= *reinterpret_cast<std::size_t *>(base);
    std::free(base);
}
void *operator new(std::size_t n) { return hooked_alloc(n); }
void *operator new[](std::size_t n) { return hooked_alloc(n); }
void operator delete(void *p) noexcept { hooked_free(p); }
void operator delete[](void *p) noexcept { hooked_free(p); }
void operator delete(void *p, std::size_t) noexcept { hooked_free(p); }
void operator delete[](void *p, std::size_t) noexcept { hooked_free(p); }
#endif

typedef argparse::ArgumentParser Parser;
typedef Parser::Namespace NS;
typedef Parser::Argument Arg;

// ---------------------------------------------------------------- helpers
static std::string g_out;
static int g_failures = 0;

static void out(const std::string &s)
{
    g_out += s;
    g_out += '\n';
}
static std::string num(long long v)
{
    std::ostringstream o;
    o << v;
    return o.str();
}
#define CHECK(cond)                                                       \
    do                                                                    \
    {                                                                     \
        if (!(cond))                                                      \
        {                                                                 \
            ++g_failures;                                                 \
            std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #cond); \
        }                                                                 \
    } while (0)

struct Argv
{
    std::vector<std::string> strings;
    std::vector<char *> ptrs;
    explicit Argv(const std::vector<std::string> &tokens) : strings(tokens)
    {
        strings.insert(strings.begin(), "prog");
        for (std::size_t i = 0; i < strings.size(); ++i)
            ptrs.push_back(&strings[i][0]);
        ptrs.push_back(nullptr);
    }
    int argc() const { return static_cast<int>(strings.size()); }
    char **argv() { return ptrs.data(); }
};
typedef std::vector<std::string> Tokens;

static std::string describe(const std::exception &e)
{
    std::string s = "EXC ";
    if (dynamic_cast<const argparse::UnknownSubcommandError *>(&e))
        s += "UnknownSubcommandError token=" + dynamic_cast<const argparse::UnknownSubcommandError &>(e).token();
    else if (dynamic_cast<const argparse::HelpError *>(&e))
        s += std::string("HelpError hidden=") + (dynamic_cast<const argparse::HelpError &>(e).show_hidden() ? "1" : "0");
    else if (dynamic_cast<const argparse::RequiredIfError *>(&e))
        s += "RequiredIfError";
    else if (dynamic_cast<const argparse::RequiredError *>(&e))
        s += "RequiredError";
    else if (dynamic_cast<const argparse::ParseError *>(&e))
        s += "ParseError";
    else if (dynamic_cast<const argparse::UsageError *>(&e))
        s += "UsageError";
    else if (dynamic_cast<const argparse::ArgumentError *>(&e))
        s += "ArgumentError";
    else
        s += "std::exception";
    if (const argparse::ArgumentError *a = dynamic_cast<const argparse::ArgumentError *>(&e))
        s += std::string(" code=") + argparse::error_code_name(a->code());
    s += " what=";
    s += e.what();
    return s;
}
#define TRY_OUT(stmt)                 \
    do                                \
    {                                 \
        try                           \
        {                             \
            stmt;                     \
        }                             \
        catch (const std::exception &e) \
        {                             \
            out(describe(e));         \
        }                             \
    } while (0)

static std::string join(const std::vector<std::string> &v)
{
    std::string s = "[";
    for (std::size_t i = 0; i < v.size(); ++i)
        s += (i ? "|" : "") + v[i];
    return s + "]";
}

static std::string fmt(double d)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.17g", d);
    return buf;
}

enum class Colour
{
    Red,
    Green
};
enum SmallEnum : unsigned char
{
    SmallA
};

// ---------------------------------------------------------------- conversion matrix
template <typename T>
static std::string render(const T &v)
{
    std::ostringstream o;
    o << v;
    return o.str();
}
static std::string render(const double &v) { return fmt(v); }
static std::string render(const float &v) { return fmt(v); }
static std::string render(const long double &v) { return fmt(static_cast<double>(v)); }
static std::string render(const signed char &v) { return num(v); }
static std::string render(const unsigned char &v) { return num(v); }
static std::string render(const Colour &v) { return num(static_cast<int>(v)); }
static std::string render(const SmallEnum &v) { return num(static_cast<int>(v)); }

template <typename T>
static void conv(const NS &ns, const char *type)
{
    std::string line = std::string("  ") + type + ": ";
    try
    {
        line += "get=" + render(ns.get<T>("v"));
    }
    catch (const std::exception &e)
    {
        line += describe(e);
    }
    const optional<T> maybe = ns.get_if<T>("v");
    line += maybe.has_value() ? " get_if=" + render(*maybe) : std::string(" get_if=none");
    try
    {
        line += " get_or=" + render(ns.get_or<T>("v", T()));
    }
    catch (const std::exception &e)
    {
        line += describe(e);
    }
    try
    {
        const std::vector<T> all = ns.getlist<T>("v");
        line += " n=" + num(static_cast<long long>(all.size()));
    }
    catch (const std::exception &e)
    {
        line += describe(e);
    }
    out(line);
}

static void conversion_matrix()
{
    static const char *values[] = {
        "", "+", "-", "++1", "+-5", "-+5", "+5", "-5", "5", " 5", "5 ", "0x1A", "007", "-0", "+0",
        "9223372036854775807", "9223372036854775808", "-9223372036854775808", "-9223372036854775809",
        "18446744073709551615", "18446744073709551616", "99999999999999999999999",
        "127", "128", "-128", "-129", "255", "256", "32767", "32768", "65535", "65536",
        "2147483647", "2147483648", "-2147483648", "-2147483649", "4294967295", "4294967296",
        "1.5", "-2.25", "1e3", "1E-3", "inf", "-inf", "+inf", "nan", "infinity", ".5", "5.", "1e999",
        "1.5x", "abc", "true", "TRUE", "True", "yes", "YES", "on", "ON", "off", "Off", "no", "false",
        "FALSE", "0", "1", "2", "a", "ab", "12abc", "--", "- 1", "1 2"};
    for (std::size_t i = 0; i < sizeof values / sizeof *values; ++i)
    {
        Parser p("conv");
        p.add_argument("v").nargs('*');
        Argv a(Tokens{"--", values[i]});
        const NS &ns = p.parse_args(a.argc(), a.argv());
        out(std::string("value <") + values[i] + ">");
        conv<bool>(ns, "bool");
        conv<char>(ns, "char");
        conv<signed char>(ns, "schar");
        conv<unsigned char>(ns, "uchar");
        conv<short>(ns, "short");
        conv<unsigned short>(ns, "ushort");
        conv<int>(ns, "int");
        conv<unsigned>(ns, "uint");
        conv<long>(ns, "long");
        conv<unsigned long>(ns, "ulong");
        conv<long long>(ns, "llong");
        conv<unsigned long long>(ns, "ullong");
        conv<float>(ns, "float");
        conv<double>(ns, "double");
        conv<long double>(ns, "ldouble");
        conv<std::string>(ns, "string");
        conv<Colour>(ns, "enum");
        conv<SmallEnum>(ns, "uenum");
        out(std::string("  cstr=") + ns.get<const char *>("v"));
        const string_view sv = ns.get<string_view>("v");
        out("  view=" + std::string(sv.data(), sv.size()));
        TRY_OUT(const optional<int> o = ns.get<optional<int> >("v");
                out("  opt=" + (o.has_value() ? num(*o) : std::string("none"))));
        const optional<optional<int> > oo = ns.get_if<optional<int> >("v");
        out(std::string("  optopt=") + (oo.has_value() ? "some" : "none"));
    }
}

// ---------------------------------------------------------------- feature tests
static void dump_ns(const NS &ns, const std::vector<std::string> &dests)
{
    for (std::size_t i = 0; i < dests.size(); ++i)
    {
        const std::string &d = dests[i];
        std::string line = "  " + d + ": has=" + (ns.has(d) ? "1" : "0") + (ns.contains(d) ? "1" : "0") +
                           (ns.is_registered(d) ? "1" : "0") + " provided=" + (ns.provided(d) ? "1" : "0");
        try
        {
            line += " values=" + join(ns.raw_values(d));
        }
        catch (const std::exception &e)
        {
            line += " " + describe(e);
        }
        out(line);
    }
    out(std::string("  sub=") + (ns.has_subcommand() ? ns.subcommand() : std::string("-")));
    if (!ns.has_subcommand())
        TRY_OUT(ns.subcommand_namespace());
}

static void build_tool(Parser &p)
{
    p.epilog("Epilog text that is long enough to be wrapped by the formatter because it keeps going and going.");
    p.add_argument("-v", "--verbose").action("count").help("increase verbosity");
    p.add_argument("-q", "--quiet").action("store_true").help("say less");
    p.add_argument("--no-color").action("store_false").help("disable colour");
    p.add_argument("-n", "--num").default_value(4).help("a number").check(argparse::BuiltinValidators::in_range(0, 100), "num must be 0..100");
    p.add_argument("-m", "--mode").choices({"fast", "slow"}).default_value("fast").help("mode");
    p.add_argument("-I", "--include").action("append").metavar("DIR").help("include dir");
    p.add_argument("-p", "--pair").nargs(2).metavar("X").help("two values");
    p.add_argument("-o", "--opt").nargs('?').implicit_value("imp").default_value("def").help("optional value");
    p.add_argument("--ratio").default_value(0.5).help("ratio");
    p.add_argument("--token").env("BV_TOKEN").help("token from env");
    p.add_argument("--secret").hidden().default_value("s").help("hidden one");
    p.add_argument("--level").nargs(argparse::Nargs::range(1, 3));
    p.add_argument("--hy").allow_hyphen_values().default_values({"a", "b"});
    p.add_argument("input").help("input file");
    p.add_argument("extra").nargs('*').help("more files");
}
static const std::vector<std::string> &tool_dests()
{
    static const std::vector<std::string> d = {"help", "help_all", "verbose", "quiet", "no_color", "num", "mode",
                                               "include", "pair", "opt", "ratio", "token", "secret", "level",
                                               "hy", "input", "extra", "nope"};
    return d;
}

static void run_one(Parser &p, const Tokens &t, const std::vector<std::string> &dests)
{
    std::string head = ">>";
    for (std::size_t i = 0; i < t.size(); ++i)
        head += " {" + t[i] + "}";
    out(head);
    {
        Argv a(t);
        const Parser::ParseResult r = p.try_parse_args(a.argc(), a.argv());
        out(std::string(" try code=") + argparse::error_code_name(r.code) + " ok=" + (r ? "1" : "0") + " err=" + r.error());
        if (r)
        {
            dump_ns(*r, dests);
            CHECK(r->has("help"));
            CHECK(&r.value() == r.namespace_ptr);
        }
        else
        {
            TRY_OUT(r.value());
        }
    }
    {
        Argv a(t);
        TRY_OUT(const NS &ns = p.parse_known_args(a.argc(), a.argv()); dump_ns(ns, dests);
                out(" unknown=" + join(p.unknown_args()) + " opts=" + join(p.unknown_options()) +
                    " pos=" + join(p.unknown_positionals()));
                const Parser::UnknownArguments u = p.unknown(); out(" u=" + join(u.options) + join(u.positionals)));
    }
    {
        Argv a(t);
        const Parser::ParseResult r = p.try_parse_known_args(a.argc(), a.argv());
        out(std::string(" tryknown code=") + argparse::error_code_name(r.code) + " err=" + r.error());
    }
}

static void feature_tests()
{
    Parser p("tool", "A tool that does things, described at enough length that wrapping applies to it for sure.");
    build_tool(p);
    const std::vector<Tokens> cases = {
        {},
        {"in"},
        {"in", "a", "b"},
        {"-v", "-v", "-vv", "in"},
        {"-qv", "in"},
        {"--quiet=1", "in"},
        {"-q=1", "in"},
        {"--no-color", "in"},
        {"-n", "7", "in"},
        {"-n7", "in"},
        {"-n=7", "in"},
        {"--num=7", "in"},
        {"--num", "101", "in"},
        {"--num", "-1", "in"},
        {"--num"},
        {"--num", "--quiet", "in"},
        {"-n=", "9", "in"},
        {"--num=", "in"},
        {"-m", "slow", "in"},
        {"-m", "medium", "in"},
        {"-I", "a", "-Ib", "--include=c", "in"},
        {"-p", "1", "2", "in"},
        {"-p", "1", "in"},
        {"-p", "1"},
        {"-o", "in"},
        {"in", "-o"},
        {"-o", "val", "in"},
        {"--ratio", "1e3", "in"},
        {"--level", "1", "2", "3", "4"},
        {"--hy", "-weird", "in"},
        {"--hy", "--", "in"},
        {"--", "-q", "--num"},
        {"-5", "in"},
        {"in", "-3.5e2"},
        {"-", "x"},
        {"--unknown", "in"},
        {"--unknown=3", "in"},
        {"--unknown", "value"},
        {"--verbos", "in"},
        {"-z", "in"},
        {"-qzv", "in"},
        {"-h"},
        {"--help"},
        {"--help-all"},
        {"-vh", "in"},
        {"--token", "cli", "in"},
        {"this-is-a-rather-long-input-file-name-beyond-sso.txt", "--include", "/a/very/long/include/path/here"},
    };
    for (std::size_t i = 0; i < cases.size(); ++i)
        run_one(p, cases[i], tool_dests());

    setenv("BV_TOKEN", "from-env", 1);
    run_one(p, Tokens{"in"}, tool_dests());
    run_one(p, Tokens{"--token", "cli", "in"}, tool_dests());
    p.env_prefix("BV_");
    Parser pre("pre");
    pre.env_prefix("BV_");
    pre.add_argument("--token").env("TOKEN").required();
    run_one(pre, Tokens{}, {"token"});
    unsetenv("BV_TOKEN");
    run_one(pre, Tokens{}, {"token"});

    // help, usage, errors
    out(p.format_help());
    out(p.format_help(true));
    out(p.format_help(false));
    out(p.format_usage());
    {
        std::ostringstream o;
        p.print_help(o);
        p.print_usage(o);
        out(o.str());
    }
    {
        Argv a(Tokens{"--help-all"});
        const Parser::ParseResult r = p.try_parse_args(a.argc(), a.argv());
        CHECK(!r && r.code == argparse::ErrorCode::HelpRequested);
        out("after help-all:");
        out(p.format_help());
    }
    out(p.format_error(argparse::ParseError("boom")));

    // completion
    TRY_OUT(out(p.generate_completion_script("BaSh")));
    TRY_OUT(out(p.generate_completion_script("zsh")));
    TRY_OUT(out(p.generate_completion_script("fish")));
    TRY_OUT(out(p.generate_completion_script("pwsh")));
    TRY_OUT(out(p.generate_completion_script("powershell")));
    TRY_OUT(out(p.generate_completion_script("tcsh")));
    out(p.generate_completion_script(Parser::Shell::Bash));

    // setters / getters
    p.program("renamed").usage("custom usage").description("new description").epilog("e");
    out(p.program() + "/" + p.usage() + "/" + p.description() + "/" + p.epilog());
    p.program() += "!";
    p.usage().clear();
    out(p.format_usage());
    const Parser &cp = p;
    out(cp.description());
    out(cp.get_formatter().program() + "|" + cp.get_formatter().description() + "|" + cp.get_formatter().epilog());

    // move semantics keep groups working
    {
        Parser a("mv");
        Parser::ArgumentGroup &g = a.add_argument_group("grp", "group description");
        g.add_argument("--one");
        Parser b(std::move(a));
        b.add_argument("--zzz");
        Parser c("other");
        c = std::move(b);
        run_one(c, Tokens{"--one", "1", "--zzz", "2"}, {"one", "zzz"});
        out(c.format_help());
    }
}

static void registration_errors()
{
    Parser p("reg");
    p.add_argument("--dup");
    p.add_argument("pos");
    TRY_OUT(p.add_argument(""));
    TRY_OUT(p.add_argument("-"));
    TRY_OUT(p.add_argument("--"));
    TRY_OUT(p.add_argument("--a=b"));
    TRY_OUT(p.add_argument("-ab"));
    TRY_OUT(p.add_argument("--dup"));
    TRY_OUT(p.add_argument("-d", "--dup"));
    TRY_OUT(p.add_argument("--pos"));
    TRY_OUT(p.add_argument("pos"));
    TRY_OUT(p.add_argument("a", "b"));
    TRY_OUT(p.add_argument("--ok", "bad"));
    TRY_OUT(p.add_argument("--ok", ""));
    TRY_OUT(p.add_argument("-x", "--dest-x"));
    TRY_OUT(p.add_argument("dest_x"));
    TRY_OUT(p.add_argument("--h").action("nonsense"));
    TRY_OUT(p.add_argument("--i").nargs('x'));
    TRY_OUT(p.add_argument("--j").env(""));
    TRY_OUT(p.add_argument("--k").check(nullptr));
    TRY_OUT(p.add_argument("--l").depends_on(""));
    TRY_OUT(p.add_argument("--m").conflicts_with(""));
    TRY_OUT(p.add_subcommand(""));
    TRY_OUT(p.add_subcommand("-x"));
    TRY_OUT(p.add_subcommand(std::initializer_list<std::string>{}));
    TRY_OUT(p.add_subcommand_alias("a", "missing"));
    p.add_subcommand({"build", "b"}, "Build it");
    TRY_OUT(p.add_subcommand_alias("", "build"));
    TRY_OUT(p.add_subcommand_alias("-b", "build"));
    TRY_OUT(p.add_subcommand_alias("b", "build"));
    TRY_OUT(p.add_subcommand_alias("build", "build"));
    CHECK(&p.add_subcommand("b") == &p.add_subcommand("build", "Build it"));
    Arg &x = p.add_argument("-y", "--long-name", "--second");
    out(x.dest() + " " + join(x.option_names()));
#if defined(ARGPARSE_HAS_MOVE_ONLY_FUNCTION) && ARGPARSE_HAS_MOVE_ONLY_FUNCTION
    Arg copy; // C++23: Argument is move-only, so there is no copy to make; a free-standing one stands in
#else
    Arg copy = x; // Argument stays copyable
#endif
    copy.help("changed copy");
    out(p.format_help());

    // validators that throw
    Parser v("val");
    v.add_argument("--t").check([](const std::string &) -> bool
                                { throw std::runtime_error("inner"); });
    v.add_argument("--u").check([](const std::string &) -> bool
                                { throw 7; });
    v.add_argument("--w").check([](const std::string &) -> bool
                                { throw argparse::ParseError("mine"); });
    v.add_argument("--m").check([](const std::string &s)
                                { return s != "x"; }).check(&argparse::BuiltinValidators::not_empty, "empty!");
    run_one(v, Tokens{"--t", "1"}, {"t"});
    run_one(v, Tokens{"--u", "1"}, {"u"});
    run_one(v, Tokens{"--w", "1"}, {"w"});
    run_one(v, Tokens{"--m", "x"}, {"m"});
    run_one(v, Tokens{"--m="}, {"m"});
    run_one(v, Tokens{"--m", ""}, {"m"});
}

static void relation_tests()
{
    Parser p("rel");
    p.add_argument("--a").depends_on("b");
    p.add_argument("--b");
    p.add_argument("--c").requires_all({"--a", "d"});
    p.add_argument("--d").action("store_true");
    p.add_argument("--e").conflicts_with("--f");
    p.add_argument("--f").default_value("1");
    p.add_argument("--g").depends_on("missing");
    Parser::ArgumentGroup &ex = p.add_mutually_exclusive_group();
    ex.add_argument("--x").action("store_true");
    ex.add_argument("--y").action("store_true");
    Parser::ArgumentGroup &one = p.add_mutually_exclusive_group(true);
    one.add_argument("--s").action("store_true");
    one.add_argument("--t").action("store_true");
    Parser::ArgumentGroup &any = p.add_argument_group("any of").required();
    any.add_argument("--u").action("store_true");
    any.add_argument("--w").action("store_true");
    CHECK(any.title() == "any of");
    const std::vector<Tokens> cases = {
        {}, {"--s"}, {"--s", "--u"}, {"--s", "--t", "--u"}, {"--s", "--u", "--x", "--y"},
        {"--s", "--u", "--a", "1"}, {"--s", "--u", "--b", "1"}, {"--s", "--u", "--c", "1"},
        {"--s", "--u", "--c", "1", "--a", "1", "--b", "2", "--d"}, {"--s", "--u", "--e", "1"},
        {"--s", "--u", "--e", "1", "--f", "2"}};
    for (std::size_t i = 0; i < cases.size(); ++i)
        run_one(p, cases[i], {"a", "b", "c", "d", "e", "f", "g", "x", "y", "s", "t", "u", "w"});

    Parser::ArgumentGroup g("t");
    typedef Parser::GroupCardinality C;
    const C all[] = {C::All, C::AtMostOne, C::ExactlyOne, C::AtLeastOne};
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 4; ++k)
        {
            g.cardinality(all[i]);
            if (k == 0)
                g.exclusive();
            else if (k == 1)
                g.exclusive(false);
            else if (k == 2)
                g.required();
            else
                g.required(false);
            out("card " + num(static_cast<int>(g.cardinality())));
        }

    Parser bad("bad");
    bad.add_argument("--a").requires_all({"nothing"});
    bad.add_argument("--b").conflicts_with("nothing");
    run_one(bad, Tokens{"--a", "1"}, {"a"});
    run_one(bad, Tokens{"--b", "1"}, {"b"});

    Parser inter("inter");
    int calls = 0;
    inter.add_argument("--need").required().help("needed");
    inter.add_argument("file");
    inter.add_argument("--also").required();
    inter.interactive([&calls](const Arg &a) -> optional<std::string>
                      {
                          ++calls;
                          if (a.dest() == "need")
                              return std::string("typed");
                          if (a.dest() == "also")
                              return std::string("");
                          return nullopt; });
    run_one(inter, Tokens{"f"}, {"need", "file", "also"});
    out("calls " + num(calls));
    inter.interactive(false);
    run_one(inter, Tokens{"f"}, {"need", "file", "also"});
}

static void subcommand_tests()
{
    Parser p("git", "vcs");
    p.add_argument("-C").metavar("PATH").default_value(".");
    Parser &remote = p.add_subcommand({"remote", "rm"}, "manage remotes");
    Parser &add = remote.add_subcommand("add", "add remote");
    add.add_argument("name");
    add.add_argument("url");
    add.add_argument("-f", "--fetch").action("store_true");
    p.add_subcommand("status", "show status").add_argument("--short").action("store_true");
    const std::vector<std::string> dests = {"C", "help"};
    const std::vector<Tokens> cases = {
        {}, {"status"}, {"status", "--short"}, {"remote"}, {"rm", "add", "o", "u", "-f"},
        {"-C", "/tmp", "remote", "add", "origin", "https://example.com/a/long/url/repo.git"},
        {"remote", "add", "o"}, {"remot"}, {"statsu"}, {"zzzzzz"}, {"remote", "ad"},
        {"status", "--bogus"}, {"status", "extra"}, {"remote", "add", "--help"}, {"status", "--", "x"}};
    for (std::size_t i = 0; i < cases.size(); ++i)
    {
        run_one(p, cases[i], dests);
        Argv a(cases[i]);
        const Parser::ParseResult r = p.try_parse_known_args(a.argc(), a.argv());
        const NS *ns = r.namespace_ptr;
        while (ns && ns->has_subcommand())
        {
            out(" -> " + ns->subcommand());
            ns = &ns->subcommand_namespace();
            dump_ns(*ns, {"C", "name", "url", "fetch", "short"});
        }
    }
    // copies are deep and survive re-parsing
    {
        Argv a(Tokens{"remote", "add", "n1", "u1"});
        const NS &live = p.parse_args(a.argc(), a.argv());
        NS copy = live;
        NS assigned;
        assigned = live;
        Argv b(Tokens{"status", "--short"});
        p.parse_args(b.argc(), b.argv());
        CHECK(copy.subcommand() == "remote");
        CHECK(copy.subcommand_namespace().subcommand_namespace().get<std::string>("name") == "n1");
        CHECK(assigned.subcommand_namespace().subcommand_namespace().get<std::string>("url") == "u1");
        CHECK(live.subcommand() == "status");
        NS moved = std::move(copy);
        CHECK(moved.subcommand() == "remote");
        assigned = moved;
        assigned = *&assigned;
        CHECK(assigned.subcommand() == "remote");
        NS empty;
        assigned = empty;
        CHECK(!assigned.has_subcommand());
        out(add.format_help());
        out(remote.format_usage());
    }
    p.require_subcommand();
    run_one(p, Tokens{}, dests);
    out(p.format_help());
    out(p.generate_completion_script("zsh"));
    out(p.generate_completion_script("bash"));
    p.default_subcommand("status");
    run_one(p, Tokens{}, dests);
    run_one(p, Tokens{"--short"}, dests);
    run_one(p, Tokens{"whatever", "--short"}, dests);
    p.default_subcommand("nope");
    run_one(p, Tokens{}, dests);
    run_one(p, Tokens{"whatever"}, dests);

    Parser q("mixed");
    q.add_argument("first");
    q.add_subcommand("go").add_argument("--n");
    run_one(q, Tokens{"go", "--n", "1"}, {"first"});
    run_one(q, Tokens{"f", "go"}, {"first"});
    run_one(q, Tokens{"f"}, {"first"});

    Parser k("known");
    k.add_subcommand("go").add_argument("--n");
    Argv a(Tokens{"--top", "v", "go", "--sub", "w", "stray"});
    TRY_OUT(k.parse_known_args(a.argc(), a.argv()));
    out(join(k.unknown_args()) + join(k.unknown_options()) + join(k.unknown_positionals()));
    Argv b(Tokens{"go", "--sub", "w"});
    TRY_OUT(k.parse_known_args(b.argc(), b.argv()));
    out(join(k.unknown_args()) + join(k.unknown_options()) + join(k.unknown_positionals()));
    // argc == 0
    Parser z("z");
    z.add_subcommand("d").add_argument("--q").default_value(1);
    z.default_subcommand("d");
    TRY_OUT(const NS &ns = z.parse_args(0, nullptr); out("argc0 " + ns.subcommand()));
    Parser anon;
    Argv c(Tokens{});
    anon.parse_args(c.argc(), c.argv());
    out(anon.program() + "|" + anon.format_usage());
}

static void formatter_tests()
{
    typedef argparse::HelpFormatter F;
    F f(60, "fmt");
    f.description("Description words that should wrap across more than one line when the width is small.")
        .epilog("Epilog.")
        .prefix_info("PREFIX")
        .suffix_info("SUFFIX")
        .usage("fmt [options]");
    argparse::Section &s = f.add_section("Zeta", "zeta description", F::Section::Type::Notes);
    s.add_item("--very-long-option-name-that-overflows", "VALUE", "help for it that is long enough to wrap onto the next line", true);
    s.add_item("-s", "", "short");
    s.add_item("-t", "T", "");
    s.add_text("free text\n\nwith paragraphs and a fairly long second paragraph that needs wrapping").add_example("fmt -s", "run it");
    s.add_example("fmt -t", "");
    f.add_section("Alpha").add_text("a");
    CHECK(&f.get_section("Zeta") == &s);
    f.get_section("Gamma", "new").add_text("g");
    f.add_section("Hidden").visible(false);
    CHECK(!f.get_section("Hidden").visible());
    out(s.title() + s.description() + num(static_cast<int>(s.type())) + num(s.visible()));
    const F::Format formats[] = {F::Format::Plain, F::Format::Colored, F::Format::Markdown, F::Format::Compact};
    const argparse::ColorTheme themes[] = {argparse::ColorTheme(), argparse::ColorTheme::nord(),
                                           argparse::ColorTheme::monokai(), argparse::ColorTheme::dracula()};
    for (int i = 0; i < 4; ++i)
    {
        f.format(formats[i]);
        for (int t = 0; t < 4; ++t)
        {
            f.color_theme(themes[t]);
            out(f.format_help());
            out(f.format_usage());
            out(f.format_section(s));
            out(f.colorize("c", argparse::Color::Red));
            out(f.hyperlink("link", "https://example.com"));
        }
    }
    f.format(F::Format::Colored).use_color(false);
    out(f.format_help());
    f.use_color(true).sort_sections(true).line_separator('=', 20);
    out(f.format_help());
    f.format(F::Format::Markdown);
    out(f.format_help());
    f.format(F::Format::Plain).line_separator("~~~");
    out(f.format_help());
    f.line_separator(std::string()).line_separator('-', -1);
    argparse::Alignment al;
    al.indent_size = 4;
    al.wrap_help_text = false;
    al.option_width = 10;
    f.alignment(al);
    out(f.format_help());
    f.alignment().wrap_help_text = true;
    f.alignment().max_help_position = 100;
    f.width(30);
    out(f.format_help());
    const F &cf = f;
    out(num(cf.width()) + num(cf.alignment().indent_size) + num(cf.color_theme().enabled) + cf.usage() + cf.epilog() +
        cf.description() + cf.program());
    f.color_theme().enabled = false;
    out(f.wrap_text("one two three four five six seven eight nine ten eleven", 2));
    out(num(static_cast<long long>(F::visible_length("\033[31mred\033[0m \033]8;;u\033\\l\033]8;;\033\\"))));
    F::Table table;
    out(table.format(al));
    table.add_row({"a", "bbbbbbb", "c"});
    table.add_row({"aaaaaaa", "b"});
    table.add_row({});
    out(table.format(al));

    Parser p("colored");
    p.add_argument("--req").required().help("required one").choices({"a", "b"});
    p.formatter().format(F::Format::Colored);
    out(p.format_help());
    F mine(50, "x");
    mine.format(F::Format::Compact);
    mine.add_section("mine").add_text("kept");
    p.formatter(mine);
    out(p.format_help());
}

static void misc_tests()
{
    using argparse::BuiltinValidators;
    using argparse::Nargs;
    static_assert(Nargs::exactly(2).min() == 2, "constexpr");
    static_assert(Nargs::range(3, 1).max() == 3, "constexpr");
    static_assert(Nargs::zero_or_more().unbounded(), "constexpr");
    static_assert(Nargs() == Nargs::exactly(1), "constexpr");
    static_assert(Nargs::optional() != Nargs::none(), "constexpr");
    CHECK(Nargs::one_or_more().min() == 1);
    CHECK(BuiltinValidators::is_dir("."));
    CHECK(!BuiltinValidators::is_file("."));
    CHECK(BuiltinValidators::is_file("/etc/hosts"));
    CHECK(!BuiltinValidators::is_file("/etc/hosts/"));
    CHECK(!BuiltinValidators::is_dir("/etc/hosts"));
    CHECK(BuiltinValidators::exists("/dev/null"));
    CHECK(!BuiltinValidators::is_file("/dev/null"));
    CHECK(!BuiltinValidators::exists(""));
    CHECK(!BuiltinValidators::exists("/no/such/path"));
    CHECK(BuiltinValidators::one_of({"a", "b"})("b"));
    CHECK(!BuiltinValidators::one_of({"a", "b"})("c"));
    CHECK(BuiltinValidators::in_range(1.0, 2.0)("1.5"));
    CHECK(!BuiltinValidators::in_range(1, 2)("1.5"));
    CHECK(!BuiltinValidators::in_range<unsigned>(1, 2)("-1"));
    const argparse::RangeValidator<long> rv = {-5, 5};
    CHECK(rv("-5") && rv("+5") && !rv("6"));
    for (int c = -1; c <= 15; ++c) // the original's codes; later ones are not probed
        out(argparse::error_code_name(static_cast<argparse::ErrorCode>(c)));
    out(argparse::error_code_name(static_cast<argparse::ErrorCode>(99)));
    out(describe(argparse::ArgumentError("m")));
    out(describe(argparse::UsageError("m")));
    out(describe(argparse::RequiredError("m")));
    out(describe(argparse::RequiredIfError("m")));
    out(describe(argparse::UnknownSubcommandError("tok", "m")));
    out(describe(argparse::HelpError(true)));
    Parser::ParseResult empty;
    CHECK(!empty && empty.code == argparse::ErrorCode::None);

    // default_value / implicit_value stringification
    Parser p("s");
    p.add_argument("--a").default_value(true);
    p.add_argument("--b").default_value('c');
    p.add_argument("--c").default_value(static_cast<signed char>(65));
    p.add_argument("--d").default_value(static_cast<unsigned char>(66));
    p.add_argument("--e").default_value(static_cast<short>(-7));
    p.add_argument("--f").default_value(18446744073709551615ULL);
    p.add_argument("--g").default_value(-9223372036854775807LL);
    p.add_argument("--h").default_value(3.14159265);
    p.add_argument("--i").default_value(1e20f);
    p.add_argument("--j").default_value(std::string("str"));
    p.add_argument("--k").default_value(static_cast<const char *>(nullptr));
    p.add_argument("--l").default_value(1234567u);
    p.add_argument("--m").default_value(1234567L).implicit_value(-3).nargs('?');
    p.add_argument("--n").nargs('?').implicit_value(2.5);
    run_one(p, Tokens{"--m", "--n"}, {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n"});
    std::size_t two = 2;
    p.add_argument("--o").nargs(two);
    p.add_argument("--q").nargs(1, 2);
    p.add_argument("--r").nargs(2u);
    run_one(p, Tokens{"--o", "1", "2", "--q", "a", "b", "--r", "c", "d"}, {"o", "q", "r"});
}

#ifdef ARGPARSE_HAS_CONVERTER
struct Point
{
    int x, y;
};
enum class Fruit
{
    Apple,
    Pear
};
static optional<std::string> answer_from_function(const Arg &)
{
    return std::string("from-function");
}
namespace argparse
{
    template <>
    struct converter<Point>
    {
        static optional<Point> parse(const std::string &text)
        {
            Point p = {0, 0};
            if (std::sscanf(text.c_str(), "%d,%d", &p.x, &p.y) != 2)
                return optional<Point>();
            return optional<Point>(p);
        }
    };
    template <>
    struct converter<Fruit>
    {
        static optional<Fruit> parse(const std::string &text)
        {
            if (text == "apple")
                return Fruit::Apple;
            if (text == "pear")
                return Fruit::Pear;
            return optional<Fruit>();
        }
    };
}
#endif

static void reference_tests()
{
    Parser p("refs");
    p.add_argument("--v").default_value("a value long enough to leave the small buffer");
    Argv a((Tokens()));
    const NS &ns = p.parse_args(a.argc(), a.argv());
    const std::string &stored = ns.raw_values("v")[0];
    CHECK(&ns.get<const std::string &>("v") == &stored);
    CHECK(ns.get<const char *>("v") == stored.c_str());
    CHECK(ns.get<string_view>("v").data() == stored.data());
    const std::string fallback = "fallback";
    CHECK((&ns.get_or<const std::string &>("v", fallback) == &stored));
    CHECK((&ns.get_or<const std::string &>("absent", fallback) == &fallback));
}

static void extension_tests()
{
#ifdef ARGPARSE_HAS_CONVERTER
    Parser p("ext", "", "", false); // no built-in help
    p.add_argument("-h", "--host").default_value("localhost");
    p.add_argument("--at").action("append");
    p.add_argument("--fruit").default_value("pear");
    Argv a(Tokens{"-h", "example.org", "--at", "1,2", "--at", "3,4"});
    const NS &ns = p.parse_args(a.argc(), a.argv());
    CHECK(!ns.has("help"));
    CHECK(ns.get<std::string>("host") == "example.org");
    CHECK(ns.get<Point>("at").y == 2);
    CHECK(ns.getlist<Point>("at").at(1).x == 3);
    CHECK(ns.get_if<Point>("at").has_value());
    CHECK(!ns.get_if<Point>("host").has_value());
    CHECK(ns.get<Fruit>("fruit") == Fruit::Pear);
    const Point fallback = {9, 9};
    CHECK(ns.get_or<Point>("missing", fallback).x == 9);
    try
    {
        ns.get<Point>("host");
        CHECK(false);
    }
    catch (const argparse::ArgumentError &e)
    {
        CHECK(e.code() == argparse::ErrorCode::Conversion);
        CHECK(std::string(e.what()).find("argument 'host'") == 0);
    }
    Argv h(Tokens{"--help"});
    CHECK(p.try_parse_args(h.argc(), h.argv()).code == argparse::ErrorCode::UnknownOption);
    Parser &child = p.add_subcommand("c");
    child.add_argument("-h", "--height"); // children inherit add_help=false

    // a plain function or a captureless lambda is a handler, not `true`
    Parser q("handler");
    q.add_argument("--need").required();
    Argv none((Tokens()));
    q.interactive(answer_from_function);
    CHECK(q.parse_args(none.argc(), none.argv()).get<std::string>("need") == "from-function");
    q.interactive([](const Arg &) -> optional<std::string>
                  { return std::string("from-lambda"); });
    CHECK(q.parse_args(none.argc(), none.argv()).get<std::string>("need") == "from-lambda");
#endif
}

// ---------------------------------------------------------------- fuzz
struct Rng
{
    std::uint64_t s;
    explicit Rng(std::uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ULL + 1) {}
    std::uint32_t next()
    {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return static_cast<std::uint32_t>(s >> 11);
    }
    int range(int n) { return static_cast<int>(next() % static_cast<std::uint32_t>(n)); }
    bool chance(int pct) { return range(100) < pct; }
};
#define PICK(r, arr) (arr[(r).range(static_cast<int>(sizeof(arr) / sizeof *(arr)))])

static const char *kLong[] = {"--alpha", "--beta", "--gamma-ray", "--delta", "--verbose", "--output", "--num",
                              "--mode", "--file", "--x-y-z", "--alphabet", "--be"};
static const char *kShort[] = {"-a", "-b", "-c", "-v", "-o", "-n", "-m", "-x", "-5", "-d"};
static const char *kPos[] = {"input", "target", "rest", "pos-a", "alpha"};
static const char *kRef[] = {"alpha", "--beta", "-a", "gamma_ray", "gamma-ray", "--gamma-ray", "-v", "num",
                             "input", "rest", "nothing", "--verbose", "x_y_z"};
static const char *kValues[] = {"foo", "bar", "5", "10", "0", "-1", "", "true", "red", "a=b",
                                "a-rather-long-value-that-does-not-fit-in-the-small-buffer", "x y", "99"};
static const char *kWeird[] = {"--", "-", "-1", "-2.5", "-1e5", "-.5", "--zzz", "--zzz=1", "-z", "-z9",
                               "--alpah", "--verbos", "--=x", "-=", "--alpha=", "-a=", "---", "-5"};
static const char *kSub[] = {"build", "test", "run"};
static const char *kAlias[] = {"bd", "tst", "rn"};

struct Spec
{
    std::vector<std::string> names; // every option string registered
    std::vector<std::string> dests;
    std::vector<std::string> subs; // names and aliases
    std::vector<Spec> children;    // parallel to kSub
};

static bool g_friendly = false; // fewer constraints/junk: exercises success paths

static void random_argument(Rng &r, Parser &p, Parser::ArgumentGroup *g, Spec &spec)
{
    Arg *a = nullptr;
    try
    {
        if (r.chance(g_friendly ? 8 : 22))
        {
            const char *name = PICK(r, kPos);
            a = g ? &g->add_argument(name) : &p.add_argument(name);
        }
        else
        {
            const int form = r.range(4);
            const char *s = PICK(r, kShort);
            const char *l = PICK(r, kLong);
            if (form == 0)
                a = g ? &g->add_argument(s) : &p.add_argument(s);
            else if (form == 1)
                a = g ? &g->add_argument(l) : &p.add_argument(l);
            else if (form == 2)
                a = g ? &g->add_argument(s, l) : &p.add_argument(s, l);
            else
            {
                const char *l2 = PICK(r, kLong);
                const std::string first(l), second(l2);
                a = g ? &g->add_argument(first, second, s) : &p.add_argument(first, second, s);
            }
        }
    }
    catch (const std::exception &e)
    {
        out(describe(e));
        return;
    }
    spec.dests.push_back(a->dest());
    for (std::size_t i = 0; i < a->option_names().size(); ++i)
        spec.names.push_back(a->option_names()[i]);

    const int steps = r.range(4);
    for (int i = 0; i < steps; ++i)
    {
        try
        {
            int pick = r.range(15);
            if (g_friendly && (pick == 6 || pick == 7 || pick == 8 || (pick >= 11 && pick <= 13)) && r.chance(90))
                pick = 2;
            switch (pick)
            {
            case 0:
            {
                static const char *actions[] = {"store", "store_true", "store_false", "append", "count",
                                                "append", "count", "store_true", "help", "help_all", "bogus"};
                a->action(actions[r.range(!g_friendly && r.chance(5) ? 11 : 8)]);
                break;
            }
            case 1:
            {
                const int n = r.range(7);
                if (n == 0)
                    a->nargs(r.range(4));
                else if (n == 1)
                    a->nargs('?');
                else if (n == 2)
                    a->nargs('*');
                else if (n == 3)
                    a->nargs('+');
                else if (n == 4)
                    a->nargs(1, 3);
                else if (n == 5)
                    a->nargs(0, 2);
                else
                    a->nargs(argparse::Nargs::exactly(2));
                break;
            }
            case 2:
                if (r.chance(50))
                    a->default_value(PICK(r, kValues));
                else
                    a->default_value(r.range(20));
                break;
            case 3:
                if (r.chance(50))
                    a->default_values({"d1", "d2"});
                else
                    a->default_values({});
                break;
            case 4:
                a->implicit_value(PICK(r, kValues));
                break;
            case 5:
            {
                static const char *envs[] = {"FZ_A", "FZ_B", "FZ_EMPTY", "FZ_UNSET"};
                a->env(PICK(r, envs));
                break;
            }
            case 6:
                a->choices({"foo", "bar", "red", "5"});
                break;
            case 7:
            {
                const int k = r.range(3);
                if (k == 0)
                    a->check(&argparse::BuiltinValidators::not_empty, r.chance(50) ? "must not be empty" : "");
                else if (k == 1)
                    a->check(argparse::BuiltinValidators::in_range(0, 10));
                else
                    a->check(argparse::BuiltinValidators::one_of({"foo", "10", "true"}), "nope");
                break;
            }
            case 8:
                a->required(r.chance(70));
                break;
            case 9:
                a->hidden(r.chance(70));
                a->help("some help text");
                break;
            case 10:
                a->allow_hyphen_values(r.chance(70));
                break;
            case 11:
                a->depends_on(PICK(r, kRef));
                break;
            case 12:
                a->conflicts_with(PICK(r, kRef));
                break;
            case 13:
                a->requires_all({PICK(r, kRef), PICK(r, kRef)});
                break;
            default:
                a->metavar("MV").help("help with 'quotes' and \"more\"");
                break;
            }
        }
        catch (const std::exception &e)
        {
            out(describe(e));
        }
    }
}

static void random_parser(Rng &r, Parser &p, Spec &spec, int depth)
{
    spec.dests.push_back("help");
    spec.names.push_back("-h");
    spec.names.push_back("--help");
    spec.names.push_back("--help-all");
    const int n = r.range(depth ? 4 : 7);
    for (int i = 0; i < n; ++i)
        random_argument(r, p, nullptr, spec);
    if (r.chance(g_friendly ? 12 : 25))
    {
        Parser::ArgumentGroup &g = r.chance(50) ? p.add_argument_group("G", "a group")
                                                : p.add_mutually_exclusive_group(r.chance(30));
        g.cardinality(static_cast<Parser::GroupCardinality>(r.range(4)));
        const int m = 1 + r.range(3);
        for (int i = 0; i < m; ++i)
            random_argument(r, p, &g, spec);
    }
    if (depth < 2 && r.chance(depth ? 15 : 30))
    {
        const int m = 1 + r.range(3);
        spec.children.resize(static_cast<std::size_t>(m));
        for (int i = 0; i < m; ++i)
        {
            Parser &c = p.add_subcommand(kSub[i], "sub description");
            spec.subs.push_back(kSub[i]);
            if (r.chance(40))
            {
                p.add_subcommand_alias(kAlias[i], kSub[i]);
                spec.subs.push_back(kAlias[i]);
            }
            random_parser(r, c, spec.children[static_cast<std::size_t>(i)], depth + 1);
        }
        if (r.chance(25))
            p.require_subcommand();
        if (r.chance(20))
            p.default_subcommand(r.chance(80) ? kSub[r.range(m)] : "bogus");
    }
}

static Tokens random_tokens(Rng &r, const Spec &spec)
{
    Tokens t;
    const Spec *cur = &spec;
    const int n = r.range(11);
    for (int i = 0; i < n; ++i)
    {
        const int kind = r.range(100);
        const std::vector<std::string> &names = cur->names;
        if (g_friendly && kind >= 72 && kind < 84 && r.chance(93))
            t.push_back(PICK(r, kValues));
        else if (kind < 40 && !names.empty())
        {
            const std::string name = names[static_cast<std::size_t>(r.range(static_cast<int>(names.size())))];
            if (r.chance(88) && name.compare(0, 5, "--hel") != 0 && name != "-h")
            {
                if (name.size() == 2 && r.chance(25))
                {
                    std::string cluster = name;
                    if (r.chance(60))
                    {
                        const std::string other = names[static_cast<std::size_t>(r.range(static_cast<int>(names.size())))];
                        if (other.size() == 2 && other != "-h")
                            cluster += other[1];
                    }
                    if (r.chance(35))
                        cluster += r.chance(50) ? "=" : "";
                    if (r.chance(40))
                        cluster += PICK(r, kValues);
                    t.push_back(cluster);
                }
                else if (r.chance(15))
                    t.push_back(name + "=" + PICK(r, kValues));
                else
                    t.push_back(name);
            }
            else if (r.chance(30))
                t.push_back(name);
        }
        else if (kind < 72)
            t.push_back(PICK(r, kValues));
        else if (kind < 84)
            t.push_back(PICK(r, kWeird));
        else if (!cur->subs.empty())
        {
            const std::string s = cur->subs[static_cast<std::size_t>(r.range(static_cast<int>(cur->subs.size())))];
            if (r.chance(10))
                t.push_back(s + "x");
            else
            {
                t.push_back(s);
                for (int k = 0; k < 3; ++k)
                    if (s == kSub[k] || s == kAlias[k])
                        cur = &cur->children[static_cast<std::size_t>(k)];
            }
        }
        else
            t.push_back(PICK(r, kValues));
    }
    return t;
}

static void dump_tree(const NS &ns, const Spec &spec)
{
    dump_ns(ns, spec.dests);
    if (ns.has_subcommand())
        for (int k = 0; k < 3 && k < static_cast<int>(spec.children.size()); ++k)
            if (ns.subcommand() == kSub[k])
                dump_tree(ns.subcommand_namespace(), spec.children[static_cast<std::size_t>(k)]);
}

static void fuzz_case(std::uint64_t seed)
{
    Rng r(seed);
    g_friendly = seed % 2 == 0;
    Parser p(r.chance(90) ? "fz" : "", r.chance(30) ? "fuzz parser" : "");
    Spec spec;
    random_parser(r, p, spec, 0);
    if (r.chance(10))
        p.env_prefix("PF_");
    if (r.chance(8))
        p.interactive(Parser::InteractiveHandler([](const Arg &a) -> optional<std::string>
                      {
                          out("asked " + a.dest());
                          if (a.dest().size() % 2)
                              return std::string("foo");
                          return nullopt; }));

    const NS *held = nullptr;
    NS copy;
    const int rounds = 1 + (r.chance(35) ? 1 + r.range(3) : 0);
    for (int round = 0; round < rounds; ++round)
    {
        const Tokens t = random_tokens(r, spec);
        std::string head = ">>";
        for (std::size_t i = 0; i < t.size(); ++i)
            head += " {" + t[i] + "}";
        out(head);
        Argv a(t);
        const bool known = r.chance(35);
        if (r.chance(50))
        {
            const Parser::ParseResult res = known ? p.try_parse_known_args(a.argc(), a.argv())
                                                  : p.try_parse_args(a.argc(), a.argv());
            out(std::string("code=") + argparse::error_code_name(res.code) + " " + res.error());
            if (res)
                held = res.namespace_ptr;
        }
        else
        {
            try
            {
                held = known ? &p.parse_known_args(a.argc(), a.argv()) : &p.parse_args(a.argc(), a.argv());
                out("ok");
            }
            catch (const std::exception &e)
            {
                out(describe(e));
            }
        }
        if (held)
            dump_tree(*held, spec);
        out("unknown=" + join(p.unknown_args()) + join(p.unknown_options()) + join(p.unknown_positionals()));
        if (round > 0)
        {
            out("copy:");
            dump_tree(copy, spec);
        }
        else if (held)
            copy = *held;
    }
    if (r.chance(6))
    {
        TRY_OUT(out(p.format_help()));
        TRY_OUT(out(p.format_help(true)));
        out(p.format_usage());
        static const char *shells[] = {"bash", "zsh", "fish", "pwsh"};
        out(p.generate_completion_script(PICK(r, shells)));
    }
}

static std::uint64_t fnv(const std::string &s)
{
    std::uint64_t h = 1469598103934665603ULL;
    for (std::size_t i = 0; i < s.size(); ++i)
        h = (h ^ static_cast<unsigned char>(s[i])) * 1099511628211ULL;
    return h;
}

// ---------------------------------------------------------------- benchmarks
#if defined(_MSC_VER)
template <typename T>
static void keep(const T &v)
{
    static const volatile void *sink;
    sink = &v;
}
#else
template <typename T>
static void keep(const T &v)
{
    __asm__ __volatile__("" : : "g"(&v) : "memory");
}
#endif

static const char *g_only = nullptr; // bench NAME: run one workload
template <typename F>
static void measure(const char *name, F f)
{
    if (g_only && std::strcmp(g_only, name) != 0)
        return;
    typedef std::chrono::steady_clock Clock;
    f(); // warm up, populate reusable capacity
    f();
    const std::size_t a0 = g_allocs, l0 = g_live;
    g_peak = g_live;
    f();
    const std::size_t allocs = g_allocs - a0, peak = g_peak - l0;

    std::size_t iters = 1;
    for (;;)
    {
        const Clock::time_point t0 = Clock::now();
        for (std::size_t i = 0; i < iters; ++i)
            f();
        if (std::chrono::duration<double>(Clock::now() - t0).count() > 0.04)
            break;
        iters *= 2;
    }
    std::vector<double> samples;
    for (int b = 0; b < 15; ++b)
    {
        const Clock::time_point t0 = Clock::now();
        for (std::size_t i = 0; i < iters; ++i)
            f();
        samples.push_back(std::chrono::duration<double, std::nano>(Clock::now() - t0).count() / static_cast<double>(iters));
    }
    for (std::size_t i = 1; i < samples.size(); ++i)
        for (std::size_t j = i; j > 0 && samples[j] < samples[j - 1]; --j)
            std::swap(samples[j], samples[j - 1]);
    std::printf("%-10s ns=%.1f allocs=%zu peak_bytes=%zu\n", name, samples[samples.size() / 2], allocs, peak);
}

static void register_cli(Parser &p)
{
    p.add_argument("-v", "--verbose").action("count").help("increase verbosity");
    p.add_argument("-q", "--quiet").action("store_true").help("suppress output");
    p.add_argument("-f", "--force").action("store_true").help("overwrite existing files");
    p.add_argument("-n", "--dry-run").action("store_true").help("do not write anything");
    p.add_argument("-r", "--recursive").action("store_true").help("descend into directories");
    p.add_argument("-j", "--jobs").default_value(4).help("parallel jobs").check(argparse::BuiltinValidators::in_range(1, 512));
    p.add_argument("-o", "--output").default_value("out").metavar("DIR").help("output directory");
    p.add_argument("-c", "--config").env("BV_CONFIG").help("configuration file");
    p.add_argument("-I", "--include").action("append").help("include directory");
    p.add_argument("-D", "--define").action("append").help("define a symbol");
    p.add_argument("--format").choices({"json", "yaml", "text"}).default_value("text").help("output format");
    p.add_argument("--color").choices({"auto", "always", "never"}).default_value("auto").help("colour mode");
    p.add_argument("--timeout").default_value(30.0).help("timeout in seconds");
    p.add_argument("--retries").default_value(3).help("retry count");
    p.add_argument("--log-level").default_value("info").help("logging level");
    Parser::ArgumentGroup &g = p.add_mutually_exclusive_group();
    g.add_argument("--fast").action("store_true").help("favour speed");
    g.add_argument("--small").action("store_true").help("favour size");
    p.add_argument("input").help("input path");
    p.add_argument("files").nargs('*').help("more input paths");
}

#if defined(ARGPARSE_HAS_SCHEMA) && ARGPARSE_HAS_SCHEMA
// The same command line as register_cli(), described at compile time.
namespace cxbench
{
namespace cx = argparse::cx;
using std::string_view;
static bool jobs_in_range(string_view text, int &out) noexcept
{
    int value = 0;
    if (!argparse::detail::parse_integral(text, value) || value < 1 || value > 512)
        return false;
    out = value;
    return true;
}
static bool format_choice(string_view text, string_view &out) noexcept
{
    if (text != "json" && text != "yaml" && text != "text")
        return false;
    out = text;
    return true;
}
static bool color_choice(string_view text, string_view &out) noexcept
{
    if (text != "auto" && text != "always" && text != "never")
        return false;
    out = text;
    return true;
}
enum
{
    Help,
    Verbose,
    Quiet,
    Force,
    DryRun,
    Recursive,
    Jobs,
    Output,
    Config,
    Include,
    Define,
    Format,
    Color,
    Timeout,
    Retries,
    LogLevel,
    Fast,
    Small,
    Input,
    Files
};
constexpr auto cli = cx::schema(
    cx::help(), cx::count("-v", "--verbose").help("increase verbosity"),
    cx::flag("-q", "--quiet").help("suppress output"), cx::flag("-f", "--force").help("overwrite existing files"),
    cx::flag("-n", "--dry-run").help("do not write anything"),
    cx::flag("-r", "--recursive").help("descend into directories"),
    cx::value<int>("-j", "--jobs").fallback(4).parse_with(jobs_in_range).help("parallel jobs"),
    cx::value<string_view>("-o", "--output").fallback("out").meta("DIR").help("output directory"),
    cx::value<string_view>("-c", "--config").help("configuration file"),
    cx::multi<string_view>("-I", "--include").help("include directory"),
    cx::multi<string_view>("-D", "--define").help("define a symbol"),
    cx::value<string_view>("--format").fallback("text").parse_with(format_choice).help("output format"),
    cx::value<string_view>("--color").fallback("auto").parse_with(color_choice).help("colour mode"),
    cx::value<double>("--timeout").fallback(30.0).help("timeout in seconds"),
    cx::value<int>("--retries").fallback(3).help("retry count"),
    cx::value<string_view>("--log-level").fallback("info").help("logging level"),
    cx::flag("--fast").help("favour speed"), cx::flag("--small").help("favour size"),
    cx::positional("input").help("input path"), cx::rest("files").help("more input paths"));

static void bench_cx(Argv &a, Argv &m)
{
    measure("cx", [&] {
        auto r = cli.parse(a.argc(), a.argv());
        keep(r.get<Jobs>());
        keep(r.get<Timeout>());
        keep(r.get<Force>());
        keep(r.get<Output>());
        keep(r.get<Include>().size());
    });
    measure("cx_files1000", [&] {
        auto r = cli.parse<32768>(m.argc(), m.argv());
        keep(r.get<Files>().size());
    });
    Argv bad(Tokens{"--frmat", "json", "x"});
    measure("cx_error", [&] {
        auto r = cli.parse(bad.argc(), bad.argv());
        char text[128];
        keep(r.format_error(text, sizeof text));
    });
    measure("cx_help", [&] {
        char buffer[4096];
        std::size_t used = 0;
        cli.write_help([&](string_view piece) {
            if (used + piece.size() <= sizeof buffer)
            {
                std::memcpy(buffer + used, piece.data(), piece.size());
                used += piece.size();
            }
        }, "cli", "does things");
        keep(used);
    });
}
} // namespace cxbench
#endif

static void bench()
{
    const Tokens typical = {"-vv", "--force", "-j8", "--output=build/artifacts/release", "-I", "include",
                            "-I", "third_party/library/include", "-D", "NDEBUG=1", "--format", "json",
                            "--timeout", "12.5", "--fast", "src/main.cpp", "src/parser.cpp", "src/lexer.cpp"};
    Argv a(typical);

    measure("register", [] {
        Parser p("cli", "does things");
        register_cli(p);
        keep(p);
    });
    measure("cold", [&] {
        Parser p("cli", "does things");
        register_cli(p);
        const NS &ns = p.parse_args(a.argc(), a.argv());
        keep(ns.get<int>("jobs"));
        keep(ns.get<double>("timeout"));
        keep(ns.get<bool>("force"));
        keep(ns.get<std::string>("output"));
        keep(ns.getlist<std::string>("include"));
    });
    Parser p("cli", "does things");
    register_cli(p);
    measure("reparse", [&] { keep(p.parse_args(a.argc(), a.argv())); });

    Tokens many = {"-v"};
    for (int i = 0; i < 1000; ++i)
        many.push_back("path/to/some/source/file_" + num(i) + ".cpp");
    Argv m(many);
    measure("files1000", [&] { keep(p.parse_args(m.argc(), m.argv())); });

    Parser g("git", "vcs");
    static const char *subs[] = {"clone", "commit", "push", "pull", "status", "log", "diff", "remote"};
    for (int i = 0; i < 8; ++i)
    {
        Parser &s = g.add_subcommand(subs[i], "a subcommand");
        s.add_argument("-f", "--force").action("store_true");
        s.add_argument("-m", "--message");
        s.add_argument("args").nargs('*');
    }
#if defined(ARGPARSE_HAS_SCHEMA) && ARGPARSE_HAS_SCHEMA
    cxbench::bench_cx(a, m);
#endif
    Argv c(Tokens{"commit", "-f", "--message", "a commit message that is reasonably long", "file_one.cpp", "file_two.cpp"});
    measure("subcmd", [&] { keep(g.parse_args(c.argc(), c.argv()).subcommand_namespace()); });

    const NS &ns = p.parse_args(a.argc(), a.argv());
    measure("get", [&] {
        keep(ns.get<int>("jobs"));
        keep(ns.get<double>("timeout"));
        keep(ns.get<bool>("force"));
        keep(ns.get<bool>("quiet"));
        keep(ns.get<std::string>("format"));
        keep(ns.provided("output"));
        keep(ns.has("define"));
    });
    measure("get_if", [&] {
        keep(ns.get_if<int>("missing"));
        keep(ns.get_if<int>("output"));
    });
    measure("error", [&] {
        Argv bad(Tokens{"--frmat", "json", "x"});
        keep(p.try_parse_args(bad.argc(), bad.argv()).code);
    });
    measure("help", [&] { keep(p.format_help()); });

    const std::size_t before = g_live;
    Parser *held = new Parser("cli", "does things");
    register_cli(*held);
    std::printf("footprint  parser_bytes=%zu\n", g_live - before);
    held->parse_args(a.argc(), a.argv());
    std::printf("footprint  parsed_bytes=%zu\n", g_live - before);
    delete held;
    std::printf("sizeof     ArgumentParser=%zu Argument=%zu Namespace=%zu\n", sizeof(Parser), sizeof(Arg), sizeof(NS));
}

// ---------------------------------------------------------------- main
int main(int argc, char **argv)
{
    setenv("COLUMNS", "80", 1);
    setenv("NO_COLOR", "1", 1);
    setenv("FZ_A", "5", 1);
    setenv("FZ_B", "from env b", 1);
    setenv("FZ_EMPTY", "", 1);
    setenv("PF_FZ_A", "7", 1);
    unsetenv("BV_TOKEN");
    const std::string mode = argc > 1 ? argv[1] : "test";
    if (mode == "test")
    {
        conversion_matrix();
        feature_tests();
        registration_errors();
        relation_tests();
        subcommand_tests();
        formatter_tests();
        misc_tests();
        std::fwrite(g_out.data(), 1, g_out.size(), stdout);
        g_out.clear();
        reference_tests(); // asserts, prints nothing
        extension_tests(); // new-API only; asserts, prints nothing
        std::fprintf(stderr, "failures: %d\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (mode == "fuzz" || mode == "case")
    {
        const std::uint64_t seed = std::strtoull(argv[2], nullptr, 10);
        const std::uint64_t count = std::strtoull(argv[3], nullptr, 10);
        if (mode == "case")
        {
            fuzz_case(seed * 1000003ULL + count);
            std::fwrite(g_out.data(), 1, g_out.size(), stdout);
            return 0;
        }
        for (std::uint64_t i = 0; i < count; ++i)
        {
            g_out.clear();
            fuzz_case(seed * 1000003ULL + i);
            std::printf("%llu %016llx\n", static_cast<unsigned long long>(i), static_cast<unsigned long long>(fnv(g_out)));
        }
        return 0;
    }
    g_only = argc > 2 ? argv[2] : nullptr;
        bench();
    return 0;
}
