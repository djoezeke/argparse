// feature_tests.cpp - tests for the opt-in features of argparse.hpp:
// converters, help/error hooks, value sources, validators, nested commands,
// GNU/POSIX conventions. Plain C++11; prints failures and exits non-zero.
//   g++ -std=c++11 -I<dir> feature_tests.cpp -o feature_tests && ./feature_tests
#include "argparse.hpp"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <stdlib.h>
static void setenv(const char *name, const char *value, int) { _putenv_s(name, value); }
static void unsetenv(const char *name) { _putenv_s(name, ""); }
#endif

using argparse::ArgumentParser;
using argparse::ErrorCode;
typedef ArgumentParser Parser;
typedef std::vector<std::string> Tokens;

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
            std::fprintf(stderr, "FAIL %s:%d: %s\n   got:  %s\n   want: %s\n", __FILE__, \
                         __LINE__, #a, x_.c_str(), y_.c_str());                          \
        }                                                                                \
    } while (0)

struct Argv
{
    std::vector<std::string> strings;
    std::vector<char *> ptrs;
    explicit Argv(const Tokens &tokens) : strings(tokens)
    {
        strings.insert(strings.begin(), "prog");
        for (std::size_t i = 0; i < strings.size(); ++i)
            ptrs.push_back(&strings[i][0]);
        ptrs.push_back(nullptr);
    }
    int argc() const { return static_cast<int>(strings.size()); }
    char **argv() { return &ptrs[0]; }
};

static Parser::ParseResult attempt(Parser &p, const Tokens &t)
{
    Argv a(t);
    return p.try_parse_args(a.argc(), a.argv());
}
static ErrorCode code_of(Parser &p, const Tokens &t) { return attempt(p, t).code; }
static std::string message_of(Parser &p, const Tokens &t) { return attempt(p, t).message; }
static bool contains(const std::string &text, const std::string &part)
{
    return text.find(part) != std::string::npos;
}

struct Run
{
    int status;
    std::string out, err;
};
static Run run(Parser &p, const Tokens &t)
{
    Argv a(t);
    std::ostringstream out, err;
    const int status = p.run(a.argc(), a.argv(), out, err);
    Run r = {status, out.str(), err.str()};
    return r;
}

// A scratch file that removes itself.
struct TempFile
{
    std::string path;
    explicit TempFile(const std::string &text, const char *tag = "a")
    {
        static int counter = 0;
        path = std::string("feature_tests_") + tag + std::to_string(++counter) + ".tmp";
        std::FILE *f = std::fopen(path.c_str(), "wb");
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
    }
    ~TempFile() { std::remove(path.c_str()); }
};

// ----------------------------------------------------------------- converters
struct Point
{
    int x, y;
};
struct Seconds
{
    long value;
};
namespace argparse
{
    template <>
    struct converter<Point>
    {
        static optional<Point> parse(const std::string &text)
        {
            Point p = {0, 0};
            if (std::sscanf(text.c_str(), "%d,%d", &p.x, &p.y) != 2)
                return optional<Point>();
            return optional<Point>(p);
        }
        static const char *name() { return "a point (X,Y)"; }
    };
    template <>
    struct converter<Seconds>
    {
        static optional<Seconds> parse(const std::string &text)
        {
            if (text.size() < 2)
                return optional<Seconds>();
            const char unit = text.back();
            const long factor = unit == 's' ? 1 : unit == 'm' ? 60 : unit == 'h' ? 3600 : 0;
            char *end = nullptr;
            const long n = std::strtol(text.c_str(), &end, 10);
            if (factor == 0 || end != text.c_str() + text.size() - 1)
                return optional<Seconds>();
            Seconds s = {n * factor};
            return optional<Seconds>(s);
        }
    };
    // A user converter overrides a built-in rule.
    template <>
    struct converter<unsigned char>
    {
        static optional<unsigned char> parse(const std::string &text)
        {
            return text.size() == 1 ? optional<unsigned char>(static_cast<unsigned char>(text[0]))
                                    : optional<unsigned char>();
        }
    };
}

