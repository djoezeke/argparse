// format_tests.cpp - std::format and std::print support, and the C stream overloads that work everywhere.
// The std::formatter parts exist where <format> is in use (C++23, or C++20 with ARGPARSE_WITH_FORMAT).
#include <argparse/argparse.hpp>

#include "Plain.hpp"

#include <cstdio>
#include <sstream>
#include <stdexcept>

using argparse::ArgumentParser;
using argparse::ErrorCode;
using argparse::ParseFailure;
typedef std::vector<std::string> Tokens;

static std::string slurp(std::FILE *file)
{
    std::fflush(file);
    std::rewind(file);
    std::string text;
    char buffer[512];
    std::size_t got;
    while ((got = std::fread(buffer, 1, sizeof(buffer), file)) > 0)
    {
        text.append(buffer, got);
    }
    return text;
}

static void stream_tests()
{
    ArgumentParser parser("tool", "does things");
    parser.version("tool 2.0");
    parser.add_argument("--n").help("a number");

    std::FILE *file = std::tmpfile();
    CHECK(file != nullptr);
    if (file == nullptr)
    {
        return;
    }
    parser.print_help(file);
    CHECK_EQ(slurp(file), parser.format_help());
    std::rewind(file);
    parser.print_usage(file);
    CHECK(contains(slurp(file), "usage: tool"));
    std::fclose(file);

    // report() to C streams prints exactly what the ostream version prints
    const ParseFailure cases[] = {ParseFailure(ErrorCode::HelpRequested, "help requested"),
                                  ParseFailure(ErrorCode::VersionRequested, "tool 2.0"),
                                  ParseFailure(ErrorCode::UnknownOption, "unrecognized argument: --x")};
    for (std::size_t i = 0; i < 3; ++i)
    {
        std::ostringstream out, err;
        const int expected_status = parser.report(cases[i], out, err);
        std::FILE *c_out = std::tmpfile(), *c_err = std::tmpfile();
        CHECK(c_out != nullptr && c_err != nullptr);
        if (c_out == nullptr || c_err == nullptr)
        {
            return;
        }
        const int status = parser.report(cases[i], c_out, c_err);
        CHECK(status == expected_status);
        CHECK_EQ(slurp(c_out), out.str());
        CHECK_EQ(slurp(c_err), err.str());
        std::fclose(c_out);
        std::fclose(c_err);
    }
    std::ostringstream out, err;
    CHECK(parser.report(cases[0], out, err) == 0 && contains(out.str(), "does things") && err.str().empty());
    CHECK(parser.report(cases[1], out, err) == 0);
    CHECK(parser.report(cases[2], out, err) == 2 && contains(err.str(), "unrecognized argument: --x"));
}

#if ARGPARSE_HAS_FORMAT
#include <format>

template <typename... Args>
static std::string runtime_format(const std::string &pattern, const Args &...args)
{
    return std::vformat(pattern, std::make_format_args(args...));
}

static void formatter_tests()
{
    CHECK_EQ(std::format("{}", ErrorCode::InvalidValue), "invalid-value");
    CHECK_EQ(std::format("{:>15}|", ErrorCode::Parse), "          parse|");
    CHECK_EQ(std::format("{:<8}|", ErrorCode::Io), "io      |");

    const ParseFailure failure(ErrorCode::UnknownOption, "unrecognized argument: --x");
    CHECK_EQ(std::format("{}", failure), "unrecognized argument: --x");
    CHECK_EQ(std::format("{:c}", failure), "unknown-option: unrecognized argument: --x");
    bool threw = false;
    try
    {
        (void)runtime_format("{:z}", failure);
    }
    catch (const std::format_error &)
    {
        threw = true;
    }
    CHECK(threw);

    ArgumentParser parser("tool", "does things");
    parser.add_argument("--n");
    CHECK_EQ(std::format("{}", parser), parser.format_help());
    CHECK_EQ(std::format("{:u}", parser), parser.format_usage());
    threw = false;
    try
    {
        (void)runtime_format("{:q}", parser);
    }
    catch (const std::format_error &)
    {
        threw = true;
    }
    CHECK(threw);

    CHECK_EQ(std::format("{}", argparse::ByteSize(1572864)), "1.5 MiB");
    CHECK_EQ(std::format("{:e}", argparse::ByteSize(4ULL << 30)), "4GiB");
    CHECK_EQ(std::format("{:b}", argparse::ByteSize(1234)), "1234");
    CHECK_EQ(std::format("{} and {}", argparse::ByteSize(512), argparse::ByteSize(2048)), "512 B and 2 KiB");
}

static void error_format_tests()
{
    ArgumentParser parser("tool");
    parser.error_format("{0}: {1} [{2}]\n");
    parser.add_argument("--n").type<int>();
    const ArgumentParser::ParseResult result = parser.try_parse_args(Tokens{"--bogus"});
    CHECK(!result);
    CHECK_EQ(parser.format_error(argparse::ArgumentError(result.message, result.code)),
             "tool: unrecognized argument: --bogus [unknown-option]\n");
    std::ostringstream out, err;
    CHECK(parser.report(ParseFailure(result.code, result.message), out, err) == 2);
    CHECK_EQ(err.str(), "tool: unrecognized argument: --bogus [unknown-option]\n");

    // each code names itself
    const ArgumentParser::ParseResult missing_value = parser.try_parse_args(Tokens{"--n"});
    CHECK(contains(parser.format_error(argparse::ArgumentError(missing_value.message, missing_value.code)), "[missing-value]"));

    // a subcommand uses its parent's formatter and its own name
    ArgumentParser root("root");
    root.error_format("<{0}> {1}\n");
    ArgumentParser &leaf = root.add_subcommand("leaf");
    leaf.add_argument("--k");
    const ArgumentParser::ParseResult sub = root.try_parse_args(Tokens{"leaf", "--zzz"});
    CHECK(!sub);
    const std::string text = root.active_command().format_error(argparse::ArgumentError(sub.message, sub.code));
    CHECK(contains(text, "leaf") && contains(text, "unrecognized argument: --zzz"));
}

static void help_format_tests()
{
    ArgumentParser parser("tool");
    parser.add_argument("--jobs").helpf("at most {} jobs, {:.1f}% of {}", 8, 12.5, "the machine");
    CHECK(contains(parser.format_help(), "at most 8 jobs, 12.5% of the machine"));

    struct Options
    {
        int jobs = 1;
    };
    argparse::Typed<Options> cli = argparse::make_cli<Options>(
        {"t"}, argparse::opt(&Options::jobs, "-j").helpf("1 to {}", 64));
    CHECK(contains(cli.format_help(), "1 to 64"));
}
#endif

int main()
{
    stream_tests();
#if ARGPARSE_HAS_FORMAT
    formatter_tests();
    error_format_tests();
    help_format_tests();
#endif
    return finish("format");
}
