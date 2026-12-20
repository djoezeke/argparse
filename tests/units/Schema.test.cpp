// schema_tests.cpp - tests for argparse::cx, the compile-time schema parser (C++17).
//   g++ -std=c++17 -I<dir> schema_tests.cpp -o schema_tests && ./schema_tests
//
// Besides behaviour, it proves the claims made for cx:
//  - no heap allocation while parsing, formatting errors or writing help
//    (a replaced operator new counts every allocation; skipped under sanitizers,
//    which replace it themselves);
//  - values are views into argv (zero copy);
//  - a bad schema is rejected by the compiler (see schema_errors.sh).
#include "argparse.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <new>
#include <string>
#include <vector>

#if defined(TESTS_COUNT_ALLOCATIONS)
// set on the command line (valgrind supplies its own operator new)
#elif defined(__SANITIZE_ADDRESS__)
#define TESTS_COUNT_ALLOCATIONS 0
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(memory_sanitizer)
#define TESTS_COUNT_ALLOCATIONS 0
#endif
#endif
#ifndef TESTS_COUNT_ALLOCATIONS
#define TESTS_COUNT_ALLOCATIONS 1
#endif

static std::size_t g_allocations = 0;
#if TESTS_COUNT_ALLOCATIONS
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete" // malloc/free pair, as the standard allows
#endif
void *operator new(std::size_t size)
{
    ++g_allocations;
    if (void *p = std::malloc(size ? size : 1))
        return p;
    throw std::bad_alloc();
}
void *operator new[](std::size_t size) { return operator new(size); }
void operator delete(void *p) noexcept { std::free(p); }
void operator delete[](void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
void operator delete[](void *p, std::size_t) noexcept { std::free(p); }
#endif

namespace cx = argparse::cx;
using argparse::ErrorCode;
using std::string_view;

static int g_failures = 0, g_checks = 0;
#define CHECK(cond)                                                                      \
    do                                                                                   \
    {                                                                                    \
        ++g_checks;                                                                      \
        if (!(cond))                                                                     \
        {                                                                                \
            ++g_failures;                                                                \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                                \
    } while (0)
#define CHECK_EQ(a, b)                                                                   \
    do                                                                                   \
    {                                                                                    \
        ++g_checks;                                                                      \
        const std::string x_ = (a), y_ = (b);                                            \
        if (x_ != y_)                                                                    \
        {                                                                                \
            ++g_failures;                                                                \
            std::fprintf(stderr, "FAIL %s:%d: %s\n   got:  [%s]\n   want: [%s]\n",       \
                         __FILE__, __LINE__, #a, x_.c_str(), y_.c_str());                \
        }                                                                                \
    } while (0)

struct Argv
{
    std::vector<const char *> v;
    Argv(std::initializer_list<const char *> tokens)
    {
        v.push_back("prog");
        v.insert(v.end(), tokens.begin(), tokens.end());
    }
    int argc() const { return static_cast<int>(v.size()); }
    const char *const *argv() const { return v.data(); }
};

template <typename R>
static std::string message(const R &result)
{
    char buffer[256];
    result.format_error(buffer, sizeof buffer);
    return buffer;
}
static std::string str(string_view text) { return std::string(text); }

//-----------------------------------------------------------------------------
// The schema most tests use
//-----------------------------------------------------------------------------
enum Main
{
    Verbose,
    Quiet,
    Jobs,
    Output,
    Include,
    Ratio,
    Name,
    Files
};
constexpr auto main_cli = cx::schema(
    cx::count("-v", "--verbose").help("more output"),
    cx::flag("-q"),
    cx::value<int>("-j", "--jobs").fallback(4).help("parallel jobs"),
    cx::value<string_view>("-o", "--output"),
    cx::multi<string_view>("-I", "--include"),
    cx::value<double>("--ratio"),
    cx::positional("name"),
    cx::rest("files"));

// A schema is a constant: these are checked while compiling.
static_assert(main_cli.size == 8);
static_assert(main_cli.index("--jobs") == Jobs);
static_assert(main_cli.index("-q") == Quiet);
static_assert(main_cli.index("files") == Files);
static_assert(main_cli.option<Jobs>().fallback_value == 4);
static_assert(main_cli.option<Output>().names.short_name == "-o");
static_assert(cx::Names("-x").display() == "-x");
static_assert(cx::Names("-x", "--ex").display() == "--ex");
static_assert(cx::Names("--ex", "-x").short_name == "-x");
static_assert(noexcept(main_cli.parse(0, nullptr)));
static_assert(decltype(main_cli.parse(0, nullptr))::arena_capacity() == 4096);
static_assert(decltype(main_cli.parse<64>(0, nullptr))::arena_capacity() == 64);
constexpr auto no_lists = cx::schema(cx::flag("-a"), cx::value<int>("-b"));
static_assert(decltype(no_lists.parse(0, nullptr))::arena_capacity() == 0);
constexpr auto empty_cli = cx::schema();
static_assert(empty_cli.size == 0);

static void basic_tests()
{
    {
        Argv a{"-vv", "-j8", "-o", "out.txt", "-I", "x", "--include=y", "-Iz", "alice", "f1", "f2"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(static_cast<bool>(r));
        CHECK(r.code() == ErrorCode::None);
        CHECK(r.get<Verbose>() == 2);
        CHECK(r.get<Quiet>() == false);
        CHECK(r.get<Jobs>() == 8);
        CHECK_EQ(str(r.get<Output>()), "out.txt");
        CHECK(r.provided<Verbose>() && r.provided<Jobs>() && r.provided<Output>());
        CHECK(!r.provided<Quiet>() && !r.provided<Ratio>());
        std::string includes;
        for (string_view s : r.get<Include>())
            includes += str(s) + ",";
        CHECK_EQ(includes, "x,y,z,");
        CHECK(r.get<Include>().size() == 3);
        CHECK_EQ(str(r.get<Include>()[1]), "y");
        CHECK_EQ(str(r.get<Include>().front()), "x");
        CHECK_EQ(str(r.get<Name>()), "alice");
        std::string files;
        for (string_view s : r.get<Files>())
            files += str(s) + ",";
        CHECK_EQ(files, "f1,f2,");
        CHECK(r.get<Files>().size() == 2);
    }
    { // nothing given: defaults
        Argv a{};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(static_cast<bool>(r));
        CHECK(r.get<Jobs>() == 4 && !r.provided<Jobs>());
        CHECK(r.get<Verbose>() == 0 && r.get<Output>().empty());
        CHECK(r.get<Include>().empty() && r.get<Files>().empty() && r.get<Name>().empty());
        CHECK(r.arena_used() == 0);
    }
    { // the last of repeated value options wins
        Argv a{"-j", "1", "--jobs", "2", "--jobs=3"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Jobs>() == 3);
    }
    { // a switch given twice is still just a switch
        Argv a{"-q", "-q"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Quiet>() && r.provided<Quiet>());
    }
    { // parsing again with the same schema gives independent results
        Argv a{"-j", "1"}, b{"-j", "2"};
        auto r1 = main_cli.parse(a.argc(), a.argv());
        auto r2 = main_cli.parse(b.argc(), b.argv());
        CHECK(r1.get<Jobs>() == 1 && r2.get<Jobs>() == 2);
    }
    { // argc == 0 / argc == 1 are fine
        auto r = main_cli.parse(0, nullptr);
        CHECK(static_cast<bool>(r));
        const char *only[] = {"prog"};
        CHECK(static_cast<bool>(main_cli.parse(1, only)));
    }
}

static void syntax_tests()
{
    { // clusters
        Argv a{"-vqj4"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Verbose>() == 1 && r.get<Quiet>() && r.get<Jobs>() == 4);
    }
    {
        Argv a{"-vqj", "5"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Jobs>() == 5 && r.get<Verbose>() == 1 && r.get<Quiet>());
    }
    {
        Argv a{"-vvv"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Verbose>() == 3);
    }
    { // -j=4 and --jobs=4
        Argv a{"-j=6"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Jobs>() == 6);
        Argv b{"--jobs=7"};
        auto s = main_cli.parse(b.argc(), b.argv());
        CHECK(s && s.get<Jobs>() == 7);
    }
    { // a value that itself contains '='
        Argv a{"-o", "a=b", "--output=c=d"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && str(r.get<Output>()) == "c=d");
        Argv b{"-oa=b"};
        auto s = main_cli.parse(b.argc(), b.argv());
        CHECK(s && str(s.get<Output>()) == "a=b");
    }
    { // empty value is a value
        Argv a{"--output="};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.provided<Output>() && r.get<Output>().empty());
        Argv b{"--jobs="};
        auto s = main_cli.parse(b.argc(), b.argv());
        CHECK(!s && s.code() == ErrorCode::InvalidValue);
        Argv c{"-o="};
        auto t = main_cli.parse(c.argc(), c.argv());
        CHECK(t && t.provided<Output>() && t.get<Output>().empty());
    }
    { // -- ends options
        Argv a{"-q", "--", "-v", "--jobs", "-"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Quiet>() && r.get<Verbose>() == 0);
        CHECK_EQ(str(r.get<Name>()), "-v");
        CHECK(r.get<Files>().size() == 2);
        CHECK_EQ(str(r.get<Files>()[0]), "--jobs");
        CHECK_EQ(str(r.get<Files>()[1]), "-");
    }
    { // a second -- is an operand
        Argv a{"--", "--"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && str(r.get<Name>()) == "--");
    }
    { // "-" alone is an operand, negative numbers are operands
        Argv a{"-", "-5", "-2.5e3"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && str(r.get<Name>()) == "-" && r.get<Files>().size() == 2);
        CHECK_EQ(str(r.get<Files>()[0]), "-5");
    }
    { // negative numbers are values; other dash words are not
        Argv a{"-j", "-3"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<Jobs>() == -3);
        Argv b{"--ratio", "-0.5"};
        auto s = main_cli.parse(b.argc(), b.argv());
        CHECK(s && s.get<Ratio>() == -0.5);
        Argv c{"-o", "-x"};
        auto t = main_cli.parse(c.argc(), c.argv());
        CHECK(!t && t.code() == ErrorCode::MissingValue);
        CHECK_EQ(message(t), "argument requires a value: --output");
    }
    { // interleaved options and operands
        Argv a{"x", "-v", "y", "--jobs", "2", "z"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && str(r.get<Name>()) == "x" && r.get<Files>().size() == 2 && r.get<Jobs>() == 2);
    }
}

static void error_tests()
{
    struct Case
    {
        std::initializer_list<const char *> tokens;
        ErrorCode code;
        const char *message;
    };
    const Case cases[] = {
        {{"--nope"}, ErrorCode::UnknownOption, "unrecognized argument: --nope"},
        {{"--nope=3"}, ErrorCode::UnknownOption, "unrecognized argument: --nope=3"},
        {{"-z"}, ErrorCode::UnknownOption, "unrecognized argument: -z"},
        {{"-vz"}, ErrorCode::UnknownOption, "unrecognized argument: -z"},
        {{"-j"}, ErrorCode::MissingValue, "argument requires a value: --jobs"},
        {{"-vj"}, ErrorCode::MissingValue, "argument requires a value: --jobs"},
        {{"--output"}, ErrorCode::MissingValue, "argument requires a value: --output"},
        {{"-o", "--"}, ErrorCode::MissingValue, "argument requires a value: --output"},
        {{"-o", "-v"}, ErrorCode::MissingValue, "argument requires a value: --output"},
        {{"-j", "x"}, ErrorCode::InvalidValue, "invalid value for argument '--jobs': x"},
        {{"-j1x"}, ErrorCode::InvalidValue, "invalid value for argument '--jobs': 1x"},
        {{"-j", "99999999999"}, ErrorCode::InvalidValue, "invalid value for argument '--jobs': 99999999999"},
        {{"--ratio=abc"}, ErrorCode::InvalidValue, "invalid value for argument '--ratio': abc"},
        {{"--ratio", " 1"}, ErrorCode::InvalidValue, "invalid value for argument '--ratio':  1"},
        {{"-q=1"}, ErrorCode::InvalidValue, "argument '-q' does not take a value"},
        {{"--verbose=2"}, ErrorCode::InvalidValue, "argument '--verbose' does not take a value"},
        {{"-v="}, ErrorCode::InvalidValue, "argument '--verbose' does not take a value"},
        {{"--verbose="}, ErrorCode::InvalidValue, "argument '--verbose' does not take a value"},
    };
    for (const Case &c : cases)
    {
        Argv a{};
        a.v.insert(a.v.end(), c.tokens.begin(), c.tokens.end());
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(!r);
        CHECK(r.code() == c.code);
        CHECK_EQ(message(r), c.message);
        if (r.code() != c.code)
            std::fprintf(stderr, "   for: %s\n", *c.tokens.begin());
    }
    { // a schema with no operands rejects them
        constexpr auto flags_only = cx::schema(cx::flag("-a"));
        Argv a{"-a", "stray"};
        auto r = flags_only.parse(a.argc(), a.argv());
        CHECK(!r && r.code() == ErrorCode::UnknownPositional);
        CHECK_EQ(message(r), "unrecognized positional argument: stray");
    }
    { // operands past the last positional (no rest)
        constexpr auto one = cx::schema(cx::positional("src"));
        Argv a{"a", "b"};
        auto r = one.parse(a.argc(), a.argv());
        CHECK(!r && r.code() == ErrorCode::UnknownPositional);
        CHECK_EQ(message(r), "unrecognized positional argument: b");
    }
    { // an error keeps the status of the first problem; the token is a view into argv
        Argv a{"--nope", "-j", "x"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r.status().token.data() == a.v[1]);
    }
    { // format_error truncates and terminates
        Argv a{"--this-option-has-a-rather-long-name"};
        auto r = main_cli.parse(a.argc(), a.argv());
        char small[12];
        const std::size_t length = r.format_error(small, sizeof small);
        CHECK(length > sizeof small - 1);
        CHECK(std::strlen(small) == sizeof small - 1);
        CHECK(std::strncmp(small, "unrecognize", 11) == 0);
        char one[1] = {'x'};
        r.format_error(one, 1);
        CHECK(one[0] == '\0');
        CHECK(r.format_error(nullptr, 0) == length); // size query
    }
    { // success has an empty message
        Argv a{};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK_EQ(message(r), "");
    }
}

enum class Color
{
    Red,
    Green
};
constexpr auto typed_cli = cx::schema(
    cx::value<bool>("--b"),
    cx::value<char>("--c"),
    cx::value<unsigned>("--u"),
    cx::value<unsigned char>("--byte"),
    cx::value<long long>("--ll"),
    cx::value<float>("--f"),
    cx::value<double>("--d"),
    cx::value<Color>("--color"),
    cx::positional<int>("count"));
enum Typed
{
    B,
    C,
    U,
    Byte,
    LL,
    F,
    D,
    ColorIndex,
    Count
};

template <typename T>
static bool one_value(const char *flag, const char *text, T &out)
{
    Argv a{flag, text};
    auto r = typed_cli.parse(a.argc(), a.argv());
    if (!r)
        return false;
    if (std::strcmp(flag, "--b") == 0)
        out = static_cast<T>(r.get<B>());
    return true;
}

static void type_tests()
{
    auto ok = [](std::initializer_list<const char *> t)
    {
        Argv a{};
        a.v.insert(a.v.end(), t.begin(), t.end());
        return typed_cli.parse(a.argc(), a.argv());
    };
    for (const char *yes : {"1", "true", "TRUE", "Yes", "on"})
    {
        auto r = ok({"--b", yes});
        CHECK(r && r.get<B>());
    }
    for (const char *no : {"0", "false", "No", "OFF"})
    {
        auto r = ok({"--b", no});
        CHECK(r && !r.get<B>());
    }
    CHECK(!ok({"--b", "maybe"}));
    CHECK(!ok({"--b", ""}));
    CHECK(ok({"--c", "x"}).get<C>() == 'x');
    CHECK(!ok({"--c", "xy"}));
    CHECK(ok({"--u", "4000000000"}).get<U>() == 4000000000u);
    CHECK(!ok({"--u", "-1"}));
    CHECK(!ok({"--u", "4294967296"}));
    CHECK(ok({"--byte", "255"}).get<Byte>() == 255);
    CHECK(!ok({"--byte", "256"}));
    CHECK(ok({"--ll", "-9223372036854775808"}).get<LL>() == (std::numeric_limits<long long>::min)());
    CHECK(!ok({"--ll", "9223372036854775808"}));
    CHECK(ok({"--ll", "+5"}).get<LL>() == 5);
    CHECK(ok({"--f", "1.5"}).get<F>() == 1.5f);
    CHECK(ok({"--d", "-2e3"}).get<D>() == -2000.0);
    CHECK(ok({"--d", "0.25"}).get<D>() == 0.25);
    CHECK(ok({"--d", "+.5"}).get<D>() == 0.5 || !ok({"--d", "+.5"})); // ".5": both libraries may differ
    CHECK(std::isinf(ok({"--d", "inf"}).get<D>()));
    CHECK(std::isinf(ok({"--d=-Infinity"}).get<D>()) && ok({"--d=-Infinity"}).get<D>() < 0);
    CHECK(!ok({"--d", "-Infinity"})); // looks like an option, so the value is missing
    CHECK(std::isnan(ok({"--d", "nan"}).get<D>()));
    CHECK(!ok({"--d", "1.5x"}));
    CHECK(!ok({"--d", "0x10"}));
    CHECK(!ok({"--d", ""}));
    CHECK(!ok({"--d", "1e999"})); // out of range
    CHECK(!ok({"--f", "1e999"}));
    CHECK(ok({"--color", "1"}).get<ColorIndex>() == Color::Green);
    CHECK(!ok({"--color", "green"}));
    CHECK(ok({"12"}).get<Count>() == 12);
    {
        auto r = ok({"x"});
        CHECK(!r && r.code() == ErrorCode::InvalidValue);
        CHECK_EQ(message(r), "invalid value for argument 'count': x");
    }
    bool dummy = false;
    CHECK(one_value("--b", "yes", dummy) && dummy);
}

static bool parse_pair(string_view text, std::pair<int, int> &out) noexcept
{
    const std::size_t comma = text.find(',');
    if (comma == string_view::npos)
        return false;
    int a = 0, b = 0;
    if (!argparse::detail::parse_integral(text.substr(0, comma), a) ||
        !argparse::detail::parse_integral(text.substr(comma + 1), b))
        return false;
    out = {a, b};
    return true;
}
struct Point
{
    int x = 0, y = 0;
};
static bool parse_point(string_view text, Point &out) noexcept
{
    std::pair<int, int> pair;
    if (!parse_pair(text, pair))
        return false;
    out.x = pair.first;
    out.y = pair.second;
    return true;
}
static bool parse_hex(string_view text, unsigned &out) noexcept
{
    if (text.size() < 3 || text[0] != '0' || text[1] != 'x')
        return false;
    unsigned value = 0;
    for (char c : text.substr(2))
    {
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (digit < 0)
            return false;
        value = value * 16 + static_cast<unsigned>(digit);
    }
    out = value;
    return true;
}

enum Custom
{
    At,
    Mask,
    Points,
    Pos
};
constexpr auto custom_cli = cx::schema(
    cx::value<Point>("--at").parse_with(parse_point),
    cx::value<unsigned>("--mask").parse_with(parse_hex).fallback(0xFFu),
    cx::multi<Point>("-p", "--point").parse_with(+[](string_view t, Point &o) noexcept { return parse_point(t, o); }),
    cx::positional<Point>("pos").parse_with(parse_point));

static void custom_type_tests()
{
    Argv a{"--at=3,-4", "--mask", "0xff00", "-p", "1,2", "-p3,4", "5,6"};
    auto r = custom_cli.parse(a.argc(), a.argv());
    CHECK(r);
    CHECK(r.get<At>().x == 3 && r.get<At>().y == -4);
    CHECK(r.get<Mask>() == 0xff00u);
    CHECK(r.get<Points>().size() == 2 && r.get<Points>()[1].y == 4);
    CHECK(r.get<Pos>().x == 5 && r.get<Pos>().y == 6);
    Argv b{};
    auto s = custom_cli.parse(b.argc(), b.argv());
    CHECK(s && s.get<Mask>() == 0xFFu);
    Argv c{"--at", "oops"};
    auto t = custom_cli.parse(c.argc(), c.argv());
    CHECK(!t && t.code() == ErrorCode::InvalidValue);
    CHECK_EQ(message(t), "invalid value for argument '--at': oops");
    Argv d{"--mask", "ff"};
    CHECK(!custom_cli.parse(d.argc(), d.argv()));
    // an element of a list that fails stops the parse
    Argv e{"-p", "1,2", "-p", "bad"};
    CHECK(!custom_cli.parse(e.argc(), e.argv()));
}

enum Req
{
    RIn,
    ROut,
    RMore
};
constexpr auto required_cli = cx::schema(
    cx::positional("in").required(),
    cx::value<string_view>("-o", "--output").required(),
    cx::rest("more").required());

static void required_tests()
{
    {
        Argv a{"a", "-o", "b", "c"};
        auto r = required_cli.parse(a.argc(), a.argv());
        CHECK(r && str(r.get<RIn>()) == "a" && r.get<RMore>().size() == 1);
    }
    {
        Argv a{"a", "-o", "b"};
        auto r = required_cli.parse(a.argc(), a.argv());
        CHECK(!r && r.code() == ErrorCode::MissingRequired);
        CHECK_EQ(message(r), "required argument missing: more");
    }
    {
        Argv a{"a", "c"};
        auto r = required_cli.parse(a.argc(), a.argv());
        CHECK(!r && r.code() == ErrorCode::MissingRequired);
        CHECK_EQ(message(r), "required argument missing: --output");
    }
    {
        Argv a{};
        auto r = required_cli.parse(a.argc(), a.argv());
        CHECK_EQ(message(r), "required argument missing: in");
    }
    { // an option given as an empty string still counts as given
        Argv a{"a", "-o", "", "c"};
        CHECK(required_cli.parse(a.argc(), a.argv()));
    }
}

enum Help
{
    HHelp,
    HName
};
constexpr auto help_cli = cx::schema(cx::help(), cx::positional("name").required());

static void help_tests()
{
    {
        Argv a{"-h"};
        auto r = help_cli.parse(a.argc(), a.argv());
        CHECK(!r && r.help_requested() && r.code() == ErrorCode::HelpRequested);
        CHECK(r.get<HHelp>() && r.provided<HHelp>());
    }
    { // help wins over later errors and over missing required operands
        Argv a{"--help", "--bogus"};
        auto r = help_cli.parse(a.argc(), a.argv());
        CHECK(r.help_requested());
    }
    { // ...but not over earlier errors
        Argv a{"--bogus", "--help"};
        auto r = help_cli.parse(a.argc(), a.argv());
        CHECK(!r.help_requested() && r.code() == ErrorCode::UnknownOption);
    }
    { // after -- it is an operand
        Argv a{"--", "-h"};
        auto r = help_cli.parse(a.argc(), a.argv());
        CHECK(r && str(r.get<HName>()) == "-h");
    }
    {
        Argv a{"-xh"};
        auto r = help_cli.parse(a.argc(), a.argv());
        CHECK(r.code() == ErrorCode::UnknownOption);
        Argv b{"-hx"};
        auto s = help_cli.parse(b.argc(), b.argv());
        CHECK(s.help_requested());
    }
}

static std::string capture_help(const char *program, string_view description = string_view())
{
    std::string text;
    main_cli.write_help([&text](string_view piece) { text.append(piece.data(), piece.size()); }, program, description);
    return text;
}

static void help_text_tests()
{
    CHECK_EQ(capture_help("prog"),
             "usage: prog [--verbose] [-q] [--jobs JOBS] [--output OUTPUT] [--include INCLUDE] [--ratio RATIO] "
             "[name] [files ...]\n"
             "\n"
             "optional arguments:\n"
             "  -v, --verbose          more output\n"
             "  -q\n"
             "  -j, --jobs JOBS        parallel jobs\n"
             "  -o, --output OUTPUT\n"
             "  -I, --include INCLUDE\n"
             "  --ratio RATIO\n"
             "\n"
             "positional arguments:\n"
             "  name\n"
             "  files\n");
    {
        const std::string plain = capture_help("prog");
        const std::size_t line = plain.find('\n') + 1;
        CHECK_EQ(capture_help("prog", "Does things"), plain.substr(0, line) + "\nDoes things\n" + plain.substr(line));
    }

    std::string usage;
    help_cli.write_usage([&usage](string_view p) { usage.append(p.data(), p.size()); }, "tool");
    CHECK_EQ(usage, "usage: tool [--help] name\n");
    std::string help;
    help_cli.write_help([&help](string_view p) { help.append(p.data(), p.size()); }, "tool");
    CHECK_EQ(help,
             "usage: tool [--help] name\n"
             "\n"
             "optional arguments:\n"
             "  -h, --help  show this help message and exit\n"
             "\n"
             "positional arguments:\n"
             "  name\n");

    // meta(), long left columns, short-only options with values, required lists
    constexpr auto custom = cx::schema(
        cx::value<int>("-n").meta("COUNT").help("how many"),
        cx::value<string_view>("--a-rather-long-option-name").help("wraps under the name"),
        cx::multi<string_view>("-I", "--include-dir").required().help("dirs"),
        cx::flag("--x"),
        cx::positional("src").required().help("source"),
        cx::rest("more").required());
    std::string text;
    custom.write_help([&text](string_view p) { text.append(p.data(), p.size()); }, "p");
    CHECK_EQ(text,
             "usage: p [-n COUNT] [--a-rather-long-option-name A_RATHER_LONG_OPTION_NAME] "
             "--include-dir INCLUDE_DIR [--x] src more [more ...]\n"
             "\n"
             "optional arguments:\n"
             "  -n COUNT                      how many\n"
             "  --a-rather-long-option-name A_RATHER_LONG_OPTION_NAME\n"
             "                                wraps under the name\n"
             "  -I, --include-dir INCLUDE_DIR\n"
             "                                dirs\n"
             "  --x\n"
             "\n"
             "positional arguments:\n"
             "  src                           source\n"
             "  more\n");
}

static void arena_tests()
{
    { // each string_view node is 4 bytes of link plus 16 of value
        Argv a{"-I", "a", "-I", "b", "-I", "c"};
        auto r = main_cli.parse(a.argc(), a.argv());
        CHECK(r && r.arena_used() == 3 * (4 + sizeof(string_view)));
    }
    { // running out of arena is an error, not a crash
        Argv a{"-I", "a", "-I", "b", "-I", "c", "-I", "d"};
        auto r = main_cli.parse<64>(a.argc(), a.argv()); // room for three
        CHECK(!r && r.code() == ErrorCode::Usage);
        CHECK_EQ(message(r), "no room to keep more values of '--include'");
        CHECK(r.get<Include>().size() == 3); // what fit is still readable
    }
    { // exactly full is fine
        Argv a{"-I", "a", "-I", "b", "-I", "c"};
        auto r = main_cli.parse<60>(a.argc(), a.argv());
        CHECK(r && r.arena_used() == 60);
        auto s = main_cli.parse<59>(a.argc(), a.argv());
        CHECK(!s);
    }
    { // a schema with lists and a zero-size arena can still parse when no list is used
        Argv a{"-j", "3"};
        auto r = main_cli.parse<0>(a.argc(), a.argv());
        CHECK(r && r.get<Jobs>() == 3);
        Argv b{"x", "y"};
        CHECK(!main_cli.parse<0>(b.argc(), b.argv()));
    }
    { // many values with a bigger arena
        std::vector<const char *> tokens;
        for (int i = 0; i < 1000; ++i)
            tokens.push_back("f");
        std::vector<const char *> argv{"prog", "first"};
        argv.insert(argv.end(), tokens.begin(), tokens.end());
        auto r = main_cli.parse<32768>(static_cast<int>(argv.size()), argv.data());
        CHECK(r && r.get<Files>().size() == 1000);
        std::size_t seen = 0;
        for (string_view s : r.get<Files>())
            seen += s.size();
        CHECK(seen == 1000);
    }
    { // two lists share one arena without mixing their values
        constexpr auto two = cx::schema(cx::multi<int>("-a"), cx::multi<string_view>("-b"));
        Argv a{"-a", "1", "-b", "x", "-a", "2", "-b", "y", "-a3"};
        auto r = two.parse(a.argc(), a.argv());
        CHECK(r);
        int sum = 0;
        for (int v : r.get<0>())
            sum = sum * 10 + v;
        CHECK(sum == 123);
        std::string joined;
        for (string_view v : r.get<1>())
            joined += str(v);
        CHECK_EQ(joined, "xy");
        CHECK(r.arena_used() == 3 * (4 + sizeof(int)) + 2 * (4 + sizeof(string_view)));
    }
    { // a Result can be copied; its lists stay valid (offsets, not pointers)
        Argv a{"-I", "a", "-I", "b"};
        auto r = main_cli.parse(a.argc(), a.argv());
        auto copy = r;
        CHECK(copy.get<Include>().size() == 2 && str(copy.get<Include>()[1]) == "b");
    }
}

static void zero_copy_tests()
{
    Argv a{"--output", "OUT", "-oSHORT", "--output=LONG", "operand", "r1", "-Iinc"};
    auto r = main_cli.parse(a.argc(), a.argv());
    CHECK(r);
    CHECK(r.get<Output>().data() == a.v[4] + 9); // the last -o wins: after "--output="
    CHECK(r.get<Name>().data() == a.v[5]);
    CHECK(r.get<Files>().front().data() == a.v[6]);
    CHECK(r.get<Include>().front().data() == a.v[7] + 2);
    Argv b{"-oSHORT"};
    auto s = main_cli.parse(b.argc(), b.argv());
    CHECK(s.get<Output>().data() == b.v[1] + 2);
    Argv c{"-o", "SEPARATE"};
    auto t = main_cli.parse(c.argc(), c.argv());
    CHECK(t.get<Output>().data() == c.v[2]);
}

constexpr auto hyphen_cli = cx::schema(
    cx::value<string_view>("--expr").allow_hyphen_values(),
    cx::multi<string_view>("-e").allow_hyphen_values(),
    cx::flag("-v"));

static void hyphen_tests()
{
    Argv a{"--expr", "-x", "-e", "-y", "-e", "--", "-v"};
    auto r = hyphen_cli.parse(a.argc(), a.argv());
    CHECK(r);
    CHECK_EQ(str(r.get<0>()), "-x");
    CHECK(r.get<1>().size() == 2 && str(r.get<1>()[0]) == "-y" && str(r.get<1>()[1]) == "--");
    CHECK(r.get<2>());
    Argv b{"--expr"};
    CHECK(!hyphen_cli.parse(b.argc(), b.argv()));
}

static bool nothing(string_view, int &) noexcept { return true; }

static void misc_schema_tests()
{
    { // optional positionals with fallbacks
        constexpr auto cli = cx::schema(cx::positional<int>("a").fallback(1), cx::positional<int>("b").fallback(2));
        Argv a{"9"};
        auto r = cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<0>() == 9 && r.get<1>() == 2 && r.provided<0>() && !r.provided<1>());
    }
    { // option names: short only, long only, either order
        constexpr auto cli = cx::schema(cx::flag("--long", "-l"), cx::value<int>("-n"), cx::flag("--solo"));
        Argv a{"-l", "-n5", "--solo"};
        auto r = cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<0>() && r.get<1>() == 5 && r.get<2>());
    }
    { // an empty schema accepts nothing
        Argv a{};
        CHECK(empty_cli.parse(a.argc(), a.argv()));
        Argv b{"x"};
        CHECK(!empty_cli.parse(b.argc(), b.argv()));
        Argv c{"-x"};
        CHECK(!empty_cli.parse(c.argc(), c.argv()));
        std::string usage;
        empty_cli.write_help([&usage](string_view p) { usage.append(p.data(), p.size()); }, "p");
        CHECK_EQ(usage, "usage: p\n");
    }
    { // a schema may be a plain (non-constexpr) object too
        const auto cli = cx::schema(cx::flag("-a"));
        Argv a{"-a"};
        CHECK(cli.parse(a.argc(), a.argv()).get<0>());
    }
    { // option names that look alike but differ
        constexpr auto cli = cx::schema(cx::flag("--v"), cx::flag("-v"), cx::flag("--verbose"));
        Argv a{"--v", "--verbose"};
        auto r = cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<0>() && !r.get<1>() && r.get<2>());
    }
    { // a custom converter that always succeeds; unused parse_with on Multi
        constexpr auto cli = cx::schema(cx::value<int>("-n").parse_with(nothing));
        Argv a{"-n", "x"};
        auto r = cli.parse(a.argc(), a.argv());
        CHECK(r && r.get<0>() == 0);
    }
    { // print_help writes to a C stream
        std::FILE *file = std::tmpfile();
        CHECK(file != nullptr);
        if (file)
        {
            main_cli.print_help(file, "prog");
            main_cli.print_usage(file, "prog");
            CHECK(std::ftell(file) > 100);
            std::fclose(file);
        }
    }
}

