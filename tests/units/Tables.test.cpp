// tables_tests.cpp - lazy value ranges and the declarative option table.
// Plain C++11; the range-library checks run where <ranges> is in use.
#include <argparse/argparse.hpp>

#include "Plain.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <list>
#include <numeric>
#include <set>
#include <sstream>
#ifndef _WIN32
#include <cstring>
#endif

using argparse::ArgumentParser;
using argparse::ErrorCode;
using argparse::ValueRange;
typedef std::vector<std::string> Tokens;

// ----- lazy value ranges ---------------------------------------------------------------------

static void range_basics()
{
    ArgumentParser parser("t");
    parser.add_argument("--n").nargs('*');
    parser.add_argument("--s").nargs('*');
    const ArgumentParser::Namespace &ns = parser.parse_args(Tokens{"--n", "3", "1", "2"});

    ValueRange<int> numbers = ns["n"].values<int>();
    CHECK(numbers.size() == 3);
    CHECK(!numbers.empty());
    CHECK(numbers[0] == 3 && numbers[1] == 1 && numbers[2] == 2);
    CHECK(numbers.front() == 3 && numbers.back() == 2);

    int total = 0;
    for (int n : numbers)
    {
        total += n;
    }
    CHECK(total == 6);
    CHECK(std::accumulate(numbers.begin(), numbers.end(), 0) == 6);
    // (std::max_element and the like need forward iterators; the values are made on demand, so
    // use std::ranges::max_element or to_vector() for those)
    CHECK(*std::find(numbers.begin(), numbers.end(), 2) == 2);
    CHECK(std::distance(numbers.begin(), numbers.end()) == 3);
    CHECK(std::count_if(numbers.begin(), numbers.end(), [](int n) { return n > 1; }) == 2);

    // random access
    ValueRange<int>::iterator it = numbers.begin();
    CHECK(*(it + 2) == 2);
    CHECK(it[1] == 1);
    CHECK((numbers.end() - it) == 3);
    it += 2;
    CHECK(*it == 2);
    CHECK(it > numbers.begin() && it < numbers.end() && it >= it && it <= it && it != numbers.begin());
    CHECK(*(it - 1) == 1);
    CHECK(*(2 + numbers.begin()) == 2);
    ValueRange<int>::iterator again = numbers.begin();
    CHECK(*again++ == 3);
    CHECK(*again == 1);
    CHECK(*--again == 3);

    // into containers
    CHECK(numbers.to<std::vector<int>>().size() == 3);
    CHECK(numbers.to<std::set<int>>().size() == 3);
    CHECK(numbers.to<std::list<int>>().back() == 2);
    CHECK(numbers.to_vector()[1] == 1);
    CHECK(numbers.try_to_vector() && numbers.try_to_vector()->size() == 3);
    CHECK(numbers.to<std::vector<long>>().size() == 3); // the container's own element type

    // an empty one, and a range that was never filled
    ValueRange<int> none = ns["s"].values<int>();
    CHECK(none.empty() && none.size() == 0 && none.begin() == none.end());
    CHECK(none.to_vector().empty());
    ValueRange<int> unset;
    CHECK(unset.empty() && unset.begin() == unset.end() && unset.raw().empty());

    // text without a copy
    ValueRange<const std::string &> words = ns["n"].values<const std::string &>();
    CHECK(words.size() == 3);
    CHECK(&words[0] == &ns["n"].raw()[0]);
    CHECK(&*words.begin() == &ns["n"].raw()[0]);
    CHECK_EQ(words.back(), "2");

    // the same through the Namespace's other readers
    CHECK(ns["n"].list<int>().size() == 3);
}

static void range_laziness()
{
    ArgumentParser parser("t");
    parser.add_argument("--n").nargs('*'); // no type check: a bad value is found when it is reached
    const ArgumentParser::Namespace &ns = parser.parse_args(Tokens{"--n", "1", "two", "3"});
    ValueRange<int> numbers = ns["n"].values<int>();

    CHECK(numbers.size() == 3); // sizes and iterators do not convert
    ValueRange<int>::iterator it = numbers.begin();
    CHECK(*it == 1);            // the good one before the bad one is still readable
    ++it;
    bool threw = false;
    try
    {
        (void)*it;
    }
    catch (const argparse::ArgumentError &error)
    {
        threw = error.code() == ErrorCode::Conversion && contains(error.what(), "two") && contains(error.what(), "n");
    }
    CHECK(threw);
    CHECK(*(it + 1) == 3);

    CHECK(!numbers.try_to_vector());
    bool all_threw = false;
    try
    {
        (void)numbers.to_vector();
    }
    catch (const argparse::ArgumentError &)
    {
        all_threw = true;
    }
    CHECK(all_threw);

    // an argument checked during parsing cannot fail later
    ArgumentParser checked("t");
    std::vector<int> bound;
    checked.add_argument("--n").nargs('*').bind(bound);
    CHECK(!checked.try_parse_args(Tokens{"--n", "1", "two"}));
}

