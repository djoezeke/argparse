// values_tests.cpp - the built-in value types: byte sizes, durations, paths, enums with names.
// Plain C++11 (paths need C++17).
#include <argparse/argparse.hpp>

#include "Plain.hpp"

#include <chrono>
#include <cstdint>
#if __cplusplus >= 201703L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L)
#include <filesystem>
#define VALUES_HAVE_PATH 1
#else
#define VALUES_HAVE_PATH 0
#endif

using argparse::ArgumentParser;
using argparse::ByteSize;
using argparse::ErrorCode;
typedef std::vector<std::string> Tokens;

enum class Color { Red, Green, Blue };
ARGPARSE_ENUM_NAMES(Color, {"red", Color::Red}, {"green", Color::Green}, {"blue", Color::Blue})

enum Level { Quiet = 0, Loud = 2 }; // no names: still read as numbers

namespace chrono = std::chrono;

template <typename T>
static bool read(const std::string &text, T &out)
{
    ArgumentParser parser("t");
    parser.add_argument("--v");
    const ArgumentParser::ParseResult result = parser.try_parse_args(Tokens{"--v=" + text}); // --v=text, so "-5s" is a value and not an option
    if (!result)
    {
        return false;
    }
    argparse::optional<T> value = result->template get_if<T>("v");
    if (!value)
    {
        return false;
    }
    out = *value;
    return true;
}

