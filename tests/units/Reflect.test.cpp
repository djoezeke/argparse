// Reflect.test.cpp - argparse::reflect_cli() and the argparse::attr annotations (C++26 reflection).
// Needs a compiler with P2996 (GCC 16: -std=c++26 -freflection). Without one this file builds to a program
// that says so and exits with 77, the status that ctest treats as "skipped" (SKIP_RETURN_CODE).
#ifndef ARGPARSE_WITH_REFLECTION
#define ARGPARSE_WITH_REFLECTION
#endif
#include <argparse/argparse.hpp>

#include "Plain.hpp"

#include <cstdlib>
#include <sstream>
#ifndef _WIN32
#include <cstring>
#endif

#if !ARGPARSE_HAS_REFLECTION

int main()
{
    std::fprintf(stderr, "reflect: skipped, this compiler does not implement static reflection\n");
    return 77;
}

#else

namespace a = argparse::attr;
using argparse::ErrorCode;
typedef std::vector<std::string> Tokens;

enum class [[=a::named]] Level
{
    Low,
    MediumHigh,
    extra_strong,
    Maximum [[=a::name("max")]]
};

enum class Mode
{
    Fast,
    Safe
};
template <>
struct argparse::enum_names<Mode> : argparse::reflected_enum_names<Mode>
{
};

enum class Plain // no annotation, no specialization: integers, as before
{
    A,
    B
};

struct Sample
{
    [[=a::help("worker threads"), =a::short_name('j'), =a::range(1, 64)]] int jobs = 4;
    [[=a::help("more output")]] bool verbose = false;
    std::string output_dir = "out";
    std::string outputFile = "a.out";
    std::string HTTPServer = "localhost";
    bool v = false;
    [[=a::count, =a::short_name('q')]] int quiet = 0;
    [[=a::negatable]] bool color = true;
    [[=a::name("target"), =a::metavar("TRIPLE"), =a::help("what to build for")]] std::string arch = "native";
    [[=a::env("ARGPARSE_REFLECT_TEST_SEED")]] int seed = 7;
    [[=a::required]] std::string token;
    [[=a::hidden]] int secret = 0;
    [[=a::skip]] int internal = 42;
    [[=a::nargs("+")]] std::vector<int> ids;
    Level level = Level::Low;
    Mode mode = Mode::Fast;
    Plain plain = Plain::A;
    [[=a::positional, =a::help("files to read")]] std::vector<std::string> inputs;
};

struct WithPrivate
{
    int shown = 2;

private:
    int hidden_value = 1;

public:
    int hidden() const { return hidden_value; }
};

static std::string help_of(argparse::Typed<Sample> &cli) { return cli.parser().format_help(); }

static void names_and_kinds()
{
    argparse::Typed<Sample> cli = argparse::reflect_cli<Sample>({"tool", "does things", "tool 1.0"});
    const std::string help = help_of(cli);
    CHECK(contains(help, "-j, --jobs"));
    CHECK(contains(help, "worker threads"));
    CHECK(contains(help, "--verbose"));
    CHECK(contains(help, "--output-dir"));  // snake_case
    CHECK(contains(help, "--output-file")); // camelCase
    CHECK(contains(help, "--http-server")); // an acronym
    CHECK(contains(help, " -v"));           // a one-letter member
    CHECK(contains(help, "-q, --quiet"));
    CHECK(contains(help, "--color"));
    CHECK(contains(help, "--target TRIPLE")); // name and metavar
    CHECK(contains(help, "what to build for"));
    CHECK(!contains(help, "--internal"));  // skipped
    CHECK(!contains(help, "--secret"));    // hidden
    CHECK(contains(help, "files to read"));
    CHECK(contains(cli.parser().format_help(true), "--secret")); // shown by --help-all
}