#if ARGPARSE_HAS_RANGES
static void range_library()
{
    ArgumentParser parser("t");
    parser.add_argument("--n").nargs('*');
    const ArgumentParser::Namespace &ns = parser.parse_args(Tokens{"--n", "3", "1", "2", "5"});
    static_assert(std::ranges::random_access_range<ValueRange<int>>, "random access");
    static_assert(std::ranges::view<ValueRange<int>>, "a view");
    static_assert(std::ranges::sized_range<ValueRange<int>>, "sized");
    static_assert(std::ranges::view<ValueRange<const std::string &>>, "a view of text too");

    std::vector<int> out;
    for (int v : ns["n"].values<int>() | std::views::filter([](int x) { return x > 1; }) |
                     std::views::transform([](int x) { return x * 10; }))
    {
        out.push_back(v);
    }
    CHECK(out.size() == 3 && out[0] == 30 && out[1] == 20 && out[2] == 50);
    CHECK(std::ranges::max(ns["n"].values<int>()) == 5);
    CHECK(std::ranges::distance(ns["n"].values<int>() | std::views::reverse) == 4);
    CHECK(*(ns["n"].values<int>() | std::views::reverse).begin() == 5);
#if defined(__cpp_lib_ranges_to_container)
    const std::vector<int> collected = ns["n"].values<int>() | std::ranges::to<std::vector>();
    CHECK(collected.size() == 4 && collected[3] == 5);
#endif
}
#endif

// ----- the option table ----------------------------------------------------------------------

struct Options
{
    int jobs = 4;
    bool verbose = false;
    bool color = true;
    int level = 0;
    std::string output;
    std::vector<std::string> include;
    std::string input;
    std::vector<std::string> files;
    int port = 0;
    std::string mode = "fast";
    std::string secret;
    argparse::ByteSize cache;
    std::chrono::seconds wait{5};
};

static std::vector<std::string> g_unused;

static argparse::Typed<Options> build()
{
    return argparse::make_cli<Options>(
        {"tool", "does things", "tool 1.2"},
        argparse::opt(&Options::jobs, "-j", "--jobs").help("parallel jobs").default_text("4").check(argparse::validators::range(1, 64)),
        argparse::opt(&Options::verbose, "-v", "--verbose").help("chatty"),
        argparse::opt(&Options::color, "--color").help("colored output").negatable(),
        argparse::opt(&Options::level, "-l").count().help("level"),
        argparse::opt(&Options::output, "-o", "--output").help("where").metavar("FILE"),
        argparse::opt(&Options::include, "-I", "--include").help("search path"),
        argparse::opt(&Options::input, "input").required().help("source"),
        argparse::opt(&Options::files, "files").help("more sources"),
        argparse::opt(&Options::port, "--port").env("TABLES_TEST_PORT"),
        argparse::opt(&Options::mode, "--mode").choices({"fast", "small"}),
        argparse::opt(&Options::secret, "--secret").hidden(),
        argparse::opt(&Options::cache, "--cache"),
        argparse::opt(&Options::wait, "--wait"));
}