static void converter_tests()
{
    Parser p("conv");
    p.add_argument("--at").action("append");
    p.add_argument("--wait");
    p.add_argument("--grade");
    Argv a(Tokens{"--at", "1,2", "--at", "3,4", "--wait", "2h", "--grade", "A"});
    const Parser::Namespace &ns = p.parse_args(a.argc(), a.argv());
    CHECK(ns.get<Point>("at").x == 1);
    CHECK(ns.getlist<Point>("at").size() == 2 && ns.getlist<Point>("at")[1].y == 4);
    CHECK(ns.get<Seconds>("wait").value == 7200);
    CHECK(ns.get<unsigned char>("grade") == 'A');
    CHECK(ns.get_or<Seconds>("absent", Seconds{5}).value == 5);
    CHECK(!ns.get_if<Seconds>("grade").has_value());
    CHECK(ns.get<argparse::optional<Point>>("at").has_value());
    try
    {
        ns.get<Point>("wait");
        CHECK(false);
    }
    catch (const argparse::ArgumentError &e)
    {
        CHECK_EQ(e.what(), "argument 'wait': cannot convert value '2h' to a point (X,Y)");
        CHECK(e.code() == ErrorCode::Conversion);
    }
    try
    {
        ns.get<Seconds>("grade");
        CHECK(false);
    }
    catch (const argparse::ArgumentError &e)
    {
        CHECK(contains(e.what(), "to the requested type")); // no name() given
    }
    // check() with a custom type rejects while parsing
    Parser q("conv");
    q.add_argument("--at").type<Point>();
    CHECK(code_of(q, Tokens{"--at", "1,2"}) == ErrorCode::None);
    CHECK(code_of(q, Tokens{"--at", "nope"}) == ErrorCode::InvalidValue);
    CHECK(contains(message_of(q, Tokens{"--at", "nope"}), "(expected a point (X,Y))"));
}

// ----------------------------------------------------------------- validators
static void validator_tests()
{
    using namespace argparse;
    const Validator port = validators::range(1, 65535) || validators::one_of({"auto"});
    CHECK(port("80") && port("auto") && !port("0") && !port("x") && !port("65536"));
    CHECK_EQ(port.expected(), "a value from 1 to 65535 or one of auto");

    const Validator odd = validators::range(1, 10) && !validators::one_of({"5"});
    CHECK(odd("4") && !odd("5") && !odd("11"));
    CHECK_EQ(odd.expected(), "a value from 1 to 10 and not one of 5");
    const Validator mixed = odd || validators::one_of({"x"});
    CHECK_EQ(mixed.expected(), "(a value from 1 to 10 and not one of 5) or one of x");
    CHECK(mixed("x") && mixed("3") && !mixed("5"));

    CHECK(validators::at_least(10)("10") && !validators::at_least(10)("9"));
    CHECK(validators::at_most(2.5)("2.5") && !validators::at_most(2.5)("2.6"));
    CHECK(validators::length(2, 3)("ab") && !validators::length(2, 3)("a") && !validators::length(2, 3)("abcd"));
    CHECK(validators::type<int>()("12") && !validators::type<int>()("1.5"));
    CHECK(validators::type<bool>()("yes") && !validators::type<bool>()("maybe"));
    CHECK(validators::not_empty()("x") && !validators::not_empty()(""));
    CHECK(validators::exists()(".") && validators::directory()(".") && !validators::file()("."));

    Parser p("v");
    p.add_argument("--port").check(port);
    p.add_argument("--name").check(validators::length(2, 4)).check(validators::not_empty() && !validators::one_of({"root"}));
    p.add_argument("--lambda").check([](const std::string &v) { return v == "ok"; });
    p.add_argument("--custom").check(validators::range(1, 3), "custom is 1 to 3");
    p.add_argument("--count").type<int>();

    CHECK(code_of(p, Tokens{"--port", "auto"}) == ErrorCode::None);
    CHECK_EQ(message_of(p, Tokens{"--port", "0"}),
             "invalid value for argument '--port PORT': 0 (expected a value from 1 to 65535 or one of auto)");
    CHECK(code_of(p, Tokens{"--port", "0"}) == ErrorCode::InvalidValue);
    CHECK(code_of(p, Tokens{"--name", "abc"}) == ErrorCode::None);
    CHECK(code_of(p, Tokens{"--name", "a"}) == ErrorCode::InvalidValue);
    CHECK(code_of(p, Tokens{"--name", "root"}) == ErrorCode::InvalidValue);
    CHECK_EQ(message_of(p, Tokens{"--lambda", "no"}), "invalid value for argument '--lambda LAMBDA': no");
    CHECK_EQ(message_of(p, Tokens{"--custom", "9"}), "custom is 1 to 3");
    CHECK_EQ(message_of(p, Tokens{"--count", "x"}),
             "invalid value for argument '--count COUNT': x (expected an integer)");
}