static void parsing()
{
    Sample plain_defaults = [] {
        argparse::expected<Sample, argparse::ParseFailure> r =
            argparse::reflect_parse<Sample>(Tokens{"--token", "t"}, {"tool"});
        CHECK(r.has_value());
        return r ? *r : Sample();
    }();
    CHECK(plain_defaults.jobs == 4);
    CHECK_EQ(plain_defaults.output_dir, "out");
    CHECK(plain_defaults.seed == 7);
    CHECK(plain_defaults.color);
    CHECK(plain_defaults.internal == 42);
    CHECK(plain_defaults.level == Level::Low);

    argparse::expected<Sample, argparse::ParseFailure> r = argparse::reflect_parse<Sample>(
        Tokens{"-j", "8", "--verbose", "--output-dir", "build", "--output-file", "x", "--http-server", "h", "-v", "-qq",
               "--no-color", "--target", "arm", "--token", "T", "--ids", "1", "2", "3", "--level", "medium-high",
               "--mode", "safe", "--plain", "1", "one.txt", "two.txt"},
        {"tool"});
    CHECK(r.has_value());
    if (!r)
    {
        std::fprintf(stderr, "   %s\n", r.error().message.c_str());
        return;
    }
    CHECK(r->jobs == 8);
    CHECK(r->verbose);
    CHECK_EQ(r->output_dir, "build");
    CHECK_EQ(r->outputFile, "x");
    CHECK_EQ(r->HTTPServer, "h");
    CHECK(r->v);
    CHECK(r->quiet == 2);
    CHECK(!r->color);
    CHECK_EQ(r->arch, "arm");
    CHECK_EQ(r->token, "T");
    CHECK(r->ids.size() == 3 && r->ids[2] == 3);
    CHECK(r->level == Level::MediumHigh);
    CHECK(r->mode == Mode::Safe);
    CHECK(r->plain == Plain::B); // an unnamed enum still reads its number
    CHECK(r->inputs.size() == 2 && r->inputs[1] == "two.txt");
}

static void checks_and_requirements()
{
    argparse::expected<Sample, argparse::ParseFailure> none = argparse::reflect_parse<Sample>(Tokens{}, {"tool"});
    CHECK(!none && none.error().code == ErrorCode::MissingRequired);

    argparse::expected<Sample, argparse::ParseFailure> too_many =
        argparse::reflect_parse<Sample>(Tokens{"--token", "t", "-j", "100"}, {"tool"});
    CHECK(!too_many && too_many.error().code == ErrorCode::InvalidValue);
    argparse::expected<Sample, argparse::ParseFailure> too_few =
        argparse::reflect_parse<Sample>(Tokens{"--token", "t", "-j", "0"}, {"tool"});
    CHECK(!too_few);
    argparse::expected<Sample, argparse::ParseFailure> edge =
        argparse::reflect_parse<Sample>(Tokens{"--token", "t", "-j", "64"}, {"tool"});
    CHECK(edge && edge->jobs == 64);

    argparse::expected<Sample, argparse::ParseFailure> skipped =
        argparse::reflect_parse<Sample>(Tokens{"--token", "t", "--internal", "1"}, {"tool"});
    CHECK(!skipped && skipped.error().code == ErrorCode::UnknownOption);

    argparse::expected<Sample, argparse::ParseFailure> bad_level =
        argparse::reflect_parse<Sample>(Tokens{"--token", "t", "--level", "Medium_High"}, {"tool"});
    CHECK(!bad_level && bad_level.error().code == ErrorCode::InvalidChoice);
}

static void environment()
{
#ifndef _WIN32
    setenv("ARGPARSE_REFLECT_TEST_SEED", "99", 1);
    argparse::expected<Sample, argparse::ParseFailure> r = argparse::reflect_parse<Sample>(Tokens{"--token", "t"}, {"tool"});
    CHECK(r && r->seed == 99);
    unsetenv("ARGPARSE_REFLECT_TEST_SEED");
#endif
}

static void enums()
{
    const auto names = argparse::enum_names<Level>::values();
    CHECK(names.size() == 4);
    CHECK_EQ(names[0].first, "low");
    CHECK_EQ(names[1].first, "medium-high");
    CHECK_EQ(names[2].first, "extra-strong");
    CHECK_EQ(names[3].first, "max"); // renamed with [[=a::name]]
    CHECK(argparse::enum_names<Mode>::values()[1].second == Mode::Safe);
    CHECK_EQ(argparse::enum_names<Mode>::values()[1].first, "safe");
    CHECK(!argparse::detail::has_enum_names<Plain>::value); // no annotation: the legacy integer behaviour
    argparse::expected<Sample, argparse::ParseFailure> r =
        argparse::reflect_parse<Sample>(Tokens{"--token", "t", "--level", "max"}, {"tool"});
    CHECK(r && r->level == Level::Maximum);
}

