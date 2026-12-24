# argparse.hpp

A fast, small, highly customizable command-line argument parser for C++11 and later, in one header with no dependencies.

```cpp args="Ada -n 2 --shout"
#include <argparse/argparse.hpp>
#include <iostream>

int main(int argc, char **argv)
{
    int times = 1;
    bool shout = false;
    std::string name;

    argparse::ArgumentParser parser("greet", "Greets people.");
    parser.add_argument("name").bind(name).help("who to greet");
    parser.add_argument("-n", "--times").bind(times).help("how many times");
    parser.add_argument("-s", "--shout").action("store_true").bind(shout).help("use capitals");

    parser.on_run([&](const argparse::ArgumentParser::Context &) {
        for (int i = 0; i < times; ++i)
            std::cout << (shout ? "HELLO, " : "Hello, ") << name << "!\n";
        return 0;
    });
    return parser.run(argc, argv); // prints help, version and errors for you
}
```

```output
HELLO, Ada!
HELLO, Ada!
```

- **One header.** Copy `include/argparse/argparse.hpp`, or add the repository with CMake. Nothing to build or link.
- **C++11 through C++26** on GCC, Clang and MSVC. Nothing is required beyond C++11; newer standards add `std::expected` chaining, move-only callbacks, `std::format` and `std::print`, ranges, `import argparse;` and, on a compiler that has it, a parser declared by reflecting your struct ([C++23 and later](#c23-and-later)).
- **Fast and small.** Argument vectors are viewed in place and copied once, when a value is stored. A re-parse recycles its storage (2 allocations for an 18-token line, down from 83), and a parser that does not use a feature does not pay for it. An optional compile-time schema (`argparse::cx`) parses with no heap, no exceptions and no virtual calls.
- **Customizable.** Your own types, validators, value sources (environment, config files, anything), help and error text, subcommands, POSIX and GNU conventions.
- **Four ways to declare and read values**, pick what suits the program: variables you bind (`bind`), a struct (`Typed<Options>`), a table over a struct (`opt(&Options::jobs, "-j")`, [see below](#a-table-for-your-options)), or a lookup (`args["jobs"].as<int>()`).
- **Values you do not parse by hand**: byte sizes (`4GiB`), durations (`2h30m`), paths and enums by name.

## Contents

1. [Install](#install)
2. [Quick start](#quick-start)
3. [Guide](#guide)
   - [Declaring arguments](#declaring-arguments)
   - [Reading values](#reading-values)
   - [Lazy value ranges](#lazy-value-ranges)
   - [Binding to variables](#binding-to-variables)
   - [A struct for your options](#a-struct-for-your-options)
   - [A table for your options](#a-table-for-your-options)
   - [Tokens from anywhere](#tokens-from-anywhere)
   - [Errors as values](#errors-as-values)
   - [Chaining results](#chaining-results)
   - [Your own types](#your-own-types)
   - [Sizes, durations, paths and enum names](#sizes-durations-paths-and-enum-names)
   - [Validators](#validators)
   - [Where values come from](#where-values-come-from)
   - [Subcommands](#subcommands)
   - [POSIX and GNU conventions](#posix-and-gnu-conventions)
   - [Help, errors and completion](#help-errors-and-completion)
   - [Compile-time schema](#compile-time-schema)
   - [C++23 and later](#c23-and-later): [features](#choosing-the-features), [move-only callbacks](#move-only-callbacks), [format and print](#formatting-and-printing), [modules](#modules), [reflection](#reflection-c26)
   - [Several files](#several-files)
4. [Which standard gives what](#which-standard-gives-what)
5. [Performance and footprint](#performance-and-footprint)
6. [API reference](#api-reference)
7. [Compatibility, testing and limits](#compatibility-testing-and-limits)

## Install

The library is one header, `include/argparse/argparse.hpp` (`include/argparse.hpp` forwards to it, so both `<argparse/argparse.hpp>` and `<argparse.hpp>` work). Use it in any of these ways.

**Copy the header.** Put `argparse/argparse.hpp` somewhere on your include path and include it.

```text
#include <argparse/argparse.hpp>
```

**As a CMake subdirectory** (a git submodule, for example). Point at the directory that holds `CMakeLists.txt`, not at `include/`:

```text
add_subdirectory(deps/argparse)
target_link_libraries(my_tool PRIVATE Argparse::Argparse)
```

**With FetchContent:**

```text
include(FetchContent)
FetchContent_Declare(Argparse GIT_REPOSITORY https://github.com/djoezeke/argparse.git GIT_TAG <a release tag or commit>)
FetchContent_MakeAvailable(Argparse)
target_link_libraries(my_tool PRIVATE Argparse::Argparse)
```

**Installed** (`cmake --install build --prefix <dir>`), then in your project:

```text
find_package(Argparse CONFIG REQUIRED)
target_link_libraries(my_tool PRIVATE Argparse::Argparse)
```

The target sets no language standard above C++11; your project chooses it, and newer standards switch on extra features.

By default every definition is `inline`, so the header can be included from any number of files. In a large project you can compile it once instead:

```text
// every file, before including (or -DARGPARSE_DECLARATIONS_ONLY on the command line):
#define ARGPARSE_DECLARATIONS_ONLY
#include <argparse/argparse.hpp>

// exactly one .cpp file:
#define ARGPARSE_IMPLEMENTATION
#include <argparse/argparse.hpp>
```

See [Several files](#several-files).

## Quick start

The same small tool three ways. Pick the style you like; they mix freely.

### 1. Look values up

```cpp args="Ada -n 2 --shout"
#include <argparse/argparse.hpp>
#include <cctype>
#include <iostream>

int main(int argc, char **argv)
{
    argparse::ArgumentParser parser("greet", "Greets people.");
    parser.add_argument("name").help("who to greet");
    parser.add_argument("-n", "--times").default_value(1).help("how many times");
    parser.add_argument("-s", "--shout").action("store_true").help("use capitals");

    try
    {
        const auto &args = parser.parse_args(argc, argv);
        std::string name = args["name"].as<std::string>();
        if (args["shout"].as<bool>())
            for (char &c : name)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (int i = 0; i < args["times"].as<int>(); ++i)
            std::cout << "Hello, " << name << "!\n";
    }
    catch (const argparse::HelpError &)
    {
        parser.print_help();
    }
    catch (const argparse::ArgumentError &error)
    {
        std::cerr << parser.format_error(error);
        return 2;
    }
}
```

```output
Hello, ADA!
Hello, ADA!
```

`parse_args` throws `argparse::ArgumentError` (and `HelpError` for `-h`); `try_parse_args` and `try_parse` return the failure instead.

### 2. Bind to your variables

```cpp args="-j 8 -I src -I include -v --ratio 0.25 main.cpp"
#include <argparse/argparse.hpp>
#include <iostream>
#include <vector>

int main(int argc, char **argv)
{
    int jobs = 4;                      // the variable's own value is the default
    double ratio = 1.0;
    bool verbose = false;
    std::string input;
    std::vector<std::string> include;

    argparse::ArgumentParser parser("build", "Builds things.");
    parser.add_argument("-j", "--jobs").bind(jobs).help("parallel jobs");
    parser.add_argument("--ratio").bind(ratio);
    parser.add_argument("-v", "--verbose").action("store_true").bind(verbose);
    parser.add_argument("-I", "--include").action("append").bind(include);
    parser.add_argument("input").bind(input);

    const auto args = parser.try_parse(argc, argv); // argparse::expected<Namespace, ParseFailure>
    if (!args)
    {
        const bool asked = args.error().code == argparse::ErrorCode::HelpRequested;
        (asked ? std::cout : std::cerr) << args.error().message << '\n';
        return asked ? 0 : 2;
    }
    std::cout << "jobs=" << jobs << " ratio=" << ratio << " verbose=" << verbose << " input=" << input
              << " include=" << include.size() << '\n';
}
```

```output
jobs=8 ratio=0.25 verbose=1 input=main.cpp include=2
```

### 3. Declare a struct

```cpp args="-j 8 --output x.bin -I a -I b"
#include <argparse/argparse.hpp>
#include <iostream>
#include <vector>

struct Options
{
    int jobs = 4;
    std::string output = "a.out";
    std::vector<std::string> include;
    bool verbose = false;
};

int main(int argc, char **argv)
{
    argparse::Typed<Options> cli("tool", "Does things.");
    cli.add(&Options::jobs, "-j", "--jobs").help("parallel jobs");
    cli.add(&Options::output, "-o", "--output");
    cli.add(&Options::include, "-I", "--include").action("append");
    cli.add(&Options::verbose, "-v", "--verbose").action("store_true");

    const auto result = cli.try_parse(argc, argv); // argparse::expected<Options, ParseFailure>
    if (!result)
    {
        std::cerr << result.error().message << '\n';
        return 2;
    }
    const Options &options = *result;
    std::cout << options.jobs << ' ' << options.output << ' ' << options.include.size() << '\n';
}
```

```output
8 x.bin 2
```

## Guide

### Declaring arguments

`add_argument` takes one or more names. A name starting with `-` is an option, anything else is an operand (positional). Every call returns the `Argument`, so the settings chain.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    argparse::ArgumentParser parser("demo", "What it does.", "Epilog shown after the options.");

    parser.add_argument("-o", "--output").help("write here").metavar("FILE");
    parser.add_argument("--mode").choices({"fast", "slow"}).default_value("fast");
    parser.add_argument("-v", "--verbose").action("store_true");        // flag
    parser.add_argument("-q").action("count");                          // -q, -qq, -qqq
    parser.add_argument("-I").action("append");                         // may repeat
    parser.add_argument("--level").nargs('?').implicit_value(3);        // --level or --level N
    parser.add_argument("--pair").nargs(2);                             // exactly two values
    parser.add_argument("--token").env("DEMO_TOKEN").required();        // or $DEMO_TOKEN
    parser.add_argument("--color").action("store_true").negatable();    // --color and --no-color
    parser.add_argument("files").nargs('*').help("input files");        // operands

    std::cout << parser.format_usage();
}
```

```output
usage: demo [--help] [--help-all] [--output FILE] [--mode {fast,slow}] [--verbose] [-q] [-I I] [--level [LEVEL]] [--pair PAIR PAIR] --token TOKEN [--color] [files ...]
```

Actions are `store` (the default), `store_true`, `store_false`, `append`, `count`, `help`, `help_all` and `version`. `nargs` takes `'?'`, `'*'`, `'+'`, a count, a `(min, max)` pair or an `argparse::Nargs`.

Related tools:

| Need                           | Use                                                                |
| ------------------------------ | ------------------------------------------------------------------ |
| Allowed values                 | `choices({"a", "b"})`                                              |
| Default value                  | `default_value(x)`, `default_values({"a", "b"})`                   |
| Value when the option has none | `implicit_value(x)`                                                |
| Environment variable           | `env("NAME")`, with `ArgumentParser::env_prefix("TOOL_")` in front |
| Must be given                  | `required()`                                                       |
| Hidden from `--help`           | `hidden()` (shown by `--help-all`)                                 |
| Needs or excludes another      | `depends_on("x")`, `requires_all({...})`, `conflicts_with("x")`    |
| Accepted by subcommands too    | `global()`                                                         |
| Check a value                  | `check(...)`, `type<T>()`, see [Validators](#validators)           |
| Option groups                  | `add_argument_group`, `add_mutually_exclusive_group`               |

#### Arguments as data: `ArgSpec`

An `ArgSpec` describes an argument with plain fields, handy when the arguments come from a table.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    argparse::ArgumentParser parser("tool");

    argparse::ArgSpec jobs = argparse::ArgSpec(); // empty: no help, no default, not required
    jobs.names = {"-j", "--jobs"};
    jobs.help = "parallel jobs";
    jobs.default_value = "4";
    parser.add(jobs).type<int>();

    argparse::ArgSpec mode = argparse::ArgSpec();
    mode.names = {"--mode"};
    mode.choices = {"fast", "slow"};
    mode.required = true;
    parser.add(mode);

    const auto &args = parser.parse_args({"--mode", "slow"});
    std::cout << args["jobs"].as<int>() << ' ' << args["mode"].as<std::string>() << '\n';
}
```

```output
4 slow
```

Fields, in this order: `names`, `help`, `metavar`, `action`, `default_value` (text, or `nullptr`), `env`, `nargs` (`"?"`, `"*"`, `"+"` or a count such as `"2"`), `choices`, `required`, `hidden`, `negatable`, `global`.

In C++20 you can name the fields, in that order:

```cpp std=20
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    argparse::ArgumentParser parser("tool");
    parser.add({.names = {"-j", "--jobs"}, .help = "parallel jobs", .default_value = "4"});
    parser.add({.names = {"--mode"}, .choices = {"fast", "slow"}, .required = true});

    const auto &args = parser.parse_args({"--mode", "fast"});
    std::cout << args["jobs"].as<int>() << ' ' << args["mode"].as<std::string>() << '\n';
}
```

```output
4 fast
```

Designated initializers do not warn under `-Wextra` from C++14 on, because the fields have default values there. In C++11 an aggregate cannot have them, so start from `ArgSpec()`, as above, or list every field.

### Reading values

Three ways, all reading the same parse result.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    argparse::ArgumentParser parser("show");
    parser.add_argument("-j", "--jobs").default_value(4);
    parser.add_argument("-o", "--output");
    parser.add_argument("-I").action("append");
    parser.add_argument("--ratio");

    const auto &args = parser.parse_args({"-j", "8", "-I", "a", "-I", "b", "--ratio", "fast"});

    std::cout << args.get<int>("jobs") << '\n';                       // the classic form
    std::cout << args["jobs"].as<int>() << '\n';                      // the lookup form
    std::cout << args["output"].value_or("stdout") << '\n';           // absent: the fallback
    for (const std::string &dir : args["I"].list<std::string>())      // every value
        std::cout << "-I " << dir << '\n';
    std::cout << args["ratio"].maybe<double>().has_value() << '\n';   // "fast" is not a number: nullopt
    std::cout << args["jobs"].provided() << args["output"].provided() << '\n'; // typed on the command line?
    std::cout << (args["jobs"].source() == argparse::ValueSource::CommandLine) << '\n';
}
```

```output
8
8
stdout
-I a
-I b
0
10
1
```

`args["name"]` returns a small view (`Namespace::Value`), valid as long as the `Namespace` is. It throws `ArgumentError` for a name that was never registered.

| `args["x"]`                     | Does                                                                                                                                   |
| ------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------- |
| `.as<T>()`                      | The first value as `T`. Throws if there is none, or it does not convert.                                                               |
| `.value_or(fallback)`           | The first value, or `fallback` when there is none. A string literal fallback gives a `std::string`.                                    |
| `.maybe<T>()`                   | An `optional<T>`: empty when there is no value or it does not convert.                                                                 |
| `.list<T>()`                    | Every value as a `std::vector<T>`.                                                                                                     |
| `.provided()`                   | Was it typed on the command line?                                                                                                      |
| `.has_value()`, `operator bool` | Does it have a value from anywhere (command line, environment, default, ...)?                                                          |
| `.source()`                     | Where the value came from: `ValueSource::CommandLine`, `Environment`, `External`, `Default`, `ActionDefault`, `Interactive` or `None`. |
| `.size()`, `.raw()`, `.name()`  | Value count, the stored text, the argument's name.                                                                                     |

The classic calls remain: `get<T>(name)`, `get_or<T>(name, fallback)`, `get_if<T>(name)`, `getlist<T>(name)`, `has`, `provided`, `source`, `raw_values`.

`T` is anything with a conversion: the arithmetic types, `bool`, `std::string`, `string_view`, enums via a [converter](#your-own-types), and your own types.

### Lazy value ranges

`args["x"].values<T>()` returns a `ValueRange<T>`: a view over the option's strings that converts each value when you reach it. Nothing is allocated up front, `values<const std::string &>()` copies nothing at all, and a loop that stops early converts only what it read. It is random access (`size()`, `[]`, `front()`, `back()`), and `to<Container>()`, `to_vector()` and `try_to_vector()` collect it.

```cpp std=20 flags="-DARGPARSE_WITH_RANGES" args="3 1 4 1 5 9"
#include <argparse/argparse.hpp>
#include <iostream>
#include <ranges>

int main(int argc, char **argv)
{
    argparse::ArgumentParser parser("odd");
    parser.add_argument("numbers").nargs('+');
    const auto &args = parser.parse_args(argc, argv);

    // each value is converted when the loop reaches it, and take(3) stops the loop early
    auto odd = args["numbers"].values<int>() | std::views::filter([](int n) { return n % 2 == 1; }) | std::views::take(3);
    const char *separator = "";
    for (int n : odd)
    {
        std::cout << separator << n;
        separator = " ";
    }
    std::cout << '\n';

    // the text itself, with no copies
    for (const std::string &word : args["numbers"].values<const std::string &>())
        std::cout << word.size();
    std::cout << '\n';
}
```

```output
3 1 1
111111
```

With `<ranges>` in use (see [Choosing the features](#choosing-the-features)) a `ValueRange` is a `std::ranges::view`, a random-access sized range, so views, `std::ranges::` algorithms and `std::ranges::to` work on it. Without ranges it still has `begin()`, `end()` and iterators. One caveat: because each element is produced on demand the iterator's `reference` is a value, so it reports itself as an input iterator to legacy algorithms. `std::accumulate`, `std::find`, `std::count_if` and range-`for` are fine; an algorithm that insists on forward iterators (`std::max_element` on libc++) wants `std::ranges::max_element` or `.to_vector()`.

### Binding to variables

`bind(variable)` stores the parsed value in your variable once the whole parse has succeeded.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>
#include <vector>

int main()
{
    int jobs = 4;                     // its own value is the default
    int level = 1;
    std::string name = "anon";
    std::vector<std::string> tags = {"old"};
    argparse::optional<int> depth;    // std::optional in C++17

    argparse::ArgumentParser parser("rules");
    parser.add_argument("-j").bind(jobs);
    parser.add_argument("-l").default_value(7).bind(level);   // an explicit default wins
    parser.add_argument("--name").bind(name);
    parser.add_argument("--tag").action("append").bind(tags);
    parser.add_argument("--depth").bind(depth);

    parser.parse_args({"--tag", "a", "--tag", "b", "--depth", "3"});
    std::cout << jobs << ' ' << level << ' ' << name << ' ' << tags.size() << ' ' << *depth << '\n';

    // A parse that fails changes nothing, not even the options that were fine.
    const auto failed = parser.try_parse_args({"-j", "9", "--name", "zed", "--bogus"});
    std::cout << (failed ? "ok" : "failed") << ' ' << jobs << ' ' << name << '\n';
}
```

```output
4 7 anon 2 3
failed 4 anon
```

The rules, in full:

- **Absent means untouched.** An option that was not given leaves the variable alone, so the variable's own value is the default. If you gave `default_value(...)`, the option always has a value and that value is stored.
- **Flags that were not given** (`store_true`, `count`) leave it alone too.
- **Types.** Anything `get<T>()` reads, a `std::vector<T>` (receives every value and replaces what it held), or an `optional<T>` (engaged when a value was given).
- **Checked while parsing.** A value that cannot convert is an error (`ErrorCode::InvalidValue`), exactly as with `type<T>()`. A parse that fails leaves every variable untouched.
- **Subcommands.** Variables bound in the subcommand that ran are stored, together with the parents'. Other subcommands' variables are not touched.
- **Lifetime.** The variable must outlive the parse. `const char *` and `string_view` are rejected at compile time, because they would point into text the next parse replaces. Bind a `std::string`.
- **Re-parsing.** Each successful parse stores what it found; nothing is reset. A second parse that lacks an option keeps the earlier value.
- **Cost.** Binding six variables adds about the same as six `get<T>()` calls (see [Performance](#performance-and-footprint)).

Binding works on the `Argument` returned by `add_argument`, `add(ArgSpec)` and `Typed::add`.

### A struct for your options

`Typed<Options>` ties members to arguments by pointer. Every parse starts from a fresh `Options`, and the result is returned by value.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>
#include <vector>

struct Options
{
    int jobs = 4;
    std::string output = "a.out";
    std::vector<std::string> include;
    argparse::optional<int> depth;
};

int main()
{
    argparse::Typed<Options> cli("tool", "Does things.");
    cli.add(&Options::jobs, "-j", "--jobs").help("parallel jobs");
    cli.add(&Options::output, "-o", "--output");
    cli.add(&Options::include, "-I", "--include").action("append");
    cli.add(&Options::depth, "--depth");

    const Options first = cli.parse({"-j", "8", "-I", "x", "--depth", "2"}); // throws like parse_args
    const Options second = cli.parse({"-o", "b.out"});                       // not affected by the first
    std::cout << first.jobs << ' ' << first.include.size() << ' ' << *first.depth << '\n';
    std::cout << second.jobs << ' ' << second.output << ' ' << second.include.size() << '\n';

    const auto bad = cli.try_parse({"-j", "many"});
    std::cout << (bad ? "ok" : bad.error().message) << '\n';
}
```

```output
8 1 2
4 b.out 0
invalid value for argument '-j, --jobs JOBS': many (expected an integer)
```

`Options` must be default-constructible and copy-assignable. `Typed::add(member, spec)` takes an `ArgSpec`. `cli.parser()` is the underlying `ArgumentParser`, for groups, subcommands, formatters and the rest. A `Typed` can be moved.

### A table for your options

When the struct is the whole interface, a table keeps each option's names and settings together, and one call declares, parses and handles `--help`, `--version` and mistakes:

```cpp args="-j 8 --verbose -o out.bin a.txt b.txt"
#include <argparse/argparse.hpp>
#include <iostream>
#include <string>
#include <vector>

struct Options
{
    int jobs = 4;
    bool verbose = false;
    std::string output = "a.out";
    std::vector<std::string> inputs;
};

int main(int argc, char **argv)
{
    const Options o = argparse::parse_or_exit<Options>(
        argc, argv, {"build", "Builds things.", "build 1.0"},
        argparse::opt(&Options::jobs, "-j", "--jobs").help("parallel jobs").check(argparse::validators::range(1, 64)),
        argparse::opt(&Options::verbose, "-v", "--verbose").help("more output"),
        argparse::opt(&Options::output, "-o", "--output").metavar("FILE").help("where to write"),
        argparse::opt(&Options::inputs, "inputs").help("files to read"));
    std::cout << o.jobs << ' ' << o.verbose << ' ' << o.output << ' ' << o.inputs.size() << "\n";
}
```

```output
8 1 out.bin 2
```

`opt(&Options::member, names...)` describes one option. The kind follows the member's type: a `bool` is a flag, a `std::vector` repeats the option (`-I a -I b`; an operand vector takes all that remain), anything else takes one value; a single name that does not start with `-` is an operand. Defaults are the members' own initial values. Every setter returns a changed copy, so an entry is a value you can keep, reuse and combine:

| Setter                                               | Effect                                                                                     |
| ---------------------------------------------------- | ------------------------------------------------------------------------------------------ |
| `.help(text)`, `.helpf(pattern, args...)`            | The line in `--help` (`helpf` checks a `std::format` pattern while compiling, C++20/23).   |
| `.metavar(text)`, `.default_text(text)`              | The placeholder in usage, and the default as shown in help.                                |
| `.env(name)`                                         | An environment variable that supplies the value.                                           |
| `.nargs(pattern)`, `.choices({...})`                 | How many values (`"+"`, `"*"`, `"?"`, a number), and which are allowed.                    |
| `.required()`, `.hidden()`, `.negatable()`, `.global()` | As on `Argument`.                                                                       |
| `.count()`, `.append()`, `.single()`                 | `-vvv` into an integer member; repeat; take exactly one value whatever the member's type.  |
| `.check(validator, message)`                         | A [validator](#validators) on each value.                                                  |

The pieces are also available separately: `make_cli<Options>(about, table...)` gives you the `Typed<Options>` to add to, parse yourself or print help from; `parse<Options>(argc, argv, about, table...)` returns `expected<Options, ParseFailure>` (the same call takes `const char *const *` or a `std::vector<std::string>` of tokens); `parse_or_exit<Options>(...)` returns the struct or prints what `run()` would and exits with 0 (help, version) or 2 (a mistake). `Typed<Options>::add(entry)` and `add_all(entries...)` register table entries on a parser you already have.

### Tokens from anywhere

Every parse function (`parse_args`, `parse_known_args`, `try_parse_args`, `try_parse_known_args`, `try_parse`) takes the usual `argc, argv`, and also the tokens after the program name in any of these forms. The tokens are copied, so temporaries are fine.

```cpp
#include <argparse/argparse.hpp>
#include <array>
#include <iostream>
#include <list>
#include <vector>

int main()
{
    argparse::ArgumentParser parser("tool");
    parser.add_argument("-j").default_value(1);

    std::vector<std::string> v = {"-j", "2"};
    std::array<std::string, 2> a = {{"-j", "3"}};
    std::list<std::string> l = {"-j", "4"};
    const char *const argv[] = {"tool", "-j", "5", nullptr};

    std::cout << parser.parse_args({"-j", "1"})["j"].as<int>()   // a braced list
              << parser.parse_args(v)["j"].as<int>()             // a vector
              << parser.parse_args(a)["j"].as<int>()             // any container or array
              << parser.parse_args(l)["j"].as<int>()
              << parser.parse_args(3, argv)["j"].as<int>()       // a const argv
              << '\n';
}
```

```output
12345
```

With C++20 a `std::span` (of `std::string`, `const char *`, `std::string_view`) works the same way:

```cpp std=20
#include <argparse/argparse.hpp>
#include <iostream>
#include <span>

int main()
{
    argparse::ArgumentParser parser("tool");
    parser.add_argument("-j").default_value(1);

    const char *const tokens[] = {"-j", "6"};
    std::span<const char *const> view(tokens);
    std::cout << parser.parse_args(view)["j"].as<int>() << '\n';
}
```

```output
6
```

### Errors as values

`try_parse` returns `argparse::expected<Namespace, ParseFailure>`, which is `std::expected` on C++23 and a small stand-in with the same core before that (`has_value`, `operator bool`, `value()`, `error()`, `*`, `->`, `value_or`). The `Namespace` is a copy, so it stays valid when the parser is used again.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    argparse::ArgumentParser parser("tool");
    parser.version("1.2.3");
    parser.add_argument("-j", "--jobs").default_value(1).type<int>();
    parser.add_argument("--mode").choices({"fast", "slow"});
    parser.add_argument("input");

    const char *lines[][4] = {
        {"-j", "4", "file", nullptr},
        {"-j", "many", "file", nullptr},
        {"--mode", "warp", "file", nullptr},
        {"--nope", "file", nullptr, nullptr},
        {"-j", "4", nullptr, nullptr},
        {"--version", nullptr, nullptr, nullptr},
    };
    for (auto &line : lines)
    {
        std::vector<std::string> tokens;
        for (const char *token : line)
            if (token != nullptr)
                tokens.push_back(token);

        auto args = parser.try_parse(tokens);
        if (args)
            std::cout << "ok: input=" << (*args)["input"].as<std::string>() << '\n';
        else
            std::cout << argparse::error_code_name(args.error().code) << ": " << args.error().message << '\n';
    }
}
```

```output
ok: input=file
invalid-value: invalid value for argument '-j, --jobs JOBS': many (expected an integer)
invalid-choice: invalid choice for argument '--mode MODE': warp (choose from fast, slow)
unknown-option: unrecognized argument: --nope. Did you mean --mode?
missing-required: missing positional argument: input
version-requested: 1.2.3
```

`ParseFailure` has `code` (an `ErrorCode`), `message` and `what()`. `-h` and `--version` arrive as failures with `HelpRequested` and `VersionRequested`; `message` holds the help or version text, so you decide what to print and what to return. On C++23 `argparse::expected` is `std::expected`; define `ARGPARSE_NO_STD_EXPECTED` to use the stand-in everywhere.

The older `try_parse_args` returns a `ParseResult` (`operator bool`, `*`, `->`, `value()`, `code`, `message`, `error()`) and does not copy the `Namespace`.

### Chaining results

`try_parse` and `parse` return an `expected`, and it chains. `transform`, `and_then`, `or_else` and `transform_error` (with `error_or` and `==`) are `std::expected`'s on C++23, and the stand-in used before has the same members, so the code reads the same in C++11. A failure also knows what to do with itself: `is_request()` is true for help and version, `exit_code()` is 0 for those and 2 for a mistake, and `ArgumentParser::report(failure)` prints what `run()` would.

```cpp args="-j 6 in.txt"
#include <argparse/argparse.hpp>
#include <iostream>

struct Options
{
    int jobs = 1;
    std::string input;
};

int main(int argc, char **argv)
{
    auto cli = argparse::make_cli<Options>({"tool"}, argparse::opt(&Options::jobs, "-j"), argparse::opt(&Options::input, "input"));

    auto status = cli.try_parse(argc, argv)
                      .transform([](const Options &o) {
                          std::cout << "jobs: " << o.jobs << ", input: " << o.input << "\n";
                          return 0;
                      })
                      .transform_error([&](const argparse::ParseFailure &failure) { return cli.parser().report(failure); });
    return status ? *status : status.error();
}
```

```output
jobs: 6, input: in.txt
```

### Your own types

Specialize `argparse::converter<T>` with a `static parse` that returns an `optional<T>` (empty means invalid), and optionally a `name()` used in error messages. After that `get<T>`, `args[..].as<T>()`, `bind` and `type<T>()` all work.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

enum class Mode { Fast, Slow };
struct Point { int x, y; };

namespace argparse
{
    template <>
    struct converter<Mode>
    {
        static optional<Mode> parse(const std::string &text)
        {
            if (text == "fast") return Mode::Fast;
            if (text == "slow") return Mode::Slow;
            return nullopt;
        }
        static const char *name() { return "mode"; }
    };

    template <>
    struct converter<Point>
    {
        static optional<Point> parse(const std::string &text) // "3,4"
        {
            const std::size_t comma = text.find(',');
            if (comma == std::string::npos)
                return nullopt;
            return Point{std::stoi(text.substr(0, comma)), std::stoi(text.substr(comma + 1))};
        }
    };
}

int main()
{
    Mode mode = Mode::Slow;
    Point at = {0, 0};
    argparse::ArgumentParser parser("tool");
    parser.add_argument("--mode").bind(mode);
    parser.add_argument("--at").bind(at);

    parser.parse_args({"--mode", "fast", "--at", "3,4"});
    std::cout << (mode == Mode::Fast) << ' ' << at.x << ',' << at.y << '\n';

    const auto bad = parser.try_parse_args({"--mode", "warp"});
    std::cout << bad.error() << '\n';
}
```

```output
1 3,4
invalid value for argument '--mode MODE': warp (expected mode)
```

A type with no converter is a compile error that says so, not a page of template noise:

```text
static assertion failed: argparse: there is no conversion from text to this type. Specialize
argparse::converter<T> with a static parse(const std::string &) that returns
argparse::optional<T> (see the README, section 'Your own types')
```

#### Concepts (C++20)

`argparse::Convertible<T>` (can be read from text), `argparse::Bindable<T>` (can be given to `bind`: a `Convertible`, or a `vector` or `optional` of one, but not `const char *` or `string_view`) and `argparse::TokenRange<R>` (a range of strings) are available when the compiler supports concepts. They constrain the library's own templates, so a wrong call is reported as "constraints not satisfied" at the call, and you can use them yourself:

```cpp std=20
#include <argparse/argparse.hpp>
#include <iostream>

template <argparse::Convertible T>
T read(const argparse::ArgumentParser::Namespace &args, const char *name, T fallback)
{
    return args[name].value_or(fallback);
}

struct Opaque {};

static_assert(argparse::Convertible<int>);
static_assert(argparse::Bindable<std::vector<double>>);
static_assert(!argparse::Bindable<const char *>);
static_assert(!argparse::Convertible<Opaque>);
static_assert(argparse::TokenRange<std::vector<std::string>>);

int main()
{
    argparse::ArgumentParser parser("tool");
    parser.add_argument("-j");
    parser.add_argument("-x");
    const auto &args = parser.parse_args({"-j", "12"});
    std::cout << read<int>(args, "j", 1) << ' ' << read<double>(args, "x", 0.5) << '\n'; // -x was not given
}
```

```output
12 0.5
```

### Sizes, durations, paths and enum names

Four kinds of value that programs keep parsing by hand are built in. They work with `bind`, `get<T>()`, `args["x"].as<T>()`, `Typed<Options>` and the option table alike:

```cpp std=17 args="--limit 4GiB --timeout 1h30m --mode safe --config etc/app.toml"
#include <argparse/argparse.hpp>
#include <chrono>
#include <filesystem>
#include <iostream>

enum class Mode
{
    Fast,
    Safe
};
ARGPARSE_ENUM_NAMES(Mode, {"fast", Mode::Fast}, {"safe", Mode::Safe}) // at global scope

struct Options
{
    argparse::ByteSize limit;
    std::chrono::seconds timeout{0};
    Mode mode = Mode::Fast;
    std::filesystem::path config;
};

int main(int argc, char **argv)
{
    const Options o = argparse::parse_or_exit<Options>(
        argc, argv, {"fetch"}, argparse::opt(&Options::limit, "--limit"), argparse::opt(&Options::timeout, "--timeout"),
        argparse::opt(&Options::mode, "--mode"), argparse::opt(&Options::config, "--config"));
    std::cout << "limit " << o.limit << " = " << o.limit.bytes << " bytes\n";
    std::cout << "timeout " << o.timeout.count() << " s\n";
    std::cout << "mode " << (o.mode == Mode::Safe ? "safe" : "fast") << "\n";
    std::cout << "config " << o.config.filename().string() << "\n";
}
```

```output
limit 4 GiB = 4294967296 bytes
timeout 5400 s
mode safe
config app.toml
```

- **Byte sizes** (`argparse::ByteSize`, converts to `std::uint64_t`): `4096`, `64k`, `1.5MiB`, `4GiB`, `10MB`. `K`, `M`, `G`, `T`, `P` alone and the `KiB` family are powers of 1024; `KB`, `MB`, ... are powers of 1000. Units are not case sensitive, a fraction is rounded to a whole byte, bits are not supported. `human()` gives `1.5 MiB`, `exact()` gives text that reads back to the same number (`4GiB`, `1536KiB`).
- **Durations**: any `std::chrono::duration`, found by its shape, so the library does not include `<chrono>`. A sign, then number-and-unit pairs: `90`, `250ms`, `1.5s`, `2h30m`, `-5s`. Units are `ns us ms s m h d w` (also `sec`, `min`), not case sensitive. A bare number is in the duration's own unit. A value the type cannot hold exactly (`1500ms` into whole seconds, `1.5s` into an `int` of seconds) is an error, not a silent truncation.
- **Paths**: `std::filesystem::path` and anything shaped like it (a `string_type`, constructible from a string); no `<filesystem>` include in the library.
- **Enums with names**: `ARGPARSE_ENUM_NAMES(Type, {"name", Type::Value}, ...)` at global scope, or specialize `argparse::enum_names<E>` with a static `values()` returning a `std::vector<std::pair<std::string, E>>`. Names are matched exactly (case sensitive), numbers are refused, the names become the option's `choices` and show in help. An enum without names keeps reading an integer, as before.

### Validators

`argparse::validators` has ready-made checks. Combine them with `&&`, `||` and `!`, and hand them to `check()` (or `type<T>()` for the type check alone). A failed check is an `ArgumentError` with `ErrorCode::InvalidValue`.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    namespace v = argparse::validators;

    argparse::ArgumentParser parser("tool");
    parser.add_argument("--jobs").check(v::type<int>() && v::range(1, 64), "must be a number from 1 to 64");
    parser.add_argument("--name").check(v::length(2, 8) && !v::one_of({"root", "admin"}));
    parser.add_argument("--in").check(v::file() || v::directory());

    for (const char *jobs : {"8", "0", "x"})
    {
        const auto result = parser.try_parse_args({"--jobs", jobs});
        std::cout << jobs << ": " << (result ? "ok" : result.error()) << '\n';
    }
    std::cout << (parser.try_parse_args({"--name", "ada"}) ? "ok" : "bad") << ' '
              << (parser.try_parse_args({"--name", "root"}) ? "ok" : "bad") << '\n';
}
```

```output
8: ok
0: must be a number from 1 to 64
x: must be a number from 1 to 64
ok bad
```

Built in: `range(lo, hi)`, `at_least(n)`, `at_most(n)`, `type<T>()`, `one_of({...})`, `length(min, max)`, `not_empty()`, `file()`, `directory()`, `exists()`. A `Validator` can also be built from any `bool(const std::string &)` callable.

### Where values come from

A value is taken from the first of these that has one:

1. the command line;
2. sources added with `add_source(provider, true)` ("above the environment");
3. the environment variable named by `env()`, with `env_prefix()`;
4. config files (`config_file()`, `config_option()`);
5. other sources (`add_source(provider)`), in the order added;
6. `default_value()`;
7. what the action implies (`false` for a flag, `0` for a count).

`Namespace::source()` and `args["x"].source()` say which one supplied a value, and `provided()` is true only for the command line.

```cpp
#include <argparse/argparse.hpp>
#include <cstdlib>
#include <fstream>
#include <iostream>

#if defined(_WIN32)
static void set_env(const char *name, const char *value) { _putenv_s(name, value); }
#else
static void set_env(const char *name, const char *value) { setenv(name, value, 1); }
#endif

int main()
{
    std::ofstream("tool.cfg") << "# settings\nname = from-file\nlevel = 2\n";
    set_env("TOOL_JOBS", "6");

    using Provider = argparse::ArgumentParser::Argument;
    argparse::ArgumentParser parser("tool");
    parser.env_prefix("TOOL_");                       // --jobs reads $TOOL_JOBS
    parser.add_argument("--jobs").env("JOBS").default_value(1);
    parser.add_argument("--name").default_value("anon");
    parser.add_argument("--level").default_value(0);
    parser.add_argument("--region").default_value("none");
    parser.config_file("tool.cfg");                   // read now; keys are argument names
    parser.add_source([](const Provider &argument, const std::string &) -> argparse::optional<std::vector<std::string>> {
        if (argument.dest() == "region")              // any place: a service, a registry, ...
            return std::vector<std::string>{"eu-west"};
        return argparse::nullopt;
    });

    const auto &args = parser.parse_args({"--level", "9"});
    const char *names[] = {"jobs", "name", "level", "region"};
    for (const char *name : names)
    {
        const auto value = args[name];
        std::cout << name << " = " << value.as<std::string>() << "  ["
                  << (value.provided() ? "command line"
                      : value.source() == argparse::ValueSource::Environment ? "environment"
                      : value.source() == argparse::ValueSource::External    ? "config or source"
                                                                              : "default")
                  << "]\n";
    }
}
```

```output
jobs = 6  [environment]
name = from-file  [config or source]
level = 9  [command line]
region = eu-west  [config or source]
```

Config files are `key = value` lines (keys are argument names, `#` and `;` start comments, repeated keys make a list, `[remote add]` sections apply to that subcommand). `config_option("--config")` loads the file named by another argument; `config_file(path, true)` fails if the file is missing. Subcommands use their parents' sources.

### Subcommands

`add_subcommand` returns the subcommand's own `ArgumentParser`; nest as deep as you like. `on_run` attaches a handler, and `run(argc, argv)` parses, calls the handler of the command that was selected, and returns its result (help and version return 0, errors print the message and usage and return 2). A handler's `Context` reads its own values and its parents'.

```cpp args="-q remote add origin https://example.com --track"
#include <argparse/argparse.hpp>
#include <iostream>

int main(int argc, char **argv)
{
    using Context = argparse::ArgumentParser::Context;

    argparse::ArgumentParser tool("tool", "Manages things.");
    tool.add_argument("-q", "--quiet").action("store_true").global();   // accepted by every subcommand

    auto &remote = tool.add_subcommand("remote", "Manage remotes");
    auto &add = remote.add_subcommand("add", "Add a remote");
    add.add_argument("name");
    add.add_argument("url");
    add.add_argument("--track").action("store_true");
    add.on_run([](const Context &context) {
        std::cout << context.command() << ": " << context.get<std::string>("name") << " -> "
                  << context.get<std::string>("url") << " track=" << context.get<bool>("track")
                  << " quiet=" << context.get<bool>("quiet") << '\n';
        return 0;
    });
    remote.add_subcommand_alias("ls", "add"); // alias: `tool remote ls` is `tool remote add`

    return tool.run(argc, argv);
}
```

```output
remote add: origin -> https://example.com track=1 quiet=1
```

Also: `require_subcommand()`, `default_subcommand(name)`, `add_subcommand({"a", "b"}, help)` for several names, `Namespace::subcommand()` and `subcommand_namespace()` to read the result without handlers, `active_command()` and `command_path()` for the chosen parser. Variables bound in the chosen subcommand and its parents are stored after the parse.

### POSIX and GNU conventions

| Convention                                                                                        | How                     |
| ------------------------------------------------------------------------------------------------- | ----------------------- |
| `--name value`, `--name=value`, `-j4`, `-j 4`, `-abc` clusters                                    | always                  |
| `--` ends the options                                                                             | always                  |
| `--verbose` abbreviated to any unambiguous prefix (`--verb`)                                      | `allow_abbrev()`        |
| `--color` and `--no-color`                                                                        | `Argument::negatable()` |
| Options stop at the first operand; optional values only when attached (`-ovalue`, `--name=value`) | `posix()`               |
| `--version`                                                                                       | `version("1.2.3")`      |

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    argparse::ArgumentParser gnu("tool");
    gnu.allow_abbrev();
    gnu.add_argument("--verbose").action("store_true");
    gnu.add_argument("--color").action("store_true").negatable();
    std::cout << gnu.parse_args({"--verb", "--no-color"})["color"].as<bool>() << '\n';

    argparse::ArgumentParser posix("tool");
    posix.posix();                                    // `-v` after the first operand is an operand
    posix.add_argument("-v").action("store_true");
    posix.add_argument("rest").nargs('*');
    const auto &args = posix.parse_args({"-v", "build", "-v"});
    std::cout << args["v"].as<bool>() << ' ' << args["rest"].size() << '\n';
}
```

```output
0
1 2
```

### Help, errors and completion

Help is built from a model you can inspect, and rendered by a function you can replace. Errors go through a formatter you can replace.

```cpp
#include <argparse/argparse.hpp>
#include <iostream>

int main()
{
    argparse::ArgumentParser parser("tool", "Does things.", "See the manual.");
    parser.add_argument("-o", "--output").default_value("out").help("where to write");
    parser.add_argument("--secret").hidden();
    parser.add_argument("input").help("what to read");

    std::cout << parser.format_help() << '\n';

    // Your own layout: the renderer receives the HelpModel (groups of entries).
    parser.help_renderer([](const argparse::HelpModel &model) {
        std::string text = "# " + model.program + "\n";
        for (const auto &group : model.groups)
            for (const auto &entry : group.entries)
                text += "- " + entry.name + (entry.required ? " (required)" : "") + "\n";
        return text;
    });
    std::cout << parser.format_help();

    // Your own error text.
    parser.error_formatter([](const argparse::ArgumentError &error, const argparse::ArgumentParser &) {
        return std::string("error[") + argparse::error_code_name(error.code()) + "] " + error.what() + "\n";
    });
    std::cout << parser.format_error(argparse::ArgumentError("boom"));
}
```

```output
usage: tool [--help] [--help-all] [--output OUTPUT] input

Does things.

optional arguments:
  -h, --help                                show this help message and exit
  --help-all                                show all arguments, including hidden ones
  -o, --output OUTPUT                         where to write

positional arguments:
  input [REQUIRED]                          what to read

See the manual.

# tool
- -h, --help
- --help-all
- -o, --output
- input (required)
error[usage] boom
```

`HelpFormatter` (via `formatter()`) controls width, alignment, sections, colors (`use_color`, `ColorTheme`) and hyperlinks. `print_help(std::ostream &)`, `print_usage`, `format_usage()` and `help_model(show_hidden)` complete the set.

`generate_completion_script(Shell::Bash | Zsh | Fish | PowerShell)` returns a completion script for the parser, its options and its subcommands. `interactive()` makes missing required values prompt on `std::cin` (or call your handler).

### Compile-time schema

`argparse::cx` (C++17 and later) describes the options in a `constexpr` schema. The compiler checks the schema (duplicate names, a required positional after an optional one, ... are compile errors that name the problem), and `parse` becomes one pass of generated code with no heap, no exceptions and no virtual calls. Results live in a buffer on your stack, and values point into `argv`.

```cpp std=17 args="-vv -j 8 -o out.bin a.c b.c"
#include <argparse/argparse.hpp>
#include <cstdio>

namespace cx = argparse::cx;

enum Opt { Verbose, Jobs, Output, Files };

constexpr auto cli = cx::schema(
    cx::count("-v", "--verbose").help("more output"),
    cx::value<int>("-j", "--jobs").fallback(4).help("parallel jobs"),
    cx::value<std::string_view>("-o", "--output").required().meta("FILE"),
    cx::rest("files"));

int main(int argc, char **argv)
{
    auto args = cli.parse(argc, argv);
    if (!args)
    {
        char text[256];
        args.format_error(text, sizeof text);
        std::fputs(text, stderr);
        return 2;
    }
    if (args.help_requested())
    {
        cli.print_help(stdout, "tool", "Compiles things.");
        return 0;
    }
    std::printf("verbose=%u jobs=%d output=%.*s files:", args.get<Verbose>(), args.get<Jobs>(),
                static_cast<int>(args.get<Output>().size()), args.get<Output>().data());
    for (std::string_view file : args.get<Files>())
        std::printf(" %.*s", static_cast<int>(file.size()), file.data());
    std::printf("\n");
}
```

```output
verbose=2 jobs=8 output=out.bin files: a.c b.c
```

Read results by position: an unscoped `enum` names them, or `cli.index("--jobs")` finds the position while compiling. Option kinds are `flag`, `count`, `value<T>`, `multi<T>`, `positional<T>`, `rest` and `help`; modifiers are `.help()`, `.meta()`, `.fallback()`, `.required()`, `.parse_with(fn)` (custom conversion and checks) and `.allow_hyphen_values()`. Lists live in an arena sized by `parse<Bytes>(argc, argv)` (4096 by default); running out of room is a reported error, not an overflow.

It leaves to `ArgumentParser`: subcommands, abbreviations and negation, environment and file sources, groups, and several errors per run. Everything else in this README is the dynamic parser.

### C++23 and later

Everything above works in C++11. The rest of this section is what newer standards add. It is opt-in or automatic depending on what it costs to compile; `argparse::features` (and the `ARGPARSE_HAS_*` macros) tell you what a build has.

#### Choosing the features

| Feature                                                              | Turn it on                                   | Turn it off              | Default                                   |
| -------------------------------------------------------------------- | -------------------------------------------- | ------------------------ | ----------------------------------------- |
| `ValueRange` is a `std::ranges` view                                 | C++20: `ARGPARSE_WITH_RANGES`                | `ARGPARSE_NO_RANGES`     | on from C++23, off in C++20               |
| `std::formatter`s, `helpf()`, `error_format()`; output via `std::print` | C++20: `ARGPARSE_WITH_FORMAT`             | `ARGPARSE_NO_FORMAT`     | on from C++23, off in C++20               |
| Move-only callbacks (`std::move_only_function`)                      | automatic                                    | `ARGPARSE_NO_MOVE_ONLY_FUNCTION` | on when the library has it        |
| `argparse::expected` is `std::expected`                              | automatic                                    | `ARGPARSE_NO_STD_EXPECTED` | on when the library has it              |
| Deducing `this` in the stand-in `expected`                           | `ARGPARSE_USE_DEDUCING_THIS`                 |                          | off, see below                            |
| `import argparse;`                                                   | build `modules/argparse.cppm`                |                          | not built                                 |
| Static reflection: `reflect_cli`                                     | `ARGPARSE_WITH_REFLECTION` (C++26 compiler)  | `ARGPARSE_NO_REFLECTION` | off                                       |

Why some are off in C++20: including `<ranges>` costs about 0.05 to 0.1 s per source file with GCC 14 and Clang 19, `<format>` about 0.4 s (GCC 14) and `<meta>` about 0.4 s, on top of the usual standard headers. In C++23 `<format>` gets much cheaper (about 0.02 to 0.05 s on libstdc++ 14 and libc++ 19) and `<ranges>` plus `<format>` plus `<print>` together add roughly 4 to 8% to a file that already includes `<algorithm>`, `<filesystem>` and `<expected>` on GCC 14, and 9 to 11% on libc++ 19; best of 7 on a noisy machine, so read them as a range. The library does not make every file in your project pay for a feature that file may not use. The deducing-`this` version of the monadic members generates the same code as the three-overload version but compiled 13% slower in a stress test of 800 calls (`std::expected` itself was 57% slower than the overloads), so it stays opt-in and is only tested on GCC 14 and 16 (Clang 18 and 19 do not define `__cpp_explicit_this_parameter`, so the option does nothing there).

#### Move-only callbacks

With `std::move_only_function` (C++23) every callback the parser stores (`on_run`, `interactive`, `add_source`, `help_renderer`, `error_formatter`, `Argument::check`) accepts a lambda that owns something move-only. Before that they are `std::function`, which needs a copyable lambda, and a move-only one is rejected with a message saying so. `Validator`s stay copyable on purpose, because they are composed and reused. In C++23 `Argument` itself is therefore move-only: `auto a = parser.add_argument("x");` no longer compiles (it copied the argument, so later changes to `a` were lost; write `auto &a`). If something of yours copies an `Argument` on purpose, define `ARGPARSE_NO_MOVE_ONLY_FUNCTION` and every callback is a `std::function` again.

```cpp std=23 gxx=g++-14 clangxx=none
#include <argparse/argparse.hpp>
#include <iostream>
#include <memory>
#include <string>

int main(int argc, char **argv)
{
    argparse::ArgumentParser parser("greeter");
    auto greeting = std::make_unique<std::string>("hello from state only the callback owns");

    // a move-only lambda: with std::move_only_function behind on_run() this needs no shared_ptr
    parser.on_run([greeting = std::move(greeting)](const argparse::ArgumentParser::Context &) {
        std::cout << *greeting << "\n";
        return 0;
    });
    return parser.run(argc, argv);
}
```

```output
hello from state only the callback owns
```

#### Formatting and printing

With `<format>`, `ErrorCode`, `ParseFailure`, `ArgumentParser` and `ByteSize` are formattable, help text can be a checked format string, and the error text can be a pattern:

| Spec                     | Prints                                                                          |
| ------------------------ | ------------------------------------------------------------------------------- |
| `{}` on an `ErrorCode`   | its name (`unknown-option`); width and alignment work                           |
| `{}` / `{:c}` on a `ParseFailure` | the message / `code: message`                                          |
| `{}` / `{:u}` on an `ArgumentParser` | the help / the usage line                                           |
| `{}` / `{:e}` / `{:b}` on a `ByteSize` | `1.5 MiB` / `1536KiB` / `1572864`                                 |
| `argument.helpf(pattern, args...)` | `help(std::format(...))`, the pattern checked when you compile          |
| `parser.error_format(pattern)`     | the error line: `{0}` program, `{1}` message, `{2}` error code's name    |

```cpp std=23 gxx=g++-14 clangxx=none
#include <argparse/argparse.hpp>
#include <format>
#include <iostream>

int main()
{
    argparse::ArgumentParser parser("fetch", "Downloads things.");
    constexpr int max_jobs = 16;
    parser.add_argument("-j", "--jobs").default_value("4").helpf("at most {} at a time", max_jobs);
    parser.error_format("{0}: error: {1} [{2}]"); // program, message, error code

    auto result = parser.try_parse(std::vector<std::string>{"--bogus"});
    if (!result)
    {
        parser.report(result.error(), std::cout, std::cout);    // uses error_format()
        std::cout << std::format("{:c}\n", result.error());     // "code: message"
        std::cout << std::format("{}\n", result.error().code);  // just the code's name
    }
    std::cout << std::format("{:u}\n", parser);                 // usage only
    std::cout << std::format("{}", argparse::ByteSize(1536)) << "\n";
}
```

```output
fetch: error: unrecognized argument: --bogus [unknown-option]unknown-option: unrecognized argument: --bogus
unknown-option
usage: fetch [--help] [--help-all] [--jobs JOBS]

1.5 KiB
```

The `FILE *` overloads `print_help(FILE *)`, `print_usage(FILE *)` and `report(failure, FILE *out, FILE *err)` exist in every standard; with `<print>` they go through `std::print`, so Unicode reaches a Windows console as text (that path is untested, there was no Windows machine).

#### Modules

`modules/argparse.cppm` is a module interface unit that wraps the header: `import argparse;` instead of `#include <argparse/argparse.hpp>`. The header goes in the global module fragment, so every entity keeps its linkage and name: a program can mix `import argparse;` and the plain `#include` freely, even in one file, and objects built either way link together (the tests do exactly that). The export list is generated from the header (`scripts/gen_module_exports.py --check` keeps it current).

```cpp module args="--mode safe --limit 2MiB"
#include <argparse/macros.hpp>
#include <iostream>
#include <string>
import argparse;

enum class Mode
{
    Fast,
    Safe
};
ARGPARSE_ENUM_NAMES(Mode, {"fast", Mode::Fast}, {"safe", Mode::Safe})

struct Options
{
    Mode mode = Mode::Fast;
    argparse::ByteSize limit;
};

int main(int argc, char **argv)
{
    const Options o = argparse::parse_or_exit<Options>(argc, argv, {"app"}, argparse::opt(&Options::mode, "--mode"),
                                                       argparse::opt(&Options::limit, "--limit"));
    std::cout << (o.mode == Mode::Safe ? "safe" : "fast") << ' ' << o.limit << "\n";
}
```

```output
safe 2 MiB
```

- **Macros do not cross an import.** `<argparse/macros.hpp>` is a tiny header with `ARGPARSE_ENUM_NAMES` only (it declares nothing, and does nothing if the main header is included as well). Everything else a macro told you is a constant in `argparse::features`.
- **The module turns the optional parts on** (`<ranges>`, `<format>`, and reflection where the compiler has it), since a compiled interface pays for them once. Build the module and the code that imports it with the same standard and flags; CMake does that if you set `CMAKE_CXX_STANDARD` once.
- **Standard headers before the import.** With libc++ 19 a standard header included *after* `import argparse;` can fail to merge (a libc++ limitation); put your `#include`s above the import, as the example does. `cmdtool.hpp` is not part of the module; including it next to `import argparse;` works.
- **Compilers.** Verified: Clang 18 and 19 (libstdc++ and libc++) and GCC 16. GCC 14 does not work: a program that only imports the module fails to link with `undefined reference to guard variable ...` for a function-local static in an inline function (GCC bug, reproduced in six lines with no argparse code); CMake refuses GCC older than 15 for this option. GCC 15 is untested. MSVC is untested.
- **CMake** (3.28 or newer, with Ninja or Visual Studio): configure with `-DARGPARSER_BUILD_MODULE=ON`, then link `Argparse::Module`; it works from `add_subdirectory`, `FetchContent` and from an installed package (`find_package(Argparse)`). Without CMake: `clang++ -std=c++23 --precompile modules/argparse.cppm -o argparse.pcm` and `-fmodule-file=argparse=argparse.pcm`, or GCC's `-fmodules`.

Measured (typical program of one declarative parse plus one `ArgumentParser`, C++23, best of 7): Clang 19 `-O0` 2.77 s with the include and 1.34 s with the import; GCC 16 `-O0` 3.72 s and 2.25 s. At `-O2` the gain shrinks to 18% (Clang) and 8% (GCC) because code generation for the templates you instantiate dominates. That is 970 ms of the 1.34 s that a file including nothing but `<iostream>`, `<string>` and `<vector>` costs.

#### Reflection (C++26)

On a compiler that implements static reflection (P2996: GCC 16 with `-std=c++26 -freflection`), `argparse::reflect_cli<Options>()` reads names, types and defaults from the struct itself, so the struct is the whole declaration. Annotations (`[[=argparse::attr::help("...")]]`) add what a name and type cannot say.

```cpp reflect args="-j 8 --output-dir build --level high a.txt b.txt"
#include <argparse/argparse.hpp>
#include <iostream>
#include <string>
#include <vector>

namespace a = argparse::attr;

enum class [[=a::named]] Level
{
    Low,
    Medium,
    High
};

struct Options
{
    [[=a::help("worker threads"), =a::short_name('j'), =a::range(1, 64)]] int jobs = 4;
    [[=a::help("print more")]] bool verbose = false;
    std::string output_dir = "out"; // --output-dir
    Level level = Level::Medium;    // --level low|medium|high
    [[=a::positional, =a::help("files to read")]] std::vector<std::string> inputs;
};

int main(int argc, char **argv)
{
    const Options o = argparse::reflect_parse_or_exit<Options>(argc, argv, {"build", "Builds things.", "build 1.0"});
    std::cout << "jobs=" << o.jobs << " dir=" << o.output_dir << " level=" << static_cast<int>(o.level)
              << " inputs=" << o.inputs.size() << "\n";
}
```

```output
jobs=8 dir=build level=2 inputs=2
```

- **Names**: a member `output_dir`, `outputDir` or `OutputDir` is `--output-dir`; `HTTPServer` is `--http-server`; a one-letter member `v` is `-v`. `attr::name("x")` picks the text, `attr::short_name('j')` adds `-j`, `attr::positional` makes an operand.
- **Kinds and settings** follow the same rules as `opt()`: a `bool` is a flag, a vector repeats, defaults are the members' own values. Annotations: `help`, `metavar`, `env`, `nargs`, `range(low, high)` (a number member), and the tags `positional`, `required`, `hidden`, `negatable`, `count`, `global`, `skip`. Texts live inside the annotation, so they have a fixed capacity (help 127 characters, name 47, metavar 31, environment variable 47); a longer one is a compile error. Only public members are reflected; a const member or a bit-field must be marked `skip`.
- **Enums**: put `[[=argparse::attr::named]]` on the enum, or write `template <> struct argparse::enum_names<Mode> : argparse::reflected_enum_names<Mode> {};`, and the enumerators are the names, in kebab-case (`MediumHigh` is `medium-high`; `attr::name("max")` on an enumerator picks the text). An enum with neither keeps reading an integer.
- **Mix it with a table**: `reflect_cli<Options>(about, opt(&Options::jobs, "-n", "--num"))` replaces the reflected option of that member and keeps the struct's order; an entry for a skipped member is still registered. `reflect_parse` and `reflect_parse_or_exit` are `parse` and `parse_or_exit`.
- **Cost**: `<meta>` is the expensive part (about 0.4 s per file), which is why it is opt-in. The reflection only supplies constants; the options are registered by the same run-time code as an `opt()` table, and the example above gives the same help as the table version, with a 10% longer compile at `-O0` and 8 KB more code (see [Performance](#performance-and-footprint)).
- **What is verified**: GCC 16.2 (conda-forge) only. P2996 is young, other implementations may differ in details (for instance GCC 16 rejects `const char *` in an annotation, which is why texts are fixed arrays), and nothing here has been tried with a second implementation.

### Several files

Define `ARGPARSE_DECLARATIONS_ONLY` for the whole project and `ARGPARSE_IMPLEMENTATION` in exactly one `.cpp` before including `argparse/argparse.hpp`, as in [Install](#install). Compiling a file that only includes the declarations takes about a third of the time of one that includes everything (about 1.1 s against 3.5 to 4 s here). The default (everything inline) is correct for any number of files, so this is purely a build-speed option.

## Which standard gives what

Everything in this README works in C++11 unless the table says otherwise.

| Feature                                                                                             |   C++11    |   C++14    |      C++17      |        C++20         |        C++23         |      C++26       |
| --------------------------------------------------------------------------------------------------- | :--------: | :--------: | :-------------: | :------------------: | :------------------: | :--------------: |
| `bind`, `args["x"]`, token overloads, `ArgSpec`, `Typed<Options>`, `try_parse`                      |    yes     |    yes     |       yes       |         yes          |         yes          |       yes        |
| `opt()` option table, `parse_or_exit`, byte sizes, durations, named enums, `values<T>()`, `report()` |    yes     |    yes     |       yes       |         yes          |         yes          |       yes        |
| Chaining on results: `transform`, `and_then`, `or_else`, `transform_error`                          |  stand-in  |  stand-in  |    stand-in     |       stand-in       |   `std::expected`    |  `std::expected` |
| `ArgSpec` fields have default values (warning-free partial initializers)                            |            |    yes     |       yes       |         yes          |         yes          |       yes        |
| `optional` and `string_view`                                                                        | stand-ins  | stand-ins  |     `std::`     |       `std::`        |       `std::`        |     `std::`      |
| `[[nodiscard]]` on queries                                                                          | Clang only | Clang only |       yes       |         yes          |         yes          |       yes        |
| Paths (`std::filesystem::path`) as values                                                           |            |            |       yes       |         yes          |         yes          |       yes        |
| `argparse::cx` compile-time schema                                                                  |            |            |       yes       |         yes          |         yes          |       yes        |
| `ArgSpec` with named fields (`.names = ...`)                                                        |            |            |                 |         yes          |         yes          |       yes        |
| `std::span` as tokens                                                                               |            |            |                 |         yes          |         yes          |       yes        |
| Concepts `Convertible`, `Bindable`, `TokenRange`                                                    |            |            |                 |         yes          |         yes          |       yes        |
| `ValueRange` is a `std::ranges` view                                                                |            |            |                 | `ARGPARSE_WITH_RANGES` |        yes         |       yes        |
| `std::formatter`s, `helpf()`, `error_format()`                                                      |            |            |                 | `ARGPARSE_WITH_FORMAT` |       yes          |       yes        |
| `std::print` output for the `FILE *` overloads                                                      |            |            |                 |                      | yes (library permitting) | yes          |
| Move-only callbacks                                                                                 |            |            |                 |                      | yes (library permitting) | yes          |
| `import argparse;`                                                                                  |            |            |                 |   yes (see Modules)  |         yes          |       yes        |
| `reflect_cli`, `argparse::attr`, enum names from enumerators                                        |            |            |                 |                      |                      | `ARGPARSE_WITH_REFLECTION`, P2996 compiler |

In C++11 and C++14 `argparse::optional` and `argparse::string_view` are small stand-ins with the parts the API uses; in C++17 and later they are aliases for the standard types, so the same code compiles either way. On GCC `[[nodiscard]]` is used from C++17; before that only Clang honours the attribute in a way a `(void)` cast can silence, so GCC gets none. `ARGPARSE_NO_NODISCARD` turns the attribute off everywhere.

## Performance and footprint

Numbers from the development machine (GCC 13.3, `-O3`, one pinned core, best of 12 alternating runs of `bench_verify bench`). They show the shape, not a promise; the machine is noisy, so single runs differ by 10% or more. Reproduce them with `tests/units/bench_verify.cpp`.

Compared with the header this one was optimized from:

| Workload                                     |                  Before |                    Now |
| -------------------------------------------- | ----------------------: | ---------------------: |
| Register a parser of 19 arguments            |  10.6 µs, 140 allocations |  8.7 µs, 81 allocations |
| Cold start: build that parser and parse once |   16.9 µs, 252 allocations | 13.1 µs, 115 allocations |
| Re-parse an 18-token line                    |    4040 ns, 83 allocations |    1310 ns, 2 allocations |
| Parse 1000 file operands                     |  122 µs, 4071 allocations | 28.8 µs, 1000 allocations |
| Parse through a subcommand                   |    1850 ns, 50 allocations |    477 ns, 1 allocation |
| `get_if` of one value                        |     2400 ns, 5 allocations |    14 ns, no allocation |
| Hello-world program, code size (GCC 14 `-O2`, C++17, stripped) | 124,399 bytes | 108,482 bytes |

`argparse::cx` parses the same 18-token line in about 360 ns with no allocations, and 1000 file operands in about 9.4 µs.

What the modern API costs, for a 14-token line with six options (one repeated): the parse takes about 450 ns. Reading five values afterwards costs about 80 ns through `args["x"].as<T>()` and 165 ns through `get<T>()`; `getlist<int>()` of two values 43 ns, walking `values<int>()` 22 ns and no allocation. Parsing into a struct through the option table (`try_parse`) is about 860 ns in all, `bind` about 800 ns, and building the table and parsing once from nothing (`parse<Options>(...)`) about 7.3 µs. `sizeof(Argument)` is still 208 bytes.

Against the header of the previous release, nothing that existed got slower: on every workload above the best of 12 runs is within 6% either way (the allocation counts are identical), and a loop of `get` calls executes the same number of instructions under Valgrind (47.77 million before, 47.65 million now, for 20,000 rounds of seven calls) even though its wall time moved by up to 7% with code placement. Output is identical too: the behaviour transcript and 20,000 random command lines give the same results as the previous header at C++17 (GCC 13) and at C++23 (GCC 14).

What C++23 and later cost and save, measured on GCC 14 unless noted:

- **Including the header** costs more than before once C++23 switches `<ranges>`, `<format>` and `<print>` on: 1469 ms to 1638 ms per file for a hello-world (1529 ms with `ARGPARSE_NO_RANGES` and `ARGPARSE_NO_FORMAT`), against 868 ms to 882 ms at C++17 where they stay off. `import argparse;` is the cure; see [Modules](#modules) for its numbers.
- **Move-only callbacks** are a little smaller than `std::function`: 1.5 KB (0.9%) less code in a program with four callbacks.
- **One call path for callbacks** (the "funnel") removed every `call_with` instantiation from a C++17 stress file (25 to 0), with 5% less text at `-O0` and 13% at `-O2`, and 2% on an ordinary file. Small, but free.
- **Deducing `this`** produces identical code and compiles slower (13% more than three overloads), so it stays opt-in with `ARGPARSE_USE_DEDUCING_THIS`.
- **Reflection** (GCC 16): the same program declared by `reflect_cli` and by an `opt()` table gives identical help and compiles 10% slower at `-O0` (4.7 s against 4.2 s; 4% when both build with `-freflection`), 7% slower at `-O2`, and links 8 KB (4%) larger.

Where the speed comes from: tokens are `string_view`s over `argv` and nothing is copied until a value is stored; options are found through a sorted hash index; a re-parse recycles its storage; rarely used features (validators, environment names, dependencies, bindings) live behind one pointer, so an argument that does not use them does not carry them; optional machinery (help rendering, sources, completion, the schema) is not instantiated unless you call it.

## API reference

Everything is in `namespace argparse`. Tables list what is public; defaults are in the header's comments.

### `ArgumentParser`

**Construction.** `ArgumentParser(program = "", description = "", epilog = "")`, and a four-argument form whose last argument, `add_help`, is `false` to leave `-h`, `--help` and `--help-all` to you. Parsers can be moved, not copied.

| Setting                                                             | Does                                                      |
| ------------------------------------------------------------------- | --------------------------------------------------------- |
| `program(name)`, `description(text)`, `epilog(text)`, `usage(text)` | Texts shown in help. Each also reads back.                |
| `version(text)`                                                     | Adds `--version`.                                         |
| `env_prefix(prefix)`                                                | Prefix for `Argument::env(name)`.                         |
| `allow_abbrev(bool = true)`                                         | GNU abbreviations of long options.                        |
| `posix(bool = true)`                                                | POSIX operand handling.                                   |
| `formatter()`, `formatter(HelpFormatter)`, `get_formatter()`        | Width, alignment, color and sections of the default help. |
| `help_renderer(fn)`, `help_model(show_hidden)`                      | Replace or feed the help layout.                          |
| `error_formatter(fn)`                                               | Replace the error text.                                   |
| `interactive(bool)`, `interactive(handler)`                         | Prompt for missing required values.                       |

**Adding arguments.**

| Call                                                                                               | Returns                                                                                                                        |
| -------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| `add_argument(names...)`                                                                           | `Argument &`. Names are strings: options start with `-`, operands do not.                                                      |
| `add(ArgSpec)`                                                                                     | `Argument &`.                                                                                                                  |
| `add_argument_group(title, description = "")`                                                      | `ArgumentGroup &`: a titled help section; also has `add_argument`.                                                             |
| `add_mutually_exclusive_group(required = false)`                                                   | `ArgumentGroup &`; `cardinality(GroupCardinality::AtMostOne \| ExactlyOne \| AtLeastOne \| All)`, `required()`, `exclusive()`. |
| `add_subcommand(name, help = "")`, `add_subcommand({names...}, help)`                              | `ArgumentParser &`.                                                                                                            |
| `add_subcommand_alias(alias, name)`, `default_subcommand(name)`, `require_subcommand(bool = true)` | `ArgumentParser &`.                                                                                                            |

**Parsing.** All take `(int argc, char **argv)`, `(int, const char *const *)`, `(const std::vector<std::string> &)`, `(std::initializer_list<const char *>)` or any range of strings.

| Call                                                | Returns                                                                                                             |
| --------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| `parse_args(...)`                                   | `const Namespace &`. Throws `ArgumentError` (`HelpError`, `VersionError` for `-h` and `--version`).                 |
| `parse_known_args(...)`                             | Same, but leaves unknown arguments for `unknown_args()`, `unknown_options()`, `unknown_positionals()`, `unknown()`. |
| `try_parse_args(...)`, `try_parse_known_args(...)`  | `ParseResult`. No exceptions.                                                                                       |
| `try_parse(...)`                                    | `expected<Namespace, ParseFailure>` (`ArgumentParser::Parsed`). A copy of the values.                               |
| `run(argc, argv, out = std::cout, err = std::cerr)` | `int`. Parses and calls the selected command's `on_run` handler.                                                    |
| `on_run(handler)`                                   | `int (const Context &)`.                                                                                            |

**Sources.** `add_source(provider, above_environment = false)`, with `provider` as `optional<std::vector<std::string>> (const Argument &, const std::string &command)`; `config_file(path, required = false)`; `config_option("--config")`.

**Output.** `format_help(show_hidden = nullopt)`, `format_usage()`, `format_error(error)`, `print_help(stream = std::cout)`, `print_usage(stream)`, `command_path()`, `active_command()`, `generate_completion_script(Shell)`.

### `Argument`

Returned by `add_argument`. Every setter returns the `Argument` so calls chain.

| Setter                                                                         | Does                                                                                           |
| ------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------- |
| `help(text)`, `metavar(text)`, `hidden(bool = true)`                           | Help appearance.                                                                               |
| `action(name)`                                                                 | `store`, `store_true`, `store_false`, `append`, `count`, `help`, `help_all`, `version`.        |
| `nargs('?' \| '*' \| '+')`, `nargs(count)`, `nargs(min, max)`, `nargs(Nargs)`  | How many values. `Nargs::exactly`, `range`, `optional`, `zero_or_more`, `one_or_more`, `none`. |
| `default_value(x)`, `default_values({...})`, `implicit_value(x)`               | `x` is any value `std::to_string` or a string can give.                                        |
| `choices({...})`                                                               | Allowed values.                                                                                |
| `required(bool = true)`                                                        | Must be given (or come from a source).                                                         |
| `env(name)`                                                                    | Environment variable.                                                                          |
| `allow_hyphen_values(bool = true)`                                             | A following token starting with `-` is a value.                                                |
| `negatable(bool = true)`                                                       | `--no-name` for flags.                                                                         |
| `global(bool = true)`                                                          | Subcommands accept it.                                                                         |
| `depends_on(name)`, `requires_all({...})`, `conflicts_with(name)`              | Relations to other arguments (by dest name).                                                   |
| `check(validator, message = "")`, `check(callable, message = "")`, `type<T>()` | Value validation.                                                                              |
| `bind(variable)`                                                               | Store the value in `variable` after a successful parse.                                        |
| `dest()`, `option_names()`                                                     | Read back.                                                                                     |

### `Namespace` and `Namespace::Value`

| `Namespace`                                                                        | Does                                               |
| ---------------------------------------------------------------------------------- | -------------------------------------------------- |
| `operator[](name)`                                                                 | A `Value` view; throws for unknown names.          |
| `get<T>(name)`, `get_or<T>(name, fallback)`, `get_if<T>(name)`, `getlist<T>(name)` | Typed access. `get` throws when there is no value. |
| `has(name)`, `contains(name)`, `is_registered(name)`                               | Registered?                                        |
| `provided(name)`, `source(name)`, `raw_values(name)`                               | Where and what.                                    |
| `has_subcommand()`, `subcommand()`, `subcommand_namespace()`                       | The subcommand that ran, and its values.           |

`Value` is documented under [Reading values](#reading-values). `Namespace` is copyable.

### Results and errors

| Type                                                        | Members                                                                                                                                                                                                                                                                                                                                             |
| ----------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `ParseResult`                                               | `operator bool`, `*`, `->`, `value()` (throws), `code`, `message`, `error()`.                                                                                                                                                                                                                                                                       |
| `ParseFailure`                                              | `code`, `message`, `what()`.                                                                                                                                                                                                                                                                                                                        |
| `expected<T, E>`, `unexpected<E>`, `bad_expected_access<E>` | `std::` types on C++23; otherwise `has_value`, `operator bool`, `value()`, `error()`, `*`, `->`, `value_or`.                                                                                                                                                                                                                                        |
| `ErrorCode`                                                 | `None`, `Usage`, `Parse`, `UnknownOption`, `UnknownPositional`, `UnknownSubcommand`, `MissingValue`, `MissingRequired`, `InvalidChoice`, `InvalidValue`, `MutuallyExclusive`, `DependencyMissing`, `InvalidRegistration`, `HelpRequested`, `Conversion`, `Io`, `VersionRequested`. `error_code_name(code)` gives a name such as `"invalid-choice"`. |
| Exceptions                                                  | `ArgumentError` (has `code()`), derived `ParseError`, `UsageError` (misuse of the API), `HelpError`, `VersionError`, `RequiredError`, `RequiredIfError`, `UnknownSubcommandError`.                                                                                                                                                                  |

### `ArgSpec` and `Typed<Options>`

|                                                  |                                                                                                                                                                                                                   |
| ------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `ArgSpec`                                        | Aggregate: `names`, `help`, `metavar`, `action`, `default_value`, `env`, `nargs`, `choices`, `required`, `hidden`, `negatable`, `global`.                                                                         |
| `Typed<Options>(program = "", description = "")` | `add(&Options::member, names...)`, `add(&Options::member, ArgSpec)`, `parse(...)` (returns `Options`), `try_parse(...)` (returns `expected<Options, ParseFailure>`), `parser()`, `format_help()`, `print_help()`. |

### Option table and values

|                                                          |                                                                                                                                                                                                  |
| -------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `About{program, description, version}`                   | Passed to `make_cli`, `parse`, `parse_or_exit` (and the `reflect_` versions).                                                                                                                    |
| `opt(&Options::member, names...)` → `Opt<Options, T>`    | Setters: `help`, `helpf`, `metavar`, `default_text`, `env`, `nargs`, `choices`, `required`, `hidden`, `negatable`, `global`, `count`, `append`, `single`, `check`. `apply_to(Typed&)`, `member()`.   |
| `make_cli<Options>(about, table...)`                     | A `Typed<Options>`.                                                                                                                                                                              |
| `parse<Options>(argc, argv, about, table...)`            | `expected<Options, ParseFailure>`; also `const char *const *` and `std::vector<std::string>` tokens.                                                                                             |
| `parse_or_exit<Options>(argc, argv, about, table...)`    | The struct, or prints help/version/error and exits with 0 or 2.                                                                                                                                  |
| `ParseFailure`                                           | `code`, `message`, `what()`, `is_request()`, `exit_code()`. `ArgumentParser::report(failure[, out, err])` prints it as `run()` would (`FILE *` overloads too).                                    |
| `ByteSize`                                               | `bytes`, `human()`, `exact()`, converts to `std::uint64_t`, streams as `human()`.                                                                                                                |
| `enum_names<E>`, `ARGPARSE_ENUM_NAMES`                   | Names for an enum: a static `values()` returning `std::vector<std::pair<std::string, E>>`.                                                                                                       |
| `ValueRange<T>` (from `Namespace::Value::values<T>()`)   | `begin`, `end`, `size`, `empty`, `[]`, `front`, `back`, `raw`, `to<Container>()`, `to_vector()`, `try_to_vector()`; a `std::ranges::view` when ranges are on.                                     |
| `callback<R(Args...)>`                                   | What the setters take: `std::move_only_function` (or `std::function` before C++23). `HelpRenderer`, `ErrorFormatter`, `CommandHandler`, `ValueProvider` stay `std::function` for storing.         |
| `features`                                               | Constants: `standard`, `std_expected`, `move_only_callbacks`, `deducing_this`, `ranges`, `format`, `print`, `reflection`, `schema`, `version()`.                                                |

### Reflection (C++26)

|                                                                  |                                                                                                                                                              |
| ---------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `reflect_cli<Options>(about, table...)`                          | A `Typed<Options>` whose options are the public members; table entries replace the reflected option of the same member.                                     |
| `reflect_parse<Options>(...)`, `reflect_parse_or_exit<Options>(...)` | As `parse` and `parse_or_exit`.                                                                                                                          |
| `reflected_enum_names<E>`                                        | Base for `enum_names<E>`: names from the enumerators, kebab-case.                                                                                           |
| `attr::help(text)`, `name`, `metavar`, `env`, `nargs`, `short_name(c)`, `range(low, high)` | Annotations with a value.                                                                                                         |
| `attr::positional`, `required`, `hidden`, `negatable`, `count`, `global`, `skip`, `named` | Annotations without one (`named` goes on an enum).                                                                               |

### Conversion and validation

|                                                  |                                                                                                                                 |
| ------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------- | --- | ------- |
| `converter<T>`                                   | Specialize with `static optional<T> parse(const std::string &)` and optional `static const char *name()`.                       |
| Built in                                         | The arithmetic types, `bool`, `char`, `std::string`, `string_view`, and enums with a `converter`.                               |
| `Convertible<T>`, `Bindable<T>`, `TokenRange<R>` | C++20 concepts.                                                                                                                 |
| `validators::`                                   | `range`, `at_least`, `at_most`, `type<T>`, `one_of`, `length`, `not_empty`, `file`, `directory`, `exists`; combine with `&&`, ` |     | `, `!`. |

### `Context`

Given to `on_run` handlers: `args()`, `get<T>(name)`, `get_or<T>(name, fallback)`, `command()` (the path of subcommands, such as `remote add`; empty for the root), `parser()`, `parent()` (the enclosing command's context, or null).

### `argparse::cx`

|                      |                                                                                                                                                                                                 |
| -------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Options              | `flag(short, long)`, `count(short, long)`, `help(short, long)`, `value<T>(short, long)`, `multi<T>(short, long)`, `positional<T>(name)`, `rest(name)`. A name may be just `"-x"` or `"--name"`. |
| Modifiers            | `.help(text)`, `.meta(text)`, `.fallback(v)`, `.required()`, `.parse_with(fn)`, `.allow_hyphen_values()`.                                                                                       |
| `schema(options...)` | A `constexpr` `Schema`. `index(name)`, `parse<ArenaBytes>(argc, argv)`, `write_help(out, program, description)`, `write_usage(out, program)`, `print_help(FILE *, program, description)`.       |
| `Result`             | `operator bool`, `get<I>()`, `provided<I>()`, `help_requested()`, `format_error(buffer, capacity)`, `arena_capacity()`.                                                                         |

### Macros

| Macro                                                                                                                        | Effect                                                          |
| ---------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------- |
| `ARGPARSE_DECLARATIONS_ONLY`, `ARGPARSE_IMPLEMENTATION`                                                                      | Split the header into declarations and one implementation file. |
| `ARGPARSE_NO_NODISCARD`                                                                                                      | No `[[nodiscard]]` on queries.                                  |
| `ARGPARSE_NO_STD_EXPECTED`                                                                                                   | Use the built-in `expected` even on C++23.                      |
| `ARGPARSE_WITH_RANGES`, `ARGPARSE_NO_RANGES`                                                                                 | `ValueRange` as a `std::ranges` view: ask for it in C++20 / turn it off. |
| `ARGPARSE_WITH_FORMAT`, `ARGPARSE_NO_FORMAT`                                                                                 | `std::format` and `std::print` support: ask for it in C++20 / turn it off. |
| `ARGPARSE_NO_MOVE_ONLY_FUNCTION`                                                                                             | Store `std::function` even where `std::move_only_function` exists. |
| `ARGPARSE_USE_DEDUCING_THIS`                                                                                                 | Deducing `this` in the stand-in `expected` (off by default, slower to compile). |
| `ARGPARSE_WITH_REFLECTION`, `ARGPARSE_NO_REFLECTION`                                                                         | `reflect_cli` and `argparse::attr` (needs a P2996 compiler) / turn it off. |
| `ARGPARSE_ENUM_NAMES(Type, {"name", Type::Value}, ...)`                                                                      | Names for an enum; also in `<argparse/macros.hpp>` for `import argparse;`. |
| `ARGPARSE_HAS_RANGES`, `_FORMAT`, `_PRINT`, `_MOVE_ONLY_FUNCTION`, `_DEDUCING_THIS`, `_REFLECTION`                           | Read-only: what this build has. The same facts are constants in `argparse::features`, which survive `import argparse;`. |
| `ARGPARSE_HAS_CPP17`, `ARGPARSE_HAS_SCHEMA`, `ARGPARSE_HAS_CONCEPTS`, `ARGPARSE_HAS_STD_EXPECTED`, `ARGPARSE_HAS_MODERN_API` | Read-only: what this build has.                                 |
| `ARGPARSE_VERSION_MAJOR`, `_MINOR`, `_PATCH`                                                                                 | The version.                                                    |

## Compatibility, testing and limits

- **Tested with:** the whole test suite (88 to 90 tests) builds without compiler warnings and passes in 17 configurations (four of them, GCC 14 at C++17 and C++23, Clang 19 and GCC 16, were also built with `-Wall -Wextra -Wpedantic` and stay clean): GCC 13.3 (C++17, 20), GCC 14.2 (C++17, 20, 23; C++20 with ranges and format switched on; C++23 under AddressSanitizer and UndefinedBehaviorSanitizer), GCC 16.2 (C++23; C++26 with the module and reflection), Clang 18.1 (C++17; C++20 with the module; C++23) and Clang 19 (C++20 with libc++; C++23 with libc++ and the module; C++23 with the module under both sanitizers). At C++11 and C++14 (GCC 14) the five test programs that compile there pass; the Catch2 suite and the schema tests need C++17. The new test programs also compile for MinGW (GCC 13, C++11 to 23, compile only). One compiler version per vendor, so older and newer releases are untested. **MSVC and macOS were not available and are untested**; the header avoids compiler-specific code and takes `_MSVC_LANG` into account, but treat those as unverified.
- **Modules** need Clang 17 or later, or GCC 15 or later, with CMake 3.28 and Ninja (or Visual Studio). GCC 14 compiles the module but a program that only imports it fails to link ("undefined reference to guard variable"): that is a GCC bug, independent of this library, so the CMake option refuses GCC before 15. GCC 15 is untested. With libc++, `#include` the standard headers before `import argparse;`. The module does not contain `cmdtool.hpp`; include that one as a header.
- **Reflection** is verified on GCC 16.2 (conda-forge) only.
- **Deducing `this`** (`ARGPARSE_USE_DEDUCING_THIS`) is verified on GCC 14 and 16 only.
- **Ranges and legacy algorithms**: a `ValueRange` produces its elements on demand, so an algorithm that insists on forward iterators needs `std::ranges::` or `.to_vector()` (see [Lazy value ranges](#lazy-value-ranges)).
- **Behaviour is unchanged for existing code, with one C++23 exception.** The new parse and query functions are additions: a differential test against the original header (a test transcript and 300,000 random command lines) is identical, and so is one against the previous release's header at C++17 and C++23. The exception is that in C++23 `Argument` is move-only (below).
- **What can bite when upgrading:** in C++23 `Argument` is move-only (see [Move-only callbacks](#move-only-callbacks); `ARGPARSE_NO_MOVE_ONLY_FUNCTION` brings copying back), and query functions are now `[[nodiscard]]` (ignoring the result of `try_parse_args`, `has`, `provided`, `source`, `raw_values`, `get_if`, `get_or`, `format_*` warns; `ARGPARSE_NO_NODISCARD` silences it), and the size of `ArgumentParser` grew by one word.
- **Not in this header:** exceptions cannot be disabled (use the `try_` functions to avoid throwing); `cx` has no subcommands.
- **Reading a value twice** converts it twice; keep the result if it matters.

### Testing the examples

Every `cpp` example in this file is compiled with `-Wall -Wextra -Werror` on GCC and Clang at its own standard, run, and its printed output compared with the block after it, by `check_readme.py`:

```text
python3 scripts/check_readme.py README.md include
```

Licensed under the MIT License, see the end of `include/argparse/argparse.hpp`. Original author: Sackey Ezekiel Etrue (djoezeke).
