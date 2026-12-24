// The header side of the module test: this file is compiled from <argparse/argparse.hpp> with no
// `import`. Module.test.cpp calls these functions with objects built through the module, so a
// pass means both ways of loading the library name the very same types and functions.
#include <argparse/argparse.hpp>

#include <string>
#include <utility>
#include <vector>

argparse::ArgumentParser mixed_make_parser()
{
    argparse::ArgumentParser parser("mixed");
    parser.add_argument("--level", "-l").help("verbosity level").default_value("1");
    return parser;
}

std::string mixed_help_of(const argparse::ArgumentParser &parser)
{
    return parser.format_help();
}

int mixed_level(const argparse::ArgumentParser::Namespace &ns)
{
    return ns["level"].as<int>();
}

std::string mixed_failure_text(const argparse::ParseFailure &failure)
{
    return std::string(argparse::error_code_name(failure.code)) + ": " + failure.message;
}