static void table_basics()
{
    argparse::Typed<Options> cli = build();
    argparse::expected<Options, argparse::ParseFailure> got =
        cli.try_parse(Tokens{"-j", "8", "-v", "-lll", "-o", "a.out", "-I", "x", "-I", "y", "main.cora", "u", "v",
                             "--mode", "small", "--cache", "2MiB", "--wait", "1m", "--no-color"});
    CHECK(got.has_value());
    if (!got.has_value())
    {
        std::fprintf(stderr, "   %s\n", got.error().message.c_str());
        return;
    }
    CHECK(got->jobs == 8);
    CHECK(got->verbose);
    CHECK(!got->color);
    CHECK(got->level == 3);
    CHECK_EQ(got->output, "a.out");
    CHECK(got->include.size() == 2 && got->include[1] == "y");
    CHECK_EQ(got->input, "main.cora");
    CHECK(got->files.size() == 2 && got->files[0] == "u");
    CHECK_EQ(got->mode, "small");
    CHECK(got->cache.bytes == (2ULL << 20));
    CHECK(got->wait.count() == 60);

    // defaults come from the struct, and each parse starts from them
    argparse::expected<Options, argparse::ParseFailure> bare = cli.try_parse(Tokens{"only"});
    CHECK(bare.has_value());
    CHECK(bare && bare->jobs == 4 && !bare->verbose && bare->color && bare->level == 0);
    CHECK(bare && bare->include.empty() && bare->files.empty() && bare->mode == "fast" && bare->wait.count() == 5);

    // refusals
    argparse::expected<Options, argparse::ParseFailure> missing = cli.try_parse(Tokens{});
    CHECK(!missing.has_value());
    CHECK(missing.error().code == ErrorCode::MissingRequired);
    CHECK(contains(missing.error().message, "input"));
    argparse::expected<Options, argparse::ParseFailure> range = cli.try_parse(Tokens{"in", "-j", "99"});
    CHECK(!range.has_value());
    CHECK(range.error().code == ErrorCode::InvalidValue);
    argparse::expected<Options, argparse::ParseFailure> choice = cli.try_parse(Tokens{"in", "--mode", "huge"});
    CHECK(!choice.has_value());
    CHECK(choice.error().code == ErrorCode::InvalidChoice);
    CHECK(!cli.try_parse(Tokens{"in", "--cache", "lots"}).has_value());
    CHECK(!cli.try_parse(Tokens{"in", "--wait", "soon"}).has_value());

    // the table shows up in help; hidden stays out
    const std::string help = cli.format_help();
    CHECK(contains(help, "parallel jobs"));
    CHECK(contains(help, "--include"));
    CHECK(contains(help, "FILE"));
    CHECK(contains(help, "{fast,small}"));
    CHECK(contains(help, "--no-color") || contains(help, "--color"));
    CHECK(!contains(help, "--secret"));
    CHECK(contains(help, "more sources"));

    // version and help are requests, not mistakes
    argparse::expected<Options, argparse::ParseFailure> version = cli.try_parse(Tokens{"--version"});
    CHECK(!version.has_value() && version.error().code == ErrorCode::VersionRequested && version.error().is_request());
    CHECK_EQ(version.error().message, "tool 1.2");
    CHECK(cli.try_parse(Tokens{"--help"}).error().exit_code() == 0);
}

static void table_environment()
{
#ifdef _WIN32
    _putenv_s("TABLES_TEST_PORT", "8080");
#else
    setenv("TABLES_TEST_PORT", "8080", 1);
#endif
    argparse::Typed<Options> cli = build();
    argparse::expected<Options, argparse::ParseFailure> got = cli.try_parse(Tokens{"in"});
    CHECK(got.has_value() && got->port == 8080);
    argparse::expected<Options, argparse::ParseFailure> over = cli.try_parse(Tokens{"in", "--port", "9"});
    CHECK(over.has_value() && over->port == 9);
#ifdef _WIN32
    _putenv_s("TABLES_TEST_PORT", "");
#else
    unsetenv("TABLES_TEST_PORT");
#endif
}