// ----------------------------------------------------------------- help and error hooks
static std::string json_help(const argparse::HelpModel &m)
{
    std::string out = "{\"program\":\"" + m.program + "\",\"groups\":[";
    for (std::size_t g = 0; g < m.groups.size(); ++g)
    {
        out += (g ? "," : "") + std::string("{\"title\":\"") + m.groups[g].title + "\",\"entries\":[";
        for (std::size_t e = 0; e < m.groups[g].entries.size(); ++e)
        {
            const argparse::HelpEntry &entry = m.groups[g].entries[e];
            out += (e ? "," : "") + std::string("\"") + entry.name;
            if (!entry.env.empty())
                out += "|env=" + entry.env;
            if (!entry.defaults.empty())
                out += "|default=" + entry.defaults[0];
            if (!entry.choices.empty())
                out += "|choices=" + std::to_string(entry.choices.size());
            out += entry.required ? "|required\"" : "\"";
        }
        out += "]}";
    }
    return out + "]}";
}

static void hook_tests()
{
    Parser p("tool", "does things", "bye");
    p.env_prefix("TOOL_");
    p.add_argument("-o", "--output").default_value("out").env("OUT").help("where");
    p.add_argument("--mode").choices({"a", "b"}).required();
    p.add_argument("--secret").hidden();
    p.add_argument("input");
    Parser &sub = p.add_subcommand("go", "run it");
    sub.add_argument("--fast").action("store_true");

    const std::string plain = p.format_help();
    CHECK(contains(plain, "optional arguments:") && contains(plain, "subcommands:"));
    CHECK(!contains(plain, "--secret"));

    const argparse::HelpModel model = p.help_model();
    CHECK_EQ(model.program, "tool");
    CHECK_EQ(model.description, "does things");
    CHECK_EQ(model.epilog, "bye");
    CHECK(model.groups.size() == 3);
    CHECK_EQ(model.groups[0].title, "optional arguments");
    CHECK_EQ(model.groups[0].entries[2].name, "-o, --output");
    CHECK_EQ(model.groups[0].entries[2].env, "TOOL_OUT");
    CHECK_EQ(model.groups[0].entries[2].defaults[0], "out");
    CHECK(model.groups[0].entries[3].choices.size() == 2 && model.groups[0].entries[3].required);
    CHECK(p.help_model(true).groups[0].entries.size() == model.groups[0].entries.size() + 1);
    CHECK_EQ(model.groups[2].entries[0].name, "go");

    p.help_renderer(&json_help);
    CHECK_EQ(p.format_help(),
             "{\"program\":\"tool\",\"groups\":[{\"title\":\"optional arguments\",\"entries\":["
             "\"-h, --help|default=false\",\"--help-all|default=false\",\"-o, --output|env=TOOL_OUT|default=out\","
             "\"--mode|choices=2|required\"]},"
             "{\"title\":\"positional arguments\",\"entries\":[\"input|required\"]},"
             "{\"title\":\"subcommands\",\"entries\":[\"go\"]}]}");
    // the subcommand renders with the parent's renderer
    CHECK(contains(sub.format_help(), "{\"program\":\"go\""));
    CHECK(contains(sub.format_help(), "\"title\":\"global options\"") == false);
    std::ostringstream stream;
    p.print_help(stream);
    CHECK(contains(stream.str(), "{\"program\""));

    // errors
    CHECK(contains(p.format_error(argparse::ArgumentError("boom")), "error: boom\nusage:"));
    p.error_formatter([](const argparse::ArgumentError &e, const Parser &parser)
                      { return "E[" + std::string(argparse::error_code_name(e.code())) + "] " + e.what() +
                               " <" + parser.format_usage().substr(0, 6) + ">"; });
    CHECK_EQ(p.format_error(argparse::ArgumentError("boom")), "E[usage] boom <usage:>");
    CHECK(contains(sub.format_error(argparse::UsageError("x")), "E[usage] x"));
    const Run r = run(p, Tokens{"--mode", "z", "in"});
    CHECK(r.status == 2 && r.out.empty());
    CHECK(contains(r.err, "E[invalid-choice] invalid choice for argument"));
}