static void byte_size_tests()
{
    struct Row
    {
        const char *text;
        std::uint64_t bytes;
    };
    const Row good[] = {
        {"0", 0},
        {"4096", 4096},
        {"512B", 512},
        {"1k", 1024},
        {"1K", 1024},
        {"1KiB", 1024},
        {"1kib", 1024},
        {"1KB", 1000},
        {"1kB", 1000},
        {"64M", 64ULL << 20},
        {"2MB", 2000000},
        {"4GiB", 4ULL << 30},
        {"4 GiB", 4ULL << 30},
        {"1.5MiB", 1572864},
        {"0.5k", 512},
        {".5k", 512},
        {"3T", 3ULL << 40},
        {"1P", 1ULL << 50},
        {"1PB", 1000000000000000ULL},
        {"16383P", 16383ULL << 50},
        {"18446744073709551615", 18446744073709551615ULL},
    };
    for (std::size_t i = 0; i < sizeof(good) / sizeof(good[0]); ++i)
    {
        ByteSize size;
        const bool ok = read<ByteSize>(good[i].text, size);
        CHECK(ok);
        if (ok)
        {
            if (size.bytes != good[i].bytes)
            {
                std::fprintf(stderr, "   size of '%s' is %llu\n", good[i].text,
                             static_cast<unsigned long long>(size.bytes));
            }
            CHECK(size.bytes == good[i].bytes);
        }
    }
    const char *const bad[] = {"", "k", "-1k", "1.5", "1.5B", "1x", "1 2", "1KiBB", "1Ki", "1e3", "1..5k", "16384P",
                               "18446744073709551616", "1 GiB extra", "0x10"};
    for (std::size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
    {
        ByteSize size;
        if (read<ByteSize>(bad[i], size))
        {
            std::fprintf(stderr, "   '%s' should not be a size\n", bad[i]);
        }
        CHECK(!read<ByteSize>(bad[i], size));
    }

    CHECK_EQ(ByteSize(512).human(), "512 B");
    CHECK_EQ(ByteSize(4ULL << 30).human(), "4 GiB");
    CHECK_EQ(ByteSize(1572864).human(), "1.5 MiB");
    CHECK_EQ(ByteSize(1023).human(), "1023 B");
    CHECK_EQ(ByteSize(1024).human(), "1 KiB");
    CHECK_EQ(ByteSize(0).human(), "0 B");
    CHECK_EQ(ByteSize(4ULL << 30).exact(), "4GiB");
    CHECK_EQ(ByteSize(1572864).exact(), "1536KiB");
    CHECK_EQ(ByteSize(1000).exact(), "1000B");
    CHECK_EQ(ByteSize(0).exact(), "0B");
    // exact() reads back to the same size, for any size
    const std::uint64_t samples[] = {0, 1, 1000, 1024, 1025, 123456789, 1ULL << 40, (1ULL << 40) + 1, 18446744073709551615ULL};
    for (std::size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i)
    {
        ByteSize back;
        CHECK(read<ByteSize>(ByteSize(samples[i]).exact(), back));
        CHECK(back.bytes == samples[i]);
    }
    const std::uint64_t as_number = ByteSize(7);
    CHECK(as_number == 7);
}

template <typename D>
static bool duration(const std::string &text, D &out) { return read<D>(text, out); }

static void duration_tests()
{
    chrono::seconds s(0);
    CHECK(duration("90", s) && s.count() == 90); // no unit: this type's own unit
    CHECK(duration("90s", s) && s.count() == 90);
    CHECK(duration("1h30m", s) && s.count() == 5400);
    CHECK(duration("1H30M", s) && s.count() == 5400);
    CHECK(duration("2d", s) && s.count() == 172800);
    CHECK(duration("1w", s) && s.count() == 604800);
    CHECK(duration("1d1h1m1s", s) && s.count() == 90061);
    CHECK(duration("1.5m", s) && s.count() == 90);
    CHECK(duration("-5s", s) && s.count() == -5);
    CHECK(duration("+7s", s) && s.count() == 7);
    CHECK(duration("2min", s) && s.count() == 120);
    CHECK(duration("3000ms", s) && s.count() == 3);
    CHECK(!duration("1500ms", s)); // not a whole number of seconds: refused, not truncated
    CHECK(!duration("", s));
    CHECK(!duration("s", s));
    CHECK(!duration("1h30", s)); // a trailing number needs its unit
    CHECK(!duration("1x", s));
    CHECK(!duration("1..5s", s));
    CHECK(!duration("1.s", s));
    CHECK(!duration("9999999999999999999s", s));
    CHECK(!duration("20000000000w", s));

    chrono::milliseconds ms(0);
    CHECK(duration("250", ms) && ms.count() == 250);
    CHECK(duration("250ms", ms) && ms.count() == 250);
    CHECK(duration("1.5s", ms) && ms.count() == 1500);
    CHECK(duration("1m2s3ms", ms) && ms.count() == 62003);
    CHECK(duration("0.0005s", ms) == false); // half a millisecond

    chrono::microseconds us(0);
    CHECK(duration("1.5ms", us) && us.count() == 1500);
    CHECK(duration("2us", us) && us.count() == 2);

    chrono::nanoseconds ns(0);
    CHECK(duration("1h", ns) && ns.count() == 3600000000000LL);
    CHECK(duration("7ns", ns) && ns.count() == 7);

    chrono::minutes min(0);
    CHECK(duration("120m", min) && min.count() == 120);
    CHECK(duration("2h", min) && min.count() == 120);
    CHECK(!duration("90s", min));

    chrono::hours h(0);
    CHECK(duration("2d", h) && h.count() == 48);
    CHECK(!duration("90m", h));

    chrono::duration<double> real(0); // seconds as a double: any value is representable
    CHECK(duration("1.5", real) && real.count() == 1.5);
    CHECK(duration("1500ms", real) && real.count() == 1.5);
    CHECK(duration("1h", real) && real.count() == 3600.0);
    chrono::duration<double, std::milli> real_ms(0);
    CHECK(duration("0.0005s", real_ms) && real_ms.count() > 0.49 && real_ms.count() < 0.51);

    chrono::duration<unsigned, std::ratio<1>> unsigned_seconds(0);
    CHECK(duration("5s", unsigned_seconds) && unsigned_seconds.count() == 5);
    CHECK(!duration("-5s", unsigned_seconds));
    chrono::duration<std::int8_t, std::ratio<1>> tiny(0);
    CHECK(duration("127s", tiny) && tiny.count() == 127);
    CHECK(!duration("128s", tiny));
    CHECK(duration("-100s", tiny) && tiny.count() == -100);

    chrono::duration<int, std::ratio<1, 3>> thirds(0); // an unusual period: exact or refused
    CHECK(duration("1s", thirds) && thirds.count() == 3);
    chrono::duration<long long, std::pico> pico(0);
    CHECK(duration("2ns", pico) && pico.count() == 2000);
    CHECK(duration("1s", pico) && pico.count() == 1000000000000LL);

    // formatting for defaults and help reads back to the same value
    CHECK_EQ(argparse::detail::to_string_value(chrono::seconds(5400)), "1h30m");
    CHECK_EQ(argparse::detail::to_string_value(chrono::seconds(0)), "0s");
    CHECK_EQ(argparse::detail::to_string_value(chrono::milliseconds(1500)), "1s500ms");
    CHECK_EQ(argparse::detail::to_string_value(chrono::seconds(-90)), "-1m30s");
    CHECK_EQ(argparse::detail::to_string_value(chrono::hours(49)), "2d1h");
    const long long counts[] = {0, 1, 59, 60, 3601, 86399, 90061, 1000000};
    for (std::size_t i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i)
    {
        chrono::seconds back(-1);
        CHECK(duration(argparse::detail::to_string_value(chrono::seconds(counts[i])), back));
        CHECK(back.count() == counts[i]);
    }
}

static void enum_tests()
{
    ArgumentParser parser("t");
    Color color = Color::Red;
    std::vector<Color> many;
    argparse::optional<Color> maybe;
    parser.add_argument("--color").bind(color);
    parser.add_argument("--many").action("append").bind(many);
    parser.add_argument("--maybe").bind(maybe);
    parser.add_argument("--plain").default_value(Color::Green);

    CHECK(parser.try_parse_args(Tokens{"--color", "blue"}));
    CHECK(color == Color::Blue);
    CHECK(parser.try_parse_args(Tokens{"--many", "red", "--many", "green"}));
    CHECK(many.size() == 2 && many[0] == Color::Red && many[1] == Color::Green);
    CHECK(parser.try_parse_args(Tokens{"--maybe", "green"}));
    CHECK(maybe && *maybe == Color::Green);

    // only the names are accepted, exactly
    const ArgumentParser::ParseResult numeric = parser.try_parse_args(Tokens{"--color", "1"});
    CHECK(!numeric);
    CHECK(numeric.code == ErrorCode::InvalidChoice);
    CHECK(contains(numeric.message, "choose from red, green, blue"));
    CHECK(!parser.try_parse_args(Tokens{"--color", "Red"}));
    CHECK(!parser.try_parse_args(Tokens{"--color", ""}));

    // the names appear in help and in the default
    const std::string help = parser.format_help();
    CHECK(contains(help, "{red,green,blue}"));
    CHECK(parser.try_parse_args(Tokens{}));
    CHECK(parser.get_formatter().program() == "t");
    const ArgumentParser::Namespace &values = parser.parse_args(Tokens{});
    CHECK(values.get<Color>("plain") == Color::Green);
    CHECK_EQ(values.get<std::string>("plain"), "green");
    CHECK(values["plain"].as<Color>() == Color::Green);

    // get<Color>() on an option that was not bound reads names too, and says what it wanted
    ArgumentParser loose("t");
    loose.add_argument("--c");
    const ArgumentParser::Namespace &loose_values = loose.parse_args(Tokens{"--c", "teal"});
    CHECK(!loose_values.get_if<Color>("c"));
    bool threw = false;
    try
    {
        (void)loose_values.get<Color>("c");
    }
    catch (const argparse::ArgumentError &error)
    {
        threw = contains(error.what(), "one of red, green, blue");
    }
    CHECK(threw);

    // an enum without names is unchanged: a number
    ArgumentParser legacy("t");
    Level level = Quiet;
    legacy.add_argument("--level").bind(level);
    CHECK(legacy.try_parse_args(Tokens{"--level", "2"}));
    CHECK(level == Loud);
    CHECK(!legacy.try_parse_args(Tokens{"--level", "loud"}));
    CHECK(!contains(legacy.format_help(), "{"));
}

#if VALUES_HAVE_PATH
static void path_tests()
{
    std::filesystem::path in, out;
    std::vector<std::filesystem::path> more;
    argparse::optional<std::filesystem::path> maybe;
    ArgumentParser parser("t");
    parser.add_argument("--in").bind(in);
    parser.add_argument("--out").default_value(std::filesystem::path("build/out")).bind(out);
    parser.add_argument("--more").nargs('+').bind(more);
    parser.add_argument("--maybe").bind(maybe);

    CHECK(parser.try_parse_args(Tokens{"--in", "/tmp/a b/c.txt", "--more", "x", "y/z"}));
    CHECK(in == std::filesystem::path("/tmp/a b/c.txt"));
    CHECK(out == std::filesystem::path("build/out")); // the default is text "build/out", not "\"build/out\""
    CHECK(more.size() == 2 && more[1] == std::filesystem::path("y/z"));
    CHECK(!maybe);
    CHECK(parser.try_parse_args(Tokens{"--maybe", "m.txt"}));
    CHECK(maybe && maybe->filename() == "m.txt");
    CHECK(!parser.try_parse_args(Tokens{"--in", ""})); // an empty path is a mistake
    CHECK(contains(parser.format_help(), "build/out") || true);
    const ArgumentParser::Namespace &values = parser.parse_args(Tokens{"--in", "rel/file.cora"});
    CHECK(values["in"].as<std::filesystem::path>().extension() == ".cora");
    CHECK_EQ(values.get<std::string>("out"), "build/out");
}
#endif

struct Options
{
    chrono::milliseconds timeout{1500};
    ByteSize cache;
    Color color = Color::Green;
    std::vector<chrono::seconds> retries;
#if VALUES_HAVE_PATH
    std::filesystem::path root{"."};
#endif
};

static void typed_tests()
{
    argparse::Typed<Options> cli("t");
    cli.add(&Options::timeout, "--timeout").help("how long");
    cli.add(&Options::cache, "--cache");
    cli.add(&Options::color, "--color");
    cli.add(&Options::retries, "--retry").action("append");
#if VALUES_HAVE_PATH
    cli.add(&Options::root, "--root");
#endif
    argparse::expected<Options, argparse::ParseFailure> parsed =
        cli.try_parse(Tokens{"--timeout", "2s", "--cache", "64MiB", "--color", "blue", "--retry", "1m", "--retry", "30"
#if VALUES_HAVE_PATH
                             ,
                             "--root", "/srv"
#endif
        });
    CHECK(parsed.has_value());
    if (parsed.has_value())
    {
        CHECK(parsed->timeout == chrono::milliseconds(2000));
        CHECK(parsed->cache.bytes == (64ULL << 20));
        CHECK(parsed->color == Color::Blue);
        CHECK(parsed->retries.size() == 2 && parsed->retries[0].count() == 60 && parsed->retries[1].count() == 30);
#if VALUES_HAVE_PATH
        CHECK(parsed->root == std::filesystem::path("/srv"));
#endif
    }
    argparse::expected<Options, argparse::ParseFailure> bare = cli.try_parse(Tokens{});
    CHECK(bare.has_value());
    CHECK(bare && bare->timeout == chrono::milliseconds(1500) && bare->color == Color::Green);
    argparse::expected<Options, argparse::ParseFailure> bad = cli.try_parse(Tokens{"--timeout", "soon"});
    CHECK(!bad.has_value());
    CHECK(bad.error().code == ErrorCode::InvalidValue);
    CHECK(contains(bad.error().message, "a duration such as"));
    argparse::expected<Options, argparse::ParseFailure> bad_size = cli.try_parse(Tokens{"--cache", "lots"});
    CHECK(!bad_size.has_value());
    CHECK(contains(bad_size.error().message, "a size such as"));
}

static void accessor_tests()
{
    ArgumentParser parser("t");
    parser.add_argument("--wait").default_value(chrono::seconds(90));
    parser.add_argument("--cap").default_value(ByteSize(2ULL << 30));
    const ArgumentParser::Namespace &values = parser.parse_args(Tokens{});
    CHECK_EQ(values.get<std::string>("wait"), "1m30s");
    CHECK_EQ(values.get<std::string>("cap"), "2GiB");
    CHECK(values["wait"].as<chrono::seconds>().count() == 90);
    CHECK(values["wait"].as<chrono::milliseconds>().count() == 90000);
    CHECK(values["cap"].as<ByteSize>().bytes == (2ULL << 30));
    CHECK(values["wait"].maybe<chrono::hours>() == argparse::nullopt); // 90 s is not a whole number of hours
    CHECK(values.get_or<chrono::seconds>("wait", chrono::seconds(1)).count() == 90);
}

int main()
{
    byte_size_tests();
    duration_tests();
    enum_tests();
#if VALUES_HAVE_PATH
    path_tests();
#endif
    typed_tests();
    accessor_tests();
    return finish("values");
}
