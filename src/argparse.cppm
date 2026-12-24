// ===================================================================
// Copyright © 2025 Sackey Ezekiel Etrue
// Distributed under the terms of the MIT license.
// ===================================================================
//
// Module interface unit: `import argparse;`
//
// The module re-exports the single header. The header is included in the *global module
// fragment*, so every entity keeps its normal linkage and mangling. That means:
//   * a program can mix `import argparse;` and `#include <argparse/argparse.hpp>` freely,
//     even in one translation unit, and objects built either way link together;
//   * nothing in the library changes; the module only changes how a consumer *loads* it
//     (a compiled interface instead of re-parsing ~10k lines and the standard headers
//     they pull in, in every translation unit).
//
// Macros are not exported by modules. See <argparse/macros.hpp> for ARGPARSE_ENUM_NAMES,
// and argparse::features for what this build of the library supports.
//
// Build: needs C++20, CMake 3.28+ with Ninja (see ARGPARSER_BUILD_MODULE) or a manual
// --precompile / -fmodules-ts step. The export list below is generated; do not edit it by
// hand: run scripts/gen_module_exports.py.

module;

// The module's build decides which optional parts exist. Everything that costs compile time in
// a plain C++20 include (<ranges>, <format>) is free once it is inside a compiled interface,
// so the module turns them on. (C++23 turns them on by itself.)
#if !defined(ARGPARSE_NO_RANGES) && !defined(ARGPARSE_WITH_RANGES)
    #define ARGPARSE_WITH_RANGES
#endif
#if !defined(ARGPARSE_NO_FORMAT) && !defined(ARGPARSE_WITH_FORMAT)
    #define ARGPARSE_WITH_FORMAT
#endif

// Reflection costs 0.4 s per file to include, which a compiled interface pays once. Where the compiler
// can do it (a P2996 compiler such as GCC 16 with -freflection) the module carries reflect_cli() too.
#if !defined(ARGPARSE_NO_REFLECTION) && !defined(ARGPARSE_WITH_REFLECTION) && defined(__cpp_impl_reflection)
    #define ARGPARSE_WITH_REFLECTION
#endif

#include <argparse/argparse.hpp>

export module argparse;

// --- BEGIN GENERATED EXPORTS (scripts/gen_module_exports.py) ---
export namespace argparse
{
    using ::argparse::About;
    using ::argparse::Alignment;
    using ::argparse::ArgSpec;
    using ::argparse::Argparser;
    using ::argparse::ArgumentError;
    using ::argparse::ArgumentParser;
    using ::argparse::Bindable;
    using ::argparse::BuiltinValidators;
    using ::argparse::ByteSize;
    using ::argparse::Color;
    using ::argparse::ColorTheme;
    using ::argparse::ConfigFile;
    using ::argparse::Convertible;
    using ::argparse::ErrorCode;
    using ::argparse::Formatter;
    using ::argparse::HelpEntry;
    using ::argparse::HelpError;
    using ::argparse::HelpFormatter;
    using ::argparse::HelpGroup;
    using ::argparse::HelpModel;
    using ::argparse::HelpRenderer;
    using ::argparse::Nargs;
    using ::argparse::Opt;
    using ::argparse::ParseError;
    using ::argparse::ParseFailure;
    using ::argparse::RangeValidator;
    using ::argparse::RequiredError;
    using ::argparse::RequiredIfError;
    using ::argparse::Section;
    using ::argparse::TokenRange;
    using ::argparse::Typed;
    using ::argparse::UnknownSubcommandError;
    using ::argparse::UsageError;
    using ::argparse::Validator;
    using ::argparse::ValueRange;
    using ::argparse::ValueSource;
    using ::argparse::VersionError;
    using ::argparse::bad_expected_access;
    using ::argparse::callback;
    using ::argparse::converter;
    using ::argparse::enum_names;
    using ::argparse::error_code_name;
    using ::argparse::expected;
    using ::argparse::features;
    using ::argparse::make_cli;
    using ::argparse::nullopt;
    using ::argparse::nullopt_t;
    using ::argparse::operator<<;
    using ::argparse::opt;
    using ::argparse::optional;
    using ::argparse::parse;
    using ::argparse::parse_or_exit;
    using ::argparse::string_view;
    using ::argparse::unexpected;

    namespace cx
    {
        using ::argparse::cx::Kind;
        using ::argparse::cx::ListView;
        using ::argparse::cx::Names;
        using ::argparse::cx::Opt;
        using ::argparse::cx::Result;
        using ::argparse::cx::Schema;
        using ::argparse::cx::Status;
        using ::argparse::cx::count;
        using ::argparse::cx::flag;
        using ::argparse::cx::help;
        using ::argparse::cx::is_list;
        using ::argparse::cx::is_positional;
        using ::argparse::cx::multi;
        using ::argparse::cx::positional;
        using ::argparse::cx::rest;
        using ::argparse::cx::schema;
        using ::argparse::cx::takes_value;
        using ::argparse::cx::value;
    }

    namespace validators
    {
        using ::argparse::validators::at_least;
        using ::argparse::validators::at_most;
        using ::argparse::validators::directory;
        using ::argparse::validators::exists;
        using ::argparse::validators::file;
        using ::argparse::validators::length;
        using ::argparse::validators::not_empty;
        using ::argparse::validators::one_of;
        using ::argparse::validators::range;
        using ::argparse::validators::type;
    }
}
// --- END GENERATED EXPORTS ---

// Written by hand: names that exist only where the compiler implements static reflection, which the
// generator (it asks Clang) cannot see. scripts/gen_module_exports.py --check verifies this list
// against namespace argparse::attr in the header.
#if ARGPARSE_HAS_REFLECTION
export namespace argparse
{
    using ::argparse::reflect_cli;
    using ::argparse::reflect_parse;
    using ::argparse::reflect_parse_or_exit;
    using ::argparse::reflected_enum_names;

    namespace attr
    {
        using ::argparse::attr::Env;
        using ::argparse::attr::Global;
        using ::argparse::attr::Help;
        using ::argparse::attr::Hidden;
        using ::argparse::attr::Count;
        using ::argparse::attr::Metavar;
        using ::argparse::attr::Name;
        using ::argparse::attr::Named;
        using ::argparse::attr::Nargs;
        using ::argparse::attr::Negatable;
        using ::argparse::attr::Positional;
        using ::argparse::attr::Range;
        using ::argparse::attr::Required;
        using ::argparse::attr::Short;
        using ::argparse::attr::Skip;
        using ::argparse::attr::count;
        using ::argparse::attr::env;
        using ::argparse::attr::global;
        using ::argparse::attr::help;
        using ::argparse::attr::hidden;
        using ::argparse::attr::metavar;
        using ::argparse::attr::name;
        using ::argparse::attr::named;
        using ::argparse::attr::nargs;
        using ::argparse::attr::negatable;
        using ::argparse::attr::positional;
        using ::argparse::attr::range;
        using ::argparse::attr::required;
        using ::argparse::attr::short_name;
        using ::argparse::attr::skip;
    }
}
#endif