// ----------------------------------------------------------------- value sources
static void source_tests()
{
    using argparse::ValueSource;
    // precedence: CLI > above-env source > env > config > below-env source > default
    setenv("SRC_LEVEL", "env", 1);
    setenv("SRC_ONLYENV", "env", 1);
    const TempFile file("# comment\nlevel = config\nname=cfg\nmulti = a\nmulti = b\n\n[sub]\nlevel = subconfig\n");
    Parser p("src");
    p.env_prefix("SRC_");
    p.add_argument("--level").env("LEVEL").default_value("default");
    p.add_argument("--onlyenv").env("ONLYENV").default_value("default");
    p.add_argument("--name").default_value("default");
    p.add_argument("--multi").nargs('*');
    p.add_argument("--far").default_value("default");
    p.add_argument("--none").default_value("default");
    p.add_argument("--flag").action("store_true");
    p.config_file(file.path);
    p.add_source([](const argparse::ArgumentParser::Argument &arg, const std::string &) -> argparse::optional<std::vector<std::string>>
                 { return arg.dest() == "far" ? argparse::optional<std::vector<std::string>>(std::vector<std::string>(1, "low"))
                                              : argparse::optional<std::vector<std::string>>(); });
    p.add_source([](const argparse::ArgumentParser::Argument &arg, const std::string &) -> argparse::optional<std::vector<std::string>>
                 { return arg.dest() == "level" ? argparse::optional<std::vector<std::string>>(std::vector<std::string>(1, "high"))
                                                : argparse::optional<std::vector<std::string>>(); },
                 true);
    {
        Argv a(Tokens{});
        const Parser::Namespace &ns = p.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("level"), "high");       // above the environment
        CHECK(ns.source("level") == ValueSource::External);
        CHECK_EQ(ns.get<std::string>("onlyenv"), "env");
        CHECK(ns.source("onlyenv") == ValueSource::Environment);
        CHECK_EQ(ns.get<std::string>("name"), "cfg");         // config file
        CHECK(ns.source("name") == ValueSource::External);
        CHECK(ns.getlist<std::string>("multi").size() == 2);
        CHECK_EQ(ns.get<std::string>("far"), "low");          // lower source
        CHECK_EQ(ns.get<std::string>("none"), "default");
        CHECK(ns.source("none") == ValueSource::Default);
        CHECK(ns.source("flag") == ValueSource::ActionDefault);
        CHECK(!ns.provided("name"));
    }
    {
        Argv a(Tokens{"--level", "cli", "--name", "cli"});
        const Parser::Namespace &ns = p.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("level"), "cli");
        CHECK(ns.source("level") == ValueSource::CommandLine && ns.provided("level"));
        CHECK_EQ(ns.get<std::string>("name"), "cli");
        CHECK(ns.source("missing") == ValueSource::None);
    }
    unsetenv("SRC_LEVEL");
    unsetenv("SRC_ONLYENV");

    // a required argument can be satisfied by a source, a positional too
    Parser need("need");
    need.add_argument("--token").required();
    need.add_argument("file").required();
    CHECK(code_of(need, Tokens{}) == ErrorCode::MissingRequired);
    need.add_source([](const argparse::ArgumentParser::Argument &arg, const std::string &) -> argparse::optional<std::vector<std::string>>
                    {
                        const char *value = arg.dest() == "token" ? "t0k" : arg.dest() == "file" ? "f.txt" : nullptr;
                        return value ? argparse::optional<std::vector<std::string>>(std::vector<std::string>(1, value))
                                     : argparse::optional<std::vector<std::string>>();
                    });
    {
        Argv a(Tokens{});
        const Parser::Namespace &ns = need.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("token"), "t0k");
        CHECK_EQ(ns.get<std::string>("file"), "f.txt");
    }
    CHECK_EQ(message_of(need, Tokens{"--token", "x", "given.txt"}), "");
    {
        Argv a(Tokens{"given.txt"});
        CHECK_EQ(need.parse_args(a.argc(), a.argv()).get<std::string>("file"), "given.txt");
    }

    // config_option: the file is named by another argument
    const TempFile settings("jobs = 9\nverbose = true\n[build]\njobs = 3\nlabel = \"quoted value\"\n");
    Parser tool("tool");
    tool.add_argument("--config").env("CFG");
    tool.add_argument("--jobs").default_value(1);
    tool.add_argument("--verbose").action("store_true");
    tool.config_option("--config");
    Parser &build = tool.add_subcommand("build");
    build.add_argument("--jobs").default_value(1);
    build.add_argument("--label").default_value("none");
    {
        Argv a(Tokens{"--config", settings.path});
        const Parser::Namespace &ns = tool.parse_args(a.argc(), a.argv());
        CHECK(ns.get<int>("jobs") == 9 && ns.get<bool>("verbose"));
        CHECK(ns.source("jobs") == ValueSource::External);
        CHECK_EQ(ns.get<std::string>("config"), settings.path);
    }
    {
        Argv a(Tokens{"--config", settings.path, "build"});
        const Parser::Namespace &ns = tool.parse_args(a.argc(), a.argv());
        CHECK(ns.get<int>("jobs") == 9);
        CHECK(ns.subcommand_namespace().get<int>("jobs") == 3); // [build] section
        CHECK_EQ(ns.subcommand_namespace().get<std::string>("label"), "quoted value");
    }
    {
        Argv a(Tokens{"build"}); // no config at all
        const Parser::Namespace &ns = tool.parse_args(a.argc(), a.argv());
        CHECK(ns.get<int>("jobs") == 1 && ns.subcommand_namespace().get<int>("jobs") == 1);
    }
    CHECK(code_of(tool, Tokens{"--config", "does-not-exist.cfg"}) == ErrorCode::Io);
    CHECK(contains(message_of(tool, Tokens{"--config", "does-not-exist.cfg"}), "cannot open config file"));
    setenv("CFG", settings.path.c_str(), 1);
    {
        Argv a(Tokens{});
        CHECK(tool.parse_args(a.argc(), a.argv()).get<int>("jobs") == 9); // from the environment
    }
    unsetenv("CFG");
    {
        Argv a(Tokens{}); // parse again: nothing is remembered
        CHECK(tool.parse_args(a.argc(), a.argv()).get<int>("jobs") == 1);
    }
    const TempFile broken("this is not a setting\n");
    CHECK(contains(message_of(tool, Tokens{"--config", broken.path}), ":1: expected 'key = value'"));

    // a missing default file is fine, a missing required config_file() is not
    Parser quiet("quiet");
    quiet.add_argument("--config").default_value("no-such-default.cfg");
    quiet.config_option("--config");
    CHECK(code_of(quiet, Tokens{}) == ErrorCode::None);
    bool threw = false;
    try
    {
        Parser x("x");
        x.config_file("no-such.cfg", true);
    }
    catch (const argparse::ArgumentError &e)
    {
        threw = e.code() == ErrorCode::Io;
    }
    CHECK(threw);
    Parser optional_file("opt");
    optional_file.config_file("no-such.cfg"); // not required: ignored
    CHECK(code_of(optional_file, Tokens{}) == ErrorCode::None);

    // dependencies see values that came from a source
    Parser deps("deps");
    deps.add_argument("--user");
    deps.add_argument("--password").depends_on("--user");
    deps.add_source([](const argparse::ArgumentParser::Argument &arg, const std::string &) -> argparse::optional<std::vector<std::string>>
                    { return arg.dest() == "user" ? argparse::optional<std::vector<std::string>>(std::vector<std::string>(1, "u"))
                                                  : argparse::optional<std::vector<std::string>>(); });
    CHECK(code_of(deps, Tokens{"--password", "p"}) == ErrorCode::None);
}

