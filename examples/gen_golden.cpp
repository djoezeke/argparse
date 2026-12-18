#include "argparse.hpp"

#include <fstream>
#include <string>

namespace
{
    argparse::ArgumentParser make_golden_parser()
    {
        argparse::ArgumentParser parser(
            "golden-tool",
            "Golden help output for the test suite.",
            "Run with --help for the generated usage line.");

        parser.formatter()
            .format(argparse::HelpFormatter::Format::Plain)
            .width(80)
            .use_color(false);

        parser.add_argument("-v", "--verbose")
            .action("store_true")
            .help("Enable verbose output.");
        parser.add_argument("-o", "--output")
            .metavar("FILE")
            .default_value("out.txt")
            .help("Output file.");
        parser.add_argument("--mode")
            .choices({"fast", "safe"})
            .default_value("safe")
            .help("Processing mode.");
        parser.add_argument("--secret")
            .hidden()
            .help("Hidden option.");
        parser.add_argument("input").help("Input file.");

        auto &run = parser.add_subcommand("run", "Run a job.");
        run.add_argument("path").help("Job path.");

        return parser;
    }

    void write_file(const std::string &path, const std::string &contents)
    {
        std::ofstream stream(path, std::ios::binary);
        stream << contents;
    }
} // namespace

int main()
{
    argparse::ArgumentParser parser = make_golden_parser();

    write_file("tests/golden/help_plain.txt", parser.format_help());
    write_file("tests/golden/help_with_hidden.txt", parser.format_help(true));
    write_file("tests/golden/usage_plain.txt", parser.format_usage());

    parser.formatter().format(argparse::HelpFormatter::Format::Markdown);
    write_file("tests/golden/help_markdown.txt", parser.format_help());

    return 0;
}