//-----------------------------------------------------------------------------
// No heap, ever
//-----------------------------------------------------------------------------
static void allocation_tests()
{
#if TESTS_COUNT_ALLOCATIONS
    const char *const lines[][12] = {
        {"-vv", "-j8", "-o", "out", "-I", "a", "-I", "b", "x", "y", "z", nullptr},
        {"--jobs=3", "--ratio=2.5", "--", "-a", "-b", nullptr},
        {"-vqj", "5", "--output=o", nullptr},
        // every kind of failure
        {"--nope", nullptr},
        {"-vz", nullptr},
        {"-j", nullptr},
        {"-j", "x", nullptr},
        {"--ratio", "1e999", nullptr},
        {"-q=1", nullptr},
        {nullptr},
    };
    char text[256];
    std::size_t total = 0;
    for (const auto &line : lines)
    {
        std::vector<const char *> argv{"prog"};
        for (const char *token : line)
            if (token != nullptr)
                argv.push_back(token);
        const std::size_t before = g_allocations;
        {
            auto r = main_cli.parse(static_cast<int>(argv.size()), argv.data());
            r.format_error(text, sizeof text);
            if (r)
                total += r.get<Include>().size() + r.get<Files>().size();
        }
        CHECK(g_allocations == before);
    }
    { // arena exhaustion
        const char *argv[] = {"prog", "-I", "a", "-I", "b", "-I", "c", "-I", "d"};
        const std::size_t before = g_allocations;
        auto r = main_cli.parse<64>(9, argv);
        r.format_error(text, sizeof text);
        CHECK(!r && g_allocations == before);
    }
    { // help and usage through a fixed buffer
        char buffer[2048];
        std::size_t used = 0;
        auto sink = [&](string_view piece)
        {
            if (used + piece.size() < sizeof buffer)
            {
                std::memcpy(buffer + used, piece.data(), piece.size());
                used += piece.size();
            }
        };
        const std::size_t before = g_allocations;
        main_cli.write_help(sink, "prog", "Does things");
        main_cli.write_usage(sink, "prog");
        CHECK(g_allocations == before && used > 200);
    }
    { // converting numbers, including floating point
        const char *argv[] = {"prog", "--ratio", "3.14159", "-j", "-7"};
        const std::size_t before = g_allocations;
        auto r = main_cli.parse(5, argv);
        CHECK(r && g_allocations == before);
    }
    CHECK(total > 0);
#else
    std::fprintf(stderr, "(allocation counting skipped: sanitizer build)\n");
#endif
}