// ----------------------------------------------------------------- nested commands
struct Log
{
    std::vector<std::string> lines;
};

static void command_tests()
{
    Log log;
    Parser root("git", "vcs");
    root.add_argument("-v", "--verbose").action("count").global();
    root.add_argument("--token").global();
    root.on_run([&log](const Parser::Context &c) { log.lines.push_back("root"); (void)c; return 1; });

    Parser &remote = root.add_subcommand("remote", "manage remotes");
    Parser &add = remote.add_subcommand("add", "add a remote");
    add.add_argument("name");
    add.add_argument("url");
    add.add_argument("--fetch").action("store_true");
    add.on_run([&log](const Parser::Context &c)
               {
                   log.lines.push_back("add:" + c.command() + ":" + c.get<std::string>("name") + ":" +
                                       c.get<std::string>("url") + ":v" + std::to_string(c.get<int>("verbose")) +
                                       ":" + c.get_or<std::string>("token", "-"));
                   return 7;
               });
    Parser &list = remote.add_subcommand("list");
    remote.add_subcommand_alias("ls", "list");
    list.on_run([&log](const Parser::Context &c)
                {
                    log.lines.push_back("list:" + c.command() + ":" + (c.parent() ? c.parent()->command() : "?"));
                    return 0;
                });
    remote.add_argument("--dry-run").action("store_true");
    Parser &status = root.add_subcommand("status");
    (void)status; // no handler: prints help

    CHECK_EQ(add.command_path(), "remote add");
    CHECK_EQ(root.command_path(), "");

    Run r = run(root, Tokens{"remote", "add", "origin", "http://x", "--fetch"});
    CHECK(r.status == 7 && r.err.empty());
    CHECK_EQ(log.lines.back(), "add:remote add:origin:http://x:v0:-");

    // global options anywhere on the line, merged into the root namespace
    r = run(root, Tokens{"-v", "remote", "add", "-v", "o", "u", "-vv", "--token", "T"});
    CHECK(r.status == 7);
    CHECK_EQ(log.lines.back(), "add:remote add:o:u:v4:T");
    r = run(root, Tokens{"remote", "-v", "add", "o", "u", "--token=Z"});
    CHECK_EQ(log.lines.back(), "add:remote add:o:u:v1:Z");
    {
        Argv a(Tokens{"remote", "add", "o", "u", "-vv"});
        const Parser::Namespace &ns = root.parse_args(a.argc(), a.argv());
        CHECK(ns.get<int>("verbose") == 2 && ns.provided("verbose"));
        CHECK(ns.subcommand() == "remote");
        CHECK(ns.subcommand_namespace().subcommand_namespace().get<std::string>("name") == "o");
        CHECK(!ns.subcommand_namespace().subcommand_namespace().has("verbose"));
    }
    // aliases and an inner command's own option
    r = run(root, Tokens{"remote", "ls"});
    CHECK(r.status == 0);
    CHECK_EQ(log.lines.back(), "list:remote list:remote");
    r = run(root, Tokens{"remote", "--dry-run", "list"});
    CHECK(r.status == 0);
    // handlers further out are used only when the inner command has none
    r = run(root, Tokens{});
    CHECK(r.status == 1 && log.lines.back() == "root");
    r = run(root, Tokens{"remote"});
    CHECK(r.status == 0 && contains(r.out, "usage:") && contains(r.out, "subcommands:") && contains(r.out, "add"));
    r = run(root, Tokens{"status"});
    CHECK(r.status == 0 && contains(r.out, "usage: git status"));

    // help and errors come from the command that was reached
    r = run(root, Tokens{"remote", "add", "--help"});
    CHECK(r.status == 0 && r.err.empty() && contains(r.out, "usage: git remote add"));
    CHECK(contains(r.out, "global options:") && contains(r.out, "--verbose") && contains(r.out, "--fetch"));
    CHECK(!contains(r.out, "subcommands:"));
    r = run(root, Tokens{"remote", "add", "only-one"});
    CHECK(r.status == 2 && r.out.empty());
    CHECK(contains(r.err, "missing positional argument") && contains(r.err, "usage: git remote add"));
    r = run(root, Tokens{"remote", "bogus"});
    CHECK(r.status == 2 && contains(r.err, "bogus"));
    r = run(root, Tokens{"remote", "add", "--nope"});
    CHECK(r.status == 2 && contains(r.err, "--nope") && contains(r.err, "usage: git remote add"));
    CHECK(&root.active_command() == &add);
    CHECK(code_of(root, Tokens{}) == ErrorCode::None && &root.active_command() == &root);

    // required global option supplied after the subcommand
    Parser app("app");
    app.add_argument("--token").required().global();
    app.add_argument("--level").default_value("1").global();
    Parser &deploy = app.add_subcommand("deploy");
    deploy.add_argument("--target");
    CHECK(code_of(app, Tokens{"deploy", "--token", "abc"}) == ErrorCode::None);
    CHECK(code_of(app, Tokens{"--token", "abc", "deploy"}) == ErrorCode::None);
    CHECK(code_of(app, Tokens{"deploy"}) == ErrorCode::MissingRequired);
    CHECK(code_of(app, Tokens{"deploy", "--token"}) == ErrorCode::MissingValue);
    {
        Argv a(Tokens{"deploy", "--token", "abc", "--level", "5", "--target", "x"});
        const Parser::Namespace &ns = app.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("token"), "abc");
        CHECK(ns.get<int>("level") == 5);
        CHECK_EQ(ns.subcommand_namespace().get<std::string>("target"), "x");
    }
    // parse_known_args keeps unknown options from every level
    {
        Argv a(Tokens{"deploy", "--zzz", "--token", "abc"});
        app.parse_known_args(a.argc(), a.argv());
        CHECK(app.unknown_options().size() == 1 && app.unknown_options()[0] == "--zzz");
    }
    // a command's own option of the same name wins over the global one
    Parser shadow("shadow");
    shadow.add_argument("--level").default_value("root").global();
    shadow.add_subcommand("c").add_argument("--level").default_value("child");
    {
        Argv a(Tokens{"c", "--level", "x"});
        const Parser::Namespace &ns = shadow.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("level"), "root");
        CHECK_EQ(ns.subcommand_namespace().get<std::string>("level"), "x");
    }
    // only options can be global
    bool threw = false;
    try
    {
        Parser x("x");
        x.add_argument("pos").global();
    }
    catch (const argparse::ArgumentError &e)
    {
        threw = e.code() == ErrorCode::InvalidRegistration;
    }
    CHECK(threw);

    // moving a parser keeps its commands and parents intact
    Parser moved(std::move(root));
    r = run(moved, Tokens{"remote", "add", "o", "u"});
    CHECK(r.status == 7 && log.lines.back() == "add:remote add:o:u:v0:-");
    CHECK_EQ(add.command_path(), "remote add");
}

