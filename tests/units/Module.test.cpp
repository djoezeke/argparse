// A consumer of `import argparse;`, the C++20 module (modules/argparse.cppm).
//
// Standard headers first: with libc++ 19 a standard header must be included before the import,
// not after it (see the README, "Modules"). Macros do not cross an import, so the one macro a
// program needs, ARGPARSE_ENUM_NAMES, comes from a tiny header.
#include "Plain.hpp"

#include <chrono>
#include <cstdint>
#include <ostream>
#include <ranges>
#include <sstream>
#include <string>
#include <vector>
#include <version>
#if defined(__cpp_lib_format)
    #include <format>
#endif

#include <argparse/macros.hpp>

import argparse;

enum class Mode
{
    Fast,
    Safe
};
ARGPARSE_ENUM_NAMES(Mode, {"fast", Mode::Fast}, {"safe", Mode::Safe})

// Defined in ModuleMixed.cpp, which is built from the plain header.
argparse::ArgumentParser mixed_make_parser();
std::string mixed_help_of(const argparse::ArgumentParser &parser);
int mixed_level(const argparse::ArgumentParser::Namespace &ns);
std::string mixed_failure_text(const argparse::ParseFailure &failure);

typedef std::vector<std::string> Tokens;

struct Options
{
    int jobs = 1;
    bool verbose = false;
    std::string output;
    argparse::ByteSize limit;
    std::chrono::seconds timeout{0};
    Mode mode = Mode::Fast;
    std::vector<std::string> inputs;
};

static void features_cross_the_import()
{
    // Macros are gone after an import; these constants are what replaces them.
    static_assert(argparse::features::standard >= 202002L);
    CHECK(argparse::features::schema);
    CHECK(argparse::features::ranges); // the module turns ranges on even in C++20
#if defined(__cpp_lib_format)
    CHECK(argparse::features::format);
#endif
    CHECK_EQ(argparse::features::version(), "0.2.0");
}

static void declarative_table()
{
    argparse::expected<Options, argparse::ParseFailure> r = argparse::parse<Options>(
        Tokens{"-o", "out.bin", "-j4", "--limit", "4GiB", "--timeout", "2h30m", "--mode", "safe", "a", "b", "c"},
        {"demo", "module demo"},
        argparse::opt(&Options::jobs, "-j", "--jobs"),
        argparse::opt(&Options::verbose, "-v", "--verbose"),
        argparse::opt(&Options::output, "-o", "--output").required(),
        argparse::opt(&Options::limit, "--limit"),
        argparse::opt(&Options::timeout, "--timeout"),
        argparse::opt(&Options::mode, "--mode"),
        argparse::opt(&Options::inputs, "inputs"));
    CHECK(r.has_value());
    if (!r)
        return;
    CHECK(r->jobs == 4);
    CHECK_EQ(r->output, "out.bin");
    CHECK(static_cast<std::uint64_t>(r->limit) == 4ull * 1024 * 1024 * 1024);
    CHECK(r->timeout == std::chrono::seconds(2 * 3600 + 30 * 60));
    CHECK(r->mode == Mode::Safe);
    CHECK(r->inputs.size() == 3);

    // a missing required option, a bad enum name and a bad duration all come back as values
    argparse::expected<Options, argparse::ParseFailure> missing = argparse::parse<Options>(
        Tokens{"a"}, {"demo", ""}, argparse::opt(&Options::output, "-o").required(), argparse::opt(&Options::inputs, "inputs"));
    CHECK(!missing && missing.error().code == argparse::ErrorCode::MissingRequired);
    argparse::expected<Options, argparse::ParseFailure> bad_mode =
        argparse::parse<Options>(Tokens{"--mode", "turbo"}, {"demo", ""}, argparse::opt(&Options::mode, "--mode"));
    CHECK(!bad_mode && bad_mode.error().code == argparse::ErrorCode::InvalidChoice);

    // the monadic members
    const int jobs_doubled = argparse::parse<Options>(Tokens{"-j", "5"}, {"demo", ""}, argparse::opt(&Options::jobs, "-j"))
                                 .transform([](const Options &o) { return o.jobs * 2; })
                                 .value_or(-1);
    CHECK(jobs_doubled == 10);
}

static void classic_api()
{
    argparse::ArgumentParser parser("classic");
    parser.add_argument("--n").help("a number");
    parser.add_argument("names").nargs('*');
    const argparse::ArgumentParser::Namespace &ns = parser.parse_args(Tokens{"--n", "3", "x", "y"});
    CHECK(ns["n"].as<int>() == 3);
    CHECK(ns["names"].values<std::string>().size() == 2);

    // lazy values are a real range
    std::size_t total = 0;
    for (const std::string &name : ns["names"].values<const std::string &>())
        total += name.size();
    CHECK(total == 2);
    auto upper = ns["names"].values<const std::string &>() | std::views::transform([](const std::string &s) { return s.size(); });
    CHECK(std::ranges::distance(upper) == 2);

    CHECK_THROWS_AS(parser.parse_args(Tokens{"--nope"}), argparse::ArgumentError);
}