//-----------------------------------------------------------------------------
// Differently-shaped input: a long deterministic run must never crash,
// allocate, or return a list that reads outside the arena.
//-----------------------------------------------------------------------------
static void random_tests()
{
    static const char *const vocabulary[] = {
        "-v", "-vv", "-q", "-j", "-j3", "-j=3", "--jobs", "--jobs=7", "--jobs=", "-o", "-ofile", "--output",
        "--output=x", "-I", "-Idir", "--include", "--include=a", "--ratio", "--ratio=1.5", "--", "-", "-5", "x",
        "yy", "", "-h", "--verbose=1", "-vj", "-qvj9", "--no-such", "-z", "=", "--=", "---", "-=x"};
    const std::size_t words = sizeof vocabulary / sizeof vocabulary[0];
    std::uint64_t state = 0x9E3779B97F4A7C15ull;
    auto next = [&state]() -> std::uint32_t
    {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<std::uint32_t>(state >> 33);
    };
    std::size_t accepted = 0, rejected = 0;
    char text[256];
#if TESTS_COUNT_ALLOCATIONS
    const std::size_t before = g_allocations;
#endif
    const char *argv[16];
    for (int round = 0; round < 200000; ++round)
    {
        const int argc = 1 + static_cast<int>(next() % 9);
        argv[0] = "prog";
        for (int i = 1; i < argc; ++i)
            argv[i] = vocabulary[next() % words];
        auto r = main_cli.parse<256>(argc, argv);
        r.format_error(text, sizeof text);
        if (r)
        {
            ++accepted;
            std::size_t n = 0;
            for (string_view s : r.get<Include>())
                n += s.size();
            for (string_view s : r.get<Files>())
                n += s.size();
            (void)n;
        }
        else
            ++rejected;
    }
#if TESTS_COUNT_ALLOCATIONS
    CHECK(g_allocations == before);
#endif
    CHECK(accepted > 1000 && rejected > 1000);
}

int main()
{
    basic_tests();
    syntax_tests();
    error_tests();
    type_tests();
    custom_type_tests();
    required_tests();
    help_tests();
    help_text_tests();
    arena_tests();
    zero_copy_tests();
    hyphen_tests();
    misc_schema_tests();
    allocation_tests();
    random_tests();
    std::fprintf(stderr, "%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