// ----------------------------------------------------------------- GNU and POSIX
static void convention_tests()
{
    // abbreviations
    Parser p("gnu");
    p.add_argument("--verbose").action("store_true");
    p.add_argument("--version-info").action("store_true");
    p.add_argument("--output", "--out-file");
    p.add_argument("--color").action("store_true").negatable();
    p.add_argument("--no-sync").action("store_true");
    p.add_argument("--plain").action("store_true");
    p.add_argument("--keep").action("store_false").negatable();
    CHECK(code_of(p, Tokens{"--verb"}) == ErrorCode::UnknownOption); // off by default
    p.allow_abbrev();
    {
        Argv a(Tokens{"--verb", "--outp", "x"});
        const Parser::Namespace &ns = p.parse_args(a.argc(), a.argv());
        CHECK(ns.get<bool>("verbose") && ns.get<std::string>("out_file") == "x");
    }
    {
        Argv a(Tokens{"--out=y", "--out-f=z"}); // both spellings of one option are not ambiguous
        const Parser::Namespace &ns = p.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("out_file"), "z");
    }
    CHECK(contains(message_of(p, Tokens{"--ver"}), "ambiguous option '--ver' (could be --verbose, --version-info)"));
    CHECK(code_of(p, Tokens{"--ver"}) == ErrorCode::UnknownOption);
    CHECK(code_of(p, Tokens{"--zzz"}) == ErrorCode::UnknownOption);
    CHECK(code_of(p, Tokens{"--verbose"}) == ErrorCode::None); // exact beats a longer name
    {
        Argv a(Tokens{"--ver", "--verbose"});
        p.parse_known_args(a.argc(), a.argv()); // ambiguous becomes unknown, not an error
        CHECK(p.unknown_options().size() == 1 && p.unknown_options()[0] == "--ver");
    }
    // negation
    {
        Argv a(Tokens{"--color"});
        CHECK(p.parse_args(a.argc(), a.argv()).get<bool>("color"));
    }
    {
        Argv a(Tokens{"--no-color"});
        const Parser::Namespace &ns = p.parse_args(a.argc(), a.argv());
        CHECK(!ns.get<bool>("color") && ns.provided("color"));
    }
    {
        Argv a(Tokens{"--no-keep"});
        CHECK(p.parse_args(a.argc(), a.argv()).get<bool>("keep")); // store_false negated
    }
    {
        Argv a(Tokens{"--no-sync"}); // a real option that starts with no-
        CHECK(p.parse_args(a.argc(), a.argv()).get<bool>("no_sync"));
    }
    CHECK(code_of(p, Tokens{"--no-plain"}) == ErrorCode::UnknownOption); // not negatable
    CHECK(code_of(p, Tokens{"--no-color=1"}) == ErrorCode::InvalidValue); // same as any flag given a value
    CHECK(code_of(p, Tokens{"--color", "--no-color"}) == ErrorCode::None);
    CHECK(contains(p.format_help(), "--[no-]color"));
    CHECK(contains(p.format_help(), "--no-sync"));
    CHECK(!contains(p.format_help(), "--[no-]sync"));

    // abbreviations and negation reach subcommands
    Parser root("root");
    root.allow_abbrev();
    root.add_subcommand("go").add_argument("--force").action("store_true").negatable();
    {
        Argv a(Tokens{"go", "--for"});
        CHECK(root.parse_args(a.argc(), a.argv()).subcommand_namespace().get<bool>("force"));
    }
    {
        Argv a(Tokens{"go", "--no-force"});
        CHECK(!root.parse_args(a.argc(), a.argv()).subcommand_namespace().get<bool>("force"));
    }

    // POSIX: options stop at the first operand; optional values must be attached
    Parser px("posix");
    px.add_argument("-a").action("store_true");
    px.add_argument("-c", "--color").nargs('?').implicit_value("always");
    px.add_argument("files").nargs('*');
    {
        Argv a(Tokens{"-a", "one", "-a", "--", "-x"});
        const Parser::Namespace &ns = px.parse_args(a.argc(), a.argv()); // GNU: -a twice, one, -x
        CHECK(ns.getlist<std::string>("files").size() == 2);
    }
    px.posix();
    {
        Argv a(Tokens{"-a", "one", "-a", "--", "-x"});
        const Parser::Namespace &ns = px.parse_args(a.argc(), a.argv());
        const std::vector<std::string> files = ns.getlist<std::string>("files");
        CHECK(files.size() == 4 && files[0] == "one" && files[1] == "-a" && files[2] == "--" && files[3] == "-x");
    }
    {
        Argv a(Tokens{"-c", "file"}); // not taken: the value is not attached
        const Parser::Namespace &ns = px.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("color"), "always");
        CHECK_EQ(ns.get<std::string>("files"), "file");
    }
    {
        Argv a(Tokens{"-cnever", "--color=auto"});
        CHECK_EQ(px.parse_args(a.argc(), a.argv()).get<std::string>("color"), "auto");
    }
    px.posix(false);
    {
        Argv a(Tokens{"-c", "file"});
        const Parser::Namespace &ns = px.parse_args(a.argc(), a.argv());
        CHECK_EQ(ns.get<std::string>("color"), "file");
    }
    // POSIX with subcommands: options before the command, everything after belongs to it
    Parser top("top");
    top.posix();
    top.add_argument("-q").action("store_true");
    Parser &inner = top.add_subcommand("inner");
    inner.add_argument("-z").action("store_true");
    inner.add_argument("rest").nargs('*');
    {
        Argv a(Tokens{"-q", "inner", "-z", "file", "-z"});
        const Parser::Namespace &ns = top.parse_args(a.argc(), a.argv());
        const Parser::Namespace &child = ns.subcommand_namespace();
        CHECK(ns.get<bool>("q") && child.get<bool>("z") && child.getlist<std::string>("rest").size() == 2);
    }

    // --version
    Parser v("tool", "d");
    v.version("tool 1.2.3");
    Parser &vsub = v.add_subcommand("sub");
    try
    {
        Argv a(Tokens{"--version"});
        v.parse_args(a.argc(), a.argv());
        CHECK(false);
    }
    catch (const argparse::VersionError &e)
    {
        CHECK_EQ(e.what(), "tool 1.2.3");
        CHECK(e.code() == ErrorCode::VersionRequested);
    }
    CHECK(code_of(v, Tokens{"--version"}) == ErrorCode::VersionRequested);
    CHECK(code_of(v, Tokens{"sub", "--version"}) == ErrorCode::VersionRequested);
    CHECK_EQ(message_of(v, Tokens{"sub", "--version"}), "tool 1.2.3");
    CHECK_EQ(std::string(argparse::error_code_name(ErrorCode::VersionRequested)), "version-requested");
    Run r = run(v, Tokens{"--version"});
    CHECK(r.status == 0 && r.out == "tool 1.2.3\n" && r.err.empty());
    r = run(v, Tokens{"sub", "--version"});
    CHECK(r.status == 0 && r.out == "tool 1.2.3\n");
    CHECK(contains(v.format_help(), "--version"));
    CHECK(contains(vsub.format_help(), "global options:"));
    (void)vsub;
}

