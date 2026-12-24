// cxx23_tests.cpp - expected's monadic operations and move-only callbacks.
// Plain C++11 where it can be; the move-only part is compiled only where the library has it.
//   g++ -std=c++11 -I<include> Cxx23.test.cpp          (stand-in expected, std::function callbacks)
//   g++ -std=c++23 -I<include> Cxx23.test.cpp          (std::expected, std::move_only_function)
//   g++ -std=c++23 -DARGPARSE_NO_STD_EXPECTED ...      (the stand-in again, to compare the two)
#include <argparse/argparse.hpp>

#include "Plain.hpp"

#include <memory>
#include <sstream>
#include <stdexcept>

using argparse::ArgumentParser;
using argparse::ErrorCode;
using argparse::expected;
using argparse::ParseFailure;
using argparse::unexpected;

typedef expected<int, std::string> IntOrText;

static IntOrText fail(const std::string &text) { return IntOrText(unexpected<std::string>(text)); }

static IntOrText parse_int(const std::string &text)
{
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
    {
        return fail("not a number: " + text);
    }
    return IntOrText(std::stoi(text));
}

static IntOrText twice(int n) { return IntOrText(n * 2); }
static IntOrText below_fifty(int n) { return n > 50 ? fail("too big") : IntOrText(n); }
static IntOrText minus_one(const std::string &) { return IntOrText(-1); }
static std::string to_text(int n) { return std::to_string(n); }
static int plus_one(int n) { return n + 1; }
static int length_of(const std::string &text) { return static_cast<int>(text.size()); }
static int always_zero(const std::string &) { return 0; }

static void and_then_tests()
{
    CHECK(parse_int("21").and_then(twice).and_then(below_fifty).value() == 42);
    CHECK(parse_int("30").and_then(twice).and_then(below_fifty).error() == "too big");
    CHECK(parse_int("x").and_then(twice).and_then(below_fifty).error() == "not a number: x");

    const IntOrText kept = parse_int("4");
    CHECK(kept.and_then(twice).value() == 8); // the const & overload
    CHECK(kept.value() == 4);                 // and the original is untouched
    IntOrText mutable_one = parse_int("5");
    CHECK(mutable_one.and_then(twice).value() == 10);
}

static int g_seen = 0, g_calls = 0;
static void remember(int n) { g_seen = n; }
static void count_call(int) { ++g_calls; }

static void transform_tests()
{
    CHECK(parse_int("7").transform(to_text).value() == "7");
    CHECK(parse_int("q").transform(plus_one).error() == "not a number: q");
    CHECK(parse_int("2").transform(plus_one).value() == 3);

    const expected<void, std::string> done = parse_int("9").transform(remember); // void result
    CHECK(done.has_value());
    CHECK(g_seen == 9);
    const expected<void, std::string> skipped = parse_int("z").transform(count_call);
    CHECK(!skipped.has_value());
    CHECK(g_calls == 0);
    CHECK(skipped.error() == "not a number: z");
}

static void or_else_tests()
{
    CHECK(parse_int("x").or_else(minus_one).value() == -1);
    CHECK(parse_int("5").or_else(minus_one).value() == 5);

    CHECK(parse_int("x").transform_error(length_of).error() == 15);
    CHECK(parse_int("8").transform_error(always_zero).value() == 8);

    CHECK(parse_int("x").error_or(std::string("none")) == "not a number: x");
    CHECK(parse_int("1").error_or(std::string("none")) == "none");
}

typedef expected<std::unique_ptr<int>, std::string> Owned;
static std::unique_ptr<int> bump(std::unique_ptr<int> p)
{
    *p += 1;
    return p;
}
static Owned pass_on(std::unique_ptr<int> p) { return Owned(std::move(p)); }

static void move_only_value_tests()
{
    Owned owned{std::unique_ptr<int>(new int(5))};
    Owned bumped = std::move(owned).transform(bump);
    CHECK(bumped.has_value());
    CHECK(**bumped == 6);

    Owned failed{unexpected<std::string>("gone")};
    Owned still = std::move(failed).and_then(pass_on);
    CHECK(still.error() == "gone");
}

typedef expected<void, std::string> Status;
static IntOrText three() { return IntOrText(3); }
static Status ok_status(const std::string &) { return Status(); }

static void void_tests()
{
    const Status good;
    const Status bad{unexpected<std::string>("boom")};
    CHECK(good.has_value());
    CHECK(!bad.has_value());
    CHECK(bad.error() == "boom");
    good.value();
    CHECK_THROWS_AS(bad.value(), argparse::bad_expected_access<std::string>);

    CHECK(good.and_then(three).value() == 3);
    CHECK(bad.and_then(three).error() == "boom");
    CHECK(bad.or_else(ok_status).has_value());
    CHECK(good == Status());
    CHECK(bad != good);
}