static void validators_and_schema()
{
    argparse::ArgumentParser parser("v");
    parser.add_argument("--port").check(argparse::validators::range(1, 65535), "port out of range");
    CHECK(parser.try_parse(Tokens{"--port", "80"}).has_value());
    CHECK(!parser.try_parse(Tokens{"--port", "70000"}).has_value());

    constexpr auto schema = argparse::cx::schema(argparse::cx::flag("-q"), argparse::cx::value<int>("-j", "--jobs").fallback(4));
    static_assert(schema.size == 2);
    const char *const argv[] = {"prog", "-q", "-j", "9", nullptr};
    auto result = schema.parse(4, argv);
    CHECK(static_cast<bool>(result));
    CHECK(result.get<0>() == true);
    CHECK(result.get<1>() == 9);
}

static void streaming_and_formatting()
{
    // operator<< is found by argument-dependent lookup only because the module exports it
    std::ostringstream os;
    os << argparse::ByteSize(4096);
    CHECK_EQ(os.str(), "4 KiB");

#if defined(__cpp_lib_format)
    CHECK_EQ(std::format("{}", argparse::ErrorCode::MissingRequired), "missing-required");
    CHECK_EQ(std::format("{:b}", argparse::ByteSize(1536)), "1536");
    argparse::ArgumentParser parser("fmt");
    parser.add_argument("--x");
    CHECK(contains(std::format("{}", parser), "--x"));
    CHECK(contains(std::format("{:u}", parser), "fmt"));
#endif
}

static void mixed_with_the_plain_header()
{
    // built by header code, used here through the module, and the other way round
    argparse::ArgumentParser parser = mixed_make_parser();
    const argparse::ArgumentParser::Namespace &ns = parser.parse_args(Tokens{"-l", "7"});
    CHECK(mixed_level(ns) == 7);
    CHECK_EQ(mixed_help_of(parser), parser.format_help());
    CHECK(contains(mixed_help_of(parser), "verbosity level"));

    argparse::ArgumentParser strict("strict");
    strict.add_argument("--n");
    argparse::expected<argparse::ArgumentParser::Namespace, argparse::ParseFailure> failed = strict.try_parse(Tokens{"--zzz"});
    CHECK(!failed);
    if (!failed)
        CHECK(contains(mixed_failure_text(failed.error()), "--zzz"));
}

#if defined(__cpp_impl_reflection)
// Present only when the compiler implements static reflection: the module then carries reflect_cli()
// and the annotations, and the module test is built with -freflection like the module itself.
struct Reflected
{
    [[=argparse::attr::help("worker threads"), =argparse::attr::short_name('j'), =argparse::attr::range(1, 64)]] int jobs = 4;
    std::string output_dir = "out";
    [[=argparse::attr::positional]] std::vector<std::string> inputs;
};

static void reflection_through_the_module()
{
    CHECK(argparse::features::reflection);
    argparse::expected<Reflected, argparse::ParseFailure> r =
        argparse::reflect_parse<Reflected>(Tokens{"-j", "8", "--output-dir", "b", "x", "y"}, {"demo", ""});
    CHECK(r && r->jobs == 8 && r->output_dir == "b" && r->inputs.size() == 2);
    CHECK(!argparse::reflect_parse<Reflected>(Tokens{"-j", "99"}, {"demo", ""}));
}
#endif

static void callbacks_and_hooks()
{
    argparse::ArgumentParser parser("hooks");
    parser.add_argument("--name").default_value("anon");
    parser.error_formatter([](const argparse::ArgumentError &error, const argparse::ArgumentParser &) {
        return std::string("custom: ") + error.what() + "\n";
    });
    std::ostringstream out, err;
    argparse::expected<argparse::ArgumentParser::Namespace, argparse::ParseFailure> bad = parser.try_parse(Tokens{"--bogus"});
    CHECK(!bad);
    if (!bad)
        parser.report(bad.error(), out, err);
    CHECK(contains(err.str(), "custom: "));
}

int main()
{
    features_cross_the_import();
    declarative_table();
    classic_api();
    validators_and_schema();
    streaming_and_formatting();
    mixed_with_the_plain_header();
    callbacks_and_hooks();
#if defined(__cpp_impl_reflection)
    reflection_through_the_module();
#endif
    return finish("module");
}