// ----------------------------------------------------------------- reuse and ownership
static void reuse_tests()
{
    // one parser parsed many times keeps no state between parses
    Parser p("again");
    p.add_argument("-v").action("count").global();
    p.add_subcommand("a").add_argument("x").default_value("0");
    p.add_subcommand("b");
    p.allow_abbrev();
    for (int i = 0; i < 3; ++i)
    {
        Argv a(Tokens{"a", "-vv", "7"});
        const Parser::Namespace &ns = p.parse_args(a.argc(), a.argv());
        CHECK(ns.get<int>("v") == 2 && ns.subcommand_namespace().get<int>("x") == 7);
        Argv b(Tokens{"b"});
        const Parser::Namespace &nb = p.parse_args(b.argc(), b.argv());
        CHECK(nb.get<int>("v") == 0 && nb.subcommand() == "b");
        CHECK(&p.active_command() != &p);
        Argv c(Tokens{});
        p.parse_args(c.argc(), c.argv());
        CHECK(&p.active_command() == &p);
    }
}

int main()
{
    setenv("COLUMNS", "80", 1);
    setenv("NO_COLOR", "1", 1);
    converter_tests();
    validator_tests();
    hook_tests();
    source_tests();
    command_tests();
    convention_tests();
    reuse_tests();
    std::fprintf(stderr, "%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