static int times_ten(const ArgumentParser::Namespace &args) { return args.get<int>("jobs") * 10; }

static int exit_status(ArgumentParser &parser, const std::vector<std::string> &tokens,
                       std::ostringstream &out, std::ostringstream &err)
{
    expected<int, ParseFailure> outcome = parser.try_parse(tokens).transform(times_ten);
    return outcome ? *outcome : parser.report(outcome.error(), out, err);
}

static void report_tests()
{
    ArgumentParser parser("tool");
    parser.version("tool 1.2");
    int jobs = 1;
    parser.add_argument("-j", "--jobs").bind(jobs);

    std::ostringstream out, err;
    CHECK(exit_status(parser, {"-j", "4"}, out, err) == 40);
    CHECK(exit_status(parser, {"--version"}, out, err) == 0);
    CHECK_EQ(out.str(), "tool 1.2\n");
    CHECK(exit_status(parser, {"--help"}, out, err) == 0);
    CHECK(contains(out.str(), "usage:"));
    CHECK(exit_status(parser, {"--bogus"}, out, err) == 2);
    CHECK(contains(err.str(), "unrecognized argument: --bogus"));

    const ParseFailure help(ErrorCode::HelpRequested, "help requested");
    CHECK(help.is_request());
    CHECK(help.exit_code() == 0);
    CHECK(ParseFailure(ErrorCode::InvalidValue, "x").exit_code() == 2);
}

static int g_counter = 0;
static int count_up(const ArgumentParser::Context &) { return ++g_counter; }

static void copyable_callback_tests()
{
    ArgumentParser parser("tool");
    ArgumentParser::CommandHandler named = count_up;
    parser.on_run(named);                                 // an lvalue std::function is copied in
    parser.on_run(ArgumentParser::CommandHandler(named)); // and an rvalue is moved in
    parser.on_run(count_up);                              // a plain function works too
    std::ostringstream out, err;
    std::vector<std::string> none;
    char program[] = "tool";
    char *argv[] = {program, nullptr};
    CHECK(parser.run(1, argv, out, err) == 1);
}

#if ARGPARSE_HAS_MOVE_ONLY_FUNCTION
static void move_only_callback_tests()
{
    static_assert(!std::is_copy_constructible<ArgumentParser::Argument>::value, "Argument is move-only");
    static_assert(std::is_move_constructible<ArgumentParser::Argument>::value, "but movable");

    ArgumentParser parser("tool");
    parser.add_argument("--level").check(
        [limit = std::make_unique<int>(3)](const std::string &text) { return std::stoi(text) <= *limit; },
        "level is too high");
    parser.add_source(
        [fallback = std::make_unique<std::string>("2")](const ArgumentParser::Argument &argument,
                                                        const std::string &) -> argparse::optional<std::vector<std::string>>
        {
            if (!argument.option_names().empty() && argument.option_names().front() == "--depth")
            {
                return std::vector<std::string>{*fallback};
            }
            return argparse::nullopt;
        });
    parser.add_argument("--depth").default_value(1);
    parser.on_run([banner = std::make_unique<std::string>("ran")](const ArgumentParser::Context &context)
                  { return static_cast<int>(banner->size()) + context.args().get<int>("depth"); });
    parser.error_formatter([prefix = std::make_unique<std::string>("E:")](const argparse::ArgumentError &error,
                                                                           const ArgumentParser &)
                           { return *prefix + error.what() + "\n"; });
    parser.help_renderer([title = std::make_unique<std::string>("HELP")](const argparse::HelpModel &)
                         { return *title; });
    parser.interactive([answer = std::make_unique<std::string>("x")](const ArgumentParser::Argument &)
                       { return argparse::optional<std::string>(*answer); });

    CHECK(parser.try_parse(std::vector<std::string>{"--level", "2"}).has_value());
    CHECK(contains(parser.try_parse(std::vector<std::string>{"--level", "9"}).error().message, "level is too high"));

    std::ostringstream out, err;
    char program[] = "tool";
    char *argv[] = {program, nullptr};
    CHECK(parser.run(1, argv, out, err) == 3 + 2); // "ran" plus the depth that the source supplied
    CHECK_EQ(parser.format_help(), "HELP");

    char level[] = "--level", too_high[] = "9";
    char *bad[] = {program, level, too_high, nullptr};
    CHECK(parser.run(3, bad, out, err) == 2);
    CHECK(contains(err.str(), "E:"));
}
#endif

int main()
{
    and_then_tests();
    transform_tests();
    or_else_tests();
    move_only_value_tests();
    void_tests();
    report_tests();
    copyable_callback_tests();
#if ARGPARSE_HAS_MOVE_ONLY_FUNCTION
    move_only_callback_tests();
#endif
    return finish("cxx23");
}