static void table_overrides()
{
    // an explicit entry replaces the reflected option of the same member
    argparse::expected<Sample, argparse::ParseFailure> renamed = argparse::reflect_parse<Sample>(
        Tokens{"--token", "t", "-n", "5"}, {"tool"}, argparse::opt(&Sample::jobs, "-n", "--num"));
    CHECK(renamed && renamed->jobs == 5);
    argparse::expected<Sample, argparse::ParseFailure> old_name = argparse::reflect_parse<Sample>(
        Tokens{"--token", "t", "--jobs", "5"}, {"tool"}, argparse::opt(&Sample::jobs, "-n", "--num"));
    CHECK(!old_name && old_name.error().code == ErrorCode::UnknownOption);

    // an entry for a member the struct skips is still registered
    argparse::expected<Sample, argparse::ParseFailure> extra = argparse::reflect_parse<Sample>(
        Tokens{"--token", "t", "--internal", "9"}, {"tool"}, argparse::opt(&Sample::internal, "--internal"));
    CHECK(extra && extra->internal == 9);

    // the order of the struct is kept: --jobs still comes before --verbose
    argparse::Typed<Sample> cli = argparse::reflect_cli<Sample>({"tool"}, argparse::opt(&Sample::jobs, "-n", "--num"));
    const std::string help = help_of(cli);
    CHECK(help.find("--num") < help.find("--verbose"));
}

static void access_and_forms()
{
    argparse::expected<WithPrivate, argparse::ParseFailure> r =
        argparse::reflect_parse<WithPrivate>(Tokens{"--shown", "5"}, {"tool"});
    CHECK(r && r->shown == 5 && r->hidden() == 1);
    CHECK(!argparse::reflect_parse<WithPrivate>(Tokens{"--hidden-value", "5"}, {"tool"}));

    char program[] = "tool", token[] = "--token", value[] = "t", jobs[] = "-j", count[] = "3";
    char *argv[] = {program, token, value, jobs, count, nullptr};
    argparse::expected<Sample, argparse::ParseFailure> a = argparse::reflect_parse<Sample>(5, argv, {"tool"});
    CHECK(a && a->jobs == 3);
    const char *const constant[] = {"tool", "--token", "t", "-j", "6", nullptr};
    argparse::expected<Sample, argparse::ParseFailure> b = argparse::reflect_parse<Sample>(5, constant, {"tool"});
    CHECK(b && b->jobs == 6);
    const Sample kept = argparse::reflect_parse_or_exit<Sample>(5, argv, {"tool"});
    CHECK(kept.jobs == 3);

    // the version, when asked for, comes back as a request, not a failure to report
    argparse::expected<Sample, argparse::ParseFailure> version =
        argparse::reflect_parse<Sample>(Tokens{"--version"}, {"tool", "", "tool 2.0"});
    CHECK(!version && version.error().is_request());
}

#ifndef _WIN32
static int child_main(const char *mode)
{
    char program[] = "tool", flag[] = "--version", bogus[] = "--bogus", help[] = "--help";
    char *version_argv[] = {program, flag, nullptr};
    char *bogus_argv[] = {program, bogus, nullptr};
    char *help_argv[] = {program, help, nullptr};
    char **chosen = std::strcmp(mode, "version") == 0 ? version_argv : std::strcmp(mode, "help") == 0 ? help_argv : bogus_argv;
    (void)argparse::reflect_parse_or_exit<Sample>(2, chosen, {"tool", "does things", "tool 9.9"});
    return 99;
}

static int run_child(const char *self, const char *mode, const char *capture)
{
    const std::string command = std::string("\"") + self + "\" --child " + mode + " > " + capture + " 2>&1";
    const int status = std::system(command.c_str());
    return WEXITSTATUS(status);
}

static std::string slurp(const char *path)
{
    std::ostringstream text;
    FILE *file = std::fopen(path, "r");
    if (file == nullptr)
    {
        return "";
    }
    char buffer[512];
    std::size_t got;
    while ((got = std::fread(buffer, 1, sizeof(buffer), file)) > 0)
    {
        text.write(buffer, static_cast<std::streamsize>(got));
    }
    std::fclose(file);
    return text.str();
}

static void exit_tests(const char *self)
{
    const char *capture = "reflect_child_output.txt";
    CHECK(run_child(self, "version", capture) == 0);
    CHECK(contains(slurp(capture), "tool 9.9"));
    CHECK(run_child(self, "help", capture) == 0);
    CHECK(contains(slurp(capture), "worker threads"));
    CHECK(run_child(self, "bogus", capture) == 2);
    CHECK(contains(slurp(capture), "unrecognized argument: --bogus"));
    std::remove(capture);
}
#endif

int main(int argc, char **argv)
{
#ifndef _WIN32
    if (argc == 3 && std::strcmp(argv[1], "--child") == 0)
    {
        return child_main(argv[2]);
    }
#else
    (void)argc;
    (void)argv;
#endif
    static_assert(argparse::features::reflection, "this test needs reflection");
    names_and_kinds();
    parsing();
    checks_and_requirements();
    environment();
    enums();
    table_overrides();
    access_and_forms();
#ifndef _WIN32
    exit_tests(argv[0]);
#endif
    return finish("reflect");
}

#endif // ARGPARSE_HAS_REFLECTION