static void table_pieces()
{
    // opt() builds values: a refinement leaves the original alone
    const argparse::Opt<Options, int> base = argparse::opt(&Options::jobs, "-j");
    const argparse::Opt<Options, int> shown = base.help("a");
    argparse::Typed<Options> one("t");
    one.add(shown);
    CHECK(contains(one.format_help(), "a"));
    argparse::Typed<Options> two("t");
    two.add(base);
    CHECK(!contains(two.format_help(), "parallel"));

    // add_all and add are the same as the single calls
    argparse::Typed<Options> all("t");
    all.add_all(argparse::opt(&Options::jobs, "-j"), argparse::opt(&Options::verbose, "-v"));
    argparse::expected<Options, argparse::ParseFailure> got = all.try_parse(Tokens{"-j", "2", "-v"});
    CHECK(got && got->jobs == 2 && got->verbose);

    // required() on an option (an operand is required anyway)
    struct Needs
    {
        std::string name;
    };
    argparse::Typed<Needs> needs = argparse::make_cli<Needs>({"t"}, argparse::opt(&Needs::name, "--name").required());
    CHECK(needs.try_parse(Tokens{"--name", "x"}).has_value());
    argparse::expected<Needs, argparse::ParseFailure> lacking = needs.try_parse(Tokens{});
    CHECK(!lacking.has_value() && lacking.error().code == ErrorCode::MissingRequired);

    // the kind can be chosen: one occurrence that takes two values, into a vector
    struct Shape
    {
        std::vector<std::string> one;
        std::vector<std::string> many;
    };
    argparse::Typed<Shape> shaped = argparse::make_cli<Shape>(
        {"t"}, argparse::opt(&Shape::one, "--one").single().nargs("2"), argparse::opt(&Shape::many, "--many"));
    argparse::expected<Shape, argparse::ParseFailure> shape =
        shaped.try_parse(Tokens{"--one", "a", "b", "--many", "x", "--many", "y"});
    CHECK(shape.has_value());
    CHECK(shape && shape->one.size() == 2 && shape->one[1] == "b" && shape->many.size() == 2);

    // an operand list with at least one
    struct Files
    {
        std::vector<std::string> names;
    };
    argparse::expected<Files, argparse::ParseFailure> some = argparse::parse<Files>(
        Tokens{"a", "b"}, {"t", ""}, argparse::opt(&Files::names, "names").nargs("+"));
    CHECK(some && some->names.size() == 2);
    CHECK(!argparse::parse<Files>(Tokens{}, {"t", ""}, argparse::opt(&Files::names, "names").nargs("+")).has_value());
}

static void parse_forms()
{
    char program[] = "tool", jobs[] = "-j", count[] = "6", input[] = "in";
    char *argv[] = {program, jobs, count, input, nullptr};
    argparse::expected<Options, argparse::ParseFailure> a = argparse::parse<Options>(
        4, argv, {"tool", ""}, argparse::opt(&Options::jobs, "-j"), argparse::opt(&Options::input, "input"));
    CHECK(a && a->jobs == 6 && a->input == "in");

    const char *const constant[] = {"tool", "-j", "7", "in", nullptr};
    argparse::expected<Options, argparse::ParseFailure> b = argparse::parse<Options>(
        4, constant, {"tool", ""}, argparse::opt(&Options::jobs, "-j"), argparse::opt(&Options::input, "input"));
    CHECK(b && b->jobs == 7);

    argparse::expected<Options, argparse::ParseFailure> c = argparse::parse<Options>(
        Tokens{"-j", "5", "in"}, {"tool", ""}, argparse::opt(&Options::jobs, "-j"), argparse::opt(&Options::input, "input"));
    CHECK(c && c->jobs == 5);

    // the result chains like any expected
    const int doubled = argparse::parse<Options>(Tokens{"-j", "5", "in"}, {"tool", ""},
                                                 argparse::opt(&Options::jobs, "-j"),
                                                 argparse::opt(&Options::input, "input"))
                            .transform([](const Options &o) { return o.jobs * 2; })
                            .value_or(-1);
    CHECK(doubled == 10);

    char jobs2[] = "-j", count2[] = "3", input2[] = "in";
    char *argv2[] = {program, jobs2, count2, input2, nullptr};
    const Options kept = argparse::parse_or_exit<Options>(4, argv2, {"tool", ""}, argparse::opt(&Options::jobs, "-j"),
                                                          argparse::opt(&Options::input, "input"));
    CHECK(kept.jobs == 3);
}

#ifndef _WIN32
static int child_main(const char *mode)
{
    char program[] = "tool", flag[] = "--version", bogus[] = "--bogus", help[] = "--help";
    char *version_argv[] = {program, flag, nullptr};
    char *bogus_argv[] = {program, bogus, nullptr};
    char *help_argv[] = {program, help, nullptr};
    char **chosen = std::strcmp(mode, "version") == 0 ? version_argv : std::strcmp(mode, "help") == 0 ? help_argv : bogus_argv;
    (void)argparse::parse_or_exit<Options>(2, chosen, {"tool", "does things", "tool 9.9"}, argparse::opt(&Options::jobs, "-j"));
    return 99; // not reached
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
    const char *capture = "tables_child_output.txt";
    CHECK(run_child(self, "version", capture) == 0);
    CHECK(contains(slurp(capture), "tool 9.9"));
    CHECK(run_child(self, "help", capture) == 0);
    CHECK(contains(slurp(capture), "does things"));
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
    range_basics();
    range_laziness();
#if ARGPARSE_HAS_RANGES
    range_library();
#endif
    table_basics();
    table_environment();
    table_pieces();
    parse_forms();
#ifndef _WIN32
    exit_tests(argv[0]);
#endif
    return finish("tables");
}
