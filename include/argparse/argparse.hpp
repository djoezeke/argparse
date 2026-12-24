/**
 * @file argparse.h
 * @brief Modern Argument Parser for C++11 and later (single header).
 * @author Sackey Ezekiel Etrue (djoezeke)
 * @version 0.2.0
 * @see https://www.github.com/djoezeke/argparse
 * @copyright Copyright (c) 2025 Sackey Ezekiel Etrue
 *
 * Distributed under the MIT License. See the end of this file.
 *
 * Design goals:
 *  - Real header-only support: by default every definition is inline, so the
 *    header may be included from any number of translation units.
 *  - Stable public references: arguments live in a std::deque and groups and help
 *    sections in std::list, so references returned by the API never dangle.
 *  - One predictable value model: CLI > environment > configuration file > default
 *    > action default (add_source() documents the full order). Implicit values are
 *    applied only when an option occurs without a value.
 *  - No silent failure: invalid registrations and unsupported combinations are
 *    rejected immediately.
 *  - Cheap parsing: tokens are viewed in place and re-parsing recycles storage.
 *
 * Customization (opt-in: a program that does not use a feature does not link it):
 *  - argparse::converter<T>  - parse your own types with get<T>().
 *  - argparse::validators    - range(), one_of(), file(), ... combined with && || !
 *                              and given to Argument::check() or Argument::type<T>().
 *  - add_source(), config_file(), config_option() - values from files, services, ...
 *    (Namespace::source() tells where a value came from).
 *  - help_renderer(), help_model(), error_formatter() - your own help and error text.
 *  - ArgumentParser(program, description, epilog, false) - no built-in help.
 *  - Argument::check(), ArgumentParser::interactive(), HelpFormatter themes.
 *
 * Commands and conventions:
 *  - Nested subcommands; on_run() handlers and run(); ArgumentParser::Context gives a
 *    handler its own and its parents' values; Argument::global() options.
 *  - GNU: allow_abbrev() (unambiguous --prefixes), Argument::negatable() (--[no-]x),
 *    version() (--version), --name=value and -abc clusters.
 *  - POSIX: posix() (options end at the first operand), "--".
 *
 * Modern syntax (each part is optional; C++11 keeps working, newer standards add):
 *  - Argument::bind(variable) - values land in your variables, vectors and optionals.
 *  - args["jobs"].as<int>(), .value_or(4), .list<T>(), .maybe<T>(), .provided().
 *  - parser.parse_args({"-j", "4"}), or a vector, span, array or const argv.
 *  - parser.add({.names = {"-j", "--jobs"}, .help = "..."}) with an ArgSpec (C++20 names
 *    the fields), and Typed<Options> to declare options by pointer to member.
 *  - parser.try_parse(argc, argv) returns argparse::expected<Namespace, ParseFailure>
 *    (std::expected on C++23). [[nodiscard]] on queries (ARGPARSE_NO_NODISCARD turns it off).
 *  - C++20 concepts argparse::Convertible, Bindable and TokenRange; before C++20 a
 *    static_assert explains a type that cannot be read.
 *
 * Performance and memory:
 *  - Zero-copy: argv tokens are viewed in place; a value is copied once, when stored.
 *  - One pass over argv; options found through a sorted hash index; re-parsing
 *    recycles its storage.
 *  - argparse::cx (C++17, ARGPARSE_HAS_SCHEMA): options described by a constexpr
 *    schema that the compiler checks; parsing is one pass of generated code with no
 *    heap, no exceptions and no virtual calls; results live in an arena on the
 *    caller's stack. See "Compile-time schema" below.
 *
 * Optional faster builds for projects that include this in many files:
 *  - define ARGPARSE_DECLARATIONS_ONLY for the whole project, and
 *  - define ARGPARSE_IMPLEMENTATION in exactly one .cpp before including.
 */

#ifndef DJOEZEKE_ARGPARSE_ARGPARSE_H
#define DJOEZEKE_ARGPARSE_ARGPARSE_H

// clang-format off

#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
    #define _CRT_SECURE_NO_WARNINGS
#endif

#ifdef ARGPARSE_NO_EXCEPTIONS
    #error "ARGPARSE_NO_EXCEPTIONS is not supported in argparse 0.2.0. Use ArgumentParser::try_parse_args() for a non-throwing parsing API instead."
#endif

/** @brief Major version number. */
#ifndef ARGPARSE_VERSION_MAJOR
    #define ARGPARSE_VERSION_MAJOR 0
#endif
/** @brief Minor version number. */
#ifndef ARGPARSE_VERSION_MINOR
    #define ARGPARSE_VERSION_MINOR 2
#endif
/** @brief Patch version number. */
#ifndef ARGPARSE_VERSION_PATCH
    #define ARGPARSE_VERSION_PATCH 0
#endif
/** @brief Library version string in the form "X.Y.Z". */
#ifndef ARGPARSE_VERSION
    #define ARGPARSE_VERSION "0.2.0"
#endif

// clang-format on

#if defined(_MSVC_LANG)
    #define ARGPARSE_CPLUSPLUS _MSVC_LANG
#else
    #define ARGPARSE_CPLUSPLUS __cplusplus
#endif
#if ARGPARSE_CPLUSPLUS < 201103L
    #error "argparse requires C++11 or later."
#endif
#if ARGPARSE_CPLUSPLUS >= 201703L
    #define ARGPARSE_HAS_CPP17 1
#else
    #define ARGPARSE_HAS_CPP17 0
#endif

/** @brief argparse::converter<T> is available. */
#define ARGPARSE_HAS_CONVERTER 1

/** @brief argparse::cx, the compile-time schema parser, is available (C++17 and later). */
#define ARGPARSE_HAS_SCHEMA ARGPARSE_HAS_CPP17

/** @brief argparse::Argument::bind(), Namespace::operator[], Typed<>, ArgSpec, try_parse() exist. */
#define ARGPARSE_HAS_MODERN_API 1

/**
 * @brief Marks queries whose result is their purpose ([[nodiscard]]). Define
 * ARGPARSE_NO_NODISCARD before including to turn the warnings off.
 */
#if defined(ARGPARSE_NO_NODISCARD)
    #define ARGPARSE_NODISCARD
#elif ARGPARSE_HAS_CPP17
    #define ARGPARSE_NODISCARD [[nodiscard]]
#elif defined(__clang__)
    // Before C++17 only Clang lets `(void)call();` silence the warning; GCC's attribute does not.
    #define ARGPARSE_NODISCARD __attribute__((warn_unused_result))
#else
    #define ARGPARSE_NODISCARD
#endif

/** @brief C++20 concepts argparse::Convertible, Bindable and TokenRange exist. */
#if ARGPARSE_CPLUSPLUS >= 202002L && defined(__cpp_concepts) && __cpp_concepts >= 201907L
    #define ARGPARSE_HAS_CONCEPTS 1
    #define ARGPARSE_REQUIRES(...) requires(__VA_ARGS__)
#else
    #define ARGPARSE_HAS_CONCEPTS 0
    #define ARGPARSE_REQUIRES(...)
#endif

/** @brief Linkage of the non-template definitions. */
#if defined(ARGPARSE_IMPLEMENTATION)
    #define ARGPARSE_INLINE
#else
    #define ARGPARSE_INLINE inline
#endif

/** @brief Keeps error-reporting code out of the parse loop. */
#if defined(__GNUC__) || defined(__clang__)
    #define ARGPARSE_COLD __attribute__((noinline, cold))
#elif defined(_MSC_VER)
    #define ARGPARSE_COLD __declspec(noinline)
#else
    #define ARGPARSE_COLD
#endif

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <list>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#if ARGPARSE_HAS_CPP17
#include <array>
#include <cerrno>
#include <charconv>
#include <clocale>
#include <cstring>
#include <iterator>
#include <optional>
#include <string_view>
#include <tuple>
#else
#include <cstring>
#include <iterator>
#include <new>
#include <ostream>
#endif

// <ranges> makes ValueRange a std::ranges::view. It costs 0.3 s per file in C++20 (and nothing measurable
// in C++23, where the headers already in use bring most of it), so C++20 asks for it with
// ARGPARSE_WITH_RANGES and C++23 and later switch it on. ARGPARSE_NO_RANGES turns it off everywhere.
#if ARGPARSE_CPLUSPLUS >= 202002L && !defined(ARGPARSE_NO_RANGES) && defined(__has_include) && \
    (ARGPARSE_CPLUSPLUS > 202002L || defined(ARGPARSE_WITH_RANGES))
#if __has_include(<ranges>)
#include <ranges>
#if defined(__cpp_lib_ranges) && __cpp_lib_ranges >= 201911L
#define ARGPARSE_HAS_RANGES 1
#endif
#endif
#endif
#ifndef ARGPARSE_HAS_RANGES
#define ARGPARSE_HAS_RANGES 0
#endif

// <format> and <print>: std::formatter for argparse's types, error_format() and helpf(). Like <ranges>
// they cost 0.5 s per file in C++20 and nothing measurable in C++23, so C++20 asks for them with
// ARGPARSE_WITH_FORMAT and C++23 and later switch them on. ARGPARSE_NO_FORMAT turns both off.
#if ARGPARSE_CPLUSPLUS >= 202002L && !defined(ARGPARSE_NO_FORMAT) && defined(__has_include) && \
    (ARGPARSE_CPLUSPLUS > 202002L || defined(ARGPARSE_WITH_FORMAT))
#if __has_include(<format>)
#include <format>
#if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L
#define ARGPARSE_HAS_FORMAT 1
#endif
#endif
#if defined(ARGPARSE_HAS_FORMAT) && ARGPARSE_CPLUSPLUS > 202002L && __has_include(<print>)
#include <print>
#if defined(__cpp_lib_print) && __cpp_lib_print >= 202207L
#define ARGPARSE_HAS_PRINT 1
#endif
#endif
#endif
#ifndef ARGPARSE_HAS_FORMAT
#define ARGPARSE_HAS_FORMAT 0
#endif
#ifndef ARGPARSE_HAS_PRINT
#define ARGPARSE_HAS_PRINT 0
#endif

// std::expected from C++23; define ARGPARSE_NO_STD_EXPECTED to use the built-in stand-in.
#if ARGPARSE_CPLUSPLUS > 202002L && !defined(ARGPARSE_NO_STD_EXPECTED) && defined(__has_include)
#if __has_include(<expected>)
#include <expected>
#endif
#endif
#if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202211L && !defined(ARGPARSE_NO_STD_EXPECTED)
#define ARGPARSE_HAS_STD_EXPECTED 1
#else
#define ARGPARSE_HAS_STD_EXPECTED 0
#endif

// Deducing this (C++23) lets one function stand for the &, const & and && overloads of the
// stand-in expected's monadic operations. It is opt-in: in a measured build of 800 chained calls the
// generated code was identical and compilation was slower (GCC 14: 2.5 s against 2.2 s), because
// each call also instantiates forward_like and invoke_result. Define ARGPARSE_USE_DEDUCING_THIS
// to use it anyway (it needs __cpp_explicit_this_parameter, GCC 14 or later).
#if defined(ARGPARSE_USE_DEDUCING_THIS) && defined(__cpp_explicit_this_parameter) &&              \
    __cpp_explicit_this_parameter >= 202110L && defined(__cpp_lib_forward_like) &&                \
    __cpp_lib_forward_like >= 202207L
#define ARGPARSE_HAS_DEDUCING_THIS 1
#else
#define ARGPARSE_HAS_DEDUCING_THIS 0
#endif

// std::move_only_function from C++23: callbacks may then capture move-only state.
// Define ARGPARSE_NO_MOVE_ONLY_FUNCTION to store std::function everywhere instead.
#if defined(__cpp_lib_move_only_function) && __cpp_lib_move_only_function >= 202110L && \
    !defined(ARGPARSE_NO_MOVE_ONLY_FUNCTION)
#define ARGPARSE_HAS_MOVE_ONLY_FUNCTION 1
#else
#define ARGPARSE_HAS_MOVE_ONLY_FUNCTION 0
#endif

// C++26 static reflection: argparse::reflect_cli<Options>() reads option names, types, defaults and
// help text from the struct itself. <meta> costs about 0.4 s per file, more than <ranges> or <format>,
// so this is always opt-in: define ARGPARSE_WITH_REFLECTION (it needs a compiler that implements P2996,
// such as GCC 16 with -std=c++26 -freflection). ARGPARSE_NO_REFLECTION turns it off again.
#if defined(ARGPARSE_WITH_REFLECTION) && !defined(ARGPARSE_NO_REFLECTION) && defined(__cpp_impl_reflection) && \
    __cpp_impl_reflection >= 202506L && defined(__cpp_expansion_statements) && defined(__has_include)
#if __has_include(<meta>)
#include <meta>
#if defined(__cpp_lib_reflection) && __cpp_lib_reflection >= 202506L
#define ARGPARSE_HAS_REFLECTION 1
#endif
#endif
#endif
#ifndef ARGPARSE_HAS_REFLECTION
#define ARGPARSE_HAS_REFLECTION 0
#endif

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#if ARGPARSE_HAS_CPP17
#include <filesystem>
#endif
#else
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace argparse
{

    /**
     * @brief What this build of the library supports.
     *
     * The same facts as the ARGPARSE_HAS_* macros, as constants. Macros do not cross
     * `import argparse;`, these do. Each one is a compile-time constant:
     * `if constexpr (argparse::features::format) { ... }`.
     */
    struct features
    {
        /** @brief The language standard this build was compiled with, as __cplusplus (e.g. 202302L). */
        static constexpr long standard = static_cast<long>(ARGPARSE_CPLUSPLUS);
        /** @brief argparse::expected is std::expected (otherwise a drop-in stand-in with the same API). */
        static constexpr bool std_expected = ARGPARSE_HAS_STD_EXPECTED != 0;
        /** @brief Callbacks are stored in std::move_only_function, so move-only lambdas work. */
        static constexpr bool move_only_callbacks = ARGPARSE_HAS_MOVE_ONLY_FUNCTION != 0;
        /** @brief Monadic expected members use deducing this (opt in with ARGPARSE_USE_DEDUCING_THIS). */
        static constexpr bool deducing_this = ARGPARSE_HAS_DEDUCING_THIS != 0;
        /** @brief ValueRange is a std::ranges view. */
        static constexpr bool ranges = ARGPARSE_HAS_RANGES != 0;
        /** @brief std::format integration: std::formatter specializations, helpf(), error_format(). */
        static constexpr bool format = ARGPARSE_HAS_FORMAT != 0;
        /** @brief Output goes through std::print (so Unicode reaches a Windows console). */
        static constexpr bool print = ARGPARSE_HAS_PRINT != 0;
        /** @brief reflect_cli() and the argparse::attr annotations exist (opt in with ARGPARSE_WITH_REFLECTION). */
        static constexpr bool reflection = ARGPARSE_HAS_REFLECTION != 0;
        /** @brief The compile-time schema (argparse::cx) is available (C++17 and later). */
        static constexpr bool schema = ARGPARSE_HAS_SCHEMA != 0;
        /** @brief The library version, "X.Y.Z". */
        static constexpr const char *version() noexcept { return ARGPARSE_VERSION; }
    };

    //-----------------------------------------------------------------------------
    // [SECTION] Standard library compatibility
    //-----------------------------------------------------------------------------
    // From C++17 these names are the std types, so signatures are unchanged.
    // Before C++17 they are minimal stand-ins with the same spelling.

#if ARGPARSE_HAS_CPP17

    using std::nullopt;
    using std::nullopt_t;
    using std::optional;
    using std::string_view;

#else

    /** @brief The subset of std::string_view this library needs. */
    class string_view
    {
    public:
        static const std::size_t npos = static_cast<std::size_t>(-1);

        constexpr string_view() noexcept : m_Data(""), m_Size(0) {}
        constexpr string_view(const char *data, std::size_t size) noexcept
            : m_Data(data), m_Size(size) {}
        string_view(const char *data) noexcept : m_Data(data), m_Size(std::strlen(data)) {}
        string_view(const std::string &text) noexcept : m_Data(text.data()), m_Size(text.size()) {}

        const char *data() const noexcept { return m_Data; }
        const char *begin() const noexcept { return m_Data; }
        const char *end() const noexcept { return m_Data + m_Size; }
        std::size_t size() const noexcept { return m_Size; }
        bool empty() const noexcept { return m_Size == 0; }
        char front() const noexcept { return m_Data[0]; }
        char back() const noexcept { return m_Data[m_Size - 1]; }
        char operator[](std::size_t index) const noexcept { return m_Data[index]; }

        void remove_prefix(std::size_t count) noexcept
        {
            m_Data += count;
            m_Size -= count;
        }
        string_view substr(std::size_t position, std::size_t count = npos) const
        {
            if (position > m_Size)
            {
                throw std::out_of_range("string_view::substr");
            }
            const std::size_t rest = m_Size - position;
            return string_view(m_Data + position, count < rest ? count : rest);
        }
        std::size_t find(char wanted, std::size_t from = 0) const noexcept
        {
            for (std::size_t i = from; i < m_Size; ++i)
            {
                if (m_Data[i] == wanted)
                {
                    return i;
                }
            }
            return npos;
        }
        int compare(string_view other) const noexcept
        {
            const std::size_t common = m_Size < other.m_Size ? m_Size : other.m_Size;
            const int order = std::char_traits<char>::compare(m_Data, other.m_Data, common);
            if (order != 0 || m_Size == other.m_Size)
            {
                return order;
            }
            return m_Size < other.m_Size ? -1 : 1;
        }
        explicit operator std::string() const { return std::string(m_Data, m_Size); }

        friend bool operator==(string_view lhs, string_view rhs) noexcept
        {
            return lhs.m_Size == rhs.m_Size && lhs.compare(rhs) == 0;
        }
        friend bool operator!=(string_view lhs, string_view rhs) noexcept { return !(lhs == rhs); }
        friend bool operator<(string_view lhs, string_view rhs) noexcept { return lhs.compare(rhs) < 0; }
        friend std::ostream &operator<<(std::ostream &stream, string_view text)
        {
            return stream.write(text.m_Data, static_cast<std::streamsize>(text.m_Size));
        }

    private:
        const char *m_Data;
        std::size_t m_Size;
    };

    struct nullopt_t
    {
        explicit constexpr nullopt_t(int) {}
    };
    constexpr nullopt_t nullopt{0};

    /** @brief The subset of std::optional this library needs. */
    template <typename T>
    class optional
    {
    public:
        using value_type = T;

        optional() noexcept : m_Empty(), m_Engaged(false) {}
        optional(nullopt_t) noexcept : m_Empty(), m_Engaged(false) {}
        optional(const T &value) : optional() { emplace(value); }
        optional(T &&value) : optional() { emplace(std::move(value)); }
        template <typename U,
                  typename = typename std::enable_if<
                      std::is_constructible<T, U &&>::value &&
                      !std::is_same<typename std::decay<U>::type, T>::value &&
                      !std::is_same<typename std::decay<U>::type, optional>::value &&
                      !std::is_same<typename std::decay<U>::type, nullopt_t>::value>::type>
        optional(U &&value) : optional()
        {
            emplace(std::forward<U>(value));
        }
        optional(const optional &other) : optional()
        {
            if (other.m_Engaged)
            {
                emplace(other.m_Value);
            }
        }
        optional(optional &&other) noexcept(std::is_nothrow_move_constructible<T>::value) : optional()
        {
            if (other.m_Engaged)
            {
                emplace(std::move(other.m_Value));
            }
        }
        ~optional() { reset(); }

        optional &operator=(const optional &other)
        {
            if (this != &other)
            {
                reset();
                if (other.m_Engaged)
                {
                    emplace(other.m_Value);
                }
            }
            return *this;
        }
        optional &operator=(optional &&other) noexcept(std::is_nothrow_move_constructible<T>::value)
        {
            if (this != &other)
            {
                reset();
                if (other.m_Engaged)
                {
                    emplace(std::move(other.m_Value));
                }
            }
            return *this;
        }

        template <typename... Args>
        T &emplace(Args &&...args)
        {
            reset();
            ::new (static_cast<void *>(std::addressof(m_Value))) T(std::forward<Args>(args)...);
            m_Engaged = true;
            return m_Value;
        }
        void reset() noexcept
        {
            if (m_Engaged)
            {
                m_Value.~T();
                m_Engaged = false;
            }
        }

        bool has_value() const noexcept { return m_Engaged; }
        explicit operator bool() const noexcept { return m_Engaged; }
        T &operator*() noexcept { return m_Value; }
        const T &operator*() const noexcept { return m_Value; }
        T *operator->() noexcept { return std::addressof(m_Value); }
        const T *operator->() const noexcept { return std::addressof(m_Value); }
        const T &value() const
        {
            if (!m_Engaged)
            {
                throw std::runtime_error("bad optional access");
            }
            return m_Value;
        }
        template <typename U>
        T value_or(U &&fallback) const
        {
            return m_Engaged ? m_Value : static_cast<T>(std::forward<U>(fallback));
        }
        friend bool operator==(const optional &lhs, nullopt_t) noexcept { return !lhs.m_Engaged; }
        friend bool operator!=(const optional &lhs, nullopt_t) noexcept { return lhs.m_Engaged; }

    private:
        union
        {
            char m_Empty;
            T m_Value;
        };
        bool m_Engaged;
    };

#endif // ARGPARSE_HAS_CPP17

    //-----------------------------------------------------------------------------
    // [SECTION] Callbacks
    //-----------------------------------------------------------------------------

#if ARGPARSE_HAS_MOVE_ONLY_FUNCTION

    /**
     * @brief The type the parser stores handlers in. With C++23 it holds any callable,
     * including one that owns a std::unique_ptr; before C++23 it is std::function.
     * Calling it works like std::function: through a const object, on a mutable target.
     */
    template <typename Signature>
    class callback;

    template <typename R, typename... Args>
    class callback<R(Args...)>
    {
        template <typename F>
        struct accepts
            : std::integral_constant<
                  bool, !std::is_same<typename std::decay<F>::type, callback>::value &&
                            !std::is_same<typename std::decay<F>::type, std::function<R(Args...)>>::value &&
                            std::is_invocable_r<R, typename std::decay<F>::type &, Args...>::value>
        {
        };

    public:
        callback() noexcept = default;
        callback(std::nullptr_t) noexcept {}
        template <typename F, typename = typename std::enable_if<accepts<F>::value>::type>
        callback(F &&target) : m_Function(std::forward<F>(target)) {}
        /** @brief An empty std::function gives an empty callback, as it would for a function pointer. */
        callback(std::function<R(Args...)> target)
        {
            if (target)
            {
                m_Function = std::move(target);
            }
        }
        callback(callback &&) noexcept = default;
        callback &operator=(callback &&) noexcept = default;
        callback &operator=(std::nullptr_t) noexcept
        {
            m_Function = nullptr;
            return *this;
        }

        explicit operator bool() const noexcept { return static_cast<bool>(m_Function); }
        R operator()(Args... args) const { return m_Function(std::forward<Args>(args)...); }

    private:
        mutable std::move_only_function<R(Args...)> m_Function;
    };

#else

    template <typename Signature>
    using callback = std::function<Signature>;

#endif // ARGPARSE_HAS_MOVE_ONLY_FUNCTION

    namespace detail
    {
        /** @brief The callback type that stores what a `std::function<Signature>` alias describes. */
        template <typename Function>
        struct callback_for_impl;
        template <typename Signature>
        struct callback_for_impl<std::function<Signature>>
        {
            using type = callback<Signature>;
        };
        template <typename Function>
        using callback_for = typename callback_for_impl<Function>::type;
    } // namespace detail

    //-----------------------------------------------------------------------------
    // [SECTION] Custom value types
    //-----------------------------------------------------------------------------

    /**
     * @brief Specialize to teach get<T>(), getlist<T>(), get_if<T>() and
     * get_or<T>() a new type. A specialization also overrides a built-in rule.
     *
     * @code
     * namespace argparse {
     * template <> struct converter<Point> {
     *     static optional<Point> parse(const std::string &text); // empty = invalid
     *     static const char *name() { return "a point"; }        // optional
     * };
     * }
     * @endcode
     */
    template <typename T, typename Enable = void>
    struct converter
    {
    };

    /**
     * @brief Gives an enum names, so `--color red` works and the choices show in help.
     * Specialize it for your enum (or use ARGPARSE_ENUM_NAMES). An enum with names accepts
     * only its names; names are matched exactly. An enum without them reads an integer.
     *
     * @code
     * enum class Color { Red, Green };
     * ARGPARSE_ENUM_NAMES(Color, {"red", Color::Red}, {"green", Color::Green})
     * @endcode
     */
    template <typename E, typename Enable = void>
    struct enum_names
    {
    };

#ifndef ARGPARSE_ENUM_NAMES  // also defined by <argparse/macros.hpp>; keep the two identical
#define ARGPARSE_DETAIL_CAT2(first, second) first##second
#define ARGPARSE_DETAIL_CAT(first, second) ARGPARSE_DETAIL_CAT2(first, second)
/**
 * @brief Names for an enum. Write it at global scope: ARGPARSE_ENUM_NAMES(Type, {"name", Type::Value}, ...).
 * The values are listed in a function outside namespace argparse, so `Color` means your Color and
 * not argparse::Color, which is what an unqualified name would find inside the namespace.
 */
#define ARGPARSE_ENUM_NAMES(Type, ...)                                                           \
    inline std::vector<std::pair<std::string, Type>> ARGPARSE_DETAIL_CAT(argparse_enum_values_, __LINE__)() \
    {                                                                                            \
        return {__VA_ARGS__};                                                                    \
    }                                                                                            \
    template <>                                                                                  \
    struct argparse::enum_names< ::Type>                                                         \
    {                                                                                            \
        static std::vector<std::pair<std::string, ::Type>> values()                              \
        {                                                                                        \
            return ::ARGPARSE_DETAIL_CAT(argparse_enum_values_, __LINE__)();                     \
        }                                                                                        \
    };
#endif

    /**
     * @brief A size in bytes. Reads "4096", "64k", "1.5MiB", "4GiB" or "10MB": K, M, G, T and P
     * by themselves and the KiB family are powers of 1024; KB, MB, ... are powers of 1000.
     * Units are not case sensitive and bits are not supported. Converts to std::uint64_t.
     */
    struct ByteSize
    {
        std::uint64_t bytes = 0;

        constexpr ByteSize() noexcept {}
        constexpr ByteSize(std::uint64_t count) noexcept : bytes(count) {}
        constexpr operator std::uint64_t() const noexcept { return bytes; }
        constexpr std::uint64_t value() const noexcept { return bytes; }

        /** @brief "512 B", "4 GiB", "1.5 MiB": the largest power of 1024 that fits, one decimal if needed. */
        std::string human() const
        {
            static const char *const units[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
            std::size_t unit = 0;
            std::uint64_t scale = 1;
            while (unit < 5 && bytes / scale >= 1024)
            {
                scale *= 1024;
                ++unit;
            }
            std::string text = std::to_string(bytes / scale);
            const std::uint64_t rest = bytes % scale;
            if (rest != 0)
            {
                text += '.';
                text += static_cast<char>('0' + static_cast<int>((rest * 10) / scale));
            }
            return text + ' ' + units[unit];
        }

        /** @brief Text that reads back to exactly this size: "4GiB", "1536KiB", "1000B". */
        std::string exact() const
        {
            static const char *const units[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
            std::size_t unit = 0;
            std::uint64_t count = bytes;
            while (unit < 5 && count != 0 && count % 1024 == 0)
            {
                count /= 1024;
                ++unit;
            }
            return std::to_string(count) + units[unit];
        }
    };

    inline std::ostream &operator<<(std::ostream &stream, const ByteSize &size)
    {
        return stream << size.human();
    }

    //-----------------------------------------------------------------------------
    // [SECTION] Error model
    //-----------------------------------------------------------------------------

    /**
     * @enum ErrorCode
     * @brief Stable classification for parse and registration failures.
     */
    enum class ErrorCode
    {
        None = 0,
        Usage,
        Parse,
        UnknownOption,
        UnknownPositional,
        UnknownSubcommand,
        MissingValue,
        MissingRequired,
        InvalidChoice,
        InvalidValue,
        MutuallyExclusive,
        DependencyMissing,
        InvalidRegistration,
        HelpRequested,
        Conversion,
        Io,
        VersionRequested
    };

    /**
     * @class ArgumentError
     * @brief Base exception for argument parsing failures.
     */
    class ArgumentError : public std::runtime_error
    {
    public:
        explicit ArgumentError(const std::string &message,
                               ErrorCode code = ErrorCode::Usage)
            : std::runtime_error(message), m_Code(code) {}

        /** @brief Returns the stable error classification. */
        ErrorCode code() const noexcept { return m_Code; }

    private:
        ErrorCode m_Code;
    };

    /** @brief Exception thrown when parsing fails. */
    class ParseError : public ArgumentError
    {
    public:
        explicit ParseError(const std::string &message,
                            ErrorCode code = ErrorCode::Parse)
            : ArgumentError(message, code) {}
    };

    /** @brief Exception thrown when the parser is used incorrectly. */
    class UsageError : public ArgumentError
    {
    public:
        explicit UsageError(const std::string &message)
            : ArgumentError(message, ErrorCode::Usage) {}
    };

    /** @brief Exception thrown when a required argument or value is missing. */
    class RequiredError : public ArgumentError
    {
    public:
        explicit RequiredError(const std::string &message,
                               ErrorCode code = ErrorCode::MissingRequired)
            : ArgumentError(message, code) {}
    };

    /** @brief Exception thrown when a dependency is missing. */
    class RequiredIfError : public ArgumentError
    {
    public:
        explicit RequiredIfError(const std::string &message)
            : ArgumentError(message, ErrorCode::DependencyMissing) {}
    };

    /** @brief Exception thrown when a subcommand token is not registered. */
    class UnknownSubcommandError : public ParseError
    {
    public:
        explicit UnknownSubcommandError(const std::string &token,
                                        const std::string &message)
            : ParseError(message, ErrorCode::UnknownSubcommand), m_Token(token) {}

        /** @brief Returns the unrecognized subcommand token. */
        const std::string &token() const noexcept { return m_Token; }

    private:
        std::string m_Token;
    };

    /**
     * @class HelpError
     * @brief Signal exception raised by the built-in help actions.
     */
    class HelpError : public ArgumentError
    {
    public:
        explicit HelpError(bool show_hidden = false)
            : ArgumentError("help requested", ErrorCode::HelpRequested),
              m_ShowHidden(show_hidden) {}

        /** @brief True when --help-all (hidden arguments included) was used. */
        bool show_hidden() const noexcept { return m_ShowHidden; }

    private:
        bool m_ShowHidden;
    };

    /** @brief Signal raised by --version; what() is the version text. */
    class VersionError : public ArgumentError
    {
    public:
        explicit VersionError(const std::string &text)
            : ArgumentError(text, ErrorCode::VersionRequested) {}
    };

    /** @brief Returns a stable, human-readable name for an error code. */
    inline const char *error_code_name(ErrorCode code) noexcept
    {
        switch (code)
        {
        case ErrorCode::None:
            return "none";
        case ErrorCode::Usage:
            return "usage";
        case ErrorCode::Parse:
            return "parse";
        case ErrorCode::UnknownOption:
            return "unknown-option";
        case ErrorCode::UnknownPositional:
            return "unknown-positional";
        case ErrorCode::UnknownSubcommand:
            return "unknown-subcommand";
        case ErrorCode::MissingValue:
            return "missing-value";
        case ErrorCode::MissingRequired:
            return "missing-required";
        case ErrorCode::InvalidChoice:
            return "invalid-choice";
        case ErrorCode::InvalidValue:
            return "invalid-value";
        case ErrorCode::MutuallyExclusive:
            return "mutually-exclusive";
        case ErrorCode::DependencyMissing:
            return "dependency-missing";
        case ErrorCode::InvalidRegistration:
            return "invalid-registration";
        case ErrorCode::HelpRequested:
            return "help-requested";
        case ErrorCode::Conversion:
            return "conversion";
        case ErrorCode::Io:
            return "io";
        case ErrorCode::VersionRequested:
            return "version-requested";
        }
        return "unknown";
    }

    //-----------------------------------------------------------------------------
    // [SECTION] Implementation details
    //-----------------------------------------------------------------------------

    namespace detail
    {


        template <typename T, typename... Args>
        std::unique_ptr<T> make_unique(Args &&...args)
        {
            return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
        }

        /** @brief digits[.digits] or .digits, with an optional exponent. */
        inline bool is_unsigned_decimal(string_view token)
        {
            std::size_t index = 0;
            bool has_digit = false;

            while (index < token.size() &&
                   std::isdigit(static_cast<unsigned char>(token[index])))
            {
                has_digit = true;
                ++index;
            }

            if (index < token.size() && token[index] == '.')
            {
                ++index;
                while (index < token.size() &&
                       std::isdigit(static_cast<unsigned char>(token[index])))
                {
                    has_digit = true;
                    ++index;
                }
            }

            if (!has_digit)
            {
                return false;
            }

            if (index < token.size() && (token[index] == 'e' || token[index] == 'E'))
            {
                ++index;
                if (index < token.size() && (token[index] == '+' || token[index] == '-'))
                {
                    ++index;
                }
                bool has_exponent_digit = false;
                while (index < token.size() &&
                       std::isdigit(static_cast<unsigned char>(token[index])))
                {
                    has_exponent_digit = true;
                    ++index;
                }
                if (!has_exponent_digit)
                {
                    return false;
                }
            }

            return index == token.size();
        }

        inline bool is_negative_number_token(string_view token)
        {
            return token.size() > 1 && token.front() == '-' &&
                   is_unsigned_decimal(token.substr(1));
        }

        /**
         * @brief Whole-string base-10 integer with range check: an optional
         * leading '+', then '-' for signed types only.
         */
        template <typename T>
        bool parse_integral(string_view text, T &out) noexcept
        {
            const char *next = text.data();
            const char *const end = next + text.size();
            if (next != end && *next == '+')
            {
                ++next;
            }
            const bool negative = std::is_signed<T>::value && next != end && *next == '-';
            if (negative)
            {
                ++next;
            }
            if (next == end)
            {
                return false;
            }
            const unsigned long long limit =
                static_cast<unsigned long long>((std::numeric_limits<T>::max)()) + (negative ? 1u : 0u);
            unsigned long long value = 0;
            for (; next != end; ++next)
            {
                const unsigned digit = static_cast<unsigned>(static_cast<unsigned char>(*next)) - '0';
                if (digit > 9 || digit > limit || value > (limit - digit) / 10)
                {
                    return false;
                }
                value = value * 10 + digit;
            }
            out = negative && value != 0
                      ? static_cast<T>(-static_cast<long long>(value - 1) - 1)
                      : static_cast<T>(value);
            return true;
        }

        /** @brief Case-insensitive match against a lowercase literal. */
        inline bool equals_lower(const std::string &text, const char *lower) noexcept
        {
            std::size_t i = 0;
            for (; i < text.size(); ++i)
            {
                if (lower[i] == '\0' ||
                    std::tolower(static_cast<unsigned char>(text[i])) != lower[i])
                {
                    return false;
                }
            }
            return lower[i] == '\0';
        }

        template <typename T>
        bool parse_floating(string_view text, T &out)
        {
            if (text.empty())
            {
                return false;
            }

            if (text.front() == '+')
            {
                text.remove_prefix(1);
                if (text.empty())
                {
                    return false;
                }
            }

#if ARGPARSE_HAS_CPP17 && defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
            T value{};
            const auto first = text.data();
            const auto last = text.data() + text.size();
            const auto result = std::from_chars(first, last, value);
            if (result.ec != std::errc() || result.ptr != last)
            {
                return false;
            }
            out = value;
            return true;
#else
            // No floating std::from_chars here: accept exactly what it would.
            const bool negative = text.front() == '-';
            const string_view magnitude = text.substr(negative ? 1 : 0);
            if (!is_unsigned_decimal(magnitude))
            {
                const std::string word(magnitude.data(), magnitude.size());
                const bool infinite = equals_lower(word, "inf") || equals_lower(word, "infinity");
                if (!infinite && !equals_lower(word, "nan"))
                {
                    return false;
                }
                const T special = infinite ? std::numeric_limits<T>::infinity()
                                           : std::numeric_limits<T>::quiet_NaN();
                out = negative ? -special : special;
                return true;
            }
            std::istringstream stream{std::string(text)};
            stream.imbue(std::locale::classic());
            T value{};
            stream >> value;
            if (stream.fail() || !stream.eof())
            {
                return false;
            }
            // from_chars reports underflow; a stream may silently return zero.
            if (value == T{})
            {
                for (const char c : magnitude)
                {
                    if (c == 'e' || c == 'E')
                    {
                        break;
                    }
                    if (c >= '1' && c <= '9')
                    {
                        return false;
                    }
                }
            }
            out = value;
            return true;
#endif
        }

        template <typename T>
        bool parse_number(string_view text, T &out, std::true_type /*floating*/)
        {
            return parse_floating(text, out);
        }
        template <typename T>
        bool parse_number(string_view text, T &out, std::false_type /*integral*/)
        {
            return parse_integral(text, out);
        }
        template <typename T>
        bool parse_number(string_view text, T &out)
        {
            return parse_number(text, out, std::is_floating_point<T>{});
        }

        inline std::string to_lower(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(),
                           [](unsigned char c)
                           { return static_cast<char>(std::tolower(c)); });
            return text;
        }

        inline std::string to_upper(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(),
                           [](unsigned char c)
                           { return static_cast<char>(std::toupper(c)); });
            return text;
        }


        //-- Built-in value types: paths, durations, byte sizes and enums with names.
        // Paths and durations are recognised by their members, so this header includes neither
        // <filesystem> nor <chrono> (together they add 0.1 to 0.5 s to every file that includes it).

        template <typename...>
        struct make_void
        {
            using type = void;
        };

        /** @brief std::filesystem::path and look-alikes: a string_type, native(), filename(), extension(). */
        template <typename T, typename = void>
        struct is_path_like : std::false_type
        {
        };
        template <typename T>
        struct is_path_like<T, typename make_void<typename T::string_type, decltype(std::declval<const T &>().native()),
                                                  decltype(std::declval<const T &>().string()),
                                                  decltype(std::declval<const T &>().filename()),
                                                  decltype(std::declval<const T &>().extension())>::type>
            : std::integral_constant<bool, std::is_class<T>::value && std::is_constructible<T, const std::string &>::value>
        {
        };

        /** @brief std::chrono::duration and look-alikes: arithmetic rep, a ratio period, count(). */
        template <typename T, typename = void>
        struct is_duration_like : std::false_type
        {
        };
        template <typename T>
        struct is_duration_like<T, typename make_void<typename T::rep, typename T::period, decltype(T::period::num),
                                                      decltype(T::period::den),
                                                      decltype(std::declval<const T &>().count())>::type>
            : std::integral_constant<bool, std::is_arithmetic<typename T::rep>::value &&
                                               std::is_constructible<T, typename T::rep>::value>
        {
        };

        /** @brief enum_names<E> was specialized for E. */
        template <typename E, typename = void>
        struct has_enum_names : std::false_type
        {
        };
        template <typename E>
        struct has_enum_names<E, typename make_void<decltype(enum_names<E>::values())>::type> : std::true_type
        {
        };

        /** @brief The names of an enum, read once. */
        template <typename E>
        struct EnumTable
        {
            using Table = decltype(enum_names<E>::values());
            static const Table &get()
            {
                static const Table table = enum_names<E>::values();
                return table;
            }
            static std::vector<std::string> names()
            {
                std::vector<std::string> result;
                for (const auto &entry : get())
                {
                    result.push_back(entry.first);
                }
                return result;
            }
            /** @brief "one of red, green, blue". */
            static const char *expected()
            {
                static const std::string text = []() -> std::string {
                    std::string list = "one of ";
                    bool first = true;
                    for (const auto &entry : get())
                    {
                        list += (first ? "" : ", ") + std::string(entry.first);
                        first = false;
                    }
                    return list;
                }();
                return text.c_str();
            }
            static optional<E> parse(const std::string &text)
            {
                for (const auto &entry : get())
                {
                    if (text == entry.first)
                    {
                        return optional<E>(entry.second);
                    }
                }
                return nullopt;
            }
            /** @brief The name of a value, or its number when it has none. */
            static std::string name_of(E value)
            {
                for (const auto &entry : get())
                {
                    if (entry.second == value)
                    {
                        return entry.first;
                    }
                }
                return std::to_string(static_cast<long long>(static_cast<typename std::underlying_type<E>::type>(value)));
            }
        };

        // Durations are read as an exact count of nanoseconds, then scaled to the target type.
        inline unsigned long long duration_unit_ns(const std::string &unit)
        {
            const std::string name = to_lower(unit);
            if (name == "ns")
                return 1ULL;
            if (name == "us")
                return 1000ULL;
            if (name == "ms")
                return 1000000ULL;
            if (name == "s" || name == "sec")
                return 1000000000ULL;
            if (name == "m" || name == "min")
                return 60ULL * 1000000000ULL;
            if (name == "h")
                return 3600ULL * 1000000000ULL;
            if (name == "d")
                return 86400ULL * 1000000000ULL;
            if (name == "w")
                return 604800ULL * 1000000000ULL;
            return 0;
        }

        /** @brief "1h30m", "250ms", "1.5s", "-2d": an optional sign, then number-and-unit pairs. */
        inline bool parse_duration_ns(const std::string &text, unsigned long long &out, bool &negative)
        {
            const unsigned long long limit = (std::numeric_limits<unsigned long long>::max)();
            std::size_t index = 0;
            const std::size_t size = text.size();
            negative = false;
            if (index < size && (text[index] == '+' || text[index] == '-'))
            {
                negative = text[index] == '-';
                ++index;
            }
            if (index >= size)
            {
                return false;
            }
            unsigned long long total = 0;
            while (index < size)
            {
                unsigned long long whole = 0;
                bool digits = false;
                while (index < size && text[index] >= '0' && text[index] <= '9')
                {
                    const unsigned digit = static_cast<unsigned>(text[index] - '0');
                    if (whole > (limit - digit) / 10)
                    {
                        return false;
                    }
                    whole = whole * 10 + digit;
                    digits = true;
                    ++index;
                }
                long double fraction = 0;
                bool has_fraction = false;
                if (index < size && text[index] == '.')
                {
                    ++index;
                    long double place = 0.1L;
                    while (index < size && text[index] >= '0' && text[index] <= '9')
                    {
                        fraction += static_cast<long double>(text[index] - '0') * place;
                        place /= 10;
                        has_fraction = true;
                        ++index;
                    }
                    if (!has_fraction)
                    {
                        return false;
                    }
                }
                if (!digits && !has_fraction)
                {
                    return false;
                }
                const std::size_t unit_begin = index;
                while (index < size && std::isalpha(static_cast<unsigned char>(text[index])))
                {
                    ++index;
                }
                const unsigned long long unit = duration_unit_ns(text.substr(unit_begin, index - unit_begin));
                if (unit == 0 || whole > limit / unit)
                {
                    return false;
                }
                unsigned long long part = whole * unit;
                if (has_fraction)
                {
                    const unsigned long long extra = static_cast<unsigned long long>(fraction * static_cast<long double>(unit) + 0.5L);
                    if (part > limit - extra)
                    {
                        return false;
                    }
                    part += extra;
                }
                if (total > limit - part)
                {
                    return false;
                }
                total += part;
            }
            out = total;
            return true;
        }

        /** @brief 90061000000000 -> "1d1h1m1s". */
        inline std::string format_duration_ns(unsigned long long ns, bool negative)
        {
            if (ns == 0)
            {
                return "0s";
            }
            static const struct
            {
                const char *name;
                unsigned long long ns;
            } units[] = {{"d", 86400000000000ULL}, {"h", 3600000000000ULL}, {"m", 60000000000ULL},
                         {"s", 1000000000ULL},     {"ms", 1000000ULL},      {"us", 1000ULL},
                         {"ns", 1ULL}};
            std::string text = negative ? "-" : "";
            for (std::size_t i = 0; i < sizeof(units) / sizeof(units[0]); ++i)
            {
                if (ns >= units[i].ns)
                {
                    text += std::to_string(ns / units[i].ns) + units[i].name;
                    ns %= units[i].ns;
                }
            }
            return text;
        }

        /** @brief Nanoseconds as a count of T, for a floating-point rep. */
        template <typename T>
        optional<T> duration_from_ns(unsigned long long ns, bool negative, std::true_type /*floating*/)
        {
            using Rep = typename T::rep;
            const long double ticks = static_cast<long double>(ns) * static_cast<long double>(T::period::den) /
                                      (static_cast<long double>(T::period::num) * 1000000000.0L);
            return optional<T>(T(static_cast<Rep>(negative ? -ticks : ticks)));
        }
        /**
         * @brief How a duration's tick relates to a nanosecond, worked out while compiling so that only the
         * arithmetic that applies to this period is ever instantiated (no divide by a constant zero).
         */
        template <typename T>
        struct PeriodScale
        {
            static constexpr unsigned long long limit = (std::numeric_limits<unsigned long long>::max)();
            static constexpr unsigned long long num = static_cast<unsigned long long>(T::period::num);
            static constexpr unsigned long long den = static_cast<unsigned long long>(T::period::den);
            static constexpr bool fits = num <= limit / 1000000000ULL;
            static constexpr unsigned long long ns_per_period = fits ? num * 1000000000ULL : 1ULL;
            /** 0: a tick is a whole number of nanoseconds. 1: finer than a nanosecond. 2: neither. */
            static constexpr int kind = !fits ? 2 : (ns_per_period % den == 0 ? 0 : (den % ns_per_period == 0 ? 1 : 2));
            static constexpr unsigned long long per_tick = kind == 0 ? ns_per_period / den : 1ULL;
            static constexpr unsigned long long per_ns = kind == 1 ? den / ns_per_period : 1ULL;
        };
        template <typename T>
        bool ticks_from_ns(unsigned long long ns, unsigned long long &ticks, std::integral_constant<int, 0>)
        {
            if (ns % PeriodScale<T>::per_tick != 0)
            {
                return false;
            }
            ticks = ns / PeriodScale<T>::per_tick;
            return true;
        }
        template <typename T>
        bool ticks_from_ns(unsigned long long ns, unsigned long long &ticks, std::integral_constant<int, 1>)
        {
            if (ns > PeriodScale<T>::limit / PeriodScale<T>::per_ns)
            {
                return false;
            }
            ticks = ns * PeriodScale<T>::per_ns;
            return true;
        }
        template <typename T>
        bool ticks_from_ns(unsigned long long ns, unsigned long long &ticks, std::integral_constant<int, 2>)
        {
            const long double exact = static_cast<long double>(ns) * static_cast<long double>(T::period::den) /
                                      (static_cast<long double>(T::period::num) * 1000000000.0L);
            ticks = static_cast<unsigned long long>(exact);
            return static_cast<long double>(ticks) == exact;
        }
        /** @brief ... for an integral rep: only an exact number of ticks is accepted. */
        template <typename T>
        optional<T> duration_from_ns(unsigned long long ns, bool negative, std::false_type /*integral*/)
        {
            using Rep = typename T::rep;
            if (negative && !std::is_signed<Rep>::value)
            {
                return nullopt;
            }
            unsigned long long ticks = 0;
            if (!ticks_from_ns<T>(ns, ticks, std::integral_constant<int, PeriodScale<T>::kind>()))
            {
                return nullopt;
            }
            if (ticks > static_cast<unsigned long long>((std::numeric_limits<Rep>::max)()))
            {
                return nullopt;
            }
            const Rep count = static_cast<Rep>(ticks);
            return optional<T>(T(negative ? static_cast<Rep>(-count) : count));
        }

        /** @brief The text of a duration as nanosecond-based units, for default values and help. */
        template <typename T>
        std::string duration_text(const T &value)
        {
            long double ns = static_cast<long double>(value.count()) * static_cast<long double>(T::period::num) *
                             1000000000.0L / static_cast<long double>(T::period::den);
            const bool negative = ns < 0;
            if (negative)
            {
                ns = -ns;
            }
            return format_duration_ns(static_cast<unsigned long long>(ns + 0.5L), negative);
        }

        /** @brief "4096", "64k", "1.5MiB": see ByteSize. */
        inline bool parse_byte_size(const std::string &text, std::uint64_t &out)
        {
            const unsigned long long limit = (std::numeric_limits<std::uint64_t>::max)();
            std::size_t index = 0;
            const std::size_t size = text.size();
            unsigned long long whole = 0;
            bool digits = false;
            while (index < size && text[index] >= '0' && text[index] <= '9')
            {
                const unsigned digit = static_cast<unsigned>(text[index] - '0');
                if (whole > (limit - digit) / 10)
                {
                    return false;
                }
                whole = whole * 10 + digit;
                digits = true;
                ++index;
            }
            long double fraction = 0;
            bool has_fraction = false;
            if (index < size && text[index] == '.')
            {
                ++index;
                long double place = 0.1L;
                while (index < size && text[index] >= '0' && text[index] <= '9')
                {
                    fraction += static_cast<long double>(text[index] - '0') * place;
                    place /= 10;
                    has_fraction = true;
                    ++index;
                }
                if (!has_fraction)
                {
                    return false;
                }
            }
            if (!digits && !has_fraction)
            {
                return false;
            }
            while (index < size && text[index] == ' ')
            {
                ++index;
            }
            const std::string unit = to_lower(text.substr(index));
            unsigned long long scale = 0;
            if (unit.empty() || unit == "b")
            {
                scale = 1;
            }
            else
            {
                static const char letters[] = "kmgtp";
                const std::size_t at = unit.empty() ? std::string::npos : std::string(letters).find(unit[0]);
                if (at == std::string::npos)
                {
                    return false;
                }
                const std::string tail = unit.substr(1);
                unsigned long long base = 0;
                if (tail.empty() || tail == "ib")
                {
                    base = 1024;
                }
                else if (tail == "b")
                {
                    base = 1000;
                }
                else
                {
                    return false;
                }
                scale = 1;
                for (std::size_t i = 0; i <= at; ++i)
                {
                    scale *= base;
                }
            }
            if (scale == 1 && has_fraction)
            {
                return false; // there is no half byte
            }
            if (whole > limit / scale)
            {
                return false;
            }
            unsigned long long bytes = whole * scale;
            if (has_fraction)
            {
                const unsigned long long extra = static_cast<unsigned long long>(fraction * static_cast<long double>(scale) + 0.5L);
                if (bytes > limit - extra)
                {
                    return false;
                }
                bytes += extra;
            }
            out = bytes;
            return true;
        }

        /** @brief How to_string_value() writes a type: 0 by stream, 1 a path, 2 a duration, 3 a named enum, 4 a ByteSize. */
        template <typename T>
        struct value_kind
            : std::integral_constant<int, is_path_like<T>::value                                   ? 1
                                          : is_duration_like<T>::value                             ? 2
                                          : (std::is_enum<T>::value && has_enum_names<T>::value)   ? 3
                                          : std::is_same<T, ByteSize>::value                       ? 4
                                                                                                   : 0>
        {
        };

        template <typename T, int Kind = value_kind<T>::value>
        struct StreamText
        {
            static std::string run(const T &value)
            {
                std::ostringstream stream;
                stream.imbue(std::locale::classic());
                stream << value;
                return stream.str();
            }
        };
        template <typename T>
        struct StreamText<T, 1>
        {
            static std::string run(const T &value) { return value.string(); }
        };
        template <typename T>
        struct StreamText<T, 2>
        {
            static std::string run(const T &value) { return duration_text(value); }
        };
        template <typename T>
        struct StreamText<T, 3>
        {
            static std::string run(const T &value) { return EnumTable<T>::name_of(value); }
        };
        template <typename T>
        struct StreamText<T, 4>
        {
            static std::string run(const T &value) { return value.exact(); }
        };

        /** @brief Integers std::to_string prints exactly like a classic-locale stream. */
        template <typename T>
        struct is_plain_integer
            : std::integral_constant<bool,
                                     std::is_integral<T>::value && (sizeof(T) <= sizeof(long long)) &&
                                         !std::is_same<T, bool>::value && !std::is_same<T, char>::value &&
                                         !std::is_same<T, signed char>::value &&
                                         !std::is_same<T, unsigned char>::value &&
                                         !std::is_same<T, wchar_t>::value && !std::is_same<T, char16_t>::value &&
                                         !std::is_same<T, char32_t>::value>
        {
        };

        template <typename T, bool = is_plain_integer<T>::value>
        struct Stringify
        {
            static std::string run(const T &value) { return StreamText<T>::run(value); }
        };
        template <typename T>
        struct Stringify<T, true>
        {
            static std::string run(T value) { return std::to_string(value); }
        };
        template <>
        struct Stringify<std::string, false>
        {
            static std::string run(const std::string &value) { return value; }
        };
        template <>
        struct Stringify<const char *, false>
        {
            static std::string run(const char *value)
            {
                return value == nullptr ? std::string() : std::string(value);
            }
        };
        template <>
        struct Stringify<char *, false> : Stringify<const char *, false>
        {
        };
        template <>
        struct Stringify<bool, false>
        {
            static std::string run(bool value) { return value ? "true" : "false"; }
        };
        template <>
        struct Stringify<char, false>
        {
            static std::string run(char value) { return std::string(1, value); }
        };

        template <typename T>
        std::string to_string_value(const T &value)
        {
            return Stringify<typename std::decay<T>::type>::run(value);
        }

        inline std::size_t levenshtein_distance(string_view lhs,
                                                string_view rhs)
        {
            const std::size_t m = lhs.size();
            const std::size_t n = rhs.size();
            if (m == 0)
            {
                return n;
            }
            if (n == 0)
            {
                return m;
            }

            std::vector<std::size_t> costs(n + 1);
            for (std::size_t k = 0; k <= n; ++k)
            {
                costs[k] = k;
            }

            std::size_t i = 0;
            for (char c1 : lhs)
            {
                costs[0] = i + 1;
                std::size_t corner = i;
                std::size_t j = 0;
                for (char c2 : rhs)
                {
                    const std::size_t upper = costs[j + 1];
                    if (c1 == c2)
                    {
                        costs[j + 1] = corner;
                    }
                    else
                    {
                        const std::size_t t = corner < upper ? corner : upper;
                        costs[j + 1] = (t < costs[j] ? t : costs[j]) + 1;
                    }
                    corner = upper;
                    ++j;
                }
                ++i;
            }
            return costs[n];
        }


        inline std::size_t visible_length(string_view text)
        {
            std::size_t length = 0;
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] == '\033' && i + 1 < text.size() && text[i + 1] == '[')
                {
                    i += 2;
                    while (i < text.size())
                    {
                        const char c = text[i];
                        if (c >= '@' && c <= '~')
                        {
                            break;
                        }
                        ++i;
                    }
                    continue;
                }
                if (text[i] == '\033' && i + 1 < text.size() && text[i + 1] == ']')
                {
                    i += 2;
                    while (i + 1 < text.size() &&
                           !(text[i] == '\033' && text[i + 1] == '\\'))
                    {
                        ++i;
                    }
                    ++i;
                    continue;
                }
                ++length;
            }
            return length;
        }

        enum class PathKind
        {
            Any,
            File,
            Directory
        };

        /** @brief Follows symlinks; false on any error. */
        inline bool path_is(const std::string &path, PathKind kind)
        {
#if defined(_WIN32) && ARGPARSE_HAS_CPP17
            std::error_code error;
            const bool result =
                kind == PathKind::File        ? std::filesystem::is_regular_file(path, error)
                : kind == PathKind::Directory ? std::filesystem::is_directory(path, error)
                                              : std::filesystem::exists(path, error);
            return result && !error;
#elif defined(_WIN32)
            const DWORD attributes = ::GetFileAttributesA(path.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES)
            {
                return false;
            }
            const bool directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            return kind == PathKind::File        ? !directory
                   : kind == PathKind::Directory ? directory
                                                 : true;
#else
            struct ::stat info;
            if (::stat(path.c_str(), &info) != 0)
            {
                return false;
            }
            return kind == PathKind::File        ? S_ISREG(info.st_mode)
                   : kind == PathKind::Directory ? S_ISDIR(info.st_mode)
                                                 : true;
#endif
        }

        /** @brief FNV-1a, used by the option index. */
        inline std::uint32_t hash_name(string_view text) noexcept
        {
            std::uint32_t hash = 2166136261u;
            for (const char c : text)
            {
                hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
            }
            return hash;
        }

        /** @brief Owning pointer that copies its value, so owners stay copyable. */
        template <typename T>
        class ClonePtr
        {
        public:
            ClonePtr() noexcept = default;
            ClonePtr(const ClonePtr &other)
                : m_Value(other.m_Value ? new T(*other.m_Value) : nullptr) {}
            ClonePtr(ClonePtr &&) noexcept = default;
            ClonePtr &operator=(ClonePtr other) noexcept
            {
                m_Value.swap(other.m_Value);
                return *this;
            }
            void emplace() { m_Value.reset(new T()); }
            explicit operator bool() const noexcept { return m_Value != nullptr; }
            T &operator*() const noexcept { return *m_Value; }

        private:
            std::unique_ptr<T> m_Value;
        };

        //-- Text to value. run() returns an empty optional instead of throwing.

        template <typename T, typename Enable = void>
        struct Converter
        {
            static constexpr bool unsupported = true; ///< No built-in rule for T (see As<T>).
        };

        template <>
        struct Converter<std::string>
        {
            static const char *expected() { return "a string"; }
            static optional<std::string> run(const std::string &text) { return text; }
        };
        template <>
        struct Converter<string_view>
        {
            static const char *expected() { return "a string"; }
            static optional<string_view> run(const std::string &text)
            {
                return string_view(text);
            }
        };
        template <>
        struct Converter<const char *>
        {
            static const char *expected() { return "a string"; }
            static optional<const char *> run(const std::string &text) { return text.c_str(); }
        };
        template <>
        struct Converter<bool>
        {
            static const char *expected() { return "bool"; }
            static optional<bool> run(const std::string &text)
            {
                if (text == "1" || equals_lower(text, "true") || equals_lower(text, "yes") ||
                    equals_lower(text, "on"))
                {
                    return true;
                }
                if (text == "0" || equals_lower(text, "false") || equals_lower(text, "no") ||
                    equals_lower(text, "off"))
                {
                    return false;
                }
                return nullopt;
            }
        };
        template <>
        struct Converter<char>
        {
            static const char *expected() { return "a character (expected exactly one byte)"; }
            static optional<char> run(const std::string &text)
            {
                if (text.size() != 1)
                {
                    return nullopt;
                }
                return text.front();
            }
        };
        template <typename T>
        struct Converter<T, typename std::enable_if<std::is_integral<T>::value &&
                                                    !std::is_same<T, bool>::value &&
                                                    !std::is_same<T, char>::value>::type>
        {
            static const char *expected() { return "an integer"; }
            static optional<T> run(const std::string &text)
            {
                T value{};
                if (!parse_integral<T>(text, value))
                {
                    return nullopt;
                }
                return value;
            }
        };
        template <typename T>
        struct Converter<T, typename std::enable_if<std::is_floating_point<T>::value>::type>
        {
            static const char *expected() { return "a number"; }
            static optional<T> run(const std::string &text)
            {
                T value{};
                if (!parse_floating<T>(text, value))
                {
                    return nullopt;
                }
                return value;
            }
        };
        template <typename T>
        struct Converter<T, typename std::enable_if<std::is_enum<T>::value>::type>
        {
            using Raw = typename std::underlying_type<T>::type;
            static const char *expected() { return expected(has_enum_names<T>()); }
            static optional<T> run(const std::string &text) { return run(text, has_enum_names<T>()); }

        private:
            static const char *expected(std::true_type) { return EnumTable<T>::expected(); }
            static optional<T> run(const std::string &text, std::true_type) { return EnumTable<T>::parse(text); }
            static const char *expected(std::false_type) { return Converter<Raw>::expected(); }
            static optional<T> run(const std::string &text, std::false_type)
            {
                const auto raw = Converter<Raw>::run(text);
                if (!raw)
                {
                    return nullopt;
                }
                return static_cast<T>(*raw);
            }
        };

        template <typename T>
        struct Converter<T, typename std::enable_if<is_path_like<T>::value>::type>
        {
            static const char *expected() { return "a path"; }
            static optional<T> run(const std::string &text)
            {
                if (text.empty())
                {
                    return nullopt;
                }
                return optional<T>(T(text));
            }
        };

        template <typename T>
        struct Converter<T, typename std::enable_if<is_duration_like<T>::value>::type>
        {
            using Rep = typename T::rep;
            static const char *expected() { return "a duration such as 90s, 250ms, 1.5h or 1h30m"; }
            static optional<T> run(const std::string &text)
            {
                Rep bare{};
                if (parse_number<Rep>(text, bare))
                {
                    return optional<T>(T(bare)); // no unit: a count of this type's own unit
                }
                unsigned long long ns = 0;
                bool negative = false;
                if (!parse_duration_ns(text, ns, negative))
                {
                    return nullopt;
                }
                return duration_from_ns<T>(ns, negative, std::is_floating_point<Rep>());
            }
        };

        template <>
        struct Converter<ByteSize>
        {
            static const char *expected() { return "a size such as 4096, 64k, 1.5MiB or 4GiB"; }
            static optional<ByteSize> run(const std::string &text)
            {
                std::uint64_t bytes = 0;
                if (!parse_byte_size(text, bytes))
                {
                    return nullopt;
                }
                return optional<ByteSize>(ByteSize(bytes));
            }
        };

        [[noreturn]] ARGPARSE_COLD inline void fail_conversion(const std::string &name,
                                                               const std::string &text,
                                                               const char *expected)
        {
            throw ArgumentError("argument '" + name + "': cannot convert value '" + text +
                                    "' to " + expected,
                                ErrorCode::Conversion);
        }

        template <typename T, typename = void>
        struct has_converter : std::false_type
        {
        };
        template <typename T>
        struct has_converter<T, typename make_void<decltype(converter<T>::parse(
                                    std::declval<const std::string &>()))>::type> : std::true_type
        {
        };
        template <typename T, typename = void>
        struct has_converter_name : std::false_type
        {
        };
        template <typename T>
        struct has_converter_name<T, typename make_void<decltype(converter<T>::name())>::type>
            : std::true_type
        {
        };
        template <typename T>
        const char *converter_name(std::true_type) { return converter<T>::name(); }
        template <typename T>
        const char *converter_name(std::false_type) { return "the requested type"; }

        template <typename T>
        struct UserConverter
        {
            static_assert(std::is_convertible<decltype(converter<T>::parse(std::declval<const std::string &>())),
                                              optional<T>>::value,
                          "argparse::converter<T>::parse(const std::string &) must return argparse::optional<T>; "
                          "an empty optional means the text is invalid");
            static const char *expected() { return converter_name<T>(has_converter_name<T>{}); }
            static optional<T> run(const std::string &text) { return converter<T>::parse(text); }
        };

        /** @brief True for types that have neither a built-in rule nor a converter<T>. */
        template <typename T, typename = void>
        struct is_unsupported : std::false_type
        {
        };
        template <typename T>
        struct is_unsupported<T, typename make_void<decltype(Converter<T>::unsupported)>::type> : std::true_type
        {
        };
        /** @brief get<T>() can convert to T: a built-in rule or a converter<T> exists. */
        template <typename T>
        struct is_convertible_value
            : std::integral_constant<bool, has_converter<T>::value || !is_unsupported<T>::value>
        {
        };

        /** @brief What Argument::bind(T &) accepts: a convertible T, vector<T> or optional<T>. */
        template <typename T>
        struct bind_traits
        {
            using Element = T;
            // string_view and const char * would point into text that the next parse replaces.
            static constexpr bool ok = is_convertible_value<T>::value && !std::is_same<T, const char *>::value &&
                                       !std::is_same<T, string_view>::value;
        };
        template <typename U, typename A>
        struct bind_traits<std::vector<U, A>>
        {
            using Element = U;
            static constexpr bool ok = bind_traits<U>::ok;
        };
        template <typename U>
        struct bind_traits<optional<U>>
        {
            using Element = U;
            static constexpr bool ok = bind_traits<U>::ok;
        };

        /** @brief A range of things a std::string can be made from (vector, array, span, ...). */
        template <typename R, typename = void>
        struct is_token_range : std::false_type
        {
        };
        template <typename R>
        struct is_token_range<R, typename make_void<decltype(std::begin(std::declval<const R &>())),
                                                    decltype(std::end(std::declval<const R &>()))>::type>
            : std::integral_constant<
                  bool, std::is_constructible<std::string, decltype(*std::begin(std::declval<const R &>()))>::value &&
                            !std::is_same<typename std::decay<R>::type, std::string>::value>
        {
        };
        /** @brief A const argv (const char *const *), but not char ** or nullptr. */
        template <typename A>
        struct is_const_argv
            : std::integral_constant<bool, std::is_convertible<A, const char *const *>::value &&
                                               !std::is_convertible<A, char **>::value>
        {
        };

        /**
         * @brief Any range of strings as one std::vector<std::string>. Every parse function that takes
         * tokens funnels through this, so a new container type costs one instantiation, not one per function.
         */
        template <typename Range>
        std::vector<std::string> to_tokens(const Range &tokens)
        {
            std::vector<std::string> result;
            for (const auto &token : tokens)
            {
                result.push_back(std::string(token));
            }
            return result;
        }

        /** @brief The tokens as a mutable argv with the program name in front; not a template. */
        class ArgvBuffer
        {
        public:
            ArgvBuffer(const std::string &program, const std::vector<std::string> &tokens)
            {
                m_Storage.reserve(tokens.size() + 1);
                m_Storage.push_back(program);
                m_Storage.insert(m_Storage.end(), tokens.begin(), tokens.end());
                m_Pointers.reserve(m_Storage.size() + 1);
                for (std::string &text : m_Storage)
                {
                    m_Pointers.push_back(&text[0]);
                }
                m_Pointers.push_back(nullptr);
            }
            ArgvBuffer(const ArgvBuffer &) = delete;
            ArgvBuffer &operator=(const ArgvBuffer &) = delete;
            int argc() const { return static_cast<int>(m_Storage.size()); }
            char **argv() { return m_Pointers.data(); }

        private:
            std::vector<std::string> m_Storage;
            std::vector<char *> m_Pointers;
        };

        /** @brief What get<T>() and get_if<T>() do for one stored string. */
        template <typename T>
        struct As
        {
            using Value = typename std::decay<T>::type;
            static_assert(has_converter<Value>::value || !is_unsupported<Value>::value,
                          "argparse: there is no conversion from text to this type. Specialize "
                          "argparse::converter<T> with a static parse(const std::string &) that returns "
                          "argparse::optional<T> (see the README, section 'Your own types')");
            using Source = typename std::conditional<has_converter<Value>::value,
                                                     UserConverter<Value>, Converter<Value>>::type;
            static T get(const std::string &text, const std::string &name)
            {
                auto result = Source::run(text);
                if (!result)
                {
                    fail_conversion(name, text, Source::expected());
                }
                return std::move(*result);
            }
            static optional<T> try_get(const std::string &text)
            {
                auto result = Source::run(text);
                if (!result)
                {
                    return nullopt;
                }
                return optional<T>(std::move(*result));
            }
        };
        /** @brief Hands out the stored string itself. */
        template <>
        struct As<const std::string &>
        {
            static const std::string &get(const std::string &text, const std::string &) { return text; }
        };
        template <typename U>
        struct As<optional<U>>
        {
            static optional<U> get(const std::string &text, const std::string &name)
            {
                return optional<U>(As<U>::get(text, name));
            }
            static optional<optional<U>> try_get(const std::string &text)
            {
                auto result = As<U>::try_get(text);
                if (!result)
                {
                    return nullopt;
                }
                return optional<optional<U>>(std::move(result));
            }
        };

        /** @brief bind() into a scalar: the first value. */
        template <typename T>
        void assign_bound(T &target, const std::vector<std::string> &values, const std::string &name)
        {
            target = As<T>::get(values.front(), name);
        }
        /** @brief bind() into a vector: every value, replacing what was there. */
        template <typename U, typename A>
        void assign_bound(std::vector<U, A> &target, const std::vector<std::string> &values, const std::string &name)
        {
            target.clear();
            target.reserve(values.size());
            for (const std::string &text : values)
            {
                target.push_back(As<U>::get(text, name));
            }
        }
        /** @brief bind() into an optional: engaged with the first value. */
        template <typename U>
        void assign_bound(optional<U> &target, const std::vector<std::string> &values, const std::string &name)
        {
            target = optional<U>(As<U>::get(values.front(), name));
        }

    } // namespace detail

    //-----------------------------------------------------------------------------
    // [SECTION] Nargs
    //-----------------------------------------------------------------------------

    /**
     * @class Nargs
     * @brief Strong value type describing how many values an argument accepts.
     *
     * Using a named type keeps `.nargs(2)` unambiguous and makes call sites
     * self-documenting:
     *
     * @code
     * parser.add_argument("--pair").nargs(Nargs::exactly(2));
     * parser.add_argument("files").nargs(Nargs::zero_or_more());
     * @endcode
     */
    class Nargs
    {
    public:
        constexpr Nargs() : m_Min(1), m_Max(1) {}

        static constexpr Nargs exactly(std::size_t count)
        {
            return Nargs(count, count);
        }
        static constexpr Nargs range(std::size_t minimum, std::size_t maximum)
        {
            return Nargs(minimum, maximum < minimum ? minimum : maximum);
        }
        static constexpr Nargs optional() { return Nargs(0, 1); }
        static constexpr Nargs zero_or_more()
        {
            return Nargs(0, (std::numeric_limits<std::size_t>::max)());
        }
        static constexpr Nargs one_or_more()
        {
            return Nargs(1, (std::numeric_limits<std::size_t>::max)());
        }
        static constexpr Nargs none() { return Nargs(0, 0); }

        constexpr std::size_t min() const noexcept { return m_Min; }
        constexpr std::size_t max() const noexcept { return m_Max; }
        constexpr bool unbounded() const noexcept
        {
            return m_Max == (std::numeric_limits<std::size_t>::max)();
        }

        friend constexpr bool operator==(Nargs lhs, Nargs rhs) noexcept
        {
            return lhs.m_Min == rhs.m_Min && lhs.m_Max == rhs.m_Max;
        }
        friend constexpr bool operator!=(Nargs lhs, Nargs rhs) noexcept
        {
            return !(lhs == rhs);
        }

    private:
        constexpr Nargs(std::size_t minimum, std::size_t maximum)
            : m_Min(minimum), m_Max(maximum) {}

        std::size_t m_Min;
        std::size_t m_Max;
    };

    //-----------------------------------------------------------------------------
    // [SECTION] Built-in validators
    //-----------------------------------------------------------------------------

    /**
     * @struct RangeValidator
     * @brief Type-aware numeric range validator.
     */
    template <typename T>
    struct RangeValidator
    {
        T minimum;
        T maximum;

        bool operator()(const std::string &value) const
        {
            T parsed{};
            if (!detail::parse_number<T>(value, parsed))
            {
                return false;
            }
            return parsed >= minimum && parsed <= maximum;
        }
    };

    /** @brief Ready-made validators for common CLI values. */
    struct BuiltinValidators
    {
        /** @brief True when the path names an existing regular file. */
        static bool is_file(const std::string &path)
        {
            return detail::path_is(path, detail::PathKind::File);
        }

        /** @brief True when the path names an existing directory. */
        static bool is_dir(const std::string &path)
        {
            return detail::path_is(path, detail::PathKind::Directory);
        }

        /** @brief True when the path exists (file, directory, or other). */
        static bool exists(const std::string &path)
        {
            return detail::path_is(path, detail::PathKind::Any);
        }

        /**
         * @brief Returns a type-aware inclusive range validator.
         * @details Integral ranges reject fractional input instead of
         * truncating it, and conversions are locale-independent.
         */
        template <typename T>
        static RangeValidator<T> in_range(T minimum, T maximum)
        {
            return RangeValidator<T>{minimum, maximum};
        }

        /** @brief Accepts only the listed strings. */
        static std::function<bool(const std::string &)> one_of(
            std::initializer_list<std::string> values)
        {
            std::vector<std::string> allowed(values);
            return [allowed](const std::string &value)
            {
                return std::find(allowed.begin(), allowed.end(), value) != allowed.end();
            };
        }

        /** @brief Accepts strings with a non-zero length. */
        static bool not_empty(const std::string &value)
        {
            return !value.empty();
        }
    };

    //-----------------------------------------------------------------------------
    // [SECTION] Composable validators
    //-----------------------------------------------------------------------------

    /**
     * @class Validator
     * @brief A reusable value check that combines with &&, || and !.
     *
     * Pass one to Argument::check(). When it fails, expected() is appended to the
     * error message unless check() was given a message of its own.
     *
     * @code
     * using namespace argparse;
     * const Validator port = validators::range(1, 65535) || validators::one_of({"auto"});
     * parser.add_argument("--port").check(port);
     * @endcode
     */
    class Validator
    {
    public:
        explicit Validator(std::function<bool(const std::string &)> predicate,
                           std::string expected)
            : m_Predicate(std::move(predicate)), m_Expected(std::move(expected)) {}

        bool operator()(const std::string &value) const { return m_Predicate(value); }
        /** @brief What a passing value looks like. */
        const std::string &expected() const { return m_Expected; }

        friend Validator operator&&(const Validator &lhs, const Validator &rhs)
        {
            Validator both([lhs, rhs](const std::string &value)
                           { return lhs(value) && rhs(value); },
                           lhs.grouped() + " and " + rhs.grouped());
            both.m_Compound = true;
            return both;
        }
        friend Validator operator||(const Validator &lhs, const Validator &rhs)
        {
            Validator either([lhs, rhs](const std::string &value)
                             { return lhs(value) || rhs(value); },
                             lhs.grouped() + " or " + rhs.grouped());
            either.m_Compound = true;
            return either;
        }
        friend Validator operator!(const Validator &inner)
        {
            return Validator([inner](const std::string &value)
                             { return !inner(value); },
                             "not " + inner.grouped());
        }

    private:
        std::string grouped() const { return m_Compound ? "(" + m_Expected + ")" : m_Expected; }

        std::function<bool(const std::string &)> m_Predicate;
        std::string m_Expected;
        bool m_Compound = false;
    };

    /** @brief Ready-made Validator objects. */
    namespace validators
    {
        template <typename T>
        Validator range(T low, T high)
        {
            return Validator(RangeValidator<T>{low, high},
                             "a value from " + detail::to_string_value(low) + " to " +
                                 detail::to_string_value(high));
        }
        template <typename T>
        Validator at_least(T low)
        {
            return Validator(RangeValidator<T>{low, (std::numeric_limits<T>::max)()},
                             "a value of at least " + detail::to_string_value(low));
        }
        template <typename T>
        Validator at_most(T high)
        {
            return Validator(RangeValidator<T>{std::numeric_limits<T>::lowest(), high},
                             "a value of at most " + detail::to_string_value(high));
        }
        /** @brief Accepts whatever get<T>() would accept. */
        template <typename T>
        Validator type()
        {
            return Validator([](const std::string &value)
                             { return detail::As<T>::try_get(value).has_value(); },
                             detail::As<T>::Source::expected());
        }
        inline Validator one_of(std::initializer_list<std::string> values)
        {
            std::string expected = "one of ";
            for (const std::string &value : values)
            {
                expected += (expected.size() > 7 ? ", " : "") + value;
            }
            return Validator(BuiltinValidators::one_of(values), std::move(expected));
        }
        inline Validator length(std::size_t minimum, std::size_t maximum)
        {
            return Validator([minimum, maximum](const std::string &value)
                             { return value.size() >= minimum && value.size() <= maximum; },
                             std::to_string(minimum) + " to " + std::to_string(maximum) +
                                 " characters");
        }
        inline Validator not_empty() { return Validator(&BuiltinValidators::not_empty, "a non-empty value"); }
        inline Validator file() { return Validator(&BuiltinValidators::is_file, "an existing file"); }
        inline Validator directory() { return Validator(&BuiltinValidators::is_dir, "an existing directory"); }
        inline Validator exists() { return Validator(&BuiltinValidators::exists, "an existing path"); }
    } // namespace validators

    //-----------------------------------------------------------------------------
    // [SECTION] Help model
    //-----------------------------------------------------------------------------

    /** @brief One row of help: an argument or a subcommand. */
    struct HelpEntry
    {
        std::string name;    ///< "-o, --output", "input", or a subcommand.
        std::string metavar; ///< Empty for flags, positionals and subcommands.
        std::string help;
        std::vector<std::string> choices;
        std::vector<std::string> defaults;
        std::string env; ///< Environment variable, prefix included.
        bool required;
    };

    struct HelpGroup
    {
        std::string title;
        std::string description;
        std::vector<HelpEntry> entries;
    };

    /** @brief Everything help is built from; see ArgumentParser::help_renderer(). */
    struct HelpModel
    {
        std::string program;
        std::string usage;
        std::string description;
        std::string epilog;
        std::vector<HelpGroup> groups;
        bool show_hidden;
    };

    using HelpRenderer = std::function<std::string(const HelpModel &)>;

    //-----------------------------------------------------------------------------
    // [SECTION] Value sources
    //-----------------------------------------------------------------------------

    /** @brief Where a parsed value came from. */
    enum class ValueSource : std::uint8_t
    {
        None,          ///< No value.
        CommandLine,
        Environment,
        External,      ///< add_source() or a config file.
        Default,       ///< default_value().
        ActionDefault, ///< "false", "true" or "0" implied by a flag.
        Interactive
    };

    /**
     * @class ConfigFile
     * @brief "key = value" settings. Keys are argument dest names; a "[remote add]"
     * section applies to that subcommand. Lines starting with # or ; are comments.
     */
    class ConfigFile
    {
    public:
        /** @brief Reads the file now. A missing file is an error only if required. */
        explicit ConfigFile(const std::string &path, bool required = false);

        /** @brief All values of key in section ("" is the unnamed one), in file order. */
        optional<std::vector<std::string>> find(const std::string &section,
                                                const std::string &key) const;

    private:
        struct Item
        {
            std::string section;
            std::string key;
            std::string value;
        };
        void add_line(std::string line, std::string &section,
                      const std::string &path, std::size_t number);

        std::vector<Item> m_Items;
    };

    //-----------------------------------------------------------------------------
    // [SECTION] HelpFormatter
    //-----------------------------------------------------------------------------

    /**
     * @class HelpFormatter
     * @brief Help renderer with themes, sections, tables, and multiple formats.
     */
    class HelpFormatter
    {
    public:
        /** @brief ANSI color and text-style codes. */
        enum class Color
        {
            Reset = 0,
            Bold = 1,
            Dim = 2,
            Italic = 3,
            Underline = 4,
            Blink = 5,
            Reverse = 7,
            Hidden = 8,
            Black = 30,
            Red = 31,
            Green = 32,
            Yellow = 33,
            Blue = 34,
            Magenta = 35,
            Cyan = 36,
            White = 37,
            Default = 39,
            BgBlack = 40,
            BgRed = 41,
            BgGreen = 42,
            BgYellow = 43,
            BgBlue = 44,
            BgMagenta = 45,
            BgCyan = 46,
            BgWhite = 47,
            BgDefault = 49
        };

        /** @brief Supported help output formats. */
        enum class Format
        {
            Plain,    ///< Plain text without colors.
            Colored,  ///< Text with ANSI colors.
            Markdown, ///< Markdown document.
            Compact   ///< Single-line rows without wrapping.
        };

        /** @brief Color scheme for help messages. */
        struct ColorTheme
        {
            bool enabled = true;
            Color usage_color = Color::Green;
            Color option_color = Color::Blue;
            Color warnings_color = Color::Red;
            Color required_color = Color::Red;
            Color heading_color = Color::Bold;
            Color section_color = Color::Cyan;
            Color notes_color = Color::Magenta;
            Color examples_color = Color::Green;
            Color metavar_color = Color::Yellow;
            Color description_color = Color::Default;

            static ColorTheme nord();
            static ColorTheme monokai();
            static ColorTheme dracula();
        };

        /** @brief Layout and wrapping configuration. */
        struct Alignment
        {
            std::size_t indent_size = 2;
            char indent_char = ' ';
            std::size_t option_width = 20;
            bool wrap_help_text = true;
            std::size_t max_help_position = 24;
            std::size_t min_description_width = 20;
        };

        /** @brief A logical block of help content. */
        class Section
        {
        public:
            /** @brief Section classification. */
            enum class Type
            {
                Notes,
                Custom,
                Examples,
                Warnings,
                Arguments,
            };

            Section(const std::string &title = "",
                    const std::string &description = "",
                    Type type = Type::Custom);

            Section &add_item(const std::string &option,
                              const std::string &metavar,
                              const std::string &help,
                              bool required = false);
            Section &add_text(const std::string &text);
            Section &add_example(const std::string &command,
                                 const std::string &description);
            bool visible();
            Section &visible(bool visible);
            const std::string &title() const;
            const std::string &description() const;
            Type type() const;
            bool visible() const;

        private:
            friend class HelpFormatter;

            struct Item
            {
                std::string option;
                std::string metavar;
                std::string help;
                bool required;
            };

            struct Example
            {
                std::string command;
                std::string description;
            };

            std::string m_Title;
            std::string m_Description;
            Type m_Type;
            bool m_Visible = true;
            std::vector<Item> m_Items;
            std::vector<std::string> m_Texts;
            std::vector<Example> m_Examples;
        };

        /** @brief Utility for rendering aligned tabular data. */
        class Table
        {
        public:
            void add_row(std::vector<std::string> columns);
            std::string format(const Alignment &align) const;

        private:
            std::vector<std::vector<std::string>> m_Rows;
        };

    public:
        /**
         * @brief Constructs a formatter.
         * @param width Output width. Zero selects the detected terminal width.
         * @param prog_name Program name used in usage text.
         */
        explicit HelpFormatter(std::size_t width = 0,
                               const std::string &prog_name = "");

        HelpFormatter &program(const std::string &name);
        HelpFormatter &usage(const std::string &usage);
        HelpFormatter &epilog(const std::string &epilog);
        HelpFormatter &description(const std::string &description);
        HelpFormatter &prefix_info(const std::string &info);
        HelpFormatter &suffix_info(const std::string &info);
        HelpFormatter &width(std::size_t width);
        HelpFormatter &format(Format format);
        HelpFormatter &alignment(const Alignment &align);
        HelpFormatter &use_color(bool enable);
        HelpFormatter &color_theme(const ColorTheme &theme);
        HelpFormatter &line_separator(const std::string &separator);
        HelpFormatter &line_separator(char sep = '-', int width = 80);
        HelpFormatter &sort_sections(bool sort);

        Section &add_section(const std::string &title,
                             const std::string &description = "",
                             Section::Type type = Section::Type::Custom);
        Section &get_section(const std::string &title,
                             const std::string &description = "",
                             Section::Type type = Section::Type::Custom);

        const std::string &program() const;
        std::size_t width() const;
        ColorTheme &color_theme();
        const ColorTheme &color_theme() const;
        Alignment &alignment();
        const Alignment &alignment() const;
        const std::string &usage() const;
        const std::string &epilog() const;
        const std::string &description() const;

        std::string format_help() const;
        std::string format_usage() const;
        std::string format_section(const Section &section) const;
        std::string wrap_text(const std::string &text,
                              std::size_t indent_level = 0) const;
        std::string colorize(const std::string &text, Color color) const;
        std::string hyperlink(const std::string &text,
                              const std::string &url) const;

        /** @brief Returns the printable length of text, ignoring ANSI escapes. */
        static std::size_t visible_length(const std::string &text);

        /** @brief Detects whether the standard output supports ANSI colors. */
        static bool supports_color();

    private:
        static std::size_t get_terminal_width();

        Color get_color_for_format(Color default_color) const;
        std::string format_colored(const std::string &text, Color color) const;
        std::string wrap_indented(const std::string &text,
                                  std::size_t first_indent,
                                  std::size_t subsequent_indent) const;
        std::string wrap_words(const std::vector<std::string> &words,
                               std::size_t first_indent,
                               std::size_t subsequent_indent) const;
        std::string format_item(const Section::Item &item) const;
        std::string format_example(const Section::Example &example) const;
        std::string format_help_markdown() const;
        std::string format_section_markdown(const Section &section) const;

    private:
        std::size_t m_Width;
        std::string m_Program;
        std::string m_Usage;
        std::string m_Epilog;
        std::string m_Description;
        std::string m_PrefixInfo;
        std::string m_SuffixInfo;
        std::string m_LineSeparator;
        bool m_SortSections = false;
        std::list<Section> m_Sections;
        ColorTheme m_Theme;
        Alignment m_Alignment;
        Format m_Format;
    };

    //-----------------------------------------------------------------------------
    // [SECTION] Modern vocabulary: expected results, option specs, concepts
    //-----------------------------------------------------------------------------

    /** @brief Why a parse failed: the error side of try_parse(). */
    struct ParseFailure
    {
        ErrorCode code = ErrorCode::None; ///< HelpRequested and VersionRequested are reported here too.
        std::string message;              ///< The error text, or the version text; "help requested" for help.

        ParseFailure() = default;
        ParseFailure(ErrorCode failure_code, std::string text)
            : code(failure_code), message(std::move(text)) {}
        const char *what() const noexcept { return message.c_str(); }

        /** @brief True for --help and --version: not a mistake, and the program should exit with 0. */
        bool is_request() const noexcept
        {
            return code == ErrorCode::HelpRequested || code == ErrorCode::VersionRequested;
        }
        /** @brief 0 for --help and --version, 2 for a mistake: the status run() returns. */
        int exit_code() const noexcept { return is_request() ? 0 : 2; }
    };

#if ARGPARSE_HAS_STD_EXPECTED
    /** @brief std::expected where the library has it (C++23), else a stand-in with the same core. */
    template <typename T, typename E>
    using expected = std::expected<T, E>;
    template <typename E>
    using unexpected = std::unexpected<E>;
    template <typename E>
    using bad_expected_access = std::bad_expected_access<E>;
#else
    /** @brief The error wrapper used to build a failed expected. */
    template <typename E>
    class unexpected
    {
    public:
        explicit unexpected(E error) : m_Error(std::move(error)) {}
        const E &error() const & noexcept { return m_Error; }
        E &error() & noexcept { return m_Error; }
        E &&error() && noexcept { return std::move(m_Error); }

    private:
        E m_Error;
    };

    /** @brief Thrown by expected::value() when there is no value. */
    template <typename E>
    class bad_expected_access : public std::exception
    {
    public:
        explicit bad_expected_access(E error) : m_Error(std::move(error)) {}
        const char *what() const noexcept override { return "bad expected access"; }
        const E &error() const & noexcept { return m_Error; }
        E &error() & noexcept { return m_Error; }

    private:
        E m_Error;
    };

    template <typename T, typename E>
    class expected;

    namespace detail
    {
        /** @brief What transform() returns for a callable whose result type is R: expected<R, E>, or expected<void, E>. */
        template <typename R, typename E>
        struct transform_call
        {
            using type = expected<typename std::decay<R>::type, E>;
            template <typename F, typename... Args>
            static type call(F &&function, Args &&...args)
            {
                return type(std::forward<F>(function)(std::forward<Args>(args)...));
            }
        };
        template <typename E>
        struct transform_call<void, E>
        {
            using type = expected<void, E>;
            template <typename F, typename... Args>
            static type call(F &&function, Args &&...args)
            {
                std::forward<F>(function)(std::forward<Args>(args)...);
                return type();
            }
        };
    } // namespace detail

    /**
     * @brief A value or an error, with the core of std::expected: has_value(),
     * operator bool, value(), error(), operator*, operator->, value_or(), error_or(),
     * and the monadic and_then(), or_else(), transform() and transform_error().
     * (Not provided: emplace(), swap(), comparison with a bare value.) The monadic
     * functions take any callable, not member pointers.
     */
    template <typename T, typename E>
    class expected
    {
    public:
        using value_type = T;
        using error_type = E;
        using unexpected_type = unexpected<E>;

        expected(const T &value) : m_Has(true) { new (static_cast<void *>(&m_Storage.value)) T(value); }
        expected(T &&value) : m_Has(true) { new (static_cast<void *>(&m_Storage.value)) T(std::move(value)); }
        template <typename G>
        expected(unexpected<G> failure) : m_Has(false)
        {
            new (static_cast<void *>(&m_Storage.error)) E(std::move(failure).error());
        }
        expected(const expected &other) : m_Has(other.m_Has) { construct(other); }
        expected(expected &&other) noexcept(std::is_nothrow_move_constructible<T>::value &&
                                            std::is_nothrow_move_constructible<E>::value)
            : m_Has(other.m_Has)
        {
            construct(std::move(other));
        }
        expected &operator=(expected other)
        {
            destroy();
            m_Has = other.m_Has;
            construct(std::move(other));
            return *this;
        }
        ~expected() { destroy(); }

        bool has_value() const noexcept { return m_Has; }
        explicit operator bool() const noexcept { return m_Has; }

        T &value() &
        {
            check();
            return m_Storage.value;
        }
        const T &value() const &
        {
            check();
            return m_Storage.value;
        }
        T &&value() &&
        {
            check();
            return std::move(m_Storage.value);
        }
        E &error() & noexcept { return m_Storage.error; }
        const E &error() const & noexcept { return m_Storage.error; }
        E &&error() && noexcept { return std::move(m_Storage.error); }

        T &operator*() & noexcept { return m_Storage.value; }
        const T &operator*() const & noexcept { return m_Storage.value; }
        T &&operator*() && noexcept { return std::move(m_Storage.value); }
        T *operator->() noexcept { return &m_Storage.value; }
        const T *operator->() const noexcept { return &m_Storage.value; }

        template <typename U>
        T value_or(U &&fallback) const &
        {
            return m_Has ? m_Storage.value : static_cast<T>(std::forward<U>(fallback));
        }
        template <typename U>
        T value_or(U &&fallback) &&
        {
            return m_Has ? std::move(m_Storage.value) : static_cast<T>(std::forward<U>(fallback));
        }
        template <typename U>
        E error_or(U &&fallback) const &
        {
            return m_Has ? static_cast<E>(std::forward<U>(fallback)) : m_Storage.error;
        }
        template <typename U>
        E error_or(U &&fallback) &&
        {
            return m_Has ? static_cast<E>(std::forward<U>(fallback)) : std::move(m_Storage.error);
        }

#if ARGPARSE_HAS_DEDUCING_THIS
        //-- Monadic operations, one template each: Self is expected&, const expected& or expected&&.
        /** @brief f(value) when there is a value, which returns an expected<U, E>; else this error. */
        template <typename Self, typename F>
        auto and_then(this Self &&self, F &&f)
        {
            using Result = std::remove_cvref_t<std::invoke_result_t<F, decltype(std::forward_like<Self>(self.m_Storage.value))>>;
            if (self.m_Has)
            {
                return Result(std::forward<F>(f)(std::forward_like<Self>(self.m_Storage.value)));
            }
            return Result(unexpected<E>(std::forward_like<Self>(self.m_Storage.error)));
        }

        /** @brief f(value) wrapped in a new expected; the error passes through. A void f gives expected<void, E>. */
        template <typename Self, typename F>
        auto transform(this Self &&self, F &&f)
        {
            using Call = detail::transform_call<std::invoke_result_t<F, decltype(std::forward_like<Self>(self.m_Storage.value))>, E>;
            if (self.m_Has)
            {
                return Call::call(std::forward<F>(f), std::forward_like<Self>(self.m_Storage.value));
            }
            return typename Call::type(unexpected<E>(std::forward_like<Self>(self.m_Storage.error)));
        }

        /** @brief This value, or f(error), which returns an expected<T, G>. */
        template <typename Self, typename F>
        auto or_else(this Self &&self, F &&f)
        {
            using Result = std::remove_cvref_t<std::invoke_result_t<F, decltype(std::forward_like<Self>(self.m_Storage.error))>>;
            if (self.m_Has)
            {
                return Result(std::forward_like<Self>(self.m_Storage.value));
            }
            return Result(std::forward<F>(f)(std::forward_like<Self>(self.m_Storage.error)));
        }

        /** @brief This value, or an expected holding f(error) as its error. */
        template <typename Self, typename F>
        auto transform_error(this Self &&self, F &&f)
        {
            using Failure = std::remove_cvref_t<std::invoke_result_t<F, decltype(std::forward_like<Self>(self.m_Storage.error))>>;
            using Other = expected<T, Failure>;
            if (self.m_Has)
            {
                return Other(std::forward_like<Self>(self.m_Storage.value));
            }
            return Other(unexpected<Failure>(std::forward<F>(f)(std::forward_like<Self>(self.m_Storage.error))));
        }
#else
        //-- Monadic operations: f(value) -> expected<U, E>, f(error) -> expected<T, G>, ...
        /** @brief f(value) when there is a value, which returns an expected<U, E>; else this error. */
        template <typename F>
        auto and_then(F &&f) & -> decltype(std::forward<F>(f)(std::declval<T &>()))
        {
            using Result = decltype(std::forward<F>(f)(std::declval<T &>()));
            return m_Has ? std::forward<F>(f)(m_Storage.value) : Result(unexpected<E>(m_Storage.error));
        }
        template <typename F>
        auto and_then(F &&f) const & -> decltype(std::forward<F>(f)(std::declval<const T &>()))
        {
            using Result = decltype(std::forward<F>(f)(std::declval<const T &>()));
            return m_Has ? std::forward<F>(f)(m_Storage.value) : Result(unexpected<E>(m_Storage.error));
        }
        template <typename F>
        auto and_then(F &&f) && -> decltype(std::forward<F>(f)(std::declval<T &&>()))
        {
            using Result = decltype(std::forward<F>(f)(std::declval<T &&>()));
            return m_Has ? std::forward<F>(f)(std::move(m_Storage.value))
                         : Result(unexpected<E>(std::move(m_Storage.error)));
        }

        /** @brief f(value) wrapped in a new expected; the error passes through. A void f gives expected<void, E>. */
        template <typename F>
        auto transform(F &&f) & -> typename detail::transform_call<decltype(std::forward<F>(f)(std::declval<T &>())), E>::type
        {
            using Call = detail::transform_call<decltype(std::forward<F>(f)(std::declval<T &>())), E>;
            if (m_Has)
            {
                return Call::call(std::forward<F>(f), m_Storage.value);
            }
            return typename Call::type(unexpected<E>(m_Storage.error));
        }
        template <typename F>
        auto transform(F &&f) const & -> typename detail::transform_call<decltype(std::forward<F>(f)(std::declval<const T &>())), E>::type
        {
            using Call = detail::transform_call<decltype(std::forward<F>(f)(std::declval<const T &>())), E>;
            if (m_Has)
            {
                return Call::call(std::forward<F>(f), m_Storage.value);
            }
            return typename Call::type(unexpected<E>(m_Storage.error));
        }
        template <typename F>
        auto transform(F &&f) && -> typename detail::transform_call<decltype(std::forward<F>(f)(std::declval<T &&>())), E>::type
        {
            using Call = detail::transform_call<decltype(std::forward<F>(f)(std::declval<T &&>())), E>;
            if (m_Has)
            {
                return Call::call(std::forward<F>(f), std::move(m_Storage.value));
            }
            return typename Call::type(unexpected<E>(std::move(m_Storage.error)));
        }

        /** @brief This value, or f(error), which returns an expected<T, G>. */
        template <typename F>
        auto or_else(F &&f) & -> decltype(std::forward<F>(f)(std::declval<E &>()))
        {
            using Result = decltype(std::forward<F>(f)(std::declval<E &>()));
            return m_Has ? Result(m_Storage.value) : std::forward<F>(f)(m_Storage.error);
        }
        template <typename F>
        auto or_else(F &&f) const & -> decltype(std::forward<F>(f)(std::declval<const E &>()))
        {
            using Result = decltype(std::forward<F>(f)(std::declval<const E &>()));
            return m_Has ? Result(m_Storage.value) : std::forward<F>(f)(m_Storage.error);
        }
        template <typename F>
        auto or_else(F &&f) && -> decltype(std::forward<F>(f)(std::declval<E &&>()))
        {
            using Result = decltype(std::forward<F>(f)(std::declval<E &&>()));
            return m_Has ? Result(std::move(m_Storage.value)) : std::forward<F>(f)(std::move(m_Storage.error));
        }

        /** @brief This value, or an expected holding f(error) as its error. */
        template <typename F>
        auto transform_error(F &&f) & -> expected<T, typename std::decay<decltype(std::forward<F>(f)(std::declval<E &>()))>::type>
        {
            using Other = expected<T, typename std::decay<decltype(std::forward<F>(f)(std::declval<E &>()))>::type>;
            using Failure = typename Other::error_type;
            return m_Has ? Other(m_Storage.value) : Other(unexpected<Failure>(std::forward<F>(f)(m_Storage.error)));
        }
        template <typename F>
        auto transform_error(F &&f) const & -> expected<T, typename std::decay<decltype(std::forward<F>(f)(std::declval<const E &>()))>::type>
        {
            using Other = expected<T, typename std::decay<decltype(std::forward<F>(f)(std::declval<const E &>()))>::type>;
            using Failure = typename Other::error_type;
            return m_Has ? Other(m_Storage.value) : Other(unexpected<Failure>(std::forward<F>(f)(m_Storage.error)));
        }
        template <typename F>
        auto transform_error(F &&f) && -> expected<T, typename std::decay<decltype(std::forward<F>(f)(std::declval<E &&>()))>::type>
        {
            using Other = expected<T, typename std::decay<decltype(std::forward<F>(f)(std::declval<E &&>()))>::type>;
            using Failure = typename Other::error_type;
            return m_Has ? Other(std::move(m_Storage.value))
                         : Other(unexpected<Failure>(std::forward<F>(f)(std::move(m_Storage.error))));
        }

#endif // ARGPARSE_HAS_DEDUCING_THIS

        friend bool operator==(const expected &lhs, const expected &rhs)
        {
            return lhs.m_Has == rhs.m_Has &&
                   (lhs.m_Has ? lhs.m_Storage.value == rhs.m_Storage.value : lhs.m_Storage.error == rhs.m_Storage.error);
        }
        friend bool operator!=(const expected &lhs, const expected &rhs) { return !(lhs == rhs); }

    private:
        void check() const
        {
            if (!m_Has)
            {
                throw bad_expected_access<E>(m_Storage.error);
            }
        }
        void destroy() noexcept
        {
            if (m_Has)
            {
                m_Storage.value.~T();
            }
            else
            {
                m_Storage.error.~E();
            }
        }
        void construct(const expected &other)
        {
            if (m_Has)
            {
                new (static_cast<void *>(&m_Storage.value)) T(other.m_Storage.value);
            }
            else
            {
                new (static_cast<void *>(&m_Storage.error)) E(other.m_Storage.error);
            }
        }
        void construct(expected &&other)
        {
            if (m_Has)
            {
                new (static_cast<void *>(&m_Storage.value)) T(std::move(other.m_Storage.value));
            }
            else
            {
                new (static_cast<void *>(&m_Storage.error)) E(std::move(other.m_Storage.error));
            }
        }

        union Storage
        {
            Storage() {}
            ~Storage() {}
            T value;
            E error;
        } m_Storage;
        bool m_Has;
    };

    /** @brief Success without a value: what a handler that only reports failure returns. */
    template <typename E>
    class expected<void, E>
    {
    public:
        using value_type = void;
        using error_type = E;
        using unexpected_type = unexpected<E>;

        expected() noexcept {}
        template <typename G>
        expected(unexpected<G> failure) : m_Error(E(std::move(failure).error())) {}

        bool has_value() const noexcept { return !m_Error; }
        explicit operator bool() const noexcept { return !m_Error; }
        void operator*() const noexcept {}
        void value() const
        {
            if (m_Error)
            {
                throw bad_expected_access<E>(*m_Error);
            }
        }
        E &error() & noexcept { return *m_Error; }
        const E &error() const & noexcept { return *m_Error; }
        E &&error() && noexcept { return std::move(*m_Error); }
        template <typename U>
        E error_or(U &&fallback) const &
        {
            return m_Error ? *m_Error : static_cast<E>(std::forward<U>(fallback));
        }

        /** @brief f() when successful, which returns an expected<U, E>; else this error. */
        template <typename F>
        auto and_then(F &&f) const -> decltype(std::forward<F>(f)())
        {
            using Result = decltype(std::forward<F>(f)());
            return m_Error ? Result(unexpected<E>(*m_Error)) : std::forward<F>(f)();
        }
        template <typename F>
        auto transform(F &&f) const -> typename detail::transform_call<decltype(std::forward<F>(f)()), E>::type
        {
            using Call = detail::transform_call<decltype(std::forward<F>(f)()), E>;
            if (!m_Error)
            {
                return Call::call(std::forward<F>(f));
            }
            return typename Call::type(unexpected<E>(*m_Error));
        }
        template <typename F>
        auto or_else(F &&f) const -> decltype(std::forward<F>(f)(std::declval<const E &>()))
        {
            using Result = decltype(std::forward<F>(f)(std::declval<const E &>()));
            return m_Error ? std::forward<F>(f)(*m_Error) : Result();
        }
        template <typename F>
        auto transform_error(F &&f) const -> expected<void, typename std::decay<decltype(std::forward<F>(f)(std::declval<const E &>()))>::type>
        {
            using Other = expected<void, typename std::decay<decltype(std::forward<F>(f)(std::declval<const E &>()))>::type>;
            using Failure = typename Other::error_type;
            return m_Error ? Other(unexpected<Failure>(std::forward<F>(f)(*m_Error))) : Other();
        }

        friend bool operator==(const expected &lhs, const expected &rhs)
        {
            return lhs.has_value() == rhs.has_value() && (lhs.has_value() || *lhs.m_Error == *rhs.m_Error);
        }
        friend bool operator!=(const expected &lhs, const expected &rhs) { return !(lhs == rhs); }

    private:
        optional<E> m_Error;
    };
#endif // ARGPARSE_HAS_STD_EXPECTED

    // C++14 and later give the fields default values, so a designated initializer that names a
    // few of them is warning-free under -Wextra; in C++11 an aggregate cannot have them, and
    // `ArgSpec spec = ArgSpec();` (value-initialisation) gives the same empty/false/null start.
#if ARGPARSE_CPLUSPLUS >= 201402L
#define ARGPARSE_SPEC_FIELD(type, name, value) type name = value
#else
#define ARGPARSE_SPEC_FIELD(type, name, value) type name
#endif

    /**
     * @brief An option written as data, for ArgumentParser::add(). A plain aggregate:
     * every field you leave out is empty, false or null. In C++20 name the fields
     * (in this order); in C++11 to C++17 list them positionally or assign them
     * (C++11: start from `ArgSpec spec = ArgSpec();`).
     *
     * @code
     * parser.add({.names = {"-j", "--jobs"}, .help = "parallel jobs", .default_value = "4"});
     * @endcode
     */
    struct ArgSpec
    {
        ARGPARSE_SPEC_FIELD(std::vector<std::string>, names, {}); ///< "-j", "--jobs", or one name for an operand.
        ARGPARSE_SPEC_FIELD(std::string, help, {});
        ARGPARSE_SPEC_FIELD(std::string, metavar, {});
        ARGPARSE_SPEC_FIELD(std::string, action, {});        ///< "store_true", "count", "append", ...
        ARGPARSE_SPEC_FIELD(const char *, default_value, nullptr); ///< Text, as it would be typed; null for none.
        ARGPARSE_SPEC_FIELD(std::string, env, {});           ///< Environment variable that supplies a value.
        ARGPARSE_SPEC_FIELD(std::string, nargs, {});         ///< "?", "*", "+" or a count such as "2".
        ARGPARSE_SPEC_FIELD(std::vector<std::string>, choices, {});
        ARGPARSE_SPEC_FIELD(bool, required, false);
        ARGPARSE_SPEC_FIELD(bool, hidden, false);
        ARGPARSE_SPEC_FIELD(bool, negatable, false); ///< --no-name for store_true and store_false flags.
        ARGPARSE_SPEC_FIELD(bool, global, false);    ///< Subcommands accept it too.
    };
#undef ARGPARSE_SPEC_FIELD

#if ARGPARSE_HAS_CONCEPTS
    /** @brief T can be read from text: a built-in rule or a converter<T> exists. */
    template <typename T>
    concept Convertible = detail::is_convertible_value<typename std::decay<T>::type>::value;
    /** @brief T can be given to Argument::bind(): a Convertible, or a vector or optional of one. */
    template <typename T>
    concept Bindable = detail::bind_traits<T>::ok;
    /** @brief Command-line tokens held in any container, array or span of strings. */
    template <typename R>
    concept TokenRange = detail::is_token_range<R>::value;
#endif


    //-----------------------------------------------------------------------------
    // [SECTION] Lazy value ranges
    //-----------------------------------------------------------------------------

    namespace detail
    {
#if ARGPARSE_HAS_RANGES
        using view_base = std::ranges::view_base;
#else
        struct view_base
        {
        };
#endif
        /** @brief Writes text to a C stream. With <print> it goes through std::print, which writes Unicode to a Windows console. */
        inline void write_text(std::FILE *stream, const std::string &text)
        {
#if ARGPARSE_HAS_PRINT
            std::print(stream, "{}", text);
#else
            std::fwrite(text.data(), 1, text.size(), stream);
#endif
        }
        template <typename C>
        auto reserve_if_possible(C &container, std::size_t count, int) -> decltype(container.reserve(count), void())
        {
            container.reserve(count);
        }
        template <typename C>
        void reserve_if_possible(C &, std::size_t, long)
        {
        }
    } // namespace detail

    /**
     * @brief The values of one argument as T, converted one at a time as you go: no vector, no copy
     * of the text, no allocation until you ask for one. From Namespace::Value::values<T>(). It is a
     * random-access range of T (and a std::ranges::view when <ranges> is in use, see ARGPARSE_WITH_RANGES),
     * so it works in a range-for, with the standard algorithms and with views.
     *
     * A value that does not convert throws ArgumentError when it is reached. An argument checked while
     * parsing (bind(), type<T>()) cannot fail. The range points into the Namespace it came from and is
     * valid as long as that Namespace is, like a string_view.
     *
     * @code
     * for (int n : args["nums"].values<int>()) total += n;
     * auto first = args["names"].values<const std::string &>().front();   // no copy
     * std::vector<long> all = args["ids"].values<long>().to<std::vector<long>>();
     * @endcode
     */
    template <typename T>
    class ValueRange : public detail::view_base
    {
    public:
        using value_type = typename std::decay<T>::type;

        class iterator
        {
        public:
            using iterator_category = std::input_iterator_tag;
#if ARGPARSE_CPLUSPLUS >= 202002L
            using iterator_concept = std::random_access_iterator_tag;
#endif
            using value_type = typename std::decay<T>::type;
            using difference_type = std::ptrdiff_t;
            using pointer = void;
            using reference = T;

            iterator() = default;

            reference operator*() const { return detail::As<T>::get((*m_Values)[m_Index], *m_Name); }
            reference operator[](difference_type offset) const { return *(*this + offset); }

            iterator &operator++()
            {
                ++m_Index;
                return *this;
            }
            iterator operator++(int)
            {
                iterator before = *this;
                ++m_Index;
                return before;
            }
            iterator &operator--()
            {
                --m_Index;
                return *this;
            }
            iterator operator--(int)
            {
                iterator before = *this;
                --m_Index;
                return before;
            }
            iterator &operator+=(difference_type offset)
            {
                m_Index = static_cast<std::size_t>(static_cast<difference_type>(m_Index) + offset);
                return *this;
            }
            iterator &operator-=(difference_type offset) { return *this += -offset; }
            friend iterator operator+(iterator it, difference_type offset) { return it += offset; }
            friend iterator operator+(difference_type offset, iterator it) { return it += offset; }
            friend iterator operator-(iterator it, difference_type offset) { return it -= offset; }
            friend difference_type operator-(const iterator &lhs, const iterator &rhs)
            {
                return static_cast<difference_type>(lhs.m_Index) - static_cast<difference_type>(rhs.m_Index);
            }
            friend bool operator==(const iterator &lhs, const iterator &rhs) { return lhs.m_Index == rhs.m_Index; }
            friend bool operator!=(const iterator &lhs, const iterator &rhs) { return lhs.m_Index != rhs.m_Index; }
            friend bool operator<(const iterator &lhs, const iterator &rhs) { return lhs.m_Index < rhs.m_Index; }
            friend bool operator>(const iterator &lhs, const iterator &rhs) { return lhs.m_Index > rhs.m_Index; }
            friend bool operator<=(const iterator &lhs, const iterator &rhs) { return lhs.m_Index <= rhs.m_Index; }
            friend bool operator>=(const iterator &lhs, const iterator &rhs) { return lhs.m_Index >= rhs.m_Index; }

        private:
            friend class ValueRange;
            iterator(const std::vector<std::string> *values, const std::string *name, std::size_t index) noexcept
                : m_Values(values), m_Name(name), m_Index(index) {}

            const std::vector<std::string> *m_Values = nullptr;
            const std::string *m_Name = nullptr;
            std::size_t m_Index = 0;
        };
        using const_iterator = iterator;

        ValueRange() = default;
        ValueRange(const std::vector<std::string> &values, const std::string &name) noexcept
            : m_Values(&values), m_Name(&name) {}

        iterator begin() const noexcept { return iterator(m_Values, m_Name, 0); }
        iterator end() const noexcept { return iterator(m_Values, m_Name, size()); }
        std::size_t size() const noexcept { return m_Values == nullptr ? 0 : m_Values->size(); }
        bool empty() const noexcept { return size() == 0; }
        /** @brief The i-th value; throws ArgumentError if it does not convert. Not range checked, like std::vector. */
        T operator[](std::size_t index) const { return *(begin() + static_cast<std::ptrdiff_t>(index)); }
        T front() const { return (*this)[0]; }
        T back() const { return (*this)[size() - 1]; }
        /** @brief The text as stored. */
        const std::vector<std::string> &raw() const noexcept
        {
            static const std::vector<std::string> none;
            return m_Values == nullptr ? none : *m_Values;
        }

        /** @brief Every value in a container: `.to<std::vector<int>>()`, `.to<std::set<int>>()`. Throws like operator*. */
        template <typename Container>
        Container to() const
        {
            Container result;
            detail::reserve_if_possible(result, size(), 0);
            for (iterator it = begin(), last = end(); it != last; ++it)
            {
                result.insert(result.end(), *it);
            }
            return result;
        }
        /** @brief A std::vector of the values. */
        std::vector<value_type> to_vector() const { return to<std::vector<value_type>>(); }
        /** @brief The values as a vector, or nullopt if any of them does not convert. */
        optional<std::vector<value_type>> try_to_vector() const
        {
            std::vector<value_type> result;
            result.reserve(size());
            for (const std::string &text : raw())
            {
                optional<value_type> one = detail::As<value_type>::try_get(text);
                if (!one)
                {
                    return nullopt;
                }
                result.push_back(std::move(*one));
            }
            return optional<std::vector<value_type>>(std::move(result));
        }

    private:
        const std::vector<std::string> *m_Values = nullptr;
        const std::string *m_Name = nullptr;
    };

#if ARGPARSE_HAS_RANGES
    namespace ranges_check
    {
        static_assert(std::ranges::random_access_range<ValueRange<int>>, "ValueRange is a random-access range");
        static_assert(std::ranges::view<ValueRange<int>>, "ValueRange is a view");
        static_assert(std::ranges::sized_range<ValueRange<int>>, "ValueRange is sized");
    } // namespace ranges_check
#endif

    //-----------------------------------------------------------------------------
    // [SECTION] ArgumentParser
    //-----------------------------------------------------------------------------

    /**
     * @class ArgumentParser
     * @brief Python-style command line parser for C++11 and later.
     */
    class ArgumentParser
    {
    public:
        /**
         * @class Namespace
         * @brief Parsed values with typed and raw access.
         */
        class Namespace
        {
            friend class ArgumentParser;

        public:
            Namespace() = default;
            Namespace(const Namespace &other);
            Namespace &operator=(const Namespace &other);
            Namespace(Namespace &&) noexcept = default;
            Namespace &operator=(Namespace &&) noexcept = default;
            ~Namespace() = default;

            /** @brief True when the argument is registered in this namespace. */
            ARGPARSE_NODISCARD bool has(const std::string &name) const;
            /** @brief Alias for has(). */
            ARGPARSE_NODISCARD bool contains(const std::string &name) const { return has(name); }
            /** @brief Alias for has(); makes registration semantics explicit. */
            ARGPARSE_NODISCARD bool is_registered(const std::string &name) const { return has(name); }
            /** @brief True when the argument occurred on the command line. */
            ARGPARSE_NODISCARD bool provided(const std::string &name) const;
            /** @brief Where the value came from. */
            ARGPARSE_NODISCARD ValueSource source(const std::string &name) const;
            /** @brief Raw stored values for an argument. */
            ARGPARSE_NODISCARD const std::vector<std::string> &raw_values(const std::string &name) const;
            /** @brief True when a subcommand was parsed. */
            bool has_subcommand() const;
            /** @brief Canonical name of the parsed subcommand. */
            const std::string &subcommand() const;
            /** @brief Namespace of the parsed subcommand. */
            const Namespace &subcommand_namespace() const;

            /** @brief Returns the first value converted to T. */
            template <typename T>
            T get(const std::string &name) const;
            /** @brief Returns all values converted to T. */
            template <typename T>
            std::vector<T> getlist(const std::string &name) const;
            /** @brief Returns a value when present and convertible, else nullopt. */
            template <typename T>
            ARGPARSE_NODISCARD optional<T> get_if(const std::string &name) const;
            /** @brief Returns a value or the supplied fallback when absent. */
            template <typename T>
            ARGPARSE_NODISCARD T get_or(const std::string &name, T fallback) const;

        private:
            struct Entry
            {
                std::string name;
                std::vector<std::string> values;
                std::uint32_t hash;
                bool provided;
                ValueSource source;
            };
            const Entry *find(string_view name) const;

            /** @brief For bind(): the values to copy, or null when the argument gave none (one lookup). */
            const std::vector<std::string> *bound_values(const std::string &name) const
            {
                const Entry *entry = find(name);
                if (entry == nullptr || entry->values.empty() || entry->source == ValueSource::None ||
                    entry->source == ValueSource::ActionDefault)
                {
                    return nullptr;
                }
                return &entry->values;
            }

        public:
            /**
             * @brief One argument's values, from Namespace::operator[]: the short way
             * to read them.
             *
             * @code
             * int jobs = args["jobs"].as<int>();
             * auto port = args["port"].value_or(8080);          // absent: the fallback
             * for (auto &dir : args["include"].list<std::string>()) ...
             * if (args["output"].provided()) ...                 // typed on the command line
             * @endcode
             */
            class Value
            {
                friend class Namespace;

            public:
                /** @brief The argument's dest name. */
                ARGPARSE_NODISCARD const std::string &name() const noexcept { return m_Entry->name; }
                /** @brief True when it occurred on the command line. */
                ARGPARSE_NODISCARD bool provided() const noexcept { return m_Entry->provided; }
                /** @brief True when it has a value from anywhere (command line, environment, default, ...). */
                ARGPARSE_NODISCARD bool has_value() const noexcept { return !m_Entry->values.empty(); }
                explicit operator bool() const noexcept { return has_value(); }
                ARGPARSE_NODISCARD ValueSource source() const noexcept { return m_Entry->source; }
                /** @brief How many values it holds. */
                ARGPARSE_NODISCARD std::size_t size() const noexcept { return m_Entry->values.size(); }
                /** @brief The stored text. */
                ARGPARSE_NODISCARD const std::vector<std::string> &raw() const noexcept { return m_Entry->values; }

                /** @brief The first value as T; throws ArgumentError if there is none or it does not convert. */
                template <typename T>
                ARGPARSE_REQUIRES(Convertible<T>)
                T as() const
                {
                    if (m_Entry->values.empty())
                    {
                        throw ArgumentError("argument has no value: " + m_Entry->name, ErrorCode::InvalidValue);
                    }
                    return detail::As<T>::get(m_Entry->values.front(), m_Entry->name);
                }
                /** @brief The first value as T, or `fallback` when there is none. */
                template <typename T>
                ARGPARSE_REQUIRES(Convertible<T>)
                ARGPARSE_NODISCARD T value_or(T fallback) const
                {
                    if (m_Entry->values.empty())
                    {
                        return fallback;
                    }
                    return detail::As<T>::get(m_Entry->values.front(), m_Entry->name);
                }
                /** @brief The first value as text, or the fallback; takes a string literal. */
                ARGPARSE_NODISCARD std::string value_or(const char *fallback) const
                {
                    return m_Entry->values.empty() ? std::string(fallback) : m_Entry->values.front();
                }
                /** @brief The first value as T when there is one that converts, else nullopt. */
                template <typename T>
                ARGPARSE_REQUIRES(Convertible<T>)
                ARGPARSE_NODISCARD optional<T> maybe() const
                {
                    if (m_Entry->values.empty())
                    {
                        return nullopt;
                    }
                    return detail::As<T>::try_get(m_Entry->values.front());
                }
                /** @brief Every value as T, one at a time and on demand: see ValueRange. */
                template <typename T>
                ARGPARSE_REQUIRES(Convertible<T>)
                ARGPARSE_NODISCARD ValueRange<T> values() const
                {
                    return ValueRange<T>(m_Entry->values, m_Entry->name);
                }
                /** @brief Every value as T. */
                template <typename T>
                ARGPARSE_REQUIRES(Convertible<T>)
                std::vector<T> list() const
                {
                    std::vector<T> result;
                    result.reserve(m_Entry->values.size());
                    for (const std::string &text : m_Entry->values)
                    {
                        result.push_back(detail::As<T>::get(text, m_Entry->name));
                    }
                    return result;
                }

            private:
                explicit Value(const Entry *entry) noexcept : m_Entry(entry) {}
                const Entry *m_Entry;
            };

            /** @brief The named argument; throws for a name that was never registered. */
            ARGPARSE_NODISCARD Value operator[](string_view name) const
            {
                const Entry *entry = find(name);
                if (entry == nullptr)
                {
                    throw ParseError("unknown argument: " + std::string(name), ErrorCode::UnknownPositional);
                }
                return Value(entry);
            }

        private:

            std::vector<Entry> m_Entries; ///< Sorted by name hash.
            std::string m_Subcommand;
            std::unique_ptr<Namespace> m_SubcommandNamespace;
        };

        /**
         * @class Context
         * @brief What a command handler receives: its values and, through
         * parent(), those of the commands that enclose it.
         */
        class Context
        {
        public:
            Context(const ArgumentParser &parser, const Namespace &args, const Context *parent)
                : m_Parser(&parser), m_Args(&args), m_Parent(parent) {}

            const Namespace &args() const { return *m_Args; }
            const Context *parent() const { return m_Parent; }
            const ArgumentParser &parser() const { return *m_Parser; }
            /** @brief Subcommand path such as "remote add"; empty for the root. */
            std::string command() const { return m_Parser->command_path(); }

            /** @brief Looks in this command first, then in the enclosing ones. */
            template <typename T>
            T get(const std::string &name) const
            {
                return owner(name).template get<T>(name);
            }
            template <typename T>
            T get_or(const std::string &name, T fallback) const
            {
                return owner(name).template get_or<T>(name, std::forward<T>(fallback));
            }

        private:
            const Namespace &owner(const std::string &name) const
            {
                for (const Context *context = this; context != nullptr; context = context->m_Parent)
                {
                    if (context->m_Args->has(name))
                    {
                        return *context->m_Args;
                    }
                }
                return *m_Args;
            }

            const ArgumentParser *m_Parser;
            const Namespace *m_Args;
            const Context *m_Parent;
        };

        /**
         * @class Argument
         * @brief Description of one positional or optional argument.
         */
        class Argument
        {
            friend class ArgumentParser;
            friend class ArgumentGroup;

        private:
            enum class Kind : std::uint8_t
            {
                Positional,
                Optional
            };

            enum class ActionType : std::uint8_t
            {
                Store,
                StoreTrue,
                StoreFalse,
                Append,
                Count,
                Help,
                HelpAll,
                Version
            };

            struct Check
            {
                argparse::callback<bool(const std::string &)> predicate;
                std::string message;
                std::string expected; ///< From a Validator; added to the default message.
            };

        public:
#if ARGPARSE_HAS_MOVE_ONLY_FUNCTION
            // A check() may own move-only state, so an Argument can be moved but not copied.
            // (`auto a = parser.add_argument("x");` copied before; write `auto &a`.)
            Argument() = default;
            Argument(const Argument &) = delete;
            Argument &operator=(const Argument &) = delete;
            Argument(Argument &&) noexcept = default;
            Argument &operator=(Argument &&) noexcept = default;
#endif
            Argument &help(const std::string &text);
#if ARGPARSE_HAS_FORMAT
            /** @brief help() from a std::format string, checked when you compile: `.helpf("at most {} jobs", limit)`. */
            template <typename... Args>
            Argument &helpf(std::format_string<Args...> pattern, Args &&...args)
            {
                return help(std::format(pattern, std::forward<Args>(args)...));
            }
#endif
            Argument &hidden(bool value = true);
            Argument &required(bool value = true);
            Argument &metavar(const std::string &text);
            Argument &action(const std::string &name);

            /** @brief Sets an exact number of values. `.nargs(2)` is unambiguous. */
            template <typename Count,
                      typename = typename std::enable_if<
                          std::is_integral<Count>::value &&
                          !std::is_same<typename std::decay<Count>::type, char>::value &&
                          !std::is_same<typename std::decay<Count>::type, bool>::value>::type>
            Argument &nargs(Count count)
            {
                return nargs(Nargs::exactly(static_cast<std::size_t>(count)));
            }

            /** @brief Python-style pattern: '?', '*', or '+'. */
            Argument &nargs(char pattern);
            /** @brief Strong nargs description. */
            Argument &nargs(Nargs nargs);
            /** @brief Inclusive value-count range. */
            Argument &nargs(std::size_t minimum, std::size_t maximum)
            {
                return nargs(Nargs::range(minimum, maximum));
            }

            template <typename T>
            Argument &default_value(T value)
            {
                m_DefaultValues = {detail::to_string_value(value)};
                return *this;
            }

            Argument &default_values(std::initializer_list<std::string> values);

            template <typename T>
            Argument &implicit_value(T value)
            {
                mutable_extras().implicit_value = detail::to_string_value(value);
                return *this;
            }

            Argument &env(const std::string &name);
            Argument &choices(std::initializer_list<std::string> values);

            /** @brief Adds a validator. Multiple calls compose (AND). */
            Argument &check(callback<bool(const std::string &)> validator,
                            const std::string &message = "");

            Argument &depends_on(const std::string &name);
            Argument &conflicts_with(const std::string &name);
            Argument &requires_all(std::initializer_list<std::string> names);

            /** @brief Allows values that begin with '-' to be consumed. */
            Argument &allow_hyphen_values(bool value = true);

            /** @brief check() for a Validator: failures say what was expected. */
            Argument &check(const Validator &validator, const std::string &message = "");

            /** @brief store_true and store_false flags: --no-name stores the opposite. */
            Argument &negatable(bool value = true);
            /** @brief Subcommands accept this option too; the value is stored here. */
            Argument &global(bool value = true);
            /** @brief Rejects, while parsing, any value get<T>() could not convert. */
            template <typename T>
            Argument &type()
            {
                return check(validators::type<T>());
            }

            /**
             * @brief Stores the parsed value in `target`, once the whole parse has
             * succeeded (a failed parse leaves it alone).
             *
             * T is anything get<T>() reads: numbers, bool, std::string, enums, types
             * with a converter<T>; a std::vector<T> receives every value (replacing
             * what it held); an optional<T> becomes engaged. Values that cannot
             * convert are rejected while parsing, as with type<T>().
             *
             * An argument that is absent leaves `target` as it is, so its starting
             * value is the default, unless default_value() was given, which wins.
             * Flags and counts that were not given also leave it alone.
             *
             * @code
             * int jobs = 4; std::string output; std::vector<std::string> include;
             * parser.add_argument("-j", "--jobs").bind(jobs);
             * parser.add_argument("-o", "--output").bind(output);
             * parser.add_argument("-I", "--include").action("append").bind(include);
             * parser.parse_args(argc, argv);
             * @endcode
             *
             * `target` must outlive the parse. To read a string_view or const char *
             * use get<>(); they would point into text the next parse replaces.
             */
            template <typename T>
            ARGPARSE_REQUIRES(Bindable<T>)
            Argument &bind(T &target)
            {
                static_assert(detail::bind_traits<T>::ok,
                              "argparse: bind() needs a type get<T>() can read (or a vector or optional of one), and "
                              "not string_view or const char *; see converter<T> in the README");
                using Element = typename detail::bind_traits<T>::Element;
                add_bind_check<Element>(std::is_same<Element, std::string>());
                add_enum_choices<Element>(std::integral_constant<bool, std::is_enum<Element>::value &&
                                                                           detail::has_enum_names<Element>::value>());
                Extras &extras = mutable_extras();
                extras.bind_apply = &Argument::apply_bound<T>;
                extras.bind_target = &target;
                m_Bound = true;
                return *this;
            }

            const std::string &dest() const;
            const std::vector<std::string> &option_names() const { return m_OptionNames; }

        private:
            template <typename E>
            void add_enum_choices(std::false_type) {}
            /** @brief An enum with names offers them as the choices: help lists them and completion suggests them. */
            template <typename E>
            void add_enum_choices(std::true_type)
            {
                mutable_extras().choices = detail::EnumTable<E>::names();
            }
            template <typename E>
            void add_bind_check(std::true_type) {} // text always converts to a string
            template <typename E>
            void add_bind_check(std::false_type)
            {
                check(validators::type<E>());
            }
            template <typename T>
            static void apply_bound(void *target, const Namespace &values, const std::string &dest)
            {
                const std::vector<std::string> *raw = values.bound_values(dest);
                if (raw != nullptr)
                {
                    detail::assign_bound(*static_cast<T *>(target), *raw, dest);
                }
            }

            static std::string sanitize_dest(const std::string &name);
            bool takes_value() const;
            bool is_unbounded() const;
            void apply_nargs(Nargs nargs);

            /** @brief Features most arguments never use; allocated on first use. */
            struct Extras
            {
                optional<std::string> implicit_value;
                optional<std::string> env_var;
                std::vector<std::string> choices;
                std::vector<Check> validators;
                optional<std::string> depends_on;
                std::vector<std::string> conflicts_with;
                std::vector<std::string> requires_all;
                bool global = false;
                bool negatable = false;
                void (*bind_apply)(void *, const Namespace &, const std::string &) = nullptr;
                void *bind_target = nullptr;
            };

            const Extras &extras() const
            {
                static const Extras none{};
                return m_Extras ? *m_Extras : none;
            }
            Extras &mutable_extras()
            {
                if (!m_Extras)
                {
                    m_Extras.emplace();
                }
                return *m_Extras;
            }

            // Ordered to avoid padding.
            Kind m_Kind{Kind::Positional};
            ActionType m_Action{ActionType::Store};
            bool m_Required{false};
            bool m_RequiredExplicit{false};
            bool m_AllowHyphenValues{false};
            bool m_Hidden{false};
            ValueSource m_Source{ValueSource::None}; ///< For values not typed.
            bool m_Bound{false};                     ///< bind() was called.

            std::vector<std::string> m_OptionNames;
            std::string m_Dest;
            std::string m_Help;
            std::string m_Metavar;
            Nargs m_Nargs{};
            std::vector<std::string> m_DefaultValues;
            std::vector<std::string> m_Values;
            std::size_t m_Occurrences{0};
            detail::ClonePtr<Extras> m_Extras;
        };

        /** @brief Group cardinality model. */
        enum class GroupCardinality
        {
            All,
            AtMostOne,
            ExactlyOne,
            AtLeastOne
        };

        /**
         * @class ArgumentGroup
         * @brief Group of arguments used for help output and validation.
         */
        class ArgumentGroup
        {
            friend class ArgumentParser;

        public:
            explicit ArgumentGroup(const std::string &title = "",
                                   const std::string &description = "")
                : m_Title(title), m_Description(description) {}

            ArgumentGroup &exclusive(bool value = true);
            ArgumentGroup &required(bool value = true);
            ArgumentGroup &cardinality(GroupCardinality value);
            GroupCardinality cardinality() const { return m_Cardinality; }
            const std::string &title() const { return m_Title; }

            template <typename... Names>
            Argument &add_argument(const Names &...names);

        private:
            std::string m_Title;
            std::string m_Description;
            std::vector<std::size_t> m_ArgumentIndices;
            GroupCardinality m_Cardinality{GroupCardinality::All};
            ArgumentParser *m_Parser{nullptr};
        };

        /** @brief Result of a non-throwing parse attempt. */
        struct ParseResult
        {
            const Namespace *namespace_ptr = nullptr;
            ErrorCode code = ErrorCode::None;
            std::string message;

            ParseResult() = default;
            ParseResult(const Namespace *ns, ErrorCode error_code, std::string text)
                : namespace_ptr(ns), code(error_code), message(std::move(text)) {}

            explicit operator bool() const noexcept { return namespace_ptr != nullptr; }
            const Namespace &operator*() const { return *namespace_ptr; }
            const Namespace *operator->() const { return namespace_ptr; }
            const Namespace &value() const
            {
                if (namespace_ptr == nullptr)
                {
                    throw ArgumentError(message, code);
                }
                return *namespace_ptr;
            }
            const std::string &error() const { return message; }
        };

        /** @brief Unknown tokens captured by parse_known_args(). */
        struct UnknownArguments
        {
            std::vector<std::string> options;
            std::vector<std::string> positionals;
        };

        /** @brief Supported completion shells. */
        enum class Shell
        {
            Bash,
            Zsh,
            Fish,
            PowerShell
        };

        using InteractiveHandler =
            std::function<optional<std::string>(const Argument &)>;
        /** @brief What the parser stores for an InteractiveHandler: move-only callables fit in C++23. */
        using InteractiveCallback = detail::callback_for<InteractiveHandler>;

    public:
        explicit ArgumentParser(std::string program = "",
                                std::string description = "",
                                std::string epilog = "");
        /** @brief add_help = false leaves -h, --help and --help-all to you. */
        explicit ArgumentParser(std::string program, std::string description,
                                std::string epilog, bool add_help);

        ArgumentParser(const ArgumentParser &) = delete;
        ArgumentParser &operator=(const ArgumentParser &) = delete;
        ArgumentParser(ArgumentParser &&other) noexcept;
        ArgumentParser &operator=(ArgumentParser &&other) noexcept;
        ~ArgumentParser() = default;

        ArgumentGroup &add_argument_group(const std::string &title,
                                          const std::string &description = "");
        ArgumentGroup &add_mutually_exclusive_group(bool required = false);

        std::string &program();
        ArgumentParser &program(std::string program);
        std::string &usage();
        ArgumentParser &usage(std::string usage);
        std::string &epilog();
        ArgumentParser &epilog(std::string epilog);
        std::string &description();
        const std::string &description() const;
        ArgumentParser &description(std::string description);

        ArgumentParser &env_prefix(std::string prefix);

        /** @brief Enables the built-in std::cin prompt with a retry limit. */
        ArgumentParser &interactive(bool value = true);
        /** @brief Installs a custom prompt callback. */
        ArgumentParser &interactive(InteractiveCallback handler);
        /**
         * @brief Installs a function or lambda as the prompt.
         * @details Without this a plain function converts to bool and silently
         * selects the built-in std::cin prompt instead.
         */
        template <typename Handler,
                  typename = typename std::enable_if<
                      !std::is_same<typename std::decay<Handler>::type, bool>::value &&
                      !std::is_same<typename std::decay<Handler>::type, InteractiveCallback>::value &&
                      std::is_constructible<InteractiveCallback, Handler>::value>::type>
        ArgumentParser &interactive(Handler &&handler)
        {
            return interactive(InteractiveCallback(std::forward<Handler>(handler)));
        }

        //-- Value sources ----------------------------------------------------------
        /**
         * @brief Values for an argument from outside the command line; nullopt when
         * there are none. `command` is the subcommand path, empty for the root.
         */
        using ValueProvider = std::function<optional<std::vector<std::string>>(
            const Argument &argument, const std::string &command)>;
        /**
         * @brief Adds a source, consulted in the order added. Precedence is
         * command line, sources above the environment, environment, config_option
         * file, other sources, default. Subcommands use their parents' sources.
         */
        ArgumentParser &add_source(detail::callback_for<ValueProvider> source, bool above_environment = false);
        /** @brief Adds the settings of a file, read now, as a source. */
        ArgumentParser &config_file(const std::string &path, bool required = false);
        /**
         * @brief Loads the file named by this argument's value (e.g. "--config").
         * A file named on the command line or environment must exist.
         */
        ArgumentParser &config_option(const std::string &name);

        //-- Output hooks (inherited by subcommands) --------------------------------
        /** @brief Replaces the help layout used by format_help() and print_help(). */
        ArgumentParser &help_renderer(detail::callback_for<HelpRenderer> renderer);
        /** @brief The data a help renderer receives. */
        HelpModel help_model(optional<bool> show_hidden = nullopt) const;
        using ErrorFormatter =
            std::function<std::string(const ArgumentError &error, const ArgumentParser &parser)>;
        /** @brief Replaces the text built by format_error(). */
        ArgumentParser &error_formatter(detail::callback_for<ErrorFormatter> formatter);
#if ARGPARSE_HAS_FORMAT
        /**
         * @brief The error text from a std::format string, checked when you compile. {0} is the program
         * name, {1} the message and {2} the name of the error code (see error_code_name()). Write the
         * newline yourself.
         *
         * @code
         * parser.error_format("{0}: {1} [{2}]\n");   // tool: unrecognized argument: --x [unknown-option]
         * @endcode
         */
        ArgumentParser &error_format(std::format_string<std::string_view, std::string_view, std::string_view> pattern)
        {
            return error_formatter(
                [text = std::string(pattern.get())](const ArgumentError &error, const ArgumentParser &parser)
                {
                    const std::string_view program = parser.m_Program;
                    const std::string_view message = error.what();
                    const std::string_view code = error_code_name(error.code());
                    return std::vformat(text, std::make_format_args(program, message, code));
                });
        }
#endif

        //-- Conventions (inherited by subcommands) ---------------------------------
        /** @brief GNU: accept any unambiguous prefix of a long option. */
        ArgumentParser &allow_abbrev(bool value = true);
        /**
         * @brief POSIX: options end at the first operand, and an option whose value
         * is optional takes it only when attached (-ovalue, --name=value).
         */
        ArgumentParser &posix(bool value = true);
        /** @brief GNU: adds --version, which throws VersionError with this text. */
        ArgumentParser &version(std::string text);

        //-- Commands ---------------------------------------------------------------
        using CommandHandler = std::function<int(const Context &context)>;
        /** @brief What run() calls when this command is the one selected. */
        ArgumentParser &on_run(detail::callback_for<CommandHandler> handler);
        /**
         * @brief Parses, then calls the selected command's handler and returns its
         * result. Help and version go to out (returns 0), errors to err (2).
         * A selected command without a handler prints its help.
         */
        int run(int argc, char **argv, std::ostream &out = std::cout,
                std::ostream &err = std::cerr);
        /**
         * @brief Prints what run() prints for a failed try_parse(): the help of the command
         * reached, the version, or the formatted error. Returns failure.exit_code().
         *
         * @code
         * auto outcome = parser.try_parse(argc, argv)
         *                    .transform([](const argparse::ArgumentParser::Namespace &args)
         *                               { return work(args); });
         * return outcome ? *outcome : parser.report(outcome.error());
         * @endcode
         */
        int report(const ParseFailure &failure, std::ostream &out = std::cout,
                   std::ostream &err = std::cerr);
        /** @brief report() to C streams: `return parser.report(failure, stdout, stderr);`. */
        int report(const ParseFailure &failure, std::FILE *out, std::FILE *err)
        {
            bool to_out = false;
            const std::string text = report_text(failure, to_out);
            detail::write_text(to_out ? out : err, text);
            return failure.exit_code();
        }
        /** @brief The deepest command reached by the last parse, errors included. */
        ArgumentParser &active_command();
        const ArgumentParser &active_command() const;
        /** @brief "remote add" for that nested subcommand; empty for the root. */
        ARGPARSE_NODISCARD std::string command_path() const;

        HelpFormatter &formatter();
        const HelpFormatter &get_formatter() const;
        ArgumentParser &formatter(HelpFormatter formatter);

        /** @brief Builds help text. Nullopt uses the last help request flag. */
        ARGPARSE_NODISCARD std::string format_help(optional<bool> show_hidden = nullopt) const;
        ARGPARSE_NODISCARD std::string format_usage() const;

        template <typename... Names>
        Argument &add_argument(const Names &...names);

        ArgumentParser &add_subcommand(const std::string &name,
                                       const std::string &description = "");
        ArgumentParser &add_subcommand(std::initializer_list<std::string> names,
                                       const std::string &description = "");
        ArgumentParser &add_subcommand_alias(const std::string &alias,
                                             const std::string &canonical);
        ArgumentParser &require_subcommand(bool value = true);
        ArgumentParser &default_subcommand(std::string name);

        const Namespace &parse_args(int argc, char **argv);
        const Namespace &parse_known_args(int argc, char **argv);

        /** @brief Non-throwing parse wrapper. */
        ARGPARSE_NODISCARD ParseResult try_parse_args(int argc, char **argv);
        /** @brief Non-throwing permissive parse wrapper. */
        ARGPARSE_NODISCARD ParseResult try_parse_known_args(int argc, char **argv);

        //-- Tokens from anywhere ---------------------------------------------------
        // Every parse function also takes the tokens after the program name as
        // {"-j", "4", "file"}, a std::vector<std::string>, any range of strings
        // (std::span, std::array, ...), or a const argv:
        //     parser.parse_args({"-j", "4"});
        //     parser.try_parse_args(tokens);
#define ARGPARSE_TOKEN_OVERLOADS(Attr, Return, fn)                                                            \
    Attr Return fn(const std::vector<std::string> &tokens)                                                     \
    {                                                                                                          \
        detail::ArgvBuffer buffer(m_Program, tokens);                                                          \
        return fn(buffer.argc(), buffer.argv());                                                               \
    }                                                                                                          \
    Attr Return fn(std::initializer_list<const char *> tokens)                                                 \
    {                                                                                                          \
        return fn(detail::to_tokens(tokens));                                                                  \
    }                                                                                                          \
    template <typename Range, typename = typename std::enable_if<detail::is_token_range<Range>::value>::type> \
    Attr Return fn(const Range &tokens)                                                                        \
    {                                                                                                          \
        return fn(detail::to_tokens(tokens));                                                                  \
    }                                                                                                          \
    template <typename Argv, typename = typename std::enable_if<detail::is_const_argv<Argv>::value>::type>   \
    Attr Return fn(int argc, Argv argv)                                                                        \
    {                                                                                                          \
        return fn(argc, const_cast<char **>(static_cast<const char *const *>(argv)));                         \
    }

        /** @brief What try_parse() returns: the values, or why not. */
        using Parsed = expected<Namespace, ParseFailure>;

        /**
         * @brief Non-throwing parse that returns an expected. The Namespace is a
         * copy, so it stays valid when the parser is used again.
         *
         * @code
         * if (auto args = parser.try_parse(argc, argv))
         *     run(args->get<int>("jobs"));
         * else
         *     std::cerr << args.error().message << "\n";
         * @endcode
         */
        ARGPARSE_NODISCARD Parsed try_parse(int argc, char **argv)
        {
            const ParseResult result = try_parse_args(argc, argv);
            if (result)
            {
                return Parsed(*result);
            }
            return Parsed(unexpected<ParseFailure>(ParseFailure(result.code, result.message)));
        }
        ARGPARSE_TOKEN_OVERLOADS(, const Namespace &, parse_args)
        ARGPARSE_TOKEN_OVERLOADS(, const Namespace &, parse_known_args)
        ARGPARSE_TOKEN_OVERLOADS(ARGPARSE_NODISCARD, ParseResult, try_parse_args)
        ARGPARSE_TOKEN_OVERLOADS(ARGPARSE_NODISCARD, ParseResult, try_parse_known_args)
        ARGPARSE_TOKEN_OVERLOADS(ARGPARSE_NODISCARD, Parsed, try_parse)
#undef ARGPARSE_TOKEN_OVERLOADS

        /**
         * @brief Adds an option or operand described by an ArgSpec.
         *
         * @code
         * parser.add({.names = {"-j", "--jobs"}, .help = "parallel jobs", .default_value = "4"});
         * @endcode
         */
        Argument &add(const ArgSpec &spec)
        {
            Argument &argument = register_argument(spec.names);
            if (!spec.help.empty())
            {
                argument.help(spec.help);
            }
            if (!spec.metavar.empty())
            {
                argument.metavar(spec.metavar);
            }
            if (!spec.action.empty())
            {
                argument.action(spec.action);
            }
            if (!spec.nargs.empty())
            {
                if (spec.nargs.size() == 1 && (spec.nargs[0] == '?' || spec.nargs[0] == '*' || spec.nargs[0] == '+'))
                {
                    argument.nargs(spec.nargs[0]);
                }
                else
                {
                    std::size_t count = 0;
                    if (!detail::parse_integral(string_view(spec.nargs), count))
                    {
                        throw UsageError("ArgSpec nargs must be \"?\", \"*\", \"+\" or a count, not \"" +
                                         spec.nargs + "\"");
                    }
                    argument.nargs(Nargs::exactly(count));
                }
            }
            if (spec.default_value != nullptr)
            {
                argument.m_DefaultValues = {std::string(spec.default_value)};
            }
            if (!spec.env.empty())
            {
                argument.env(spec.env);
            }
            if (!spec.choices.empty())
            {
                argument.mutable_extras().choices = spec.choices;
            }
            if (spec.required)
            {
                argument.required();
            }
            if (spec.hidden)
            {
                argument.hidden();
            }
            if (spec.negatable)
            {
                argument.negatable();
            }
            if (spec.global)
            {
                argument.global();
            }
            return argument;
        }

        const std::vector<std::string> &unknown_args() const;
        const std::vector<std::string> &unknown_options() const;
        const std::vector<std::string> &unknown_positionals() const;
        UnknownArguments unknown() const;

        void print_help(std::ostream &stream = std::cout) const;
        void print_usage(std::ostream &stream = std::cout) const;
        /** @brief print_help() to a C stream: `parser.print_help(stderr)`. Uses std::print where there is one. */
        void print_help(std::FILE *stream) const { detail::write_text(stream, format_help()); }
        void print_usage(std::FILE *stream) const { detail::write_text(stream, format_usage()); }

        /** @brief Formats a parse error together with the usage line. */
        ARGPARSE_NODISCARD std::string format_error(const ArgumentError &error) const;

        std::string generate_completion_script(const std::string &shell) const;
        std::string generate_completion_script(Shell shell) const;

    private:
        /** @brief Entry of the option index; trivially copyable on purpose. */
        struct OptionKey
        {
            std::uint32_t hash;
            std::uint32_t name;     ///< Position in m_OptionKeys.
            std::uint32_t argument; ///< Position in m_Arguments.
        };

        struct UnknownEntry
        {
            std::size_t index;
            std::string text;
            bool positional;
        };

        using Subcommand = std::pair<std::string, std::unique_ptr<ArgumentParser>>;
        /** @brief Step 0 prepares a command; 1 and 2 fill one argument (see .cpp side). */
        using External = bool (*)(ArgumentParser &, Argument *, int);

        /** @brief Optional features; allocated only when one is used. */
        struct Hooks
        {
            std::vector<std::pair<detail::callback_for<ValueProvider>, bool>> sources; ///< source, above env
            std::string config_option;
            std::shared_ptr<const ConfigFile> config; ///< Loaded by the current parse.
            bool config_loaded = false;
            bool abbrev = false;
            bool posix = false;
            detail::callback_for<HelpRenderer> help_renderer;
            detail::callback_for<ErrorFormatter> error_formatter;
            detail::callback_for<CommandHandler> handler;
            std::string version;
            // Installed by the setters that need them, so a program that never
            // calls those does not link the code behind them.
            std::string (*render_help)(const ArgumentParser &, const detail::callback_for<HelpRenderer> &,
                                       optional<bool>) = nullptr;
            External external = nullptr;
        };

        struct FormatterSink;
        struct ModelSink;
        static void label(const Argument &arg, std::string &name, std::string &metavar);
        template <typename Sink>
        void describe(Sink &sink, bool include_hidden) const;
        static std::string render_model(const ArgumentParser &parser, const detail::callback_for<HelpRenderer> &renderer,
                                        optional<bool> show_hidden);
        static bool resolve_external(ArgumentParser &parser, Argument *arg, int step);
        External external_hook() const;
        bool has_sources() const { return external_hook() != nullptr; }

        Hooks &hooks();
        bool inherits(bool Hooks::*flag) const;
        bool has_global_option() const;
        bool apply_sources(Argument &arg, bool above_environment);
        const ConfigFile *config();
        Argument *resolve_option(string_view name, ArgumentParser *&owner, bool &negated,
                                 bool allow_unknown);
        static void negate(Argument &arg);
        int invoke(const Namespace &args, const Context *parent, std::ostream &out) const;

        static bool should_treat_as_optional(string_view token);
        static bool is_value_boundary(string_view token, const Argument &arg);
        static std::string argument_display(const Argument &arg);
        static std::string usage_display(const Argument &arg);
        Argument *try_lookup_option(string_view name);
        const OptionKey *find_option_key(string_view name, std::uint32_t hash) const;
        void index_option(const std::string &name, std::size_t index);
        std::string suggest_correction(const std::string &name) const;
        std::string suggest_subcommand(const std::string &name) const;
        Argument *find_argument(const std::string &name);
        const Argument *find_argument(const std::string &name) const;
        bool argument_supplied(const Argument &arg) const;

        // Error paths, kept out of line.
        [[noreturn]] void fail_unrecognized(string_view name) const;
        [[noreturn]] void fail_unknown_subcommand(const std::string &token) const;
        [[noreturn]] static void fail_missing_value(const char *what, const Argument &arg);
        [[noreturn]] static void fail_takes_no_value(const std::string &name);
        [[noreturn]] void fail_group(const ArgumentGroup &group, bool too_many) const;

        Argument &register_argument(std::vector<std::string> names);
        /** @brief What report() prints for a failure, and whether it goes to the output (true) or error stream. */
        std::string report_text(const ParseFailure &failure, bool &to_out);

        /** @brief After a successful parse: copies values into the bind() targets, subcommands included. */
        void apply_bindings()
        {
            if (m_PendingBindings)
            {
                for (Argument &argument : m_Arguments)
                {
                    if (argument.m_Bound)
                    {
                        const Argument::Extras &extras = argument.extras();
                        extras.bind_apply(extras.bind_target, m_Namespace, argument.dest());
                    }
                }
            }
            if (m_Active != nullptr && m_Active != this)
            {
                m_Active->apply_bindings();
            }
        }
        void apply_action(Argument &arg);
        void collect_option_values(Argument &arg, int &index, int argc, char **argv,
                                   const string_view *inline_value);
        void consume_long_option(string_view token, int &index, int argc,
                                 char **argv, bool allow_unknown);
        void consume_short_cluster(string_view token, int &index, int argc,
                                   char **argv, bool allow_unknown);
        void assign_positionals(char **argv, bool allow_unknown);
        void finalize_and_validate();
        void build_namespace();
        void layout_namespace();
        void reset_parse_state();
        void record_unknown(std::size_t index, std::string text, bool positional);
        void rebuild_unknown();
        void merge_unknown(const ArgumentParser &child, std::size_t offset);
        std::string synthesize_usage() const;
        std::string subcommand_display(const std::string &canonical) const;
        ArgumentParser *find_subcommand(string_view token, const std::string *&canonical);
        void parse_impl(int argc, char **argv, bool allow_unknown);

        std::string m_Usage;
        std::string m_Epilog;
        std::string m_Program;
        std::string m_Description;

        bool m_AddHelp{true};
        bool m_RequireSubcommand{false};
        bool m_HelpShowHidden{false};
        bool m_Posix{false}; ///< posix() in effect for the current parse.
        std::string m_DefaultSubcommand;
        std::string m_EnvPrefix;

        std::deque<Argument> m_Arguments;
        std::list<ArgumentGroup> m_Groups;
        std::vector<std::size_t> m_Positionals;
        std::vector<std::string> m_OptionKeys;         ///< Append-only.
        std::vector<OptionKey> m_OptionLookup;         ///< Sorted by hash.
        std::vector<Subcommand> m_Subcommands;         ///< Registration order.
        std::vector<std::pair<std::string, std::string>> m_SubcommandAliases; ///< alias, canonical
        std::vector<UnknownEntry> m_UnknownEntries;
        std::vector<std::string> m_UnknownArgs;
        std::vector<std::string> m_UnknownOptions;
        std::vector<std::string> m_UnknownPositionals;
        InteractiveCallback m_InteractiveHandler;
        std::unique_ptr<Hooks> m_Hooks;
        ArgumentParser *m_Parent{nullptr}; ///< Enclosing command.
        ArgumentParser *m_Active{nullptr}; ///< Subcommand the last parse entered.
        bool m_PendingBindings{false};     ///< An argument of the last parse has a bind() target.

        // Scratch buffers reused between parses. They point into argv and are
        // meaningless outside parse_impl().
        std::vector<string_view> m_ScratchValues;
        std::vector<int> m_ScratchPositionals;

        Namespace m_Namespace;
        std::vector<std::uint32_t> m_NamespaceSlots; ///< Argument -> entry.
        std::unique_ptr<Namespace> m_SpareNamespace; ///< Recycled between parses.
        HelpFormatter m_HelpFormatter;
    };

    using Formatter = HelpFormatter;
    using Argparser = ArgumentParser;
    using Color = HelpFormatter::Color;
    using Section = HelpFormatter::Section;
    using Alignment = HelpFormatter::Alignment;
    using ColorTheme = HelpFormatter::ColorTheme;

    //-----------------------------------------------------------------------------
    // [SECTION] Template definitions
    //-----------------------------------------------------------------------------

    template <typename... Names>
    inline ArgumentParser::Argument &ArgumentParser::add_argument(
        const Names &...names)
    {
        // Keep this a one-liner: it is instantiated once per combination of
        // string literal lengths.
        return register_argument(std::vector<std::string>{names...});
    }

    template <typename T>
    inline T ArgumentParser::Namespace::get(const std::string &name) const
    {
        const std::vector<std::string> &values = raw_values(name);
        if (values.empty())
        {
            throw ArgumentError("argument has no value: " + name,
                                ErrorCode::InvalidValue);
        }
        return detail::As<T>::get(values.front(), name);
    }

    template <typename T>
    inline std::vector<T> ArgumentParser::Namespace::getlist(
        const std::string &name) const
    {
        const std::vector<std::string> &values = raw_values(name);
        std::vector<T> result;
        result.reserve(values.size());
        for (const auto &value : values)
        {
            result.push_back(detail::As<T>::get(value, name));
        }
        return result;
    }

    template <typename T>
    inline optional<T> ArgumentParser::Namespace::get_if(
        const std::string &name) const
    {
        const Entry *entry = find(name);
        if (entry == nullptr || entry->values.empty())
        {
            return nullopt;
        }
        try
        {
            return detail::As<T>::try_get(entry->values.front());
        }
        catch (const std::exception &)
        {
            return nullopt;
        }
    }

    template <typename T>
    inline T ArgumentParser::Namespace::get_or(const std::string &name,
                                               T fallback) const
    {
        const Entry *entry = find(name);
        if (entry == nullptr || entry->values.empty())
        {
            return fallback;
        }
        return detail::As<T>::get(entry->values.front(), name);
    }

    template <typename... Names>
    inline ArgumentParser::Argument &ArgumentParser::ArgumentGroup::add_argument(
        const Names &...names)
    {
        auto &argument = m_Parser->add_argument(names...);
        m_ArgumentIndices.push_back(m_Parser->m_Arguments.size() - 1);
        return argument;
    }

    //-----------------------------------------------------------------------------
    // [SECTION] Typed<Options>: a parser whose values land in your struct
    //-----------------------------------------------------------------------------

    /**
     * @class Typed
     * @brief Declares options by pointer to member and returns your struct.
     *
     * @code
     * struct Options { int jobs = 4; std::string output = "out"; std::vector<std::string> include; bool verbose = false; };
     *
     * argparse::Typed<Options> cli("tool", "does things");
     * cli.add(&Options::jobs, "-j", "--jobs").help("parallel jobs");
     * cli.add(&Options::output, "-o", "--output");
     * cli.add(&Options::include, "-I", "--include").action("append");
     * cli.add(&Options::verbose, "-v", "--verbose").action("store_true");
     *
     * Options options = cli.parse(argc, argv);          // throws like parse_args()
     * auto result = cli.try_parse(argc, argv);          // expected<Options, ParseFailure>
     * @endcode
     *
     * The members of a default-constructed Options are the defaults: an option that
     * is absent leaves its member alone. Every parse starts from a fresh Options.
     * Options must be default-constructible and copy-assignable. A Typed can be
     * moved; the underlying ArgumentParser (groups, subcommands, formatters) is
     * reachable through parser().
     */
    template <typename Options, typename T>
    class Opt;

    namespace detail
    {
        /** @brief cli.add(each) for a list of opt() values. */
        template <typename Cli>
        void add_each(Cli &)
        {
        }
        template <typename Cli, typename First, typename... Rest>
        void add_each(Cli &cli, const First &first, const Rest &...rest)
        {
            cli.add(first);
            add_each(cli, rest...);
        }
    } // namespace detail

    template <typename Options>
    class Typed
    {
    public:
        using Argument = ArgumentParser::Argument;

        explicit Typed(std::string program = "", std::string description = "")
            : m_Parser(std::move(program), std::move(description)),
              m_Value(new Options()),
              m_Initial(*m_Value) {}

        ArgumentParser &parser() noexcept { return m_Parser; }
        const ArgumentParser &parser() const noexcept { return m_Parser; }

        /** @brief Adds an option or operand stored in `member`. Names as for add_argument(). */
        template <typename T, typename... Names>
        Argument &add(T Options::*member, const Names &...names)
        {
            return m_Parser.add_argument(names...).bind(m_Value.get()->*member);
        }
        /** @brief Same, described by an ArgSpec. */
        template <typename T>
        Argument &add(T Options::*member, const ArgSpec &spec)
        {
            return m_Parser.add(spec).bind(m_Value.get()->*member);
        }
        /** @brief Adds an option written with argparse::opt(). */
        template <typename T>
        Argument &add(const Opt<Options, T> &option)
        {
            return option.apply_to(*this);
        }
        /** @brief Adds a whole table of opt() values. */
        template <typename... Table>
        Typed &add_all(const Table &...table)
        {
            detail::add_each(*this, table...);
            return *this;
        }

        /** @brief Parses and returns the values; throws ArgumentError like parse_args(). */
        Options parse(int argc, char **argv)
        {
            reset();
            m_Parser.parse_args(argc, argv);
            return *m_Value;
        }
        Options parse(int argc, const char *const *argv)
        {
            return parse(argc, const_cast<char **>(argv));
        }
        Options parse(const std::vector<std::string> &tokens)
        {
            reset();
            m_Parser.parse_args(tokens);
            return *m_Value;
        }
        Options parse(std::initializer_list<const char *> tokens)
        {
            reset();
            m_Parser.parse_args(tokens);
            return *m_Value;
        }

        /** @brief Non-throwing parse: the values, or why not (help and version included). */
        ARGPARSE_NODISCARD expected<Options, ParseFailure> try_parse(int argc, char **argv)
        {
            reset();
            return wrap(m_Parser.try_parse_args(argc, argv));
        }
        ARGPARSE_NODISCARD expected<Options, ParseFailure> try_parse(int argc, const char *const *argv)
        {
            return try_parse(argc, const_cast<char **>(argv));
        }
        ARGPARSE_NODISCARD expected<Options, ParseFailure> try_parse(const std::vector<std::string> &tokens)
        {
            reset();
            return wrap(m_Parser.try_parse_args(tokens));
        }
        ARGPARSE_NODISCARD expected<Options, ParseFailure> try_parse(std::initializer_list<const char *> tokens)
        {
            reset();
            return wrap(m_Parser.try_parse_args(tokens));
        }

        ARGPARSE_NODISCARD std::string format_help() const { return m_Parser.format_help(); }
        void print_help(std::ostream &stream = std::cout) const { m_Parser.print_help(stream); }

    private:
        void reset() { *m_Value = m_Initial; }
        expected<Options, ParseFailure> wrap(const ArgumentParser::ParseResult &result) const
        {
            if (result)
            {
                return expected<Options, ParseFailure>(*m_Value);
            }
            return expected<Options, ParseFailure>(unexpected<ParseFailure>(ParseFailure(result.code, result.message)));
        }

        ArgumentParser m_Parser;
        std::unique_ptr<Options> m_Value; ///< Stable address: the bindings point here.
        Options m_Initial;
    };


    //-----------------------------------------------------------------------------
    // [SECTION] Declarative option table
    //-----------------------------------------------------------------------------

    /** @brief Program name, description and version for make_cli() and parse(). */
    struct About
    {
        std::string program;
        std::string description;
        std::string version; ///< Non-empty adds --version.

        /** @brief `{"tool", "what it does", "tool 1.0"}`: the last two are optional. */
        About(std::string program_name = "", std::string text = "", std::string version_text = "")
            : program(std::move(program_name)), description(std::move(text)), version(std::move(version_text)) {}
    };

    namespace detail
    {
        enum class OptKind : std::uint8_t
        {
            Value,  ///< --name VALUE
            Flag,   ///< --name, a bool member set to true
            Count,  ///< -vvv, an integer member counting the occurrences
            Append, ///< --name A --name B, a vector member
        };

        template <typename T>
        struct opt_default_kind
        {
            static constexpr OptKind value = OptKind::Value;
        };
        template <>
        struct opt_default_kind<bool>
        {
            static constexpr OptKind value = OptKind::Flag;
        };
        template <typename U, typename A>
        struct opt_default_kind<std::vector<U, A>>
        {
            static constexpr OptKind value = OptKind::Append;
        };

    } // namespace detail

    /**
     * @brief One option of a struct, as a value you can keep in a table. Make one with opt(), refine it
     * with the chainable setters (each returns a modified copy), add it to a Typed or give it to
     * make_cli() and parse().
     *
     * The kind follows the member's type: a bool is a flag, a std::vector repeats the option
     * (`-I a -I b`), anything else takes one value. A single name that does not start with '-' is an operand.
     */
    template <typename Options, typename T>
    class Opt
    {
    public:
        using Member = T Options::*;

        Opt(Member member, std::vector<std::string> names)
            : m_Member(member), m_Names(std::move(names)), m_Kind(detail::opt_default_kind<T>::value) {}

        Opt help(std::string text) const { return with([&](Opt &o) { o.m_Help = std::move(text); }); }
#if ARGPARSE_HAS_FORMAT
        /** @brief help() from a std::format string, checked when you compile: `.helpf("at most {} jobs", limit)`. */
        template <typename... Args>
        Opt helpf(std::format_string<Args...> pattern, Args &&...args) const
        {
            return help(std::format(pattern, std::forward<Args>(args)...));
        }
#endif
        Opt metavar(std::string text) const { return with([&](Opt &o) { o.m_Metavar = std::move(text); }); }
        /** @brief Text shown as the default and used if the member's own value is not wanted: "4". */
        Opt default_text(std::string text) const { return with([&](Opt &o) { o.m_Default = std::move(text); o.m_HasDefault = true; }); }
        Opt env(std::string variable) const { return with([&](Opt &o) { o.m_Env = std::move(variable); }); }
        Opt nargs(std::string pattern) const { return with([&](Opt &o) { o.m_Nargs = std::move(pattern); }); }
        Opt choices(std::vector<std::string> values) const { return with([&](Opt &o) { o.m_Choices = std::move(values); }); }
        Opt required(bool value = true) const { return with([&](Opt &o) { o.m_Required = value; }); }
        Opt hidden(bool value = true) const { return with([&](Opt &o) { o.m_Hidden = value; }); }
        Opt negatable(bool value = true) const { return with([&](Opt &o) { o.m_Negatable = value; }); }
        Opt global(bool value = true) const { return with([&](Opt &o) { o.m_Global = value; }); }
        /** @brief Counts occurrences into an integer member: -vvv gives 3. */
        Opt count() const
        {
            static_assert(std::is_integral<T>::value && !std::is_same<T, bool>::value,
                          "argparse::Opt::count() needs an integer member");
            return with([](Opt &o) { o.m_Kind = detail::OptKind::Count; });
        }
        /** @brief Repeats: --name a --name b. */
        Opt append() const { return with([](Opt &o) { o.m_Kind = detail::OptKind::Append; }); }
        /** @brief Takes one value, whatever the member's type. */
        Opt single() const { return with([](Opt &o) { o.m_Kind = detail::OptKind::Value; }); }
        /** @brief A check on each value, as for Argument::check(). */
        Opt check(Validator validator, std::string message = "") const
        {
            return with([&](Opt &o) { o.m_Checks.push_back(std::make_pair(std::move(validator), std::move(message))); });
        }

        /** @brief The member this option describes. */
        Member member() const { return m_Member; }

        /** @brief Registers this option on a Typed; returns the Argument for further settings. */
        ArgumentParser::Argument &apply_to(Typed<Options> &cli) const
        {
            ArgSpec spec = ArgSpec();
            spec.names = m_Names;
            spec.help = m_Help;
            spec.metavar = m_Metavar;
            spec.env = m_Env;
            spec.nargs = m_Nargs;
            spec.choices = m_Choices;
            spec.required = m_Required;
            spec.hidden = m_Hidden;
            spec.negatable = m_Negatable;
            spec.global = m_Global;
            if (m_HasDefault)
            {
                spec.default_value = m_Default.c_str();
            }
            const bool operand = m_Names.size() == 1 && !m_Names.front().empty() && m_Names.front()[0] != '-';
            switch (m_Kind)
            {
            case detail::OptKind::Flag:
                spec.action = "store_true";
                break;
            case detail::OptKind::Count:
                spec.action = "count";
                break;
            case detail::OptKind::Append:
                if (operand)
                {
                    if (spec.nargs.empty())
                    {
                        spec.nargs = "*"; // an operand list: `files...`
                    }
                }
                else
                {
                    spec.action = "append";
                }
                break;
            case detail::OptKind::Value:
                break;
            }
            ArgumentParser::Argument &argument = cli.add(m_Member, spec);
            for (std::size_t i = 0; i < m_Checks.size(); ++i)
            {
                argument.check(m_Checks[i].first, m_Checks[i].second);
            }
            return argument;
        }

    private:
        template <typename Change>
        Opt with(Change change) const
        {
            Opt copy(*this);
            change(copy);
            return copy;
        }

        Member m_Member;
        std::vector<std::string> m_Names;
        std::string m_Help, m_Metavar, m_Default, m_Env, m_Nargs;
        std::vector<std::string> m_Choices;
        std::vector<std::pair<Validator, std::string>> m_Checks;
        detail::OptKind m_Kind;
        bool m_Required = false, m_Hidden = false, m_Negatable = false, m_Global = false, m_HasDefault = false;
    };

    /**
     * @brief Describes the option stored in `member`: names, then settings.
     *
     * @code
     * argparse::opt(&Options::jobs, "-j", "--jobs").help("parallel jobs")
     * argparse::opt(&Options::verbose, "-v", "--verbose")       // a bool: a flag
     * argparse::opt(&Options::include, "-I", "--include")        // a vector: repeats
     * argparse::opt(&Options::input, "input").required()         // an operand
     * @endcode
     */
    template <typename Options, typename T, typename... Names>
    Opt<Options, T> opt(T Options::*member, const Names &...names)
    {
        static_assert(sizeof...(Names) >= 1, "argparse::opt() needs at least one name");
        return Opt<Options, T>(member, std::vector<std::string>{std::string(names)...});
    }

    /**
     * @brief A Typed<Options> built from a table of opt() values.
     *
     * @code
     * auto cli = argparse::make_cli<Options>(
     *     {"tool", "does things", "tool 1.0"},
     *     argparse::opt(&Options::jobs, "-j", "--jobs").help("parallel jobs"),
     *     argparse::opt(&Options::verbose, "-v", "--verbose"));
     * @endcode
     */
    template <typename Options, typename... Table>
    Typed<Options> make_cli(About about, const Table &...table)
    {
        Typed<Options> cli(about.program, about.description);
        if (!about.version.empty())
        {
            cli.parser().version(about.version);
        }
        cli.add_all(table...);
        return cli;
    }

    /**
     * @brief Declares the options, parses, and returns the filled struct or the reason it failed,
     * in one call. Help and version come back as a ParseFailure (is_request() is true). To print them
     * use parse_or_exit(), or make_cli() and ArgumentParser::report().
     *
     * @code
     * auto args = argparse::parse<Options>(argc, argv, {"tool", "does things"},
     *                                      argparse::opt(&Options::jobs, "-j", "--jobs"));
     * if (!args) { std::cerr << args.error().message << "\n"; return args.error().exit_code(); }
     * @endcode
     */
    template <typename Options, typename... Table>
    ARGPARSE_NODISCARD expected<Options, ParseFailure> parse(int argc, char **argv, About about, const Table &...table)
    {
        Typed<Options> cli = make_cli<Options>(std::move(about), table...);
        return cli.try_parse(argc, argv);
    }
    /**
     * @brief The shortest main(): declares, parses, and either returns the struct or prints what run()
     * would (help and version to stdout, a mistake to stderr) and exits with its status (0 or 2).
     *
     * @code
     * Options args = argparse::parse_or_exit<Options>(argc, argv, {"tool", "does things"},
     *                                                 argparse::opt(&Options::jobs, "-j", "--jobs"));
     * @endcode
     */
    template <typename Options, typename... Table>
    Options parse_or_exit(int argc, char **argv, About about, const Table &...table)
    {
        Typed<Options> cli = make_cli<Options>(std::move(about), table...);
        expected<Options, ParseFailure> result = cli.try_parse(argc, argv);
        if (!result)
        {
            std::exit(cli.parser().report(result.error()));
        }
        return std::move(*result);
    }

    template <typename Options, typename... Table>
    ARGPARSE_NODISCARD expected<Options, ParseFailure> parse(int argc, const char *const *argv, About about,
                                                             const Table &...table)
    {
        return parse<Options>(argc, const_cast<char **>(argv), std::move(about), table...);
    }
    template <typename Options, typename... Table>
    ARGPARSE_NODISCARD expected<Options, ParseFailure> parse(const std::vector<std::string> &tokens, About about,
                                                             const Table &...table)
    {
        Typed<Options> cli = make_cli<Options>(std::move(about), table...);
        return cli.try_parse(tokens);
    }

#if ARGPARSE_HAS_REFLECTION

    //-----------------------------------------------------------------------------
    // [SECTION] Static reflection (opt in, C++26)
    //-----------------------------------------------------------------------------

    /**
     * @namespace argparse::attr
     * @brief Annotations for the members of an options struct: `[[=argparse::attr::help("...")]]`.
     *
     * Annotations are read by reflect_cli(). Texts live inside the annotation, so each has a fixed
     * capacity (help 127 characters, name 47, metavar 31, environment variable 47, nargs 7); a longer
     * text is a compile error. Use them like this:
     *
     * @code
     * namespace a = argparse::attr;
     * struct Options {
     *     [[=a::help("worker threads"), =a::short_name('j'), =a::range(1, 64)]] int jobs = 4;
     *     [[=a::help("more output")]] bool verbose = false;
     *     std::string output_dir = "out";                       // --output-dir
     *     [[=a::positional, =a::help("files to read")]] std::vector<std::string> inputs;
     * };
     * @endcode
     */
    namespace attr
    {
        namespace detail_attr
        {
            template <std::size_t N>
            consteval void copy_text(char (&out)[N], const char *text)
            {
                std::size_t i = 0;
                for (; text[i] != '\0'; ++i)
                {
                    if (i + 1 >= N)
                    {
                        throw "argparse::attr: the text is longer than an annotation can hold";
                    }
                    out[i] = text[i];
                }
            }
        } // namespace detail_attr

        struct Help { char text[128]; };
        struct Name { char text[48]; };
        struct Metavar { char text[32]; };
        struct Env { char text[48]; };
        struct Nargs { char text[8]; };
        struct Short { char letter; };
        struct Range { double low; double high; };
        struct Positional {};
        struct Required {};
        struct Hidden {};
        struct Negatable {};
        struct Count {};
        struct Global {};
        struct Skip {};
        struct Named {};

        /** @brief The line shown in --help. */
        consteval Help help(const char *text) { Help value{}; detail_attr::copy_text(value.text, text); return value; }
        /** @brief The option's name, without dashes, when the member's name is not the one you want. */
        consteval Name name(const char *text) { Name value{}; detail_attr::copy_text(value.text, text); return value; }
        /** @brief The placeholder in usage: `--output FILE`. */
        consteval Metavar metavar(const char *text) { Metavar value{}; detail_attr::copy_text(value.text, text); return value; }
        /** @brief An environment variable that supplies the value when the option is not given. */
        consteval Env env(const char *text) { Env value{}; detail_attr::copy_text(value.text, text); return value; }
        /** @brief How many values: "+", "*", "?" or a number. */
        consteval Nargs nargs(const char *text) { Nargs value{}; detail_attr::copy_text(value.text, text); return value; }
        /** @brief The one-letter name: `-j`. */
        consteval Short short_name(char letter) { return Short{letter}; }
        /** @brief Accepts values from low to high (a number member). */
        consteval Range range(double low, double high) { return Range{low, high}; }

        /** @brief An operand, not an option. A vector member takes all that remain. */
        inline constexpr Positional positional{};
        /** @brief Must be given. */
        inline constexpr Required required{};
        /** @brief Not shown in --help. */
        inline constexpr Hidden hidden{};
        /** @brief A bool member also gets --no-name. */
        inline constexpr Negatable negatable{};
        /** @brief An integer member counts occurrences: -vvv. */
        inline constexpr Count count{};
        /** @brief Also accepted after a subcommand. */
        inline constexpr Global global{};
        /** @brief Leave this member out (also needed for bit-fields and const members). */
        inline constexpr Skip skip{};
        /** @brief On an enum: the enumerators are its names on the command line (kebab-case). */
        inline constexpr Named named{};
    } // namespace attr

    namespace detail
    {
        namespace refl
        {
            template <typename A>
            consteval bool has(std::meta::info item)
            {
                return !std::meta::annotations_of_with_type(item, ^^A).empty();
            }
            template <typename A>
            consteval A get(std::meta::info item)
            {
                return std::meta::extract<A>(std::meta::annotations_of_with_type(item, ^^A)[0]);
            }

            /** @brief output_dir, outputDir and OutputDir all become output-dir; HTTPServer becomes http-server. */
            inline std::string kebab(const char *id)
            {
                std::string out;
                const std::size_t length = std::char_traits<char>::length(id);
                for (std::size_t i = 0; i < length; ++i)
                {
                    const char c = id[i];
                    if (c == '_')
                    {
                        if (!out.empty() && out.back() != '-')
                        {
                            out += '-';
                        }
                        continue;
                    }
                    const bool upper = c >= 'A' && c <= 'Z';
                    if (upper)
                    {
                        const char before = i > 0 ? id[i - 1] : '\0';
                        const char after = i + 1 < length ? id[i + 1] : '\0';
                        const bool word_start = (before >= 'a' && before <= 'z') || (before >= '0' && before <= '9') ||
                                                ((before >= 'A' && before <= 'Z') && (after >= 'a' && after <= 'z'));
                        if (word_start && !out.empty() && out.back() != '-')
                        {
                            out += '-';
                        }
                        out += static_cast<char>(c - 'A' + 'a');
                    }
                    else
                    {
                        out += c;
                    }
                }
                while (!out.empty() && out.back() == '-')
                {
                    out.pop_back();
                }
                return out;
            }

            template <typename Options>
            consteval auto members()
            {
                return std::define_static_array(
                    std::meta::nonstatic_data_members_of(^^Options, std::meta::access_context::current()));
            }

            template <std::meta::info M>
            using member_type = std::remove_cv_t<std::remove_reference_t<typename[:std::meta::type_of(M):]>>;

            /** @brief The option for one member, built from its name, type and annotations. */
            template <typename Options, std::meta::info M>
            Opt<Options, member_type<M>> option_for()
            {
                using T = member_type<M>;
                static_assert(!std::meta::is_const(M) && !std::meta::is_bit_field(M),
                              "argparse: a const member or a bit-field cannot be an option; mark it [[=argparse::attr::skip]]");
                static_assert(std::meta::has_identifier(M), "argparse: an unnamed member cannot be an option");
                constexpr auto pointer = &[:M:];

                const std::string id = refl::kebab(std::meta::identifier_of(M).data());
                std::string name = id;
                if constexpr (has<attr::Name>(M))
                {
                    name = get<attr::Name>(M).text;
                }
                std::vector<std::string> names;
                if constexpr (has<attr::Positional>(M))
                {
                    names.push_back(name);
                }
                else
                {
                    if constexpr (has<attr::Short>(M))
                    {
                        names.push_back(std::string("-") + get<attr::Short>(M).letter);
                    }
                    if (name.size() == 1 && !has<attr::Name>(M) && names.empty())
                    {
                        names.push_back("-" + name); // a member called `v` is -v
                    }
                    else
                    {
                        names.push_back("--" + name);
                    }
                }

                Opt<Options, T> option(pointer, std::move(names));
                if constexpr (has<attr::Help>(M))
                {
                    option = option.help(get<attr::Help>(M).text);
                }
                if constexpr (has<attr::Metavar>(M))
                {
                    option = option.metavar(get<attr::Metavar>(M).text);
                }
                if constexpr (has<attr::Env>(M))
                {
                    option = option.env(get<attr::Env>(M).text);
                }
                if constexpr (has<attr::Nargs>(M))
                {
                    option = option.nargs(get<attr::Nargs>(M).text);
                }
                if constexpr (has<attr::Required>(M))
                {
                    option = option.required();
                }
                if constexpr (has<attr::Hidden>(M))
                {
                    option = option.hidden();
                }
                if constexpr (has<attr::Negatable>(M))
                {
                    option = option.negatable();
                }
                if constexpr (has<attr::Global>(M))
                {
                    option = option.global();
                }
                if constexpr (has<attr::Count>(M))
                {
                    option = option.count();
                }
                if constexpr (has<attr::Range>(M))
                {
                    static_assert(std::is_arithmetic<T>::value && !std::is_same<T, bool>::value,
                                  "argparse::attr::range() needs a number member");
                    constexpr attr::Range limits = get<attr::Range>(M);
                    option = option.check(validators::range<T>(static_cast<T>(limits.low), static_cast<T>(limits.high)));
                }
                return option;
            }

            /** @brief Applies `entry` when it describes the same member as `pointer`. */
            template <typename Options, typename U, typename P>
            bool apply_if_same(Typed<Options> &cli, const Opt<Options, U> &entry, P Options::*pointer, bool &used)
            {
                if constexpr (std::is_same<U, P>::value)
                {
                    if (entry.member() == pointer)
                    {
                        entry.apply_to(cli);
                        used = true;
                        return true;
                    }
                }
                return false;
            }
        } // namespace refl
    }     // namespace detail

    /**
     * @brief Names an enum's values from its enumerators, so `--level high` works with no table:
     * `Low`, `Medium` and `High` become "low", "medium" and "high" (PascalCase and snake_case turn into
     * kebab-case, and `[[=argparse::attr::name("x")]]` on an enumerator picks the text). Two ways to use it:
     *
     * @code
     * enum class [[=argparse::attr::named]] Level { Low, Medium, High };        // on the declaration
     *
     * enum class Mode { Fast, Safe };                                           // or from outside
     * template <> struct argparse::enum_names<Mode> : argparse::reflected_enum_names<Mode> {};
     * @endcode
     */
    template <typename E>
    struct reflected_enum_names
    {
        static_assert(std::is_enum<E>::value, "argparse::reflected_enum_names<E> needs an enum");
        static std::vector<std::pair<std::string, E>> values()
        {
            std::vector<std::pair<std::string, E>> out;
            template for (constexpr auto e : std::define_static_array(std::meta::enumerators_of(^^E)))
            {
                std::string text = detail::refl::kebab(std::meta::identifier_of(e).data());
                if constexpr (detail::refl::has<attr::Name>(e))
                {
                    text = detail::refl::get<attr::Name>(e).text;
                }
                out.emplace_back(std::move(text), [:e:]);
            }
            return out;
        }
    };

    /** @brief An enum declared with [[=argparse::attr::named]] is named without any further code. */
    template <typename E>
        requires(std::is_enum<E>::value && detail::refl::has<attr::Named>(^^E))
    struct enum_names<E, void> : reflected_enum_names<E>
    {
    };

    /**
     * @brief A Typed<Options> whose options are the public members of Options, in declaration order.
     *
     * Names come from the members (`output_dir` is `--output-dir`, a one-letter member is `-v`), the kind
     * from the type (a bool is a flag, a vector repeats), defaults from the members' own initial values,
     * and everything else from argparse::attr annotations. Entries of an opt() table replace the
     * reflected option for the same member, so you can reflect most of a struct and spell out the rest:
     *
     * @code
     * auto cli = argparse::reflect_cli<Options>({"tool", "does things", "tool 1.0"},
     *     argparse::opt(&Options::jobs, "-j", "--jobs").check(argparse::validators::range(1, 64)));
     * @endcode
     */
    template <typename Options, typename... Table>
    Typed<Options> reflect_cli(About about, const Table &...table)
    {
        Typed<Options> cli = make_cli<Options>(std::move(about));
        bool used[sizeof...(Table) + 1] = {};
        template for (constexpr auto m : detail::refl::members<Options>())
        {
            if constexpr (!detail::refl::has<attr::Skip>(m))
            {
                using T = detail::refl::member_type<m>;
                constexpr T Options::*pointer = &[:m:];
                bool replaced = false;
                std::size_t index = 0;
                ((replaced = detail::refl::apply_if_same(cli, table, pointer, used[index++]) || replaced), ...);
                if (!replaced)
                {
                    detail::refl::option_for<Options, m>().apply_to(cli);
                }
            }
        }
        std::size_t index = 0;
        (void)index;
        ((used[index++] ? void() : void(table.apply_to(cli))), ...);
        return cli;
    }

    /** @brief reflect_cli() and parse in one call; see parse(). */
    template <typename Options, typename... Table>
    ARGPARSE_NODISCARD expected<Options, ParseFailure> reflect_parse(int argc, char **argv, About about,
                                                                     const Table &...table)
    {
        return reflect_cli<Options>(std::move(about), table...).try_parse(argc, argv);
    }
    template <typename Options, typename... Table>
    ARGPARSE_NODISCARD expected<Options, ParseFailure> reflect_parse(int argc, const char *const *argv, About about,
                                                                     const Table &...table)
    {
        return reflect_parse<Options>(argc, const_cast<char **>(argv), std::move(about), table...);
    }
    template <typename Options, typename... Table>
    ARGPARSE_NODISCARD expected<Options, ParseFailure> reflect_parse(const std::vector<std::string> &tokens, About about,
                                                                     const Table &...table)
    {
        return reflect_cli<Options>(std::move(about), table...).try_parse(tokens);
    }

    /** @brief reflect_cli(), parse, and exit with the usual output for help, version and mistakes; see parse_or_exit(). */
    template <typename Options, typename... Table>
    Options reflect_parse_or_exit(int argc, char **argv, About about, const Table &...table)
    {
        Typed<Options> cli = reflect_cli<Options>(std::move(about), table...);
        expected<Options, ParseFailure> result = cli.try_parse(argc, argv);
        if (!result)
        {
            std::exit(cli.parser().report(result.error()));
        }
        return std::move(*result);
    }

#endif // ARGPARSE_HAS_REFLECTION

#if ARGPARSE_HAS_SCHEMA

    //-----------------------------------------------------------------------------
    // [SECTION] Compile-time schema (opt-in, C++17)
    //-----------------------------------------------------------------------------

    /**
     * @namespace argparse::cx
     * @brief A parser whose options are described at compile time.
     *
     * Where ArgumentParser builds its option tables at run time, a cx::Schema is a
     * constant: names, types, defaults and checks are fixed by the compiler, which
     * also rejects a bad schema (duplicate names and the like). Parsing then is one
     * pass over argv, with no heap allocation and no exceptions:
     *
     *  - values stay views into argv, numbers are converted as they are read;
     *  - results live in a Result object on the caller's stack, sized at compile
     *    time; options that can repeat keep their values in an arena inside it;
     *  - each option is handled by code specialised for its type, with no virtual
     *    calls and no std::function.
     *
     * @code
     * enum Opt { Verbose, Jobs, Output, Files };
     * constexpr auto cli = argparse::cx::schema(
     *     argparse::cx::count("-v", "--verbose"),
     *     argparse::cx::value<int>("-j", "--jobs").fallback(4),
     *     argparse::cx::value<std::string_view>("-o", "--output").required(),
     *     argparse::cx::rest("files"));
     *
     * int main(int argc, char **argv) {
     *     auto args = cli.parse(argc, argv);
     *     if (!args) { char text[256]; args.format_error(text, sizeof text); ... }
     *     int jobs = args.get<Jobs>();
     *     for (std::string_view file : args.get<Files>()) ...
     * }
     * @endcode
     *
     * Options are read back by position (an unscoped enum names them, or
     * `cli.index("--jobs")` finds the position while compiling). Values and lists
     * point into argv, so they are valid as long as argv is.
     *
     * Syntax: -x, -xyz clusters, -j4, -j 4, -j=4, --name value, --name=value,
     * "--" ending the options, "-" and negative numbers as operands, operands and
     * options in any order. Every occurrence of a value is converted as it is read,
     * so a bad value is an error even if a later one would replace it, and
     * "--name=" and "-n=" give an empty value.
     *
     * What it leaves to ArgumentParser: subcommands, abbreviated or negated long
     * options, environment and file sources, mutually exclusive groups, choices
     * (use parse_with()) and several errors per run (only the first is reported).
     * Values that need an owner, such as std::string, stay string_views; copy
     * them if they must outlive argv.
     */
    namespace cx
    {
        /** @brief What an option is. */
        enum class Kind : std::uint8_t
        {
            Flag,       ///< -v: true when present.
            Count,      ///< -v -v: how many times.
            Help,       ///< -h: stops parsing; see Result::help_requested().
            Value,      ///< -j 4: one value, the last one wins.
            Multi,      ///< -I a -I b: every value, in order.
            Positional, ///< One operand, in declaration order.
            Rest        ///< All remaining operands.
        };

        constexpr bool is_list(Kind kind) noexcept { return kind == Kind::Multi || kind == Kind::Rest; }
        constexpr bool is_positional(Kind kind) noexcept
        {
            return kind == Kind::Positional || kind == Kind::Rest;
        }
        constexpr bool takes_value(Kind kind) noexcept
        {
            return kind == Kind::Value || kind == Kind::Multi;
        }

        /**
         * Reaching one of these while a schema is evaluated at compile time stops the
         * build, and the function's name is the reason. At run time (a schema that
         * is not constexpr) they print the reason and abort.
         */
        namespace schema_error
        {
            [[noreturn]] inline void fail(const char *reason)
            {
                std::fputs("argparse::cx schema error: ", stderr);
                std::fputs(reason, stderr);
                std::fputc('\n', stderr);
                std::abort();
            }
#define ARGPARSE_CX_SCHEMA_ERROR(name, text) \
    [[noreturn]] inline void name() { fail(text); }
            ARGPARSE_CX_SCHEMA_ERROR(option_name_must_be_dash_x_or_dash_dash_name, "option names are -x or --name")
            ARGPARSE_CX_SCHEMA_ERROR(option_has_two_short_names, "an option has two short names")
            ARGPARSE_CX_SCHEMA_ERROR(option_has_two_long_names, "an option has two long names")
            ARGPARSE_CX_SCHEMA_ERROR(option_has_no_name, "an option has no name")
            ARGPARSE_CX_SCHEMA_ERROR(duplicate_option_name, "two options share a name")
            ARGPARSE_CX_SCHEMA_ERROR(positional_after_rest, "nothing can follow rest()")
            ARGPARSE_CX_SCHEMA_ERROR(more_than_one_rest, "only one rest() is allowed")
            ARGPARSE_CX_SCHEMA_ERROR(required_positional_after_optional_one, "a required positional follows an optional one")
            ARGPARSE_CX_SCHEMA_ERROR(required_option_has_a_fallback, "an option is required and has a fallback")
            ARGPARSE_CX_SCHEMA_ERROR(custom_type_needs_parse_with, "a value of a custom type needs parse_with()")
            ARGPARSE_CX_SCHEMA_ERROR(no_option_has_that_name, "index(): no option or operand has that name")
#undef ARGPARSE_CX_SCHEMA_ERROR
        } // namespace schema_error

        /** @brief The short (-x) and long (--name) spelling of an option. */
        struct Names
        {
            string_view short_name{};
            string_view long_name{};

            constexpr Names() = default;
            constexpr Names(string_view first, string_view second = string_view())
            {
                assign(first);
                assign(second);
                if (short_name.empty() && long_name.empty())
                {
                    schema_error::option_has_no_name();
                }
            }
            /** @brief Name to show in messages: the long one when there is one. */
            constexpr string_view display() const noexcept
            {
                return long_name.empty() ? short_name : long_name;
            }

        private:
            constexpr void assign(string_view name)
            {
                if (name.empty())
                {
                    return;
                }
                if (name.size() == 2 && name[0] == '-' && name[1] != '-')
                {
                    if (!short_name.empty())
                    {
                        schema_error::option_has_two_short_names();
                    }
                    short_name = name;
                }
                else if (name.size() >= 3 && name[0] == '-' && name[1] == '-')
                {
                    if (!long_name.empty())
                    {
                        schema_error::option_has_two_long_names();
                    }
                    long_name = name;
                }
                else
                {
                    schema_error::option_name_must_be_dash_x_or_dash_dash_name();
                }
            }
        };

        namespace detail_cx
        {
            template <typename T>
            struct always_false : std::false_type
            {
            };

            /** @brief Types that parse without a custom function. */
            template <typename T>
            constexpr bool builtin_value()
            {
                return std::is_same<T, string_view>::value || std::is_arithmetic<T>::value ||
                       std::is_enum<T>::value;
            }

            constexpr bool equals_lower(string_view text, const char *lower) noexcept
            {
                std::size_t i = 0;
                for (; i < text.size(); ++i)
                {
                    const char c = text[i] >= 'A' && text[i] <= 'Z' ? static_cast<char>(text[i] - 'A' + 'a') : text[i];
                    if (lower[i] == '\0' || c != lower[i])
                    {
                        return false;
                    }
                }
                return lower[i] == '\0';
            }

            template <typename T>
            T strto(const char *text, char **end) noexcept
            {
                if constexpr (std::is_same<T, float>::value)
                {
                    return std::strtof(text, end);
                }
                else if constexpr (std::is_same<T, double>::value)
                {
                    return std::strtod(text, end);
                }
                else
                {
                    return std::strtold(text, end);
                }
            }

            /**
             * @brief Plain decimal ("1", "-2.5", "1e3"), inf and nan, like
             * std::from_chars. Never allocates: where the library has no
             * floating from_chars the text is copied to the stack for strtod.
             */
            template <typename T>
            bool parse_float(string_view text, T &out) noexcept
            {
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
                return argparse::detail::parse_floating<T>(text, out);
#else
                if (!text.empty() && text.front() == '+')
                {
                    text.remove_prefix(1);
                }
                const bool negative = !text.empty() && text.front() == '-';
                const string_view magnitude = text.substr(negative ? 1 : 0);
                if (!argparse::detail::is_unsigned_decimal(magnitude))
                {
                    const bool infinite = equals_lower(magnitude, "inf") || equals_lower(magnitude, "infinity");
                    if (!infinite && !equals_lower(magnitude, "nan"))
                    {
                        return false;
                    }
                    const T special = infinite ? std::numeric_limits<T>::infinity() : std::numeric_limits<T>::quiet_NaN();
                    out = negative ? -special : special;
                    return true;
                }
                char buffer[64];
                if (text.size() >= sizeof buffer)
                {
                    return false;
                }
                // strtod reads the decimal point of the current locale.
                const char *const point = std::localeconv()->decimal_point;
                if (point[0] == '\0' || point[1] != '\0')
                {
                    return false;
                }
                for (std::size_t i = 0; i < text.size(); ++i)
                {
                    buffer[i] = text[i] == '.' ? point[0] : text[i];
                }
                buffer[text.size()] = '\0';
                char *end = nullptr;
                errno = 0;
                const T value = strto<T>(buffer, &end);
                if (end != buffer + text.size() || errno == ERANGE)
                {
                    return false;
                }
                out = value;
                return true;
#endif
            }

            /** @brief Text to a value, without allocating. */
            template <typename T>
            bool convert(string_view text, T &out, bool (*custom)(string_view, T &)) noexcept
            {
                if (custom != nullptr)
                {
                    return custom(text, out);
                }
                if constexpr (std::is_same<T, string_view>::value)
                {
                    out = text;
                    return true;
                }
                else if constexpr (std::is_same<T, bool>::value)
                {
                    if (text == "1" || equals_lower(text, "true") || equals_lower(text, "yes") || equals_lower(text, "on"))
                    {
                        out = true;
                        return true;
                    }
                    if (text == "0" || equals_lower(text, "false") || equals_lower(text, "no") || equals_lower(text, "off"))
                    {
                        out = false;
                        return true;
                    }
                    return false;
                }
                else if constexpr (std::is_same<T, char>::value)
                {
                    if (text.size() != 1)
                    {
                        return false;
                    }
                    out = text[0];
                    return true;
                }
                else if constexpr (std::is_enum<T>::value)
                {
                    typename std::underlying_type<T>::type raw{};
                    if (!argparse::detail::parse_integral(text, raw))
                    {
                        return false;
                    }
                    out = static_cast<T>(raw);
                    return true;
                }
                else if constexpr (std::is_integral<T>::value)
                {
                    return argparse::detail::parse_integral(text, out);
                }
                else if constexpr (std::is_floating_point<T>::value)
                {
                    return parse_float(text, out);
                }
                else
                {
                    return false; // a custom type without parse_with(); rejected by Schema
                }
            }

            /** @brief What an option stores. */
            template <typename T>
            struct ScalarSlot
            {
                T value{};
                bool provided = false;
            };
            // An enumerator, not a namespace-scope constexpr: that has internal linkage, and a
            // function that uses it would expose a TU-local entity when the header is wrapped in a module.
            enum : std::uint32_t { kNull = 0xFFFFFFFFu };
            struct ListSlot
            {
                std::uint32_t head = kNull;
                std::uint32_t tail = kNull;
                std::uint32_t size = 0;
            };

            /** @brief [next offset][value], packed; both are moved with memcpy. */
            template <typename T>
            struct ListNode
            {
                static constexpr std::size_t value_offset = sizeof(std::uint32_t);
                static constexpr std::size_t size = value_offset + sizeof(T);
            };

            template <Kind K, typename T>
            using SlotFor = typename std::conditional<is_list(K), ListSlot, ScalarSlot<T>>::type;
        } // namespace detail_cx

        /**
         * @brief One option or operand. Build it with flag(), count(), help(),
         * value<T>(), multi<T>(), positional<T>() or rest(), then refine with the
         * member functions, each of which returns an adjusted copy.
         */
        template <Kind K, typename T>
        struct Opt
        {
            static_assert(std::is_trivially_copyable<T>::value && std::is_default_constructible<T>::value,
                          "cx values must be plain data; use std::string_view, not std::string");
            using value_type = T;
            static constexpr Kind kind = K;

            Names names{};
            string_view operand{}; ///< Name of a positional.
            string_view help_text{};
            string_view meta_text{};
            T fallback_value{};
            bool (*parser)(string_view, T &) = nullptr;
            bool has_fallback = false;
            bool is_required = false;
            bool hyphen_values = false;

            constexpr Opt help(string_view text) const
            {
                Opt copy = *this;
                copy.help_text = text;
                return copy;
            }
            /** @brief Placeholder shown for the value in help ("N" in "--jobs N"). */
            constexpr Opt meta(string_view text) const
            {
                Opt copy = *this;
                copy.meta_text = text;
                return copy;
            }
            /** @brief Value when the option is absent. */
            constexpr Opt fallback(T value) const
            {
                static_assert(K == Kind::Value || K == Kind::Positional, "only value() and positional() have a fallback");
                Opt copy = *this;
                copy.fallback_value = value;
                copy.has_fallback = true;
                return copy;
            }
            constexpr Opt required(bool value = true) const
            {
                static_assert(K != Kind::Flag && K != Kind::Count && K != Kind::Help, "flags cannot be required");
                Opt copy = *this;
                copy.is_required = value;
                return copy;
            }
            /** @brief Replaces the built-in conversion; return false to reject the text. */
            constexpr Opt parse_with(bool (*function)(string_view, T &)) const
            {
                static_assert(K == Kind::Value || K == Kind::Multi || K == Kind::Positional,
                              "only options with values convert text");
                Opt copy = *this;
                copy.parser = function;
                return copy;
            }
            /**
             * @brief Takes the next token as the value whatever it looks like, even "-x"
             * or "--" (as getopt does). Without this a value may not start with '-',
             * except for negative numbers; --name=value always works.
             */
            constexpr Opt allow_hyphen_values(bool value = true) const
            {
                static_assert(K == Kind::Value || K == Kind::Multi, "only options with values take hyphen values");
                Opt copy = *this;
                copy.hyphen_values = value;
                return copy;
            }
        };

        namespace detail_cx
        {
            template <Kind K, typename T>
            constexpr Opt<K, T> named(string_view first, string_view second)
            {
                Opt<K, T> option;
                option.names = Names(first, second);
                return option;
            }
            template <Kind K, typename T>
            constexpr Opt<K, T> operand(string_view name)
            {
                Opt<K, T> option;
                option.operand = name;
                return option;
            }
        } // namespace detail_cx

        /** @brief A switch: true when present. */
        constexpr Opt<Kind::Flag, bool> flag(string_view first, string_view second = string_view())
        {
            return detail_cx::named<Kind::Flag, bool>(first, second);
        }
        /** @brief A switch that counts its occurrences (-vvv is 3). */
        constexpr Opt<Kind::Count, unsigned> count(string_view first, string_view second = string_view())
        {
            return detail_cx::named<Kind::Count, unsigned>(first, second);
        }
        /** @brief -h/--help: parsing stops and Result::help_requested() is true. */
        constexpr Opt<Kind::Help, bool> help(string_view first = "-h", string_view second = "--help")
        {
            return detail_cx::named<Kind::Help, bool>(first, second);
        }
        /** @brief An option with one value; if given more than once the last wins. */
        template <typename T>
        constexpr Opt<Kind::Value, T> value(string_view first, string_view second = string_view())
        {
            return detail_cx::named<Kind::Value, T>(first, second);
        }
        /** @brief An option that may repeat; get<I>() is the list of its values. */
        template <typename T>
        constexpr Opt<Kind::Multi, T> multi(string_view first, string_view second = string_view())
        {
            return detail_cx::named<Kind::Multi, T>(first, second);
        }
        /** @brief An operand; operands are assigned in declaration order. */
        template <typename T = string_view>
        constexpr Opt<Kind::Positional, T> positional(string_view name)
        {
            return detail_cx::operand<Kind::Positional, T>(name);
        }
        /** @brief Every operand left over; get<I>() is the list. Must be the last operand. */
        constexpr Opt<Kind::Rest, string_view> rest(string_view name)
        {
            return detail_cx::operand<Kind::Rest, string_view>(name);
        }

        /** @brief The values of an option that can repeat, in the order given. */
        template <typename T>
        class ListView
        {
            using Node = detail_cx::ListNode<T>;

        public:
            class iterator
            {
            public:
                using iterator_category = std::forward_iterator_tag;
                using value_type = T;
                using difference_type = std::ptrdiff_t;
                using pointer = const T *;
                using reference = T;

                iterator(const unsigned char *arena, std::uint32_t offset) noexcept
                    : m_Arena(arena), m_Offset(offset) {}
                T operator*() const noexcept
                {
                    T value;
                    std::memcpy(&value, m_Arena + m_Offset + Node::value_offset, sizeof(T));
                    return value;
                }
                iterator &operator++() noexcept
                {
                    std::memcpy(&m_Offset, m_Arena + m_Offset, sizeof m_Offset);
                    return *this;
                }
                iterator operator++(int) noexcept
                {
                    iterator before = *this;
                    ++*this;
                    return before;
                }
                friend bool operator==(const iterator &lhs, const iterator &rhs) noexcept
                {
                    return lhs.m_Offset == rhs.m_Offset;
                }
                friend bool operator!=(const iterator &lhs, const iterator &rhs) noexcept
                {
                    return lhs.m_Offset != rhs.m_Offset;
                }

            private:
                const unsigned char *m_Arena;
                std::uint32_t m_Offset;
            };

            ListView(const unsigned char *arena, std::uint32_t head, std::uint32_t size) noexcept
                : m_Arena(arena), m_Head(head), m_Size(size) {}
            iterator begin() const noexcept { return iterator(m_Arena, m_Head); }
            iterator end() const noexcept { return iterator(m_Arena, detail_cx::kNull); }
            std::size_t size() const noexcept { return m_Size; }
            bool empty() const noexcept { return m_Size == 0; }
            T front() const noexcept { return *begin(); }
            /** @brief Walks the list: O(index). */
            T operator[](std::size_t index) const noexcept
            {
                iterator it = begin();
                while (index-- > 0)
                {
                    ++it;
                }
                return *it;
            }

        private:
            const unsigned char *m_Arena;
            std::uint32_t m_Head;
            std::uint32_t m_Size;
        };

        /** @brief What went wrong, as views into argv and the schema. */
        struct Status
        {
            ErrorCode code = ErrorCode::None;
            string_view option{}; ///< Option or operand concerned.
            string_view token{};  ///< Offending argv token or value.
            char letter = '\0';   ///< Unknown letter in a -abc cluster.
        };

        /**
         * @class Result
         * @brief What Schema::parse() returns: the status and every value.
         * @tparam ArenaBytes Space for the values of repeating options; zero when
         * the schema has none. Running out of it is a parse error.
         */
        template <typename SchemaType, std::size_t ArenaBytes>
        class Result
        {
        public:
            /** @brief True when parsing succeeded (help requested counts as not). */
            explicit operator bool() const noexcept { return m_Status.code == ErrorCode::None; }
            ErrorCode code() const noexcept { return m_Status.code; }
            const Status &status() const noexcept { return m_Status; }
            bool help_requested() const noexcept { return m_Status.code == ErrorCode::HelpRequested; }

            /**
             * @brief Writes the message (like "unrecognized argument: --x") into
             * buffer, truncated and NUL-terminated; returns its length.
             */
            std::size_t format_error(char *buffer, std::size_t capacity) const noexcept
            {
                std::size_t length = 0;
                const auto put = [&](string_view text)
                {
                    for (const char c : text)
                    {
                        if (capacity != 0 && length < capacity - 1) // no wrap-around, unlike `length + 1 < capacity`
                        {
                            buffer[length] = c;
                        }
                        ++length;
                    }
                };
                switch (m_Status.code)
                {
                case ErrorCode::UnknownOption:
                    put("unrecognized argument: ");
                    if (m_Status.letter != '\0')
                    {
                        const char dash_letter[2] = {'-', m_Status.letter};
                        put(string_view(dash_letter, 2));
                    }
                    else
                    {
                        put(m_Status.token);
                    }
                    break;
                case ErrorCode::UnknownPositional:
                    put("unrecognized positional argument: ");
                    put(m_Status.token);
                    break;
                case ErrorCode::MissingValue:
                    put("argument requires a value: ");
                    put(m_Status.option);
                    break;
                case ErrorCode::MissingRequired:
                    put("required argument missing: ");
                    put(m_Status.option);
                    break;
                case ErrorCode::InvalidValue:
                    if (m_Status.token.empty() && !m_Status.option.empty())
                    {
                        put("argument '");
                        put(m_Status.option);
                        put("' does not take a value");
                    }
                    else
                    {
                        put("invalid value for argument '");
                        put(m_Status.option);
                        put("': ");
                        put(m_Status.token);
                    }
                    break;
                case ErrorCode::HelpRequested:
                    put("help requested");
                    break;
                case ErrorCode::None:
                    break;
                default:
                    put("no room to keep more values of '");
                    put(m_Status.option);
                    put("'");
                    break;
                }
                if (capacity > 0)
                {
                    buffer[length < capacity ? length : capacity - 1] = '\0';
                }
                return length;
            }

            /**
             * @brief The value of option I: its type for value<T>() and
             * positional<T>(), bool for flags, unsigned for count(), and a
             * ListView for multi<T>() and rest().
             */
            template <std::size_t I>
            auto get() const noexcept
            {
                using O = typename SchemaType::template Option<I>;
                const auto &slot = std::get<I>(m_Slots);
                if constexpr (is_list(O::kind))
                {
                    return ListView<typename O::value_type>(m_Arena, slot.head, slot.size);
                }
                else
                {
                    return slot.value;
                }
            }
            /** @brief True when the option or operand was given on the command line. */
            template <std::size_t I>
            bool provided() const noexcept
            {
                using O = typename SchemaType::template Option<I>;
                const auto &slot = std::get<I>(m_Slots);
                if constexpr (is_list(O::kind))
                {
                    return slot.size != 0;
                }
                else if constexpr (O::kind == Kind::Count)
                {
                    return slot.value != 0;
                }
                else
                {
                    return slot.provided;
                }
            }

            /** @brief Bytes of the arena in use. */
            std::size_t arena_used() const noexcept { return m_Used; }
            static constexpr std::size_t arena_capacity() noexcept { return ArenaBytes; }

        private:
            friend SchemaType;
            using Slots = typename SchemaType::Slots;

            explicit Result(const SchemaType &schema) noexcept : m_Slots(schema.initial_slots()) {}

            bool fail(ErrorCode code, string_view option, string_view token, char letter = '\0') noexcept
            {
                m_Status.code = code;
                m_Status.option = option;
                m_Status.token = token;
                m_Status.letter = letter;
                return false;
            }

            template <typename T>
            bool push(detail_cx::ListSlot &slot, const T &value) noexcept
            {
                using Node = detail_cx::ListNode<T>;
                const std::size_t start = m_Used;
                if (Node::size > ArenaBytes - start)
                {
                    return false;
                }
                m_Used = start + Node::size;
                const std::uint32_t offset = static_cast<std::uint32_t>(start);
                const std::uint32_t none = detail_cx::kNull;
                std::memcpy(m_Arena + start, &none, sizeof none);
                std::memcpy(m_Arena + start + Node::value_offset, &value, sizeof(T));
                if (slot.tail == detail_cx::kNull)
                {
                    slot.head = offset;
                }
                else
                {
                    std::memcpy(m_Arena + slot.tail, &offset, sizeof offset);
                }
                slot.tail = offset;
                ++slot.size;
                return true;
            }

            Slots m_Slots;
            Status m_Status;
            std::size_t m_Cursor = 0; ///< Next positional operand.
            std::size_t m_Used = 0;
            unsigned char m_Arena[ArenaBytes != 0 ? ArenaBytes : 1]; // only bytes written by push() are read
        };

        /**
         * @class Schema
         * @brief The options of a program; see the example at the top of this section.
         */
        template <typename... Options>
        class Schema
        {
        public:
            static constexpr std::size_t size = sizeof...(Options);
            template <std::size_t I>
            using Option = typename std::tuple_element<I, std::tuple<Options...>>::type;
            using Slots = std::tuple<detail_cx::SlotFor<Options::kind, typename Options::value_type>...>;
            /**
             * @brief Arena size parse() uses unless told otherwise: room for about
             * two hundred string values when the schema has a list, none otherwise.
             */
            static constexpr std::size_t default_arena = (is_list(Options::kind) || ...) ? 4096 : 0;

            constexpr explicit Schema(Options... options) : m_Options(options...) { validate(); }

            template <std::size_t I>
            constexpr const Option<I> &option() const noexcept
            {
                return std::get<I>(m_Options);
            }

            /**
             * @brief Reads argv in one pass. argv[0] is skipped. Never throws and
             * never allocates; values refer to argv.
             */
            template <std::size_t ArenaBytes = default_arena>
            Result<Schema, ArenaBytes> parse(int argc, const char *const *argv) const noexcept;

            /**
             * @brief Position of the option or operand with that name ("-j",
             * "--jobs" or an operand's name). In a constant expression a name
             * that does not exist stops the build:
             * `args.get<cli.index("--jobs")>()`.
             */
            constexpr std::size_t index(string_view name) const
            {
                std::size_t found = size;
                find(name, found, std::index_sequence_for<Options...>{});
                if (found == size)
                {
                    schema_error::no_option_has_that_name();
                }
                return found;
            }

            /**
             * @brief Calls out(string_view) any number of times with the usage line
             * and a line per option, in the layout ArgumentParser prints.
             */
            template <typename Out>
            void write_help(Out &&out, string_view program, string_view description = string_view()) const
            {
                write_usage(out, program);
                if (!description.empty())
                {
                    out("\n");
                    out(description);
                    out("\n");
                }
                std::size_t column = 0;
                widest(column, std::index_sequence_for<Options...>{});
                column = column < kMaxColumn ? column : kMaxColumn;
                constexpr bool has_options = (!is_positional(Options::kind) || ...);
                constexpr bool has_operands = (is_positional(Options::kind) || ...);
                if constexpr (has_options)
                {
                    out("\noptional arguments:\n");
                    write_rows(out, column, false, std::index_sequence_for<Options...>{});
                }
                if constexpr (has_operands)
                {
                    out("\npositional arguments:\n");
                    write_rows(out, column, true, std::index_sequence_for<Options...>{});
                }
            }
            /** @brief Calls out(string_view) with the "usage: ..." line only. */
            template <typename Out>
            void write_usage(Out &&out, string_view program) const
            {
                out("usage: ");
                out(program);
                write_usage_items(out, false, std::index_sequence_for<Options...>{});
                write_usage_items(out, true, std::index_sequence_for<Options...>{});
                out("\n");
            }
            /** @brief write_help() to a C stream. */
            void print_help(std::FILE *stream, string_view program, string_view description = string_view()) const
            {
                write_help([stream](string_view text) { std::fwrite(text.data(), 1, text.size(), stream); },
                           program, description);
            }
            void print_usage(std::FILE *stream, string_view program) const
            {
                write_usage([stream](string_view text) { std::fwrite(text.data(), 1, text.size(), stream); },
                            program);
            }

        private:
            template <typename S, std::size_t B>
            friend class Result;
            enum class Step : std::uint8_t
            {
                NoMatch,
                Next,     ///< Applied; a short cluster may go on.
                Consumed, ///< Applied and took the rest of the token or the next one.
                Stop      ///< Error or help request; see the result.
            };

            //-- schema checks ------------------------------------------------------
            static constexpr std::size_t name_slots = 2 * size + 1;

            constexpr void validate() const
            {
                std::array<string_view, name_slots> names{};
                std::size_t used = 0;
                bool seen_rest = false;
                bool seen_optional_operand = false;
                validate_each(names, used, seen_rest, seen_optional_operand, std::index_sequence_for<Options...>{});
            }
            template <std::size_t... Is>
            constexpr void validate_each(std::array<string_view, name_slots> &names, std::size_t &used,
                                         bool &seen_rest, bool &seen_optional_operand,
                                         std::index_sequence<Is...>) const
            {
                (validate_one<Is>(names, used, seen_rest, seen_optional_operand), ...);
            }
            template <std::size_t I>
            constexpr void validate_one(std::array<string_view, name_slots> &names, std::size_t &used,
                                        bool &seen_rest, bool &seen_optional_operand) const
            {
                using O = Option<I>;
                const O &option = std::get<I>(m_Options);
                if (option.is_required && option.has_fallback)
                {
                    schema_error::required_option_has_a_fallback();
                }
                if constexpr (!detail_cx::builtin_value<typename O::value_type>() &&
                              (O::kind == Kind::Value || O::kind == Kind::Multi || O::kind == Kind::Positional))
                {
                    if (option.parser == nullptr)
                    {
                        schema_error::custom_type_needs_parse_with();
                    }
                }
                if constexpr (is_positional(O::kind))
                {
                    if (seen_rest)
                    {
                        if constexpr (O::kind == Kind::Rest)
                        {
                            schema_error::more_than_one_rest();
                        }
                        else
                        {
                            schema_error::positional_after_rest();
                        }
                    }
                    if (option.is_required)
                    {
                        if (seen_optional_operand)
                        {
                            schema_error::required_positional_after_optional_one();
                        }
                    }
                    else if constexpr (O::kind != Kind::Rest)
                    {
                        seen_optional_operand = true;
                    }
                    if constexpr (O::kind == Kind::Rest)
                    {
                        seen_rest = true;
                    }
                }
                else
                {
                    for (const string_view name : {option.names.short_name, option.names.long_name})
                    {
                        if (name.empty())
                        {
                            continue;
                        }
                        for (std::size_t i = 0; i < used; ++i)
                        {
                            if (names[i] == name)
                            {
                                schema_error::duplicate_option_name();
                            }
                        }
                        names[used++] = name;
                    }
                }
            }
            //-- initial values -----------------------------------------------------
            template <std::size_t I>
            constexpr auto initial_slot() const
            {
                using O = Option<I>;
                detail_cx::SlotFor<O::kind, typename O::value_type> slot{};
                if constexpr (!is_list(O::kind))
                {
                    if (std::get<I>(m_Options).has_fallback)
                    {
                        slot.value = std::get<I>(m_Options).fallback_value;
                    }
                }
                return slot;
            }
            template <std::size_t... Is>
            constexpr Slots initial_slots_impl(std::index_sequence<Is...>) const
            {
                return Slots(initial_slot<Is>()...);
            }
            constexpr Slots initial_slots() const
            {
                return initial_slots_impl(std::index_sequence_for<Options...>{});
            }

            //-- the state machine --------------------------------------------------
            /** @brief "-x" and "--name" start options; "-", "-5" and "-.5" do not. */
            static bool looks_like_option(string_view token) noexcept
            {
                if (token.size() < 2 || token[0] != '-')
                {
                    return false;
                }
                const char second = token[1];
                if ((second >= '0' && second <= '9') || second == '.')
                {
                    return !argparse::detail::is_negative_number_token(token);
                }
                return true;
            }

            /** @brief Long names always start with "--", so compare from the third character. */
            static bool same_long_name(string_view mine, string_view given) noexcept
            {
                return mine.size() == given.size() && mine[2] == given[2] &&
                       std::memcmp(mine.data(), given.data(), mine.size()) == 0;
            }

            template <typename R, std::size_t I>
            bool store(R &result, string_view text) const noexcept
            {
                using O = Option<I>;
                using T = typename O::value_type;
                const O &option = std::get<I>(m_Options);
                T parsed{};
                if (!detail_cx::convert<T>(text, parsed, option.parser))
                {
                    return result.fail(ErrorCode::InvalidValue,
                                       is_positional(O::kind) ? option.operand : option.names.display(), text);
                }
                auto &slot = std::get<I>(result.m_Slots);
                if constexpr (is_list(O::kind))
                {
                    if (!result.push(slot, parsed))
                    {
                        return result.fail(ErrorCode::Usage,
                                           is_positional(O::kind) ? option.operand : option.names.display(), text);
                    }
                }
                else
                {
                    slot.value = parsed;
                    slot.provided = true;
                }
                return true;
            }

            /**
             * @brief Applies option I. `attached` is what follows the name in the
             * same token: the value after '=' (`explicit_value`), or the rest of a
             * short cluster. A switch ignores the latter and rejects the former.
             */
            template <typename R, std::size_t I>
            Step apply(R &result, const string_view *attached, bool explicit_value, int &index, int argc,
                       const char *const *argv) const noexcept
            {
                using O = Option<I>;
                const O &option = std::get<I>(m_Options);
                const string_view display = option.names.display();
                auto &slot = std::get<I>(result.m_Slots);
                if constexpr (takes_value(O::kind))
                {
                    string_view text;
                    if (attached != nullptr)
                    {
                        text = *attached;
                    }
                    else
                    {
                        if (index + 1 >= argc)
                        {
                            result.fail(ErrorCode::MissingValue, display, string_view());
                            return Step::Stop;
                        }
                        const string_view next = argv[index + 1] != nullptr ? string_view(argv[index + 1]) : string_view();
                        if (!option.hyphen_values && (next == "--" || looks_like_option(next)))
                        {
                            result.fail(ErrorCode::MissingValue, display, string_view());
                            return Step::Stop;
                        }
                        text = next;
                        ++index;
                    }
                    return store<R, I>(result, text) ? Step::Consumed : Step::Stop;
                }
                else
                {
                    if (attached != nullptr && explicit_value)
                    {
                        result.fail(ErrorCode::InvalidValue, display, string_view());
                        return Step::Stop;
                    }
                    if constexpr (O::kind == Kind::Count)
                    {
                        ++slot.value;
                    }
                    else
                    {
                        slot.value = true;
                    }
                    slot.provided = true;
                    if constexpr (O::kind == Kind::Help)
                    {
                        result.fail(ErrorCode::HelpRequested, display, string_view());
                        return Step::Stop;
                    }
                    return Step::Next;
                }
            }

            template <typename R, std::size_t I = 0>
            Step dispatch_long(R &result, string_view name, const string_view *attached, bool explicit_value,
                               int &index, int argc, const char *const *argv) const noexcept
            {
                if constexpr (I == size)
                {
                    return Step::NoMatch;
                }
                else
                {
                    if constexpr (!is_positional(Option<I>::kind))
                    {
                        const string_view mine = std::get<I>(m_Options).names.long_name;
                        if (!mine.empty() && same_long_name(mine, name))
                        {
                            return apply<R, I>(result, attached, explicit_value, index, argc, argv);
                        }
                    }
                    return dispatch_long<R, I + 1>(result, name, attached, explicit_value, index, argc, argv);
                }
            }

            template <typename R, std::size_t I = 0>
            Step dispatch_short(R &result, char letter, const string_view *attached, bool explicit_value,
                                int &index, int argc, const char *const *argv) const noexcept
            {
                if constexpr (I == size)
                {
                    return Step::NoMatch;
                }
                else
                {
                    if constexpr (!is_positional(Option<I>::kind))
                    {
                        const string_view mine = std::get<I>(m_Options).names.short_name;
                        if (!mine.empty() && mine[1] == letter)
                        {
                            return apply<R, I>(result, attached, explicit_value, index, argc, argv);
                        }
                    }
                    return dispatch_short<R, I + 1>(result, letter, attached, explicit_value, index, argc, argv);
                }
            }

            template <typename R>
            bool parse_long(R &result, string_view token, int &index, int argc, const char *const *argv) const noexcept
            {
                const std::size_t equals = token.find('=');
                const string_view name = token.substr(0, equals);
                string_view value;
                const string_view *attached = nullptr;
                if (equals != string_view::npos)
                {
                    value = token.substr(equals + 1);
                    attached = &value;
                }
                const Step step = dispatch_long<R>(result, name, attached, attached != nullptr, index, argc, argv);
                if (step == Step::NoMatch)
                {
                    return result.fail(ErrorCode::UnknownOption, name, token);
                }
                return step != Step::Stop;
            }

            template <typename R>
            bool parse_cluster(R &result, string_view token, int &index, int argc, const char *const *argv) const noexcept
            {
                // -vj4 is -v -j 4; -j=4 and -j 4 work too. A switch lets the cluster go on;
                // an option with a value takes the rest of the token, or else the next one.
                for (std::size_t position = 1; position < token.size(); ++position)
                {
                    string_view rest = token.substr(position + 1);
                    const bool equals = !rest.empty() && rest.front() == '=';
                    if (equals)
                    {
                        rest.remove_prefix(1);
                    }
                    const string_view *attached = (equals || !rest.empty()) ? &rest : nullptr;
                    const Step step = dispatch_short<R>(result, token[position], attached, equals, index, argc, argv);
                    if (step == Step::NoMatch)
                    {
                        return result.fail(ErrorCode::UnknownOption, token, token, token[position]);
                    }
                    if (step != Step::Next) // Stop (see the result) or Consumed (the rest of the token was a value)
                    {
                        return step == Step::Consumed;
                    }
                }
                return true;
            }

            template <typename R, std::size_t I = 0>
            bool place(R &result, string_view token, std::size_t ordinal = 0) const noexcept
            {
                if constexpr (I == size)
                {
                    return result.fail(ErrorCode::UnknownPositional, string_view(), token);
                }
                else
                {
                    using O = Option<I>;
                    if constexpr (is_positional(O::kind))
                    {
                        if (ordinal == result.m_Cursor)
                        {
                            if (!store<R, I>(result, token))
                            {
                                return false;
                            }
                            if constexpr (O::kind == Kind::Positional)
                            {
                                ++result.m_Cursor;
                            }
                            return true;
                        }
                        return place<R, I + 1>(result, token, ordinal + 1);
                    }
                    else
                    {
                        return place<R, I + 1>(result, token, ordinal);
                    }
                }
            }

            template <typename R, std::size_t... Is>
            bool check_required(R &result, std::index_sequence<Is...>) const noexcept
            {
                return (check_one<R, Is>(result) && ...);
            }
            template <typename R, std::size_t I>
            bool check_one(R &result) const noexcept
            {
                using O = Option<I>;
                const O &option = std::get<I>(m_Options);
                if (!option.is_required)
                {
                    return true;
                }
                if (!result.template provided<I>())
                {
                    return result.fail(ErrorCode::MissingRequired,
                                       is_positional(O::kind) ? option.operand : option.names.display(), string_view());
                }
                return true;
            }

            //-- lookup by name -----------------------------------------------------
            template <std::size_t I>
            constexpr bool named(string_view name) const noexcept
            {
                const auto &option = std::get<I>(m_Options);
                if constexpr (is_positional(Option<I>::kind))
                {
                    return option.operand == name;
                }
                else
                {
                    return (!option.names.short_name.empty() && option.names.short_name == name) ||
                           (!option.names.long_name.empty() && option.names.long_name == name);
                }
            }
            template <std::size_t I>
            constexpr bool note(string_view name, std::size_t &found) const noexcept
            {
                if (named<I>(name))
                {
                    found = I;
                    return true;
                }
                return false;
            }
            template <std::size_t... Is>
            constexpr void find(string_view name, std::size_t &found, std::index_sequence<Is...>) const noexcept
            {
                (void)(note<Is>(name, found) || ...);
            }

            //-- help ---------------------------------------------------------------
            /** @brief Help text starts at most this far in (plus the 2-space indent and gap). */
            static constexpr std::size_t kMaxColumn = 28;

            /** @brief Value placeholder: meta() if given, else the long name in capitals. */
            static string_view metavar(string_view given, const Names &names, char (&buffer)[40]) noexcept
            {
                if (!given.empty())
                {
                    return given;
                }
                string_view source = names.long_name.empty() ? names.short_name : names.long_name;
                while (!source.empty() && source.front() == '-')
                {
                    source.remove_prefix(1);
                }
                const std::size_t length = source.size() < sizeof buffer ? source.size() : sizeof buffer;
                for (std::size_t i = 0; i < length; ++i)
                {
                    const char c = source[i];
                    buffer[i] = c == '-' ? '_' : (c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c);
                }
                return string_view(buffer, length);
            }

            template <typename Out>
            static void pad(Out &out, std::size_t count)
            {
                static const char spaces[] = "                                ";
                while (count > 0)
                {
                    const std::size_t chunk = count < sizeof spaces - 1 ? count : sizeof spaces - 1;
                    out(string_view(spaces, chunk));
                    count -= chunk;
                }
            }

            /** @brief "-j, --jobs JOBS" or an operand's name. */
            template <std::size_t I, typename Out>
            void write_left(Out &out) const
            {
                using O = Option<I>;
                const O &option = std::get<I>(m_Options);
                if constexpr (is_positional(O::kind))
                {
                    out(option.operand);
                }
                else
                {
                    bool first = true;
                    for (const string_view name : {option.names.short_name, option.names.long_name})
                    {
                        if (!name.empty())
                        {
                            if (!first)
                            {
                                out(", ");
                            }
                            out(name);
                            first = false;
                        }
                    }
                    if constexpr (takes_value(O::kind))
                    {
                        char buffer[40];
                        out(" ");
                        out(metavar(option.meta_text, option.names, buffer));
                    }
                }
            }
            template <std::size_t I>
            std::size_t left_size() const
            {
                std::size_t width = 0;
                auto count = [&width](string_view text) { width += text.size(); };
                write_left<I>(count);
                return width;
            }
            template <std::size_t... Is>
            void widest(std::size_t &column, std::index_sequence<Is...>) const
            {
                ((column = column < left_size<Is>() ? left_size<Is>() : column), ...);
            }

            template <std::size_t I, typename Out>
            void write_row(Out &out, std::size_t column, bool operands) const
            {
                using O = Option<I>;
                if (is_positional(O::kind) != operands)
                {
                    return;
                }
                const O &option = std::get<I>(m_Options);
                string_view text = option.help_text;
                if constexpr (O::kind == Kind::Help)
                {
                    if (text.empty())
                    {
                        text = "show this help message and exit";
                    }
                }
                out("  ");
                write_left<I>(out);
                if (!text.empty())
                {
                    const std::size_t width = left_size<I>();
                    if (width <= column)
                    {
                        pad(out, column - width + 2);
                    }
                    else
                    {
                        out("\n");
                        pad(out, column + 4);
                    }
                    out(text);
                }
                out("\n");
            }
            template <typename Out, std::size_t... Is>
            void write_rows(Out &out, std::size_t column, bool operands, std::index_sequence<Is...>) const
            {
                (write_row<Is>(out, column, operands), ...);
            }

            /** @brief [--jobs JOBS], --output OUTPUT, [files ...] */
            template <std::size_t I, typename Out>
            void write_usage_item(Out &out, bool operands) const
            {
                using O = Option<I>;
                if (is_positional(O::kind) != operands)
                {
                    return;
                }
                const O &option = std::get<I>(m_Options);
                out(" ");
                if constexpr (is_positional(O::kind))
                {
                    if (option.is_required)
                    {
                        out(option.operand);
                        if constexpr (O::kind == Kind::Rest)
                        {
                            out(" [");
                            out(option.operand);
                            out(" ...]");
                        }
                    }
                    else
                    {
                        out("[");
                        out(option.operand);
                        out(O::kind == Kind::Rest ? " ...]" : "]");
                    }
                }
                else
                {
                    if (!option.is_required)
                    {
                        out("[");
                    }
                    out(option.names.long_name.empty() ? option.names.short_name : option.names.long_name);
                    if constexpr (takes_value(O::kind))
                    {
                        char buffer[40];
                        out(" ");
                        out(metavar(option.meta_text, option.names, buffer));
                    }
                    if (!option.is_required)
                    {
                        out("]");
                    }
                }
            }
            template <typename Out, std::size_t... Is>
            void write_usage_items(Out &out, bool operands, std::index_sequence<Is...>) const
            {
                (void)operands; // unused by an empty schema
                (write_usage_item<Is>(out, operands), ...);
            }

            std::tuple<Options...> m_Options;
        };

        /** @brief Builds a Schema. Evaluate it in a constexpr variable to have it checked at build time. */
        template <typename... Options>
        constexpr Schema<Options...> schema(Options... options)
        {
            return Schema<Options...>(options...);
        }

        template <typename... Options>
        template <std::size_t ArenaBytes>
        Result<Schema<Options...>, ArenaBytes> Schema<Options...>::parse(int argc, const char *const *argv) const noexcept
        {
            using R = Result<Schema, ArenaBytes>;
            R result(*this);
            bool options_done = false;
            for (int index = 1; index < argc; ++index)
            {
                const string_view token = argv[index] != nullptr ? string_view(argv[index]) : string_view();
                if (!options_done && looks_like_option(token))
                {
                    if (token == "--")
                    {
                        options_done = true;
                        continue;
                    }
                    const bool ok = token[1] == '-' ? parse_long(result, token, index, argc, argv)
                                                    : parse_cluster(result, token, index, argc, argv);
                    if (!ok)
                    {
                        return result;
                    }
                    continue;
                }
                if (!place<R>(result, token))
                {
                    return result;
                }
            }
            check_required(result, std::index_sequence_for<Options...>{});
            return result;
        }

    } // namespace cx

#endif // ARGPARSE_HAS_SCHEMA

#if !defined(ARGPARSE_DECLARATIONS_ONLY) || defined(ARGPARSE_IMPLEMENTATION)

    //-----------------------------------------------------------------------------
    // [SECTION] HelpFormatter definitions
    //-----------------------------------------------------------------------------

    ARGPARSE_INLINE HelpFormatter::ColorTheme HelpFormatter::ColorTheme::nord()
    {
        ColorTheme theme;
        theme.usage_color = Color::Cyan;
        theme.option_color = Color::Blue;
        theme.heading_color = Color::Bold;
        theme.section_color = Color::Cyan;
        theme.metavar_color = Color::Yellow;
        return theme;
    }

    ARGPARSE_INLINE HelpFormatter::ColorTheme HelpFormatter::ColorTheme::monokai()
    {
        ColorTheme theme;
        theme.usage_color = Color::Magenta;
        theme.option_color = Color::Green;
        theme.heading_color = Color::Bold;
        theme.section_color = Color::Magenta;
        theme.metavar_color = Color::Yellow;
        return theme;
    }

    ARGPARSE_INLINE HelpFormatter::ColorTheme HelpFormatter::ColorTheme::dracula()
    {
        ColorTheme theme;
        theme.usage_color = Color::Magenta;
        theme.option_color = Color::Cyan;
        theme.heading_color = Color::Bold;
        theme.section_color = Color::Magenta;
        theme.metavar_color = Color::Yellow;
        return theme;
    }

    ARGPARSE_INLINE void HelpFormatter::Table::add_row(std::vector<std::string> columns)
    {
        m_Rows.push_back(std::move(columns));
    }

    ARGPARSE_INLINE std::string HelpFormatter::Table::format(const Alignment &align) const
    {
        if (m_Rows.empty())
        {
            return "";
        }

        std::size_t columns = 0;
        for (const auto &row : m_Rows)
        {
            columns = (std::max)(columns, row.size());
        }

        std::vector<std::size_t> widths(columns, 0);
        for (const auto &row : m_Rows)
        {
            for (std::size_t i = 0; i < row.size(); ++i)
            {
                widths[i] = (std::max)(widths[i], visible_length(row[i]));
            }
        }

        std::ostringstream stream;
        const std::string indent(align.indent_size, align.indent_char);
        for (const auto &row : m_Rows)
        {
            stream << indent;
            for (std::size_t i = 0; i < row.size(); ++i)
            {
                stream << row[i];
                if (i + 1 < row.size())
                {
                    const std::size_t used = visible_length(row[i]);
                    const std::size_t padding =
                        widths[i] > used ? widths[i] - used + 2 : 2;
                    stream << std::string(padding, ' ');
                }
            }
            stream << "\n";
        }
        return stream.str();
    }

    ARGPARSE_INLINE HelpFormatter::HelpFormatter(std::size_t width,
                                        const std::string &prog_name)
        : m_Width(width == 0 ? get_terminal_width() : width),
          m_Program(prog_name),
          m_Format(supports_color() ? Format::Colored : Format::Plain)
    {
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::program(const std::string &name)
    {
        m_Program = name;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::usage(const std::string &usage)
    {
        m_Usage = usage;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::epilog(const std::string &epilog)
    {
        m_Epilog = epilog;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::description(const std::string &description)
    {
        m_Description = description;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::prefix_info(const std::string &info)
    {
        m_PrefixInfo = info;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::suffix_info(const std::string &info)
    {
        m_SuffixInfo = info;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::width(std::size_t width)
    {
        m_Width = width == 0 ? get_terminal_width() : width;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::format(Format format)
    {
        m_Format = format;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::alignment(const Alignment &align)
    {
        m_Alignment = align;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::use_color(bool enable)
    {
        m_Theme.enabled = enable;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::color_theme(const ColorTheme &theme)
    {
        m_Theme = theme;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::line_separator(const std::string &separator)
    {
        m_LineSeparator = separator;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::line_separator(char sep, int width)
    {
        m_LineSeparator = std::string(width > 0 ? static_cast<std::size_t>(width) : 0, sep);
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &HelpFormatter::sort_sections(bool sort)
    {
        m_SortSections = sort;
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter::Section &HelpFormatter::add_section(
        const std::string &title, const std::string &description, Section::Type type)
    {
        m_Sections.emplace_back(title, description, type);
        return m_Sections.back();
    }

    ARGPARSE_INLINE HelpFormatter::Section &HelpFormatter::get_section(
        const std::string &title, const std::string &description, Section::Type type)
    {
        for (auto &section : m_Sections)
        {
            if (section.title() == title)
            {
                return section;
            }
        }
        return add_section(title, description, type);
    }

    ARGPARSE_INLINE const std::string &HelpFormatter::program() const { return m_Program; }
    ARGPARSE_INLINE std::size_t HelpFormatter::width() const { return m_Width; }
    ARGPARSE_INLINE HelpFormatter::ColorTheme &HelpFormatter::color_theme() { return m_Theme; }
    ARGPARSE_INLINE const HelpFormatter::ColorTheme &HelpFormatter::color_theme() const { return m_Theme; }
    ARGPARSE_INLINE HelpFormatter::Alignment &HelpFormatter::alignment() { return m_Alignment; }
    ARGPARSE_INLINE const HelpFormatter::Alignment &HelpFormatter::alignment() const { return m_Alignment; }
    ARGPARSE_INLINE const std::string &HelpFormatter::usage() const { return m_Usage; }
    ARGPARSE_INLINE const std::string &HelpFormatter::epilog() const { return m_Epilog; }
    ARGPARSE_INLINE const std::string &HelpFormatter::description() const { return m_Description; }

    ARGPARSE_INLINE std::size_t HelpFormatter::visible_length(const std::string &text)
    {
        return detail::visible_length(text);
    }

    ARGPARSE_INLINE bool HelpFormatter::supports_color()
    {
        const char *no_color = std::getenv("NO_COLOR");
        if (no_color != nullptr)
        {
            return false;
        }
        const char *force = std::getenv("CLICOLOR_FORCE");
        if (force != nullptr && std::string(force) != "0")
        {
            return true;
        }
        const char *clicolor = std::getenv("CLICOLOR");
        if (clicolor != nullptr && std::string(clicolor) == "0")
        {
            return false;
        }
#if defined(_WIN32)
        return _isatty(_fileno(stdout)) != 0;
#else
        return isatty(STDOUT_FILENO) != 0;
#endif
    }

    ARGPARSE_INLINE std::size_t HelpFormatter::get_terminal_width()
    {
        static const std::size_t cached = []() -> std::size_t
        {
            const char *columns = std::getenv("COLUMNS");
            if (columns != nullptr)
            {
                const int parsed = std::atoi(columns);
                if (parsed > 0)
                {
                    return static_cast<std::size_t>(parsed);
                }
            }
#if defined(_WIN32)
            CONSOLE_SCREEN_BUFFER_INFO info{};
            if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info))
            {
                const int width = info.srWindow.Right - info.srWindow.Left + 1;
                if (width > 0)
                {
                    return static_cast<std::size_t>(width);
                }
            }
#else
            winsize size{};
            if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0)
            {
                return static_cast<std::size_t>(size.ws_col);
            }
#endif
            return static_cast<std::size_t>(80);
        }();

        return cached;
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_help() const
    {
        if (m_Format == Format::Markdown)
        {
            return format_help_markdown();
        }

        std::ostringstream stream;
        if (!m_PrefixInfo.empty())
        {
            stream << m_PrefixInfo << "\n";
        }

        const std::string usage_text = m_Usage.empty() ? m_Program : m_Usage;
        if (!usage_text.empty())
        {
            stream << format_colored("usage: ", get_color_for_format(Color::Green))
                   << usage_text << "\n\n";
        }

        if (!m_Description.empty())
        {
            stream << wrap_text(m_Description, 0) << "\n\n";
        }

        if (!m_LineSeparator.empty())
        {
            stream << m_LineSeparator << "\n";
        }

        std::vector<const Section *> sections;
        sections.reserve(m_Sections.size());
        for (const auto &section : m_Sections)
        {
            if (section.visible())
            {
                sections.push_back(&section);
            }
        }
        if (m_SortSections)
        {
            std::stable_sort(sections.begin(), sections.end(),
                             [](const Section *lhs, const Section *rhs)
                             { return lhs->title() < rhs->title(); });
        }
        for (const Section *section : sections)
        {
            stream << format_section(*section);
        }

        if (!m_LineSeparator.empty() && !m_Epilog.empty())
        {
            stream << m_LineSeparator << "\n";
        }

        const auto ensure_blank_line = [&stream]()
        {
            const std::string current = stream.str();
            if (current.empty())
            {
                return;
            }
            if (current.size() >= 2 &&
                current[current.size() - 1] == '\n' &&
                current[current.size() - 2] == '\n')
            {
                return;
            }
            stream << (current.back() == '\n' ? "\n" : "\n\n");
        };

        if (!m_Epilog.empty())
        {
            ensure_blank_line();
            stream << wrap_text(m_Epilog, 0) << "\n";
        }
        if (!m_SuffixInfo.empty())
        {
            ensure_blank_line();
            stream << m_SuffixInfo << "\n";
        }
        return stream.str();
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_help_markdown() const
    {
        std::ostringstream stream;
        if (!m_PrefixInfo.empty())
        {
            stream << m_PrefixInfo << "\n\n";
        }
        if (!m_Program.empty())
        {
            stream << "# " << m_Program << "\n\n";
        }
        if (!m_Description.empty())
        {
            stream << m_Description << "\n\n";
        }

        const std::string usage_text = m_Usage.empty() ? m_Program : m_Usage;
        if (!usage_text.empty())
        {
            stream << "## Usage\n\n```text\nusage: " << usage_text
                   << "\n```\n\n";
        }

        std::vector<const Section *> sections;
        for (const auto &section : m_Sections)
        {
            if (section.visible())
            {
                sections.push_back(&section);
            }
        }
        if (m_SortSections)
        {
            std::stable_sort(sections.begin(), sections.end(),
                             [](const Section *lhs, const Section *rhs)
                             { return lhs->title() < rhs->title(); });
        }
        for (const Section *section : sections)
        {
            stream << format_section_markdown(*section);
        }

        if (!m_Epilog.empty())
        {
            stream << m_Epilog << "\n\n";
        }
        if (!m_SuffixInfo.empty())
        {
            stream << m_SuffixInfo << "\n";
        }
        return stream.str();
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_usage() const
    {
        std::ostringstream stream;
        stream << format_colored("usage: ", get_color_for_format(Color::Green));
        stream << (m_Usage.empty() ? m_Program : m_Usage) << "\n";
        return stream.str();
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_section(const Section &section) const
    {
        std::ostringstream stream;
        if (!section.title().empty())
        {
            const Color heading = (m_Format == Format::Compact)
                                      ? Color::Default
                                      : m_Theme.heading_color;
            stream << format_colored(section.title() + ":", heading) << "\n";
        }
        if (!section.description().empty())
        {
            stream << wrap_text(section.description(), m_Alignment.indent_size)
                   << "\n\n";
        }
        for (const auto &item : section.m_Items)
        {
            stream << format_item(item) << "\n";
        }
        for (const auto &example : section.m_Examples)
        {
            stream << format_example(example) << "\n";
        }
        for (const auto &text : section.m_Texts)
        {
            stream << wrap_text(text, m_Alignment.indent_size) << "\n";
        }
        stream << "\n";
        return stream.str();
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_section_markdown(
        const Section &section) const
    {
        std::ostringstream stream;
        if (!section.title().empty())
        {
            stream << "## " << section.title() << "\n\n";
        }
        if (!section.description().empty())
        {
            stream << section.description() << "\n\n";
        }
        for (const auto &item : section.m_Items)
        {
            stream << "- `" << item.option;
            if (!item.metavar.empty())
            {
                stream << " " << item.metavar;
            }
            stream << "`";
            if (item.required)
            {
                stream << " *(required)*";
            }
            if (!item.help.empty())
            {
                stream << " - " << item.help;
            }
            stream << "\n";
        }
        if (!section.m_Items.empty())
        {
            stream << "\n";
        }
        for (const auto &example : section.m_Examples)
        {
            stream << "```sh\n$ " << example.command << "\n```\n";
            if (!example.description.empty())
            {
                stream << "\n"
                       << example.description << "\n";
            }
            stream << "\n";
        }
        for (const auto &text : section.m_Texts)
        {
            stream << text << "\n\n";
        }
        return stream.str();
    }

    ARGPARSE_INLINE std::string HelpFormatter::wrap_text(const std::string &text,
                                                std::size_t indent_level) const
    {
        if (!m_Alignment.wrap_help_text)
        {
            return text;
        }
        const std::size_t indent = indent_level * m_Alignment.indent_size;
        return wrap_indented(text, indent, indent);
    }

    ARGPARSE_INLINE std::string HelpFormatter::wrap_indented(const std::string &text,
                                                    std::size_t first_indent,
                                                    std::size_t subsequent_indent) const
    {
        if (text.empty())
        {
            return text;
        }

        std::string result;
        std::size_t position = 0;
        while (position <= text.size())
        {
            const std::size_t newline = text.find('\n', position);
            const std::string paragraph =
                text.substr(position, newline == std::string::npos
                                          ? std::string::npos
                                          : newline - position);
            if (!paragraph.empty())
            {
                std::istringstream words_stream(paragraph);
                std::vector<std::string> words;
                std::string word;
                while (words_stream >> word)
                {
                    words.push_back(word);
                }
                result += wrap_words(words, first_indent, subsequent_indent);
            }
            if (newline == std::string::npos)
            {
                break;
            }
            result += "\n";
            position = newline + 1;
        }
        return result;
    }

    ARGPARSE_INLINE std::string HelpFormatter::wrap_words(const std::vector<std::string> &words,
                                                 std::size_t first_indent,
                                                 std::size_t subsequent_indent) const
    {
        std::string result;
        std::size_t line_width = first_indent;
        bool line_started = false;

        for (const auto &word : words)
        {
            const std::size_t word_width = visible_length(word);
            if (!line_started)
            {
                result += std::string(first_indent, ' ');
                result += word;
                line_width = first_indent + word_width;
                line_started = true;
            }
            else if (line_width + 1 + word_width <= m_Width)
            {
                result += " ";
                result += word;
                line_width += 1 + word_width;
            }
            else
            {
                result += "\n";
                result += std::string(subsequent_indent, ' ');
                result += word;
                line_width = subsequent_indent + word_width;
            }
        }
        return result;
    }

    ARGPARSE_INLINE std::string HelpFormatter::colorize(const std::string &text,
                                               Color color) const
    {
        if (m_Format != Format::Colored || !m_Theme.enabled)
        {
            return text;
        }
        return format_colored(text, color);
    }

    ARGPARSE_INLINE std::string HelpFormatter::hyperlink(const std::string &text,
                                                const std::string &url) const
    {
        if (m_Format != Format::Colored || !m_Theme.enabled)
        {
            return text;
        }
        std::ostringstream stream;
        stream << "\033]8;;" << url << "\033\\" << text << "\033]8;;\033\\";
        return stream.str();
    }

    ARGPARSE_INLINE HelpFormatter::Color HelpFormatter::get_color_for_format(
        Color default_color) const
    {
        return (m_Format == Format::Colored || m_Format == Format::Compact) &&
                       m_Theme.enabled
                   ? default_color
                   : Color::Default;
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_colored(const std::string &text,
                                                     Color color) const
    {
        if (m_Format != Format::Colored || !m_Theme.enabled ||
            color == Color::Default)
        {
            return text;
        }
        std::ostringstream stream;
        stream << "\033[" << static_cast<int>(color) << "m" << text << "\033[0m";
        return stream.str();
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_item(const Section::Item &item) const
    {
        std::ostringstream stream;
        const std::string indent(m_Alignment.indent_size, m_Alignment.indent_char);

        std::string display = item.option;
        if (item.required)
        {
            display += format_colored(" [REQUIRED]", m_Theme.required_color);
        }

        stream << indent << format_colored(display, m_Theme.option_color);
        if (!item.metavar.empty())
        {
            stream << " " << format_colored(item.metavar, m_Theme.metavar_color);
        }

        if (m_Format == Format::Compact)
        {
            if (!item.help.empty())
            {
                stream << "  " << item.help;
            }
            return stream.str();
        }

        std::size_t current = m_Alignment.indent_size + visible_length(display);
        if (!item.metavar.empty())
        {
            current += 1 + visible_length(item.metavar);
        }

        const std::size_t minimum_help =
            current + 2;
        std::size_t help_start =
            (std::max)(minimum_help, m_Alignment.indent_size + m_Alignment.option_width);
        if (help_start > m_Alignment.max_help_position)
        {
            help_start = (std::max)(minimum_help, m_Alignment.max_help_position);
        }
        if (help_start + m_Alignment.min_description_width > m_Width)
        {
            help_start = minimum_help;
        }

        if (item.help.empty())
        {
            return stream.str();
        }

        if (help_start + m_Alignment.min_description_width > m_Width)
        {
            stream << "\n"
                   << wrap_indented(item.help, help_start, help_start);
            return stream.str();
        }

        if (current < help_start)
        {
            stream << std::string(help_start - current, ' ');
        }
        else
        {
            stream << "  ";
            help_start = current + 2;
        }
        stream << wrap_indented(item.help, help_start, help_start);
        return stream.str();
    }

    ARGPARSE_INLINE std::string HelpFormatter::format_example(
        const Section::Example &example) const
    {
        std::ostringstream stream;
        const std::size_t indent = m_Alignment.indent_size;
        stream << std::string(indent, m_Alignment.indent_char) << "  $ "
               << format_colored(example.command, m_Theme.examples_color);
        if (!example.description.empty())
        {
            stream << "\n"
                   << wrap_text(example.description, indent + 1);
        }
        return stream.str();
    }

    ARGPARSE_INLINE HelpFormatter::Section::Section(const std::string &title,
                                           const std::string &description,
                                           Type type)
        : m_Title(title), m_Description(description), m_Type(type)
    {
    }

    ARGPARSE_INLINE HelpFormatter::Section &HelpFormatter::Section::add_item(
        const std::string &option, const std::string &metavar,
        const std::string &help, bool required)
    {
        m_Items.push_back({option, metavar, help, required});
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter::Section &HelpFormatter::Section::add_text(
        const std::string &text)
    {
        m_Texts.push_back(text);
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter::Section &HelpFormatter::Section::add_example(
        const std::string &command, const std::string &description)
    {
        m_Examples.push_back({command, description});
        return *this;
    }

    ARGPARSE_INLINE bool HelpFormatter::Section::visible() { return m_Visible; }

    ARGPARSE_INLINE HelpFormatter::Section &HelpFormatter::Section::visible(bool visible)
    {
        m_Visible = visible;
        return *this;
    }

    ARGPARSE_INLINE const std::string &HelpFormatter::Section::title() const { return m_Title; }
    ARGPARSE_INLINE const std::string &HelpFormatter::Section::description() const { return m_Description; }
    ARGPARSE_INLINE HelpFormatter::Section::Type HelpFormatter::Section::type() const { return m_Type; }
    ARGPARSE_INLINE bool HelpFormatter::Section::visible() const { return m_Visible; }

    //-----------------------------------------------------------------------------
    // [SECTION] ArgumentParser definitions
    //-----------------------------------------------------------------------------

    ARGPARSE_INLINE ArgumentParser::ArgumentParser(std::string program,
                                          std::string description,
                                          std::string epilog)
        : ArgumentParser(std::move(program), std::move(description),
                         std::move(epilog), true)
    {
    }

    ARGPARSE_INLINE ArgumentParser::ArgumentParser(std::string program,
                                          std::string description,
                                          std::string epilog, bool add_help)
        : m_Epilog(std::move(epilog)),
          m_Program(std::move(program)),
          m_Description(std::move(description)),
          m_AddHelp(add_help),
          m_HelpFormatter(0, m_Program)
    {
        m_HelpFormatter.program(m_Program)
            .description(m_Description)
            .epilog(m_Epilog);

        if (m_AddHelp)
        {
            add_argument("-h", "--help")
                .action("help")
                .default_value(false)
                .help("show this help message and exit");
            add_argument("--help-all")
                .action("help_all")
                .default_value(false)
                .help("show all arguments, including hidden ones");
        }
    }

    ARGPARSE_INLINE ArgumentParser::ArgumentParser(ArgumentParser &&other) noexcept
        : m_Usage(std::move(other.m_Usage)),
          m_Epilog(std::move(other.m_Epilog)),
          m_Program(std::move(other.m_Program)),
          m_Description(std::move(other.m_Description)),
          m_AddHelp(other.m_AddHelp),
          m_RequireSubcommand(other.m_RequireSubcommand),
          m_HelpShowHidden(other.m_HelpShowHidden),
          m_Posix(other.m_Posix),
          m_DefaultSubcommand(std::move(other.m_DefaultSubcommand)),
          m_EnvPrefix(std::move(other.m_EnvPrefix)),
          m_Arguments(std::move(other.m_Arguments)),
          m_Groups(std::move(other.m_Groups)),
          m_Positionals(std::move(other.m_Positionals)),
          m_OptionKeys(std::move(other.m_OptionKeys)),
          m_OptionLookup(std::move(other.m_OptionLookup)),
          m_Subcommands(std::move(other.m_Subcommands)),
          m_SubcommandAliases(std::move(other.m_SubcommandAliases)),
          m_UnknownEntries(std::move(other.m_UnknownEntries)),
          m_UnknownArgs(std::move(other.m_UnknownArgs)),
          m_UnknownOptions(std::move(other.m_UnknownOptions)),
          m_UnknownPositionals(std::move(other.m_UnknownPositionals)),
          m_InteractiveHandler(std::move(other.m_InteractiveHandler)),
          m_Hooks(std::move(other.m_Hooks)),
          m_Active(other.m_Active),
          m_Namespace(std::move(other.m_Namespace)),
          m_NamespaceSlots(std::move(other.m_NamespaceSlots)),
          m_HelpFormatter(std::move(other.m_HelpFormatter))
    {
        for (auto &group : m_Groups)
        {
            group.m_Parser = this;
        }
        for (auto &entry : m_Subcommands)
        {
            entry.second->m_Parent = this;
        }
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::operator=(ArgumentParser &&other) noexcept
    {
        if (this == &other)
        {
            return *this;
        }

        m_Usage = std::move(other.m_Usage);
        m_Epilog = std::move(other.m_Epilog);
        m_Program = std::move(other.m_Program);
        m_Description = std::move(other.m_Description);
        m_AddHelp = other.m_AddHelp;
        m_RequireSubcommand = other.m_RequireSubcommand;
        m_HelpShowHidden = other.m_HelpShowHidden;
        m_Posix = other.m_Posix;
        m_DefaultSubcommand = std::move(other.m_DefaultSubcommand);
        m_EnvPrefix = std::move(other.m_EnvPrefix);
        m_Arguments = std::move(other.m_Arguments);
        m_Groups = std::move(other.m_Groups);
        m_Positionals = std::move(other.m_Positionals);
        m_OptionKeys = std::move(other.m_OptionKeys);
        m_OptionLookup = std::move(other.m_OptionLookup);
        m_Subcommands = std::move(other.m_Subcommands);
        m_SubcommandAliases = std::move(other.m_SubcommandAliases);
        m_UnknownEntries = std::move(other.m_UnknownEntries);
        m_UnknownArgs = std::move(other.m_UnknownArgs);
        m_UnknownOptions = std::move(other.m_UnknownOptions);
        m_UnknownPositionals = std::move(other.m_UnknownPositionals);
        m_InteractiveHandler = std::move(other.m_InteractiveHandler);
        m_Hooks = std::move(other.m_Hooks);
        m_Active = other.m_Active;
        m_Namespace = std::move(other.m_Namespace);
        m_NamespaceSlots = std::move(other.m_NamespaceSlots);
        m_HelpFormatter = std::move(other.m_HelpFormatter);

        for (auto &group : m_Groups)
        {
            group.m_Parser = this;
        }
        for (auto &entry : m_Subcommands)
        {
            entry.second->m_Parent = this;
        }
        return *this;
    }

    ARGPARSE_INLINE std::string &ArgumentParser::program() { return m_Program; }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::program(std::string program)
    {
        m_Program = std::move(program);
        return *this;
    }

    ARGPARSE_INLINE std::string &ArgumentParser::usage() { return m_Usage; }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::usage(std::string usage)
    {
        m_Usage = std::move(usage);
        return *this;
    }

    ARGPARSE_INLINE std::string &ArgumentParser::epilog() { return m_Epilog; }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::epilog(std::string epilog)
    {
        m_Epilog = std::move(epilog);
        return *this;
    }

    ARGPARSE_INLINE std::string &ArgumentParser::description() { return m_Description; }

    ARGPARSE_INLINE const std::string &ArgumentParser::description() const
    {
        return m_Description;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::description(std::string description)
    {
        m_Description = std::move(description);
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::env_prefix(std::string prefix)
    {
        m_EnvPrefix = std::move(prefix);
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::interactive(bool value)
    {
        if (!value)
        {
            m_InteractiveHandler = nullptr;
            return *this;
        }

        m_InteractiveHandler = [](const Argument &argument) -> optional<std::string>
        {
            for (int attempt = 0; attempt < 3; ++attempt)
            {
                std::cout << "Enter value for " << argument_display(argument);
                if (!argument.m_Help.empty())
                {
                    std::cout << " (" << argument.m_Help << ")";
                }
                std::cout << ": ";
                std::string line;
                if (!std::getline(std::cin, line))
                {
                    return nullopt;
                }
                if (!line.empty())
                {
                    return line;
                }
            }
            return nullopt;
        };
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::interactive(InteractiveCallback handler)
    {
        m_InteractiveHandler = std::move(handler);
        return *this;
    }

    ARGPARSE_INLINE HelpFormatter &ArgumentParser::formatter() { return m_HelpFormatter; }

    ARGPARSE_INLINE const HelpFormatter &ArgumentParser::get_formatter() const
    {
        return m_HelpFormatter;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::formatter(HelpFormatter formatter)
    {
        m_HelpFormatter = std::move(formatter);
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::ArgumentGroup &ArgumentParser::add_argument_group(
        const std::string &title, const std::string &description)
    {
        m_Groups.emplace_back(title, description);
        m_Groups.back().m_Parser = this;
        return m_Groups.back();
    }

    ARGPARSE_INLINE ArgumentParser::ArgumentGroup &
    ArgumentParser::add_mutually_exclusive_group(bool required)
    {
        const std::string title =
            "option group " + std::to_string(m_Groups.size() + 1);
        auto &group = add_argument_group(title, "");
        group.cardinality(required ? GroupCardinality::ExactlyOne
                                   : GroupCardinality::AtMostOne);
        return group;
    }

    ARGPARSE_INLINE ArgumentParser::ArgumentGroup &ArgumentParser::ArgumentGroup::exclusive(
        bool value)
    {
        if (value)
        {
            m_Cardinality = m_Cardinality == GroupCardinality::AtLeastOne ||
                                    m_Cardinality == GroupCardinality::ExactlyOne
                                ? GroupCardinality::ExactlyOne
                                : GroupCardinality::AtMostOne;
        }
        else
        {
            m_Cardinality = m_Cardinality == GroupCardinality::ExactlyOne ||
                                    m_Cardinality == GroupCardinality::AtLeastOne
                                ? GroupCardinality::AtLeastOne
                                : GroupCardinality::All;
        }
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::ArgumentGroup &ArgumentParser::ArgumentGroup::required(
        bool value)
    {
        if (value)
        {
            m_Cardinality = m_Cardinality == GroupCardinality::AtMostOne ||
                                    m_Cardinality == GroupCardinality::ExactlyOne
                                ? GroupCardinality::ExactlyOne
                                : GroupCardinality::AtLeastOne;
        }
        else
        {
            m_Cardinality = m_Cardinality == GroupCardinality::ExactlyOne ||
                                    m_Cardinality == GroupCardinality::AtLeastOne
                                ? GroupCardinality::AtMostOne
                                : GroupCardinality::All;
        }
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::ArgumentGroup &ArgumentParser::ArgumentGroup::cardinality(
        GroupCardinality value)
    {
        m_Cardinality = value;
        return *this;
    }

    ARGPARSE_INLINE std::string ArgumentParser::synthesize_usage() const
    {
        std::vector<std::string> parts;
        if (!m_Program.empty())
        {
            parts.push_back(m_Program);
        }

        for (const auto &argument : m_Arguments)
        {
            if (argument.m_Kind != Argument::Kind::Optional || argument.m_Hidden)
            {
                continue;
            }

            const std::string display = usage_display(argument);
            std::string part = display;
            if (argument.takes_value())
            {
                std::string metavar = argument.m_Metavar;
                if (metavar.empty())
                {
                    if (!argument.extras().choices.empty())
                    {
                        metavar = "{";
                        for (std::size_t i = 0; i < argument.extras().choices.size(); ++i)
                        {
                            if (i != 0)
                            {
                                metavar += ",";
                            }
                            metavar += argument.extras().choices[i];
                        }
                        metavar += "}";
                    }
                    else
                    {
                        metavar = detail::to_upper(argument.m_Dest);
                    }
                }

                const std::size_t minimum = argument.m_Nargs.min();
                const std::size_t maximum = argument.m_Nargs.max();
                if (minimum == 0 && maximum == 1)
                {
                    part += " [" + metavar + "]";
                }
                else if (argument.is_unbounded())
                {
                    if (minimum == 0)
                    {
                        part += " [" + metavar + " ...]";
                    }
                    else
                    {
                        part += " " + metavar + " [" + metavar + " ...]";
                    }
                }
                else if (minimum == maximum)
                {
                    for (std::size_t i = 0; i < maximum; ++i)
                    {
                        part += " " + metavar;
                    }
                }
                else
                {
                    part += " " + metavar + " [" + metavar + " ...]";
                }
            }

            if (!argument.m_Required)
            {
                part = "[" + part + "]";
            }
            parts.push_back(part);
        }

        if (!m_Subcommands.empty())
        {
            std::ostringstream names;
            names << "{";
            for (std::size_t i = 0; i < m_Subcommands.size(); ++i)
            {
                if (i != 0)
                {
                    names << ",";
                }
                names << m_Subcommands[i].first;
            }
            names << "} ...";
            parts.push_back(m_RequireSubcommand ? names.str()
                                                : "[" + names.str() + "]");
        }

        for (const auto &argument : m_Arguments)
        {
            if (argument.m_Kind != Argument::Kind::Positional || argument.m_Hidden)
            {
                continue;
            }

            std::string name = argument.m_Metavar.empty()
                                   ? argument.m_Dest
                                   : argument.m_Metavar;
            const std::size_t minimum = argument.m_Nargs.min();
            const std::size_t maximum = argument.m_Nargs.max();

            std::string part;
            if (minimum == 0 && maximum == 1)
            {
                part = "[" + name + "]";
            }
            else if (argument.is_unbounded())
            {
                part = minimum == 0 ? "[" + name + " ...]"
                                    : name + " [" + name + " ...]";
            }
            else if (minimum == maximum)
            {
                for (std::size_t i = 0; i < maximum; ++i)
                {
                    if (i != 0)
                    {
                        part += " ";
                    }
                    part += name;
                }
            }
            else
            {
                part = name + " [" + name + " ...]";
            }

            const bool optional = !argument.m_Required ||
                                  !argument.m_DefaultValues.empty() ||
                                  argument.extras().env_var.has_value();
            if (optional && !part.empty() && part.front() != '[')
            {
                part = "[" + part + "]";
            }
            parts.push_back(part);
        }

        std::ostringstream stream;
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            if (i != 0)
            {
                stream << " ";
            }
            stream << parts[i];
        }
        return stream.str();
    }

    ARGPARSE_INLINE std::string ArgumentParser::usage_display(const Argument &argument)
    {
        if (argument.m_Kind == Argument::Kind::Positional)
        {
            return argument.m_Metavar.empty() ? argument.m_Dest
                                              : argument.m_Metavar;
        }

        std::string short_name;
        std::string long_name;
        for (const auto &name : argument.m_OptionNames)
        {
            if (name.rfind("--", 0) == 0)
            {
                long_name = name;
            }
            else if (short_name.empty())
            {
                short_name = name;
            }
        }
        if (!long_name.empty())
        {
            return long_name;
        }
        return short_name.empty()
                   ? (argument.m_OptionNames.empty() ? argument.m_Dest
                                                     : argument.m_OptionNames.front())
                   : short_name;
    }

    ARGPARSE_INLINE std::string ArgumentParser::argument_display(const Argument &argument)
    {
        if (argument.m_Kind == Argument::Kind::Positional)
        {
            return argument.m_Dest;
        }

        std::string display;
        for (std::size_t i = 0; i < argument.m_OptionNames.size(); ++i)
        {
            if (i != 0)
            {
                display += ", ";
            }
            display += argument.m_OptionNames[i];
        }
        if (argument.takes_value())
        {
            const std::string metavar =
                argument.m_Metavar.empty()
                    ? detail::to_upper(argument.m_Dest)
                    : argument.m_Metavar;
            display += " " + metavar;
        }
        return display;
    }

    ARGPARSE_INLINE std::string ArgumentParser::subcommand_display(
        const std::string &canonical) const
    {
        std::string display = canonical;
        bool first = true;
        for (const auto &entry : m_SubcommandAliases)
        {
            if (entry.second == canonical)
            {
                if (first)
                {
                    display += " (";
                    first = false;
                }
                else
                {
                    display += ", ";
                }
                display += entry.first;
            }
        }
        if (!first)
        {
            display += ")";
        }
        return display;
    }

    /** @brief Builds the usual help layout directly, with no intermediate model. */
    struct ArgumentParser::FormatterSink
    {
        HelpFormatter &formatter;
        HelpFormatter::Section *section;

        void begin(const std::string &title, const std::string &description)
        {
            section = &formatter.add_section(title, description,
                                             HelpFormatter::Section::Type::Arguments);
        }
        void argument(const Argument &argument, const std::string &)
        {
            std::string name, metavar;
            label(argument, name, metavar);
            section->add_item(name, metavar, argument.m_Help, argument.m_Required);
        }
        void command(const std::string &name, const std::string &help)
        {
            section->add_item(name, "", help, false);
        }
    };

    /** @brief Collects a HelpModel for help_model() and custom renderers. */
    struct ArgumentParser::ModelSink
    {
        HelpModel &model;

        void begin(const std::string &title, const std::string &description)
        {
            model.groups.push_back(HelpGroup());
            model.groups.back().title = title;
            model.groups.back().description = description;
        }
        void argument(const Argument &argument, const std::string &env_prefix)
        {
            HelpEntry entry;
            label(argument, entry.name, entry.metavar);
            entry.help = argument.m_Help;
            entry.required = argument.m_Required;
            entry.choices = argument.extras().choices;
            entry.defaults = argument.m_DefaultValues;
            if (argument.extras().env_var.has_value())
            {
                entry.env = env_prefix + *argument.extras().env_var;
            }
            model.groups.back().entries.push_back(std::move(entry));
        }
        void command(const std::string &name, const std::string &help)
        {
            HelpEntry entry;
            entry.name = name;
            entry.help = help;
            entry.required = false;
            model.groups.back().entries.push_back(std::move(entry));
        }
    };

    /** @brief "-o, --output" and "OUTPUT" (or "{a,b}") for one argument. */
    ARGPARSE_INLINE void ArgumentParser::label(const Argument &argument, std::string &name,
                                               std::string &metavar)
    {
        if (argument.m_Kind == Argument::Kind::Optional)
        {
            for (std::size_t i = 0; i < argument.m_OptionNames.size(); ++i)
            {
                if (i != 0)
                {
                    name += ", ";
                }
                const std::string &option = argument.m_OptionNames[i];
                if (argument.m_Extras && argument.extras().negatable &&
                    option.compare(0, 2, "--") == 0)
                {
                    name += "--[no-]";
                    name.append(option, 2, std::string::npos);
                }
                else
                {
                    name += option;
                }
            }
        }
        else
        {
            name = argument.m_Dest;
        }

        if (argument.m_Kind == Argument::Kind::Optional && argument.takes_value())
        {
            metavar = argument.m_Metavar;
            if (metavar.empty())
            {
                if (!argument.extras().choices.empty())
                {
                    metavar = "{";
                    for (std::size_t i = 0; i < argument.extras().choices.size(); ++i)
                    {
                        if (i != 0)
                        {
                            metavar += ",";
                        }
                        metavar += argument.extras().choices[i];
                    }
                    metavar += "}";
                }
                else
                {
                    metavar = detail::to_upper(argument.m_Dest);
                }
            }
        }
    }

    /** @brief Walks every help section in display order. */
    template <typename Sink>
    void ArgumentParser::describe(Sink &sink, bool include_hidden) const
    {
        const auto shown = [include_hidden](const Argument &argument)
        { return include_hidden || !argument.m_Hidden; };

        std::vector<bool> added(m_Arguments.size(), false);
        for (const auto &group : m_Groups)
        {
            bool any = false;
            for (std::size_t index : group.m_ArgumentIndices)
            {
                any = any || shown(m_Arguments[index]);
            }
            if (!any)
            {
                continue;
            }
            sink.begin(group.m_Title.empty() ? std::string("arguments") : group.m_Title,
                       group.m_Description);
            for (std::size_t index : group.m_ArgumentIndices)
            {
                if (shown(m_Arguments[index]))
                {
                    sink.argument(m_Arguments[index], m_EnvPrefix);
                    added[index] = true;
                }
            }
        }

        const auto section_of = [&](Argument::Kind kind, const char *title)
        {
            bool begun = false;
            for (std::size_t i = 0; i < m_Arguments.size(); ++i)
            {
                const Argument &argument = m_Arguments[i];
                if (argument.m_Kind != kind || !shown(argument) || added[i])
                {
                    continue;
                }
                if (!begun)
                {
                    sink.begin(title, "");
                    begun = true;
                }
                sink.argument(argument, m_EnvPrefix);
                added[i] = true;
            }
        };
        section_of(Argument::Kind::Optional, "optional arguments");
        section_of(Argument::Kind::Positional, "positional arguments");

        bool begun = false;
        for (const ArgumentParser *parser = m_Parent; parser != nullptr; parser = parser->m_Parent)
        {
            for (const Argument &argument : parser->m_Arguments)
            {
                if (argument.m_Extras && argument.extras().global && shown(argument))
                {
                    if (!begun)
                    {
                        sink.begin("global options", "");
                        begun = true;
                    }
                    sink.argument(argument, parser->m_EnvPrefix);
                }
            }
        }

        if (!m_Subcommands.empty())
        {
            sink.begin("subcommands", "");
            for (const auto &entry : m_Subcommands)
            {
                sink.command(subcommand_display(entry.first), entry.second->description());
            }
        }
    }

    ARGPARSE_INLINE HelpModel ArgumentParser::help_model(optional<bool> show_hidden) const
    {
        HelpModel model;
        model.show_hidden = show_hidden.value_or(m_HelpShowHidden);
        model.program = m_Program;
        model.usage = m_Usage.empty() ? synthesize_usage() : m_Usage;
        model.description = m_Description;
        model.epilog = m_Epilog;
        ModelSink sink = {model};
        describe(sink, model.show_hidden);
        return model;
    }

    ARGPARSE_INLINE std::string ArgumentParser::format_help(
        optional<bool> show_hidden) const
    {
        for (const ArgumentParser *parser = this; parser != nullptr; parser = parser->m_Parent)
        {
            if (parser->m_Hooks && parser->m_Hooks->render_help != nullptr)
            {
                return parser->m_Hooks->render_help(*this, parser->m_Hooks->help_renderer,
                                                    show_hidden);
            }
        }

        HelpFormatter formatter = m_HelpFormatter;
        formatter.program(m_Program)
            .description(m_Description)
            .epilog(m_Epilog)
            .usage(m_Usage.empty() ? synthesize_usage() : m_Usage);
        FormatterSink sink = {formatter, nullptr};
        describe(sink, show_hidden.value_or(m_HelpShowHidden));
        return formatter.format_help();
    }

    ARGPARSE_INLINE std::string ArgumentParser::format_usage() const
    {
        HelpFormatter formatter = m_HelpFormatter;
        formatter.program(m_Program)
            .usage(m_Usage.empty() ? synthesize_usage() : m_Usage);
        return formatter.format_usage();
    }

    ARGPARSE_INLINE void ArgumentParser::print_help(std::ostream &stream) const
    {
        stream << format_help();
    }

    ARGPARSE_INLINE void ArgumentParser::print_usage(std::ostream &stream) const
    {
        stream << format_usage();
    }

    ARGPARSE_INLINE std::string ArgumentParser::format_error(
        const ArgumentError &error) const
    {
        for (const ArgumentParser *parser = this; parser != nullptr; parser = parser->m_Parent)
        {
            if (parser->m_Hooks && parser->m_Hooks->error_formatter)
            {
                return parser->m_Hooks->error_formatter(error, *this);
            }
        }
        std::string output = "error: ";
        output += error.what();
        output += "\n";
        output += format_usage();
        return output;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::register_argument(
        std::vector<std::string> values)
    {
        if (values.empty())
        {
            throw ArgumentError("add_argument requires at least one name",
                                ErrorCode::InvalidRegistration);
        }

        Argument argument;
        const bool is_option =
            !values.front().empty() && values.front().front() == '-';

        if (is_option)
        {
            argument.m_Kind = Argument::Kind::Optional;
            for (const auto &name : values)
            {
                if (name.size() < 2 || name.front() != '-')
                {
                    throw ArgumentError(
                        "optional argument names must start with '-' and be non-empty: " + name,
                        ErrorCode::InvalidRegistration);
                }
                if (name == "--")
                {
                    throw ArgumentError("'--' is reserved and cannot be an option name",
                                        ErrorCode::InvalidRegistration);
                }
                if (name.find('=') != std::string::npos)
                {
                    throw ArgumentError("option names cannot contain '=': " + name,
                                        ErrorCode::InvalidRegistration);
                }
                if (name.rfind("--", 0) != 0 && name.size() != 2)
                {
                    throw ArgumentError(
                        "short option names must be exactly two characters: " + name +
                            " (use --" + name.substr(1) + " for a long option)",
                        ErrorCode::InvalidRegistration);
                }
            }

            std::string dest_candidate;
            for (const auto &name : values)
            {
                if (name.rfind("--", 0) == 0)
                {
                    dest_candidate = name.substr(2);
                }
            }
            if (dest_candidate.empty())
            {
                dest_candidate = values.front().substr(1);
            }
            argument.m_Dest = Argument::sanitize_dest(dest_candidate);
            if (argument.m_Dest.empty())
            {
                throw ArgumentError("option name produces an empty destination",
                                    ErrorCode::InvalidRegistration);
            }

            for (const auto &name : values)
            {
                if (try_lookup_option(name) != nullptr)
                {
                    throw ArgumentError("duplicate option: " + name,
                                        ErrorCode::InvalidRegistration);
                }
            }
            argument.m_OptionNames = std::move(values);
        }
        else
        {
            if (values.size() != 1)
            {
                throw ArgumentError(
                    "positional arguments only accept one name",
                    ErrorCode::InvalidRegistration);
            }
            if (values.front().empty())
            {
                throw ArgumentError("argument names cannot be empty",
                                    ErrorCode::InvalidRegistration);
            }
            argument.m_Kind = Argument::Kind::Positional;
            argument.m_Dest = values.front();
            argument.m_Required = true;
        }

        for (const auto &existing : m_Arguments)
        {
            if (existing.m_Dest == argument.m_Dest)
            {
                throw ArgumentError(
                    "duplicate destination '" + argument.m_Dest + "'",
                    ErrorCode::InvalidRegistration);
            }
        }

        m_Arguments.push_back(std::move(argument));
        const std::size_t index = m_Arguments.size() - 1;

        if (m_Arguments[index].m_Kind == Argument::Kind::Optional)
        {
            for (const auto &name : m_Arguments[index].m_OptionNames)
            {
                index_option(name, index);
            }
        }
        else
        {
            m_Positionals.push_back(index);
        }

        return m_Arguments[index];
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::add_subcommand(
        const std::string &name, const std::string &description)
    {
        if (name.empty() || name.front() == '-')
        {
            throw ArgumentError(
                "subcommand must be a non-empty token not starting with '-': " + name,
                ErrorCode::InvalidRegistration);
        }

        const std::string *canonical = nullptr;
        if (ArgumentParser *existing = find_subcommand(name, canonical))
        {
            // Re-registering through an alias leaves the description alone.
            if (*canonical == name)
            {
                existing->description(description);
            }
            return *existing;
        }

        m_Subcommands.emplace_back(
            name, detail::make_unique<ArgumentParser>(name, description, "", m_AddHelp));
        m_Subcommands.back().second->m_Parent = this;
        return *m_Subcommands.back().second;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::add_subcommand(
        std::initializer_list<std::string> names, const std::string &description)
    {
        if (names.size() == 0)
        {
            throw ArgumentError("add_subcommand requires at least one name",
                                ErrorCode::InvalidRegistration);
        }

        auto iterator = names.begin();
        const std::string canonical = *iterator;
        ArgumentParser &parser = add_subcommand(canonical, description);
        ++iterator;
        for (; iterator != names.end(); ++iterator)
        {
            add_subcommand_alias(*iterator, canonical);
        }
        return parser;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::add_subcommand_alias(
        const std::string &alias, const std::string &canonical)
    {
        if (alias.empty() || alias.front() == '-')
        {
            throw ArgumentError(
                "subcommand alias must be a non-empty token not starting with '-': " + alias,
                ErrorCode::InvalidRegistration);
        }
        ArgumentParser *target = nullptr;
        bool taken = false;
        for (const auto &entry : m_Subcommands)
        {
            if (entry.first == canonical)
            {
                target = entry.second.get();
            }
            taken = taken || entry.first == alias;
        }
        if (target == nullptr)
        {
            throw ArgumentError("unknown subcommand: " + canonical,
                                ErrorCode::InvalidRegistration);
        }
        for (const auto &entry : m_SubcommandAliases)
        {
            taken = taken || entry.first == alias;
        }
        if (taken)
        {
            throw ArgumentError("duplicate subcommand or alias: " + alias,
                                ErrorCode::InvalidRegistration);
        }
        m_SubcommandAliases.emplace_back(alias, canonical);
        return *target;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::require_subcommand(bool value)
    {
        m_RequireSubcommand = value;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::default_subcommand(std::string name)
    {
        m_DefaultSubcommand = std::move(name);
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser *ArgumentParser::find_subcommand(
        string_view token, const std::string *&canonical)
    {
        for (const auto &entry : m_Subcommands)
        {
            if (entry.first == token)
            {
                canonical = &entry.first;
                return entry.second.get();
            }
        }
        for (const auto &alias : m_SubcommandAliases)
        {
            if (alias.first == token)
            {
                return find_subcommand(alias.second, canonical);
            }
        }
        return nullptr;
    }

    ARGPARSE_INLINE const ArgumentParser::Namespace &ArgumentParser::parse_args(
        int argc, char **argv)
    {
        parse_impl(argc, argv, false);
        if (m_PendingBindings || m_Active != nullptr)
        {
            apply_bindings();
        }
        return m_Namespace;
    }

    ARGPARSE_INLINE const ArgumentParser::Namespace &ArgumentParser::parse_known_args(
        int argc, char **argv)
    {
        parse_impl(argc, argv, true);
        if (m_PendingBindings || m_Active != nullptr)
        {
            apply_bindings();
        }
        return m_Namespace;
    }

    ARGPARSE_INLINE ArgumentParser::ParseResult ArgumentParser::try_parse_args(
        int argc, char **argv)
    {
        try
        {
            const Namespace &result = parse_args(argc, argv);
            return ParseResult(&result, ErrorCode::None, "");
        }
        catch (const HelpError &error)
        {
            m_HelpShowHidden = error.show_hidden();
            return ParseResult(nullptr, ErrorCode::HelpRequested, error.what());
        }
        catch (const ArgumentError &error)
        {
            return ParseResult(nullptr, error.code(), error.what());
        }
        catch (const std::exception &error)
        {
            return ParseResult(nullptr, ErrorCode::Io, error.what());
        }
    }

    ARGPARSE_INLINE ArgumentParser::ParseResult ArgumentParser::try_parse_known_args(
        int argc, char **argv)
    {
        try
        {
            const Namespace &result = parse_known_args(argc, argv);
            return ParseResult(&result, ErrorCode::None, "");
        }
        catch (const HelpError &error)
        {
            m_HelpShowHidden = error.show_hidden();
            return ParseResult(nullptr, ErrorCode::HelpRequested, error.what());
        }
        catch (const ArgumentError &error)
        {
            return ParseResult(nullptr, error.code(), error.what());
        }
        catch (const std::exception &error)
        {
            return ParseResult(nullptr, ErrorCode::Io, error.what());
        }
    }

    ARGPARSE_INLINE const std::vector<std::string> &ArgumentParser::unknown_args() const
    {
        return m_UnknownArgs;
    }

    ARGPARSE_INLINE const std::vector<std::string> &ArgumentParser::unknown_options() const
    {
        return m_UnknownOptions;
    }

    ARGPARSE_INLINE const std::vector<std::string> &ArgumentParser::unknown_positionals() const
    {
        return m_UnknownPositionals;
    }

    ARGPARSE_INLINE ArgumentParser::UnknownArguments ArgumentParser::unknown() const
    {
        return UnknownArguments{m_UnknownOptions, m_UnknownPositionals};
    }


    ARGPARSE_INLINE bool ArgumentParser::should_treat_as_optional(string_view token)
    {
        // "-" and negative numbers are ordinary values.
        return token.size() >= 2 && token.front() == '-' &&
               !detail::is_negative_number_token(token);
    }


    ARGPARSE_INLINE bool ArgumentParser::is_value_boundary(string_view token,
                                                  const Argument &argument)
    {
        // "--" always ends value collection. Any other option-like token does
        // too, registered or not, so values are never silently stolen.
        return token == "--" ||
               (!argument.m_AllowHyphenValues && should_treat_as_optional(token));
    }

    ARGPARSE_INLINE const ArgumentParser::OptionKey *ArgumentParser::find_option_key(
        string_view name, std::uint32_t hash) const
    {
        auto iterator = std::lower_bound(
            m_OptionLookup.begin(), m_OptionLookup.end(), hash,
            [](const OptionKey &key, std::uint32_t wanted)
            { return key.hash < wanted; });
        for (; iterator != m_OptionLookup.end() && iterator->hash == hash; ++iterator)
        {
            if (string_view(m_OptionKeys[iterator->name]) == name)
            {
                return &*iterator;
            }
        }
        return nullptr;
    }

    ARGPARSE_INLINE ArgumentParser::Argument *ArgumentParser::try_lookup_option(
        string_view name)
    {
        const OptionKey *key = find_option_key(name, detail::hash_name(name));
        return key != nullptr ? &m_Arguments[key->argument] : nullptr;
    }

    ARGPARSE_INLINE void ArgumentParser::index_option(const std::string &name,
                                             std::size_t index)
    {
        const std::uint32_t hash = detail::hash_name(name);
        if (find_option_key(name, hash) != nullptr)
        {
            return; // the same spelling listed twice for one argument
        }
        if (m_OptionLookup.empty())
        {
            m_OptionKeys.reserve(16);
            m_OptionLookup.reserve(16);
        }
        const OptionKey key = {hash, static_cast<std::uint32_t>(m_OptionKeys.size()),
                               static_cast<std::uint32_t>(index)};
        m_OptionKeys.push_back(name);
        m_OptionLookup.insert(
            std::upper_bound(m_OptionLookup.begin(), m_OptionLookup.end(), hash,
                             [](std::uint32_t wanted, const OptionKey &other)
                             { return wanted < other.hash; }),
            key);
    }


    ARGPARSE_INLINE ArgumentParser::Argument *ArgumentParser::find_argument(
        const std::string &name)
    {
        if (auto *option = try_lookup_option(name))
        {
            return option;
        }
        for (auto &argument : m_Arguments)
        {
            if (argument.m_Dest == name)
            {
                return &argument;
            }
        }

        std::string normalized = name;
        if (normalized.rfind("--", 0) == 0)
        {
            normalized.erase(0, 2);
        }
        else if (!normalized.empty() && normalized.front() == '-')
        {
            normalized.erase(0, 1);
        }
        normalized = Argument::sanitize_dest(normalized);
        for (auto &argument : m_Arguments)
        {
            if (argument.m_Dest == normalized)
            {
                return &argument;
            }
        }
        return nullptr;
    }

    ARGPARSE_INLINE const ArgumentParser::Argument *ArgumentParser::find_argument(
        const std::string &name) const
    {
        return const_cast<ArgumentParser *>(this)->find_argument(name);
    }

    ARGPARSE_INLINE std::string ArgumentParser::suggest_correction(
        const std::string &name) const
    {
        std::string best;
        std::size_t best_distance = 3;
        for (const auto &argument : m_Arguments)
        {
            for (const auto &option : argument.m_OptionNames)
            {
                const std::size_t distance =
                    detail::levenshtein_distance(name, option);
                if (distance < best_distance ||
                    (distance == best_distance && !best.empty() && option < best))
                {
                    best_distance = distance;
                    best = option;
                }
            }
        }
        return best;
    }

    ARGPARSE_INLINE std::string ArgumentParser::suggest_subcommand(
        const std::string &name) const
    {
        std::string best;
        std::size_t best_distance = 3;
        auto consider = [&](const std::string &candidate)
        {
            const std::size_t distance =
                detail::levenshtein_distance(name, candidate);
            if (distance < best_distance ||
                (distance == best_distance && !best.empty() && candidate < best))
            {
                best_distance = distance;
                best = candidate;
            }
        };
        for (const auto &subcommand : m_Subcommands)
        {
            consider(subcommand.first);
        }
        for (const auto &alias : m_SubcommandAliases)
        {
            consider(alias.first);
        }
        return best;
    }

    ARGPARSE_COLD ARGPARSE_INLINE void ArgumentParser::fail_unrecognized(
        string_view name) const
    {
        std::string message = "unrecognized argument: " + std::string(name);
        const std::string correction = suggest_correction(std::string(name));
        if (!correction.empty())
        {
            message += ". Did you mean " + correction + "?";
        }
        throw ParseError(message, ErrorCode::UnknownOption);
    }

    ARGPARSE_COLD ARGPARSE_INLINE void ArgumentParser::fail_unknown_subcommand(
        const std::string &token) const
    {
        std::string message = "unknown subcommand: " + token;
        const std::string correction = suggest_subcommand(token);
        if (!correction.empty())
        {
            message += ". Did you mean " + correction + "?";
        }
        throw UnknownSubcommandError(token, message);
    }

    ARGPARSE_COLD ARGPARSE_INLINE void ArgumentParser::fail_missing_value(
        const char *what, const Argument &argument)
    {
        throw RequiredError(what + usage_display(argument), ErrorCode::MissingValue);
    }

    ARGPARSE_COLD ARGPARSE_INLINE void ArgumentParser::fail_takes_no_value(
        const std::string &name)
    {
        throw ParseError("argument '" + name + "' does not take a value",
                         ErrorCode::InvalidValue);
    }

    ARGPARSE_COLD ARGPARSE_INLINE void ArgumentParser::fail_group(
        const ArgumentGroup &group, bool too_many) const
    {
        const std::string title = group.m_Title.empty() ? "arguments"
                                                        : group.m_Title;
        const bool exactly = group.m_Cardinality == GroupCardinality::ExactlyOne;
        if (!too_many)
        {
            throw RequiredError(std::string(exactly ? "exactly" : "at least") +
                                " one argument from group '" + title +
                                "' is required");
        }
        std::string message =
            exactly ? "exactly one argument from group '" + title + "' may be used: "
                    : "arguments in group '" + title + "' are mutually exclusive: ";
        bool first = true;
        for (std::size_t index : group.m_ArgumentIndices)
        {
            if (m_Arguments[index].m_Occurrences > 0)
            {
                if (!first)
                {
                    message += ", ";
                }
                first = false;
                message += argument_display(m_Arguments[index]);
            }
        }
        throw ArgumentError(message, ErrorCode::MutuallyExclusive);
    }

    ARGPARSE_INLINE void ArgumentParser::reset_parse_state()
    {
        m_UnknownEntries.clear();
        m_UnknownArgs.clear();
        m_UnknownOptions.clear();
        m_UnknownPositionals.clear();
        m_HelpShowHidden = false;
        m_Active = nullptr;
        if (m_Hooks)
        {
            m_Hooks->config.reset();
            m_Hooks->config_loaded = false;
        }
        m_Namespace.m_Subcommand.clear();
        if (m_Namespace.m_SubcommandNamespace)
        {
            m_SpareNamespace = std::move(m_Namespace.m_SubcommandNamespace);
        }
        bool bound = false;
        for (auto &argument : m_Arguments)
        {
            argument.m_Values.clear();
            argument.m_Occurrences = 0;
            argument.m_Source = ValueSource::None;
            bound |= argument.m_Bound;
        }
        m_PendingBindings = bound;
    }

    ARGPARSE_INLINE void ArgumentParser::record_unknown(std::size_t index,
                                               std::string text,
                                               bool positional)
    {
        m_UnknownEntries.push_back({index, std::move(text), positional});
    }

    ARGPARSE_INLINE void ArgumentParser::rebuild_unknown()
    {
        m_UnknownArgs.clear();
        m_UnknownOptions.clear();
        m_UnknownPositionals.clear();
        if (m_UnknownEntries.empty())
        {
            return;
        }
        std::stable_sort(m_UnknownEntries.begin(), m_UnknownEntries.end(),
                         [](const UnknownEntry &lhs, const UnknownEntry &rhs)
                         { return lhs.index < rhs.index; });
        for (const auto &entry : m_UnknownEntries)
        {
            m_UnknownArgs.push_back(entry.text);
            (entry.positional ? m_UnknownPositionals : m_UnknownOptions)
                .push_back(entry.text);
        }
    }

    ARGPARSE_INLINE void ArgumentParser::merge_unknown(const ArgumentParser &child,
                                              std::size_t offset)
    {
        for (const auto &entry : child.m_UnknownEntries)
        {
            m_UnknownEntries.push_back(
                {entry.index + offset, entry.text, entry.positional});
        }
    }

    ARGPARSE_INLINE void ArgumentParser::apply_action(Argument &argument)
    {
        ++argument.m_Occurrences;

        switch (argument.m_Action)
        {
        case Argument::ActionType::Help:
            m_HelpShowHidden = false;
            throw HelpError(false);
        case Argument::ActionType::HelpAll:
            m_HelpShowHidden = true;
            throw HelpError(true);
        case Argument::ActionType::Version:
        {
            const ArgumentParser *parser = this;
            while (parser->m_Parent != nullptr && (!parser->m_Hooks || parser->m_Hooks->version.empty()))
            {
                parser = parser->m_Parent;
            }
            throw VersionError(parser->m_Hooks ? parser->m_Hooks->version : std::string());
        }
        case Argument::ActionType::StoreTrue:
            argument.m_Values.assign(1, "true");
            return;
        case Argument::ActionType::StoreFalse:
            argument.m_Values.assign(1, "false");
            return;
        case Argument::ActionType::Count:
            argument.m_Values.assign(1, std::to_string(argument.m_Occurrences));
            return;
        case Argument::ActionType::Store:
            argument.m_Values.clear();
            argument.m_Values.reserve(m_ScratchValues.size());
            break;
        case Argument::ActionType::Append:
            break;
        }
        // The only place an option's text is copied out of argv.
        for (const string_view value : m_ScratchValues)
        {
            argument.m_Values.emplace_back(value.data(), value.size());
        }
    }

    ARGPARSE_INLINE void ArgumentParser::collect_option_values(
        Argument &argument, int &index, int argc, char **argv,
        const string_view *inline_value)
    {
        m_ScratchValues.clear();

        if (!argument.takes_value())
        {
            if (inline_value != nullptr)
            {
                fail_takes_no_value(usage_display(argument));
            }
            return;
        }

        if (inline_value != nullptr)
        {
            m_ScratchValues.push_back(*inline_value);
        }

        const std::size_t minimum = argument.m_Nargs.min();
        // POSIX: an optional value is never taken from the next token.
        const std::size_t maximum =
            m_Posix && minimum == 0 ? m_ScratchValues.size() : argument.m_Nargs.max();

        while (m_ScratchValues.size() < minimum)
        {
            if (index + 1 >= argc || is_value_boundary(argv[index + 1], argument))
            {
                fail_missing_value("argument requires a value: ", argument);
            }
            m_ScratchValues.push_back(argv[++index]);
        }

        while (m_ScratchValues.size() < maximum && index + 1 < argc)
        {
            const string_view next = argv[index + 1];
            if (is_value_boundary(next, argument))
            {
                break;
            }
            ++index;
            m_ScratchValues.push_back(next);
        }

        if (m_ScratchValues.empty() && argument.extras().implicit_value.has_value())
        {
            m_ScratchValues.push_back(*argument.extras().implicit_value);
        }

        if (m_ScratchValues.size() < minimum)
        {
            fail_missing_value("argument requires more values: ", argument);
        }
    }

    ARGPARSE_INLINE void ArgumentParser::consume_long_option(
        string_view token, int &index, int argc, char **argv,
        bool allow_unknown)
    {
        const std::size_t equals = token.find('=');
        const string_view name = token.substr(0, equals);

        ArgumentParser *owner = this;
        bool negated = false;
        Argument *argument = try_lookup_option(name);
        if (argument == nullptr)
        {
            argument = resolve_option(name, owner, negated, allow_unknown);
        }
        if (argument == nullptr)
        {
            if (!allow_unknown)
            {
                fail_unrecognized(name);
            }
            record_unknown(static_cast<std::size_t>(index), std::string(token), false);
            if (equals == string_view::npos && m_Positionals.empty() &&
                index + 1 < argc)
            {
                const string_view next = argv[index + 1];
                if (next != "--" && !should_treat_as_optional(next))
                {
                    ++index;
                    record_unknown(static_cast<std::size_t>(index), std::string(next), false);
                }
            }
            return;
        }

        string_view value;
        const bool has_value = equals != string_view::npos;
        if (has_value)
        {
            value = token.substr(equals + 1);
        }
        if (negated)
        {
            if (has_value)
            {
                fail_takes_no_value(std::string(name));
            }
            negate(*argument);
            return;
        }
        owner->collect_option_values(*argument, index, argc, argv, has_value ? &value : nullptr);
        owner->apply_action(*argument);
    }

    ARGPARSE_INLINE void ArgumentParser::consume_short_cluster(
        string_view token, int &index, int argc, char **argv,
        bool allow_unknown)
    {
        for (std::size_t position = 1; position < token.size(); ++position)
        {
            const char key[2] = {'-', token[position]};
            const string_view name(key, 2);
            ArgumentParser *owner = this;
            bool negated = false;
            Argument *argument = try_lookup_option(name);
            if (argument == nullptr)
            {
                argument = resolve_option(name, owner, negated, allow_unknown);
            }
            if (argument == nullptr)
            {
                if (!allow_unknown)
                {
                    fail_unrecognized(name);
                }
                record_unknown(static_cast<std::size_t>(index),
                               "-" + std::string(token.substr(position)), false);
                return;
            }

            if (!argument->takes_value())
            {
                if (position + 1 < token.size() && token[position + 1] == '=')
                {
                    fail_takes_no_value(std::string(name));
                }
                owner->m_ScratchValues.clear();
                owner->apply_action(*argument);
                continue;
            }

            string_view remainder = token.substr(position + 1);
            if (!remainder.empty() && remainder.front() == '=')
            {
                remainder.remove_prefix(1);
            }
            owner->collect_option_values(*argument, index, argc, argv,
                                         remainder.empty() ? nullptr : &remainder);
            owner->apply_action(*argument);
            return;
        }
    }

    ARGPARSE_INLINE void ArgumentParser::assign_positionals(char **argv, bool allow_unknown)
    {
        const std::vector<int> &tokens = m_ScratchPositionals;
        const bool sourced = has_sources();
        const auto effective_minimum = [sourced](const Argument &argument) -> std::size_t
        {
            if (sourced || !argument.m_Required || !argument.m_DefaultValues.empty() ||
                argument.extras().env_var.has_value())
            {
                return std::size_t{0};
            }
            return argument.m_Nargs.min();
        };

        std::size_t cursor = 0;
        for (std::size_t p = 0; p < m_Positionals.size(); ++p)
        {
            Argument &argument = m_Arguments[m_Positionals[p]];
            const std::size_t remaining = tokens.size() - cursor;

            std::size_t reserve = 0;
            for (std::size_t j = p + 1; j < m_Positionals.size(); ++j)
            {
                reserve += effective_minimum(m_Arguments[m_Positionals[j]]);
            }

            const std::size_t minimum = effective_minimum(argument);
            if (remaining < reserve + minimum)
            {
                throw RequiredError("missing positional argument: " +
                                    argument_display(argument));
            }

            std::size_t maximum = remaining - reserve;
            if (!argument.is_unbounded())
            {
                maximum = (std::min)(maximum, argument.m_Nargs.max());
            }

            const std::size_t take = maximum;
            if (take < argument.m_Nargs.min() && minimum > 0)
            {
                throw RequiredError("missing positional argument: " +
                                    argument_display(argument));
            }

            argument.m_Values.reserve(take);
            for (std::size_t n = 0; n < take; ++n)
            {
                argument.m_Values.emplace_back(argv[tokens[cursor + n]]);
            }
            if (take > 0)
            {
                argument.m_Occurrences = 1;
            }
            cursor += take;
        }

        if (cursor < tokens.size())
        {
            if (allow_unknown)
            {
                for (; cursor < tokens.size(); ++cursor)
                {
                    record_unknown(static_cast<std::size_t>(tokens[cursor]),
                                   argv[tokens[cursor]], true);
                }
                return;
            }
            throw ParseError("unrecognized positional argument: " +
                                 std::string(argv[tokens[cursor]]),
                             ErrorCode::UnknownPositional);
        }

        for (std::size_t index : m_Positionals)
        {
            const Argument &argument = m_Arguments[index];
            if (!sourced && argument.m_Occurrences == 0 && argument.m_Required &&
                argument.m_DefaultValues.empty() &&
                !argument.extras().env_var.has_value())
            {
                throw RequiredError("missing positional argument: " +
                                    argument_display(argument));
            }
        }
    }

    ARGPARSE_INLINE void ArgumentParser::parse_impl(int argc, char **argv,
                                           bool allow_unknown)
    {
        reset_parse_state();

        if (m_Program.empty() && argc > 0 && argv != nullptr &&
            argv[0] != nullptr)
        {
            m_Program = argv[0];
        }

        m_ScratchPositionals.clear();
        m_Posix = inherits(&Hooks::posix);
        int subcommand_index = -1;
        const std::string *subcommand_name = nullptr;
        ArgumentParser *subparser = nullptr;

        int index = 1;
        while (index < argc)
        {
            const string_view token = argv[index];
            if (token == "--")
            {
                for (++index; index < argc; ++index)
                {
                    m_ScratchPositionals.push_back(index);
                }
                break;
            }

            if (should_treat_as_optional(token))
            {
                if (token[1] == '-')
                {
                    consume_long_option(token, index, argc, argv, allow_unknown);
                }
                else
                {
                    consume_short_cluster(token, index, argc, argv, allow_unknown);
                }
                ++index;
                continue;
            }

            if (!m_Subcommands.empty())
            {
                if (ArgumentParser *found = find_subcommand(token, subcommand_name))
                {
                    subcommand_index = index;
                    subparser = found;
                    break;
                }

                if (m_Positionals.empty())
                {
                    // A default subcommand receives every token that is not a
                    // parent option or a registered subcommand, including
                    // positionals belonging to the child.
                    if (m_DefaultSubcommand.empty())
                    {
                        fail_unknown_subcommand(std::string(token));
                    }
                    subparser = find_subcommand(m_DefaultSubcommand, subcommand_name);
                    if (subparser == nullptr)
                    {
                        throw UsageError("unknown default subcommand: " +
                                         m_DefaultSubcommand);
                    }
                    subcommand_index = index - 1;
                    break;
                }
            }

            m_ScratchPositionals.push_back(index);
            ++index;
            if (m_Posix)
            {
                for (; index < argc; ++index)
                {
                    m_ScratchPositionals.push_back(index);
                }
            }
        }

        assign_positionals(argv, allow_unknown);
        rebuild_unknown();
        // A subcommand may still add to this command's global options, so
        // validation waits for it when there are any.
        const bool late = (subparser != nullptr || !m_DefaultSubcommand.empty()) &&
                          has_global_option();
        if (!late)
        {
            finalize_and_validate();
            build_namespace();
        }

        const auto dispatch = [&](ArgumentParser &child,
                                  const std::string &canonical,
                                  int first_child_index)
        {
            std::string &program = child.m_Program;
            program.clear();
            if (!m_Program.empty())
            {
                program += m_Program;
                program += ' ';
            }
            program += canonical;
            child.m_HelpFormatter.program(program);

            // The child never reads argv[0] (its program name is already set),
            // so it can parse the tail of our argv in place.
            char *none[1] = {&program[0]};
            const bool has_tail = first_child_index < argc;
            const int child_argc = has_tail ? argc - first_child_index + 1 : 1;
            char **child_argv = has_tail ? argv + first_child_index - 1 : none;

            m_Active = &child;
            try
            {
                // Bindings are applied once, by the command the caller parsed with.
                child.parse_impl(child_argc, child_argv, allow_unknown);
                const Namespace &child_namespace = child.m_Namespace;

                m_Namespace.m_Subcommand = canonical;
                if (!m_SpareNamespace)
                {
                    m_SpareNamespace = detail::make_unique<Namespace>();
                }
                *m_SpareNamespace = child_namespace;
                m_Namespace.m_SubcommandNamespace = std::move(m_SpareNamespace);

                if (allow_unknown)
                {
                    const std::size_t offset =
                        first_child_index > 0
                            ? static_cast<std::size_t>(first_child_index - 1)
                            : 0;
                    merge_unknown(child, offset);
                    rebuild_unknown();
                }
                if (late)
                {
                    finalize_and_validate();
                    build_namespace();
                }
            }
            catch (const HelpError &error)
            {
                m_HelpShowHidden = error.show_hidden();
                throw;
            }
        };

        if (subparser != nullptr)
        {
            dispatch(*subparser, *subcommand_name, subcommand_index + 1);
            return;
        }

        if (!m_DefaultSubcommand.empty())
        {
            const std::string *canonical = nullptr;
            ArgumentParser *fallback =
                find_subcommand(m_DefaultSubcommand, canonical);
            if (fallback == nullptr)
            {
                throw UsageError("unknown default subcommand: " +
                                 m_DefaultSubcommand);
            }
            dispatch(*fallback, *canonical, argc);
            return;
        }

        if (m_RequireSubcommand)
        {
            std::string message = "a subcommand is required";
            if (!m_Subcommands.empty())
            {
                message += " (choose from ";
                for (std::size_t i = 0; i < m_Subcommands.size(); ++i)
                {
                    if (i != 0)
                    {
                        message += ", ";
                    }
                    message += m_Subcommands[i].first;
                }
                message += ")";
            }
            throw RequiredError(message);
        }
    }

    ARGPARSE_INLINE bool ArgumentParser::argument_supplied(const Argument &argument) const
    {
        return argument.m_Occurrences > 0 || argument.m_Source == ValueSource::Environment ||
               argument.m_Source == ValueSource::External ||
               argument.m_Source == ValueSource::Default;
    }


    ARGPARSE_INLINE void ArgumentParser::finalize_and_validate()
    {
        // 1. Value precedence: CLI > environment > explicit default > action
        // default. Implicit values are only applied while consuming an option.
        // Added sources and config files slot in around the environment.
        const External external = external_hook();
        if (external != nullptr)
        {
            external(*this, nullptr, 0);
        }
        for (auto &argument : m_Arguments)
        {
            if (argument.m_Occurrences != 0 || !argument.m_Values.empty())
            {
                continue;
            }
            const bool sourced = external != nullptr &&
                                 argument.m_Action != Argument::ActionType::Help &&
                                 argument.m_Action != Argument::ActionType::HelpAll &&
                                 argument.m_Action != Argument::ActionType::Version;
            if (sourced)
            {
                external(*this, &argument, 1);
            }

            if (argument.m_Values.empty() && argument.extras().env_var.has_value())
            {
                const std::string variable = m_EnvPrefix + *argument.extras().env_var;
                const char *value = std::getenv(variable.c_str());
                if (value != nullptr)
                {
                    argument.m_Values = {std::string(value)};
                    argument.m_Source = ValueSource::Environment;
                }
            }

            if (sourced && argument.m_Values.empty())
            {
                external(*this, &argument, 2);
            }

            if (argument.m_Values.empty() && !argument.m_DefaultValues.empty())
            {
                argument.m_Values = argument.m_DefaultValues;
                argument.m_Source = ValueSource::Default;
            }

            if (argument.m_Values.empty())
            {
                if (argument.m_Action == Argument::ActionType::StoreTrue ||
                    argument.m_Action == Argument::ActionType::StoreFalse ||
                    argument.m_Action == Argument::ActionType::Count)
                {
                    argument.m_Source = ValueSource::ActionDefault;
                }
                switch (argument.m_Action)
                {
                case Argument::ActionType::StoreTrue:
                    argument.m_Values = {"false"};
                    break;
                case Argument::ActionType::StoreFalse:
                    argument.m_Values = {"true"};
                    break;
                case Argument::ActionType::Count:
                    argument.m_Values = {"0"};
                    break;
                default:
                    break;
                }
            }
        }

        // 2. Group cardinality. Groups count explicit command line
        // occurrences; defaults and environment values do not satisfy them.
        for (const auto &group : m_Groups)
        {
            const GroupCardinality rule = group.m_Cardinality;
            if (rule == GroupCardinality::All)
            {
                continue;
            }
            std::size_t supplied = 0;
            for (std::size_t index : group.m_ArgumentIndices)
            {
                supplied += m_Arguments[index].m_Occurrences > 0;
            }
            const bool too_many = supplied > 1 && rule != GroupCardinality::AtLeastOne;
            const bool too_few = supplied == 0 && rule != GroupCardinality::AtMostOne;
            if (too_many || too_few)
            {
                fail_group(group, too_many);
            }
        }

        // 3. Required arguments. Default and environment values satisfy the
        // requirement; a configured default is a supported fallback.
        for (auto &argument : m_Arguments)
        {
            if (!argument.m_Required)
            {
                continue;
            }
            if (argument.m_Values.empty())
            {
                if (m_InteractiveHandler)
                {
                    const auto value = m_InteractiveHandler(argument);
                    if (value.has_value() && !value->empty())
                    {
                        argument.m_Values = {*value};
                        argument.m_Occurrences = 1;
                        argument.m_Source = ValueSource::Interactive;
                    }
                }
                if (argument.m_Values.empty())
                {
                    throw RequiredError("required argument missing: " +
                                        argument_display(argument));
                }
            }
        }

        // 4. Choices.
        for (const auto &argument : m_Arguments)
        {
            if (!argument.m_Extras || argument.extras().choices.empty())
            {
                continue;
            }
            for (const auto &value : argument.m_Values)
            {
                if (std::find(argument.extras().choices.begin(),
                              argument.extras().choices.end(),
                              value) == argument.extras().choices.end())
                {
                    std::string message =
                        "invalid choice for argument '" +
                        argument_display(argument) + "': " + value +
                        " (choose from ";
                    for (std::size_t i = 0; i < argument.extras().choices.size(); ++i)
                    {
                        if (i != 0)
                        {
                            message += ", ";
                        }
                        message += argument.extras().choices[i];
                    }
                    message += ")";
                    throw ArgumentError(message, ErrorCode::InvalidChoice);
                }
            }
        }

        // 5. Validators. Multiple validators compose with AND. Exceptions from
        // user callbacks are converted into ArgumentError diagnostics.
        for (const auto &argument : m_Arguments)
        {
            if (!argument.m_Extras || argument.extras().validators.empty())
            {
                continue;
            }
            for (const auto &value : argument.m_Values)
            {
                for (const auto &validator : argument.extras().validators)
                {
                    bool valid = false;
                    try
                    {
                        valid = validator.predicate(value);
                    }
                    catch (const ArgumentError &)
                    {
                        throw;
                    }
                    catch (const std::exception &error)
                    {
                        throw ArgumentError(
                            "validator for '" + argument_display(argument) +
                                "' threw: " + error.what(),
                            ErrorCode::InvalidValue);
                    }
                    catch (...)
                    {
                        throw ArgumentError(
                            "validator for '" + argument_display(argument) +
                                "' threw an unknown exception",
                            ErrorCode::InvalidValue);
                    }

                    if (!valid)
                    {
                        std::string message = validator.message;
                        if (message.empty())
                        {
                            message = "invalid value for argument '" +
                                      argument_display(argument) + "': " + value;
                            if (!validator.expected.empty())
                            {
                                message += " (expected " + validator.expected + ")";
                            }
                        }
                        throw ArgumentError(message, ErrorCode::InvalidValue);
                    }
                }
            }
        }

        // 6. Dependencies, conflicts, and all-of requirements.
        for (const auto &argument : m_Arguments)
        {
            if (!argument.m_Extras)
            {
                continue;
            }
            if (argument.extras().depends_on.has_value())
            {
                const Argument *dependency =
                    find_argument(*argument.extras().depends_on);
                if (dependency == nullptr)
                {
                    throw UsageError("unknown dependency '" +
                                     *argument.extras().depends_on +
                                     "' for argument '" +
                                     argument_display(argument) + "'");
                }
                if (argument_supplied(*dependency) &&
                    !argument_supplied(argument))
                {
                    throw RequiredIfError(
                        "argument '" + argument_display(argument) +
                        "' is required when '" +
                        argument_display(*dependency) + "' is present");
                }
            }

            if (!argument.extras().requires_all.empty() &&
                argument_supplied(argument))
            {
                for (const auto &name : argument.extras().requires_all)
                {
                    const Argument *dependency = find_argument(name);
                    if (dependency == nullptr)
                    {
                        throw UsageError("unknown dependency '" + name +
                                         "' for argument '" +
                                         argument_display(argument) + "'");
                    }
                    if (!argument_supplied(*dependency))
                    {
                        throw RequiredIfError(
                            "argument '" + argument_display(argument) +
                            "' requires '" + argument_display(*dependency) +
                            "'");
                    }
                }
            }

            if (argument_supplied(argument))
            {
                for (const auto &name : argument.extras().conflicts_with)
                {
                    const Argument *conflict = find_argument(name);
                    if (conflict == nullptr)
                    {
                        throw UsageError("unknown conflict '" + name +
                                         "' for argument '" +
                                         argument_display(argument) + "'");
                    }
                    if (argument_supplied(*conflict))
                    {
                        throw ArgumentError(
                            "argument '" + argument_display(argument) +
                                "' cannot be used together with '" +
                                argument_display(*conflict) + "'",
                            ErrorCode::MutuallyExclusive);
                    }
                }
            }
        }
    }

    ARGPARSE_INLINE void ArgumentParser::layout_namespace()
    {
        // Arguments are only ever appended and their dest never changes, so the
        // layout stays valid until the argument count changes.
        const std::size_t count = m_Arguments.size();
        std::vector<std::uint32_t> order(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            order[i] = static_cast<std::uint32_t>(i);
        }
        std::vector<std::uint32_t> hashes(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            hashes[i] = detail::hash_name(m_Arguments[i].m_Dest);
        }
        std::sort(order.begin(), order.end(),
                  [&hashes](std::uint32_t lhs, std::uint32_t rhs)
                  { return hashes[lhs] < hashes[rhs]; });
        m_Namespace.m_Entries.resize(count);
        m_NamespaceSlots.resize(count);
        for (std::size_t slot = 0; slot < count; ++slot)
        {
            m_Namespace.m_Entries[slot].name = m_Arguments[order[slot]].m_Dest;
            m_Namespace.m_Entries[slot].hash = hashes[order[slot]];
            m_NamespaceSlots[order[slot]] = static_cast<std::uint32_t>(slot);
        }
    }

    ARGPARSE_INLINE void ArgumentParser::build_namespace()
    {
        if (m_Namespace.m_Entries.size() != m_Arguments.size())
        {
            layout_namespace();
        }
        for (std::size_t i = 0; i < m_Arguments.size(); ++i)
        {
            Argument &argument = m_Arguments[i];
            Namespace::Entry &entry = m_Namespace.m_Entries[m_NamespaceSlots[i]];
            // Hand the buffer over. The argument receives the previous parse's
            // buffer and clears it on the next reset, so capacity is recycled.
            entry.values.swap(argument.m_Values);
            entry.provided = argument.m_Occurrences > 0;
            entry.source = argument.m_Source != ValueSource::None ? argument.m_Source
                           : entry.provided                      ? ValueSource::CommandLine
                                                                 : ValueSource::None;
        }
    }

    //-----------------------------------------------------------------------------
    // [SECTION] Extension points
    //-----------------------------------------------------------------------------

    ARGPARSE_INLINE ArgumentParser::Hooks &ArgumentParser::hooks()
    {
        if (!m_Hooks)
        {
            m_Hooks = detail::make_unique<Hooks>();
        }
        return *m_Hooks;
    }

    ARGPARSE_INLINE bool ArgumentParser::inherits(bool Hooks::*flag) const
    {
        for (const ArgumentParser *parser = this; parser != nullptr; parser = parser->m_Parent)
        {
            if (parser->m_Hooks && parser->m_Hooks.get()->*flag)
            {
                return true;
            }
        }
        return false;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::add_source(detail::callback_for<ValueProvider> source,
                                                               bool above_environment)
    {
        if (!source)
        {
            throw ArgumentError("value source must be callable",
                                ErrorCode::InvalidRegistration);
        }
        Hooks &state = hooks();
        state.sources.emplace_back(std::move(source), above_environment);
        state.external = &ArgumentParser::resolve_external;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::config_file(const std::string &path,
                                                                bool required)
    {
        const ConfigFile file(path, required);
        return add_source([file](const Argument &argument, const std::string &command)
                          { return file.find(command, argument.dest()); });
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::config_option(const std::string &name)
    {
        Hooks &state = hooks();
        state.config_option = name;
        state.external = &ArgumentParser::resolve_external;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::help_renderer(detail::callback_for<HelpRenderer> renderer)
    {
        Hooks &state = hooks();
        state.help_renderer = std::move(renderer);
        state.render_help = &ArgumentParser::render_model;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::error_formatter(detail::callback_for<ErrorFormatter> formatter)
    {
        hooks().error_formatter = std::move(formatter);
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::allow_abbrev(bool value)
    {
        hooks().abbrev = value;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::posix(bool value)
    {
        hooks().posix = value;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::version(std::string text)
    {
        hooks().version = std::move(text);
        if (try_lookup_option("--version") == nullptr)
        {
            add_argument("--version")
                .action("version")
                .default_value(false)
                .help("show version information and exit")
                .global(); // subcommands accept it too
        }
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::on_run(detail::callback_for<CommandHandler> handler)
    {
        hooks().handler = std::move(handler);
        return *this;
    }

    ARGPARSE_INLINE int ArgumentParser::run(int argc, char **argv, std::ostream &out,
                                            std::ostream &err)
    {
        const ParseResult result = try_parse_args(argc, argv);
        if (!result)
        {
            return report(ParseFailure(result.code, result.message), out, err);
        }
        return invoke(*result, nullptr, out);
    }

    ARGPARSE_INLINE std::string ArgumentParser::report_text(const ParseFailure &failure, bool &to_out)
    {
        to_out = true;
        if (failure.code == ErrorCode::HelpRequested)
        {
            return active_command().format_help();
        }
        if (failure.code == ErrorCode::VersionRequested)
        {
            return failure.message + '\n';
        }
        to_out = false;
        return active_command().format_error(ArgumentError(failure.message, failure.code));
    }

    ARGPARSE_INLINE int ArgumentParser::report(const ParseFailure &failure, std::ostream &out,
                                               std::ostream &err)
    {
        bool to_out = false;
        const std::string text = report_text(failure, to_out);
        (to_out ? out : err) << text;
        return failure.exit_code();
    }

    ARGPARSE_INLINE int ArgumentParser::invoke(const Namespace &args, const Context *parent,
                                               std::ostream &out) const
    {
        const Context context(*this, args, parent);
        if (m_Active != nullptr && args.has_subcommand())
        {
            return m_Active->invoke(args.subcommand_namespace(), &context, out);
        }
        if (m_Hooks && m_Hooks->handler)
        {
            return m_Hooks->handler(context);
        }
        print_help(out);
        return 0;
    }

    ARGPARSE_INLINE ArgumentParser &ArgumentParser::active_command()
    {
        ArgumentParser *parser = this;
        while (parser->m_Active != nullptr)
        {
            parser = parser->m_Active;
        }
        return *parser;
    }

    ARGPARSE_INLINE const ArgumentParser &ArgumentParser::active_command() const
    {
        return const_cast<ArgumentParser *>(this)->active_command();
    }

    ARGPARSE_INLINE std::string ArgumentParser::command_path() const
    {
        if (m_Parent == nullptr)
        {
            return std::string();
        }
        std::string path = m_Parent->command_path();
        for (const Subcommand &entry : m_Parent->m_Subcommands)
        {
            if (entry.second.get() == this)
            {
                if (!path.empty())
                {
                    path += ' ';
                }
                path += entry.first;
                break;
            }
        }
        return path;
    }

    ARGPARSE_INLINE bool ArgumentParser::has_global_option() const
    {
        for (const Argument &argument : m_Arguments)
        {
            if (argument.extras().global)
            {
                return true;
            }
        }
        return false;
    }

    ARGPARSE_COLD ARGPARSE_INLINE ArgumentParser::Argument *ArgumentParser::resolve_option(
        string_view name, ArgumentParser *&owner, bool &negated, bool allow_unknown)
    {
        // A global option of an enclosing command, spelled exactly.
        for (ArgumentParser *parser = m_Parent; parser != nullptr; parser = parser->m_Parent)
        {
            Argument *found = parser->try_lookup_option(name);
            if (found != nullptr && found->extras().global)
            {
                owner = parser;
                return found;
            }
        }
        if (name.size() < 3 || name[1] != '-')
        {
            return nullptr;
        }

        // --no-name for a negatable flag.
        if (name.size() > 5 && name.substr(0, 5) == "--no-")
        {
            const std::string positive = "--" + std::string(name.substr(5));
            for (ArgumentParser *parser = this; parser != nullptr; parser = parser->m_Parent)
            {
                Argument *found = parser->try_lookup_option(positive);
                if (found != nullptr && (parser == this || found->extras().global) &&
                    found->extras().negatable &&
                    (found->m_Action == Argument::ActionType::StoreTrue ||
                     found->m_Action == Argument::ActionType::StoreFalse))
                {
                    owner = parser;
                    negated = true;
                    return found;
                }
            }
        }

        // An unambiguous prefix.
        if (!inherits(&Hooks::abbrev))
        {
            return nullptr;
        }
        Argument *match = nullptr;
        std::string candidates;
        bool ambiguous = false;
        for (ArgumentParser *parser = this; parser != nullptr; parser = parser->m_Parent)
        {
            for (const std::string &key : parser->m_OptionKeys)
            {
                if (key.size() < 3 || key[1] != '-' ||
                    key.compare(0, name.size(), name.data(), name.size()) != 0)
                {
                    continue;
                }
                Argument *found = parser->try_lookup_option(key);
                if (parser != this && !found->extras().global)
                {
                    continue;
                }
                candidates += candidates.empty() ? key : ", " + key;
                if (match == nullptr)
                {
                    match = found;
                    owner = parser;
                }
                else if (match != found)
                {
                    ambiguous = true;
                }
            }
        }
        if (ambiguous)
        {
            owner = this;
            if (!allow_unknown)
            {
                throw ParseError("ambiguous option '" + std::string(name) + "' (could be " +
                                     candidates + ")",
                                 ErrorCode::UnknownOption);
            }
            return nullptr;
        }
        return match;
    }

    ARGPARSE_INLINE void ArgumentParser::negate(Argument &argument)
    {
        ++argument.m_Occurrences;
        argument.m_Values.assign(
            1, argument.m_Action == Argument::ActionType::StoreFalse ? "true" : "false");
    }

    ARGPARSE_INLINE ArgumentParser::External ArgumentParser::external_hook() const
    {
        for (const ArgumentParser *parser = this; parser != nullptr; parser = parser->m_Parent)
        {
            if (parser->m_Hooks && parser->m_Hooks->external != nullptr)
            {
                return parser->m_Hooks->external;
            }
        }
        return nullptr;
    }

    /**
     * Values from sources and config files, in three steps: 0 prepares this
     * command, 1 and 2 fill one argument from sources above or below the
     * environment. It sits behind a pointer that add_source(), config_file() and
     * config_option() install, so programs that use none of them do not link it.
     */
    ARGPARSE_INLINE bool ArgumentParser::resolve_external(ArgumentParser &parser,
                                                          Argument *argument, int step)
    {
        if (step == 0)
        {
            parser.config(); // load while this command's --config value is still here
            return false;
        }
        if (step == 1)
        {
            return parser.apply_sources(*argument, true);
        }
        const std::string section = parser.command_path();
        for (ArgumentParser *owner = &parser; owner != nullptr; owner = owner->m_Parent)
        {
            const ConfigFile *file = owner->config();
            if (file == nullptr || owner->find_argument(owner->m_Hooks->config_option) == argument)
            {
                continue;
            }
            if (optional<std::vector<std::string>> values = file->find(section, argument->m_Dest))
            {
                argument->m_Values = std::move(*values);
                argument->m_Source = ValueSource::External;
                return true;
            }
        }
        return parser.apply_sources(*argument, false);
    }

    ARGPARSE_INLINE std::string ArgumentParser::render_model(const ArgumentParser &parser,
                                                             const detail::callback_for<HelpRenderer> &renderer,
                                                             optional<bool> show_hidden)
    {
        return renderer(parser.help_model(show_hidden));
    }

    ARGPARSE_INLINE bool ArgumentParser::apply_sources(Argument &argument, bool above_environment)
    {
        const std::string command = command_path();
        for (const ArgumentParser *parser = this; parser != nullptr; parser = parser->m_Parent)
        {
            if (!parser->m_Hooks)
            {
                continue;
            }
            for (const auto &source : parser->m_Hooks->sources)
            {
                if (source.second != above_environment)
                {
                    continue;
                }
                optional<std::vector<std::string>> values = source.first(argument, command);
                if (values && !values->empty())
                {
                    argument.m_Values = std::move(*values);
                    argument.m_Source = ValueSource::External;
                    return true;
                }
            }
        }
        return false;
    }

    ARGPARSE_INLINE const ConfigFile *ArgumentParser::config()
    {
        if (!m_Hooks || m_Hooks->config_option.empty())
        {
            return nullptr;
        }
        if (!m_Hooks->config_loaded)
        {
            const Argument *option = find_argument(m_Hooks->config_option);
            if (option == nullptr)
            {
                throw UsageError("unknown config option: " + m_Hooks->config_option);
            }
            std::string path;
            bool required = true;
            if (!option->m_Values.empty())
            {
                path = option->m_Values.front();
                required = option->m_Source != ValueSource::Default;
            }
            else
            {
                const char *value = nullptr;
                if (option->extras().env_var.has_value())
                {
                    value = std::getenv((m_EnvPrefix + *option->extras().env_var).c_str());
                }
                if (value != nullptr)
                {
                    path = value;
                }
                else if (!option->m_DefaultValues.empty())
                {
                    path = option->m_DefaultValues.front();
                    required = false;
                }
            }
            if (!path.empty())
            {
                m_Hooks->config = std::make_shared<const ConfigFile>(path, required);
            }
            m_Hooks->config_loaded = true;
        }
        return m_Hooks->config.get();
    }

    //-----------------------------------------------------------------------------
    // [SECTION] ConfigFile definitions
    //-----------------------------------------------------------------------------

    ARGPARSE_INLINE ConfigFile::ConfigFile(const std::string &path, bool required)
    {
        std::FILE *file = std::fopen(path.c_str(), "rb");
        if (file == nullptr)
        {
            if (required)
            {
                throw ArgumentError("cannot open config file: " + path, ErrorCode::Io);
            }
            return;
        }
        const std::unique_ptr<std::FILE, int (*)(std::FILE *)> guard(file, &std::fclose);
        std::string text;
        char buffer[4096];
        for (std::size_t read = 0; (read = std::fread(buffer, 1, sizeof buffer, file)) != 0;)
        {
            text.append(buffer, read);
        }
        if (std::ferror(file) != 0)
        {
            throw ArgumentError("cannot read config file: " + path, ErrorCode::Io);
        }

        std::string section;
        std::size_t number = 0;
        for (std::size_t start = 0; start < text.size();)
        {
            std::size_t end = text.find('\n', start);
            end = end == std::string::npos ? text.size() : end;
            add_line(text.substr(start, end - start), section, path, ++number);
            start = end + 1;
        }
    }

    ARGPARSE_INLINE void ConfigFile::add_line(std::string line, std::string &section,
                                              const std::string &path, std::size_t number)
    {
        const auto trim = [](const std::string &text) -> std::string
        {
            const std::size_t first = text.find_first_not_of(" \t\r");
            return first == std::string::npos
                       ? std::string()
                       : text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
        };
        if (number == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
        {
            line.erase(0, 3); // UTF-8 byte order mark
        }
        line = trim(line);
        if (line.empty() || line.front() == '#' || line.front() == ';')
        {
            return;
        }
        if (line.front() == '[' && line.back() == ']')
        {
            section = trim(line.substr(1, line.size() - 2));
            return;
        }
        const std::size_t equals = line.find('=');
        const std::string key = equals == std::string::npos ? std::string() : trim(line.substr(0, equals));
        if (key.empty())
        {
            throw ArgumentError(path + ":" + std::to_string(number) + ": expected 'key = value'",
                                ErrorCode::Io);
        }
        std::string value = trim(line.substr(equals + 1));
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') &&
            value.back() == value.front())
        {
            value = value.substr(1, value.size() - 2);
        }
        m_Items.push_back({section, key, std::move(value)});
    }

    ARGPARSE_INLINE optional<std::vector<std::string>> ConfigFile::find(
        const std::string &section, const std::string &key) const
    {
        std::vector<std::string> values;
        for (const Item &item : m_Items)
        {
            if (item.key == key && item.section == section)
            {
                values.push_back(item.value);
            }
        }
        if (values.empty())
        {
            return nullopt;
        }
        return optional<std::vector<std::string>>(std::move(values));
    }

    //-----------------------------------------------------------------------------
    // [SECTION] Shell completion
    //-----------------------------------------------------------------------------

    ARGPARSE_INLINE std::string ArgumentParser::generate_completion_script(
        Shell shell) const
    {
        std::string identifier;
        for (char c : m_Program)
        {
            identifier += std::isalnum(static_cast<unsigned char>(c)) || c == '_'
                              ? c
                              : '_';
        }
        if (identifier.empty())
        {
            identifier = "argparse";
        }

        std::vector<std::string> options;
        std::vector<std::string> subcommands;
        for (const auto &argument : m_Arguments)
        {
            if (argument.m_Kind != Argument::Kind::Optional || argument.m_Hidden)
            {
                continue;
            }
            for (const auto &name : argument.m_OptionNames)
            {
                options.push_back(name);
            }
        }
        for (const auto &entry : m_Subcommands)
        {
            subcommands.push_back(entry.first);
        }

        const auto join = [](const std::vector<std::string> &values)
        {
            std::ostringstream stream;
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                if (i != 0)
                {
                    stream << " ";
                }
                stream << values[i];
            }
            return stream.str();
        };

        const auto escape_single = [](const std::string &text)
        {
            std::string result;
            for (char c : text)
            {
                if (c == '\'')
                {
                    result += "'\\''";
                }
                else
                {
                    result += c;
                }
            }
            return result;
        };

        std::ostringstream stream;
        switch (shell)
        {
        case Shell::Bash:
        {
            stream << "_" << identifier << "_completion() {\n";
            stream << "  local cur prev opts\n";
            stream << "  COMPREPLY=()\n";
            stream << "  cur=\"${COMP_WORDS[COMP_CWORD]}\"\n";
            stream << "  prev=\"${COMP_WORDS[COMP_CWORD-1]}\"\n";
            stream << "  opts=\"" << join(options) << "\"\n";
            stream << "  case \"$prev\" in\n";
            for (const auto &argument : m_Arguments)
            {
                if (argument.m_Kind != Argument::Kind::Optional ||
                    argument.m_Hidden || argument.extras().choices.empty() ||
                    !argument.takes_value())
                {
                    continue;
                }
                stream << "    ";
                for (std::size_t i = 0; i < argument.m_OptionNames.size(); ++i)
                {
                    if (i != 0)
                    {
                        stream << "|";
                    }
                    stream << argument.m_OptionNames[i];
                }
                stream << ") COMPREPLY=( $(compgen -W \""
                       << join(argument.extras().choices) << "\" -- \"$cur\") ); return 0 ;;\n";
            }
            stream << "  esac\n";
            stream << "  if [[ \"$cur\" == -* ]]; then\n";
            stream << "    COMPREPLY=( $(compgen -W \"$opts\" -- \"$cur\") )\n";
            stream << "    return 0\n";
            stream << "  fi\n";
            stream << "  COMPREPLY=( $(compgen -W \"" << join(subcommands)
                   << "\" -- \"$cur\") )\n";
            stream << "}\n";
            stream << "complete -F _" << identifier << "_completion "
                   << m_Program << "\n";
            break;
        }
        case Shell::Zsh:
        {
            stream << "#compdef " << m_Program << "\n\n";
            stream << "_" << identifier << "() {\n";
            stream << "  _arguments \\\n";
            for (const auto &argument : m_Arguments)
            {
                if (argument.m_Kind != Argument::Kind::Optional ||
                    argument.m_Hidden)
                {
                    continue;
                }
                const std::string help = escape_single(argument.m_Help);
                for (const auto &name : argument.m_OptionNames)
                {
                    stream << "    '" << name << "[" << help << "]";
                    if (argument.takes_value())
                    {
                        if (!argument.extras().choices.empty())
                        {
                            stream << ":" << argument.m_Dest << ":("
                                   << join(argument.extras().choices) << ")";
                        }
                        else
                        {
                            stream << ":" << argument.m_Dest << ":";
                        }
                    }
                    stream << "' \\\n";
                }
            }
            for (const auto &entry : m_Subcommands)
            {
                stream << "    '" << entry.first << ":"
                       << escape_single(entry.second->description())
                       << "' \\\n";
            }
            stream << "    '*::argument:'\n";
            stream << "}\n\n";
            stream << "_" << identifier << " \"$@\"\n";
            break;
        }
        case Shell::Fish:
        {
            for (const auto &argument : m_Arguments)
            {
                if (argument.m_Kind != Argument::Kind::Optional ||
                    argument.m_Hidden)
                {
                    continue;
                }
                stream << "complete -c " << m_Program;
                for (const auto &name : argument.m_OptionNames)
                {
                    if (name.rfind("--", 0) == 0)
                    {
                        stream << " -l " << name.substr(2);
                    }
                    else
                    {
                        stream << " -s " << name.substr(1);
                    }
                }
                if (argument.takes_value())
                {
                    stream << " -r";
                }
                if (!argument.extras().choices.empty())
                {
                    stream << " -a \"" << join(argument.extras().choices) << "\"";
                }
                if (!argument.m_Help.empty())
                {
                    stream << " -d \"" << argument.m_Help << "\"";
                }
                stream << "\n";
            }
            if (!subcommands.empty())
            {
                stream << "complete -c " << m_Program << " -f -a \""
                       << join(subcommands) << "\"\n";
            }
            break;
        }
        case Shell::PowerShell:
        {
            stream << "Register-ArgumentCompleter -Native -CommandName '"
                   << m_Program << "' -ScriptBlock {\n";
            stream << "  param($wordToComplete, $commandAst, $cursorPosition)\n";
            stream << "  $options = @(";
            for (std::size_t i = 0; i < options.size(); ++i)
            {
                if (i != 0)
                {
                    stream << ", ";
                }
                stream << "'" << options[i] << "'";
            }
            stream << ")\n";
            stream << "  $subcommands = @(";
            for (std::size_t i = 0; i < subcommands.size(); ++i)
            {
                if (i != 0)
                {
                    stream << ", ";
                }
                stream << "'" << subcommands[i] << "'";
            }
            stream << ")\n";
            stream << "  ($options + $subcommands) | Where-Object { $_ -like \"$wordToComplete*\" } | ForEach-Object {\n";
            stream << "    [System.Management.Automation.CompletionResult]::new($_, $_, 'ParameterValue', $_)\n";
            stream << "  }\n";
            stream << "}\n";
            break;
        }
        }
        return stream.str();
    }

    ARGPARSE_INLINE std::string ArgumentParser::generate_completion_script(
        const std::string &shell) const
    {
        const std::string lowered = detail::to_lower(shell);
        if (lowered == "bash")
        {
            return generate_completion_script(Shell::Bash);
        }
        if (lowered == "zsh")
        {
            return generate_completion_script(Shell::Zsh);
        }
        if (lowered == "fish")
        {
            return generate_completion_script(Shell::Fish);
        }
        if (lowered == "powershell" || lowered == "pwsh")
        {
            return generate_completion_script(Shell::PowerShell);
        }
        throw ArgumentError("unsupported completion shell: " + shell,
                            ErrorCode::Usage);
    }

    //-----------------------------------------------------------------------------
    // [SECTION] Namespace definitions
    //-----------------------------------------------------------------------------

    ARGPARSE_INLINE ArgumentParser::Namespace::Namespace(const Namespace &other)
        : m_Entries(other.m_Entries),
          m_Subcommand(other.m_Subcommand)
    {
        if (other.m_SubcommandNamespace)
        {
            m_SubcommandNamespace =
                detail::make_unique<Namespace>(*other.m_SubcommandNamespace);
        }
    }

    ARGPARSE_INLINE ArgumentParser::Namespace &ArgumentParser::Namespace::operator=(
        const Namespace &other)
    {
        if (this == &other)
        {
            return *this;
        }
        m_Entries = other.m_Entries;
        m_Subcommand = other.m_Subcommand;
        if (other.m_SubcommandNamespace)
        {
            m_SubcommandNamespace =
                detail::make_unique<Namespace>(*other.m_SubcommandNamespace);
        }
        else
        {
            m_SubcommandNamespace.reset();
        }
        return *this;
    }

    ARGPARSE_INLINE const ArgumentParser::Namespace::Entry *ArgumentParser::Namespace::find(
        string_view name) const
    {
        const std::uint32_t hash = detail::hash_name(name);
        auto iterator = std::lower_bound(
            m_Entries.begin(), m_Entries.end(), hash,
            [](const Entry &entry, std::uint32_t wanted)
            { return entry.hash < wanted; });
        for (; iterator != m_Entries.end() && iterator->hash == hash; ++iterator)
        {
            if (string_view(iterator->name) == name)
            {
                return &*iterator;
            }
        }
        return nullptr;
    }

    ARGPARSE_INLINE bool ArgumentParser::Namespace::has(const std::string &name) const
    {
        return find(name) != nullptr;
    }

    ARGPARSE_INLINE bool ArgumentParser::Namespace::provided(const std::string &name) const
    {
        const Entry *entry = find(name);
        return entry != nullptr && entry->provided;
    }

    ARGPARSE_INLINE const std::vector<std::string> &
    ArgumentParser::Namespace::raw_values(const std::string &name) const
    {
        const Entry *entry = find(name);
        if (entry == nullptr)
        {
            throw ParseError("unknown argument: " + name,
                             ErrorCode::UnknownPositional);
        }
        return entry->values;
    }

    ARGPARSE_INLINE ValueSource ArgumentParser::Namespace::source(const std::string &name) const
    {
        const Entry *entry = find(name);
        return entry != nullptr ? entry->source : ValueSource::None;
    }

    ARGPARSE_INLINE bool ArgumentParser::Namespace::has_subcommand() const
    {
        return !m_Subcommand.empty();
    }

    ARGPARSE_INLINE const std::string &ArgumentParser::Namespace::subcommand() const
    {
        return m_Subcommand;
    }

    ARGPARSE_INLINE const ArgumentParser::Namespace &
    ArgumentParser::Namespace::subcommand_namespace() const
    {
        if (!m_SubcommandNamespace)
        {
            throw ParseError("subcommand namespace not available",
                             ErrorCode::Usage);
        }
        return *m_SubcommandNamespace;
    }

    //-----------------------------------------------------------------------------
    // [SECTION] Argument definitions
    //-----------------------------------------------------------------------------

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::help(
        const std::string &text)
    {
        m_Help = text;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::hidden(bool value)
    {
        m_Hidden = value;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::required(bool value)
    {
        m_Required = value;
        m_RequiredExplicit = true;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::metavar(
        const std::string &text)
    {
        m_Metavar = text;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::action(
        const std::string &name)
    {
        if (name == "store")
        {
            m_Action = ActionType::Store;
            m_Nargs = Nargs::exactly(1);
        }
        else if (name == "store_true")
        {
            m_Action = ActionType::StoreTrue;
            m_Nargs = Nargs::none();
        }
        else if (name == "store_false")
        {
            m_Action = ActionType::StoreFalse;
            m_Nargs = Nargs::none();
        }
        else if (name == "append")
        {
            m_Action = ActionType::Append;
            m_Nargs = Nargs::exactly(1);
        }
        else if (name == "count")
        {
            m_Action = ActionType::Count;
            m_Nargs = Nargs::none();
        }
        else if (name == "help")
        {
            m_Action = ActionType::Help;
            m_Nargs = Nargs::none();
        }
        else if (name == "help_all")
        {
            m_Action = ActionType::HelpAll;
            m_Nargs = Nargs::none();
        }
        else if (name == "version")
        {
            m_Action = ActionType::Version;
            m_Nargs = Nargs::none();
        }
        else
        {
            throw ArgumentError("unknown action: " + name,
                                ErrorCode::InvalidRegistration);
        }
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::nargs(char pattern)
    {
        if (pattern == '?')
        {
            return nargs(Nargs::optional());
        }
        if (pattern == '*')
        {
            return nargs(Nargs::zero_or_more());
        }
        if (pattern == '+')
        {
            return nargs(Nargs::one_or_more());
        }
        throw ArgumentError("unknown nargs pattern: " + std::string(1, pattern),
                            ErrorCode::InvalidRegistration);
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::nargs(Nargs nargs)
    {
        apply_nargs(nargs);
        return *this;
    }

    ARGPARSE_INLINE void ArgumentParser::Argument::apply_nargs(Nargs nargs)
    {
        m_Nargs = nargs;
        if (m_Kind == Kind::Positional && !m_RequiredExplicit)
        {
            m_Required = nargs.min() > 0;
        }
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::default_values(
        std::initializer_list<std::string> values)
    {
        m_DefaultValues.assign(values.begin(), values.end());
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::check(
        const Validator &validator, const std::string &message)
    {
        check(std::function<bool(const std::string &)>(validator), message);
        mutable_extras().validators.back().expected = validator.expected();
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::negatable(bool value)
    {
        mutable_extras().negatable = value;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::global(bool value)
    {
        if (value && m_Kind != Kind::Optional)
        {
            throw ArgumentError("only options can be global: " + m_Dest,
                                ErrorCode::InvalidRegistration);
        }
        mutable_extras().global = value;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::env(
        const std::string &name)
    {
        if (name.empty())
        {
            throw ArgumentError("environment variable name cannot be empty",
                                ErrorCode::InvalidRegistration);
        }
        mutable_extras().env_var = name;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::choices(
        std::initializer_list<std::string> values)
    {
        mutable_extras().choices.assign(values.begin(), values.end());
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::check(
        callback<bool(const std::string &)> validator,
        const std::string &message)
    {
        if (!validator)
        {
            throw ArgumentError("validator must be callable",
                                ErrorCode::InvalidRegistration);
        }
        mutable_extras().validators.push_back({std::move(validator), message, std::string()});
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::depends_on(
        const std::string &name)
    {
        if (name.empty())
        {
            throw ArgumentError("dependency name cannot be empty",
                                ErrorCode::InvalidRegistration);
        }
        mutable_extras().depends_on = name;
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::conflicts_with(
        const std::string &name)
    {
        if (name.empty())
        {
            throw ArgumentError("conflict name cannot be empty",
                                ErrorCode::InvalidRegistration);
        }
        mutable_extras().conflicts_with.push_back(name);
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::requires_all(
        std::initializer_list<std::string> names)
    {
        mutable_extras().requires_all.assign(names.begin(), names.end());
        return *this;
    }

    ARGPARSE_INLINE ArgumentParser::Argument &ArgumentParser::Argument::allow_hyphen_values(
        bool value)
    {
        m_AllowHyphenValues = value;
        return *this;
    }

    ARGPARSE_INLINE const std::string &ArgumentParser::Argument::dest() const
    {
        return m_Dest;
    }

    ARGPARSE_INLINE std::string ArgumentParser::Argument::sanitize_dest(
        const std::string &name)
    {
        std::string result;
        result.reserve(name.size());
        for (char c : name)
        {
            result.push_back(c == '-' ? '_' : c);
        }
        return result;
    }

    ARGPARSE_INLINE bool ArgumentParser::Argument::takes_value() const
    {
        return m_Nargs.max() > 0;
    }

    ARGPARSE_INLINE bool ArgumentParser::Argument::is_unbounded() const
    {
        return m_Nargs.unbounded();
    }

#endif // definitions

} // namespace argparse

#if ARGPARSE_HAS_FORMAT

/** @brief std::format support: "{}" of an ErrorCode is its name, of a ParseFailure its message ("{:c}": name, then message). */
template <>
struct std::formatter<argparse::ErrorCode> : std::formatter<std::string_view>
{
    auto format(argparse::ErrorCode code, std::format_context &context) const
    {
        return std::formatter<std::string_view>::format(argparse::error_code_name(code), context);
    }
};

template <>
struct std::formatter<argparse::ParseFailure>
{
    bool m_WithCode = false;

    constexpr std::format_parse_context::iterator parse(std::format_parse_context &context)
    {
        auto it = context.begin();
        if (it != context.end() && *it == 'c')
        {
            m_WithCode = true;
            ++it;
        }
        if (it != context.end() && *it != '}')
        {
            throw std::format_error("argparse::ParseFailure: the only format option is 'c'");
        }
        return it;
    }
    auto format(const argparse::ParseFailure &failure, std::format_context &context) const
    {
        if (m_WithCode)
        {
            return std::format_to(context.out(), "{}: {}", argparse::error_code_name(failure.code), failure.message);
        }
        return std::format_to(context.out(), "{}", failure.message);
    }
};

/** @brief "{}" is the help text, "{:u}" the usage line. */
template <>
struct std::formatter<argparse::ArgumentParser>
{
    bool m_Usage = false;

    constexpr std::format_parse_context::iterator parse(std::format_parse_context &context)
    {
        auto it = context.begin();
        if (it != context.end() && *it == 'u')
        {
            m_Usage = true;
            ++it;
        }
        if (it != context.end() && *it != '}')
        {
            throw std::format_error("argparse::ArgumentParser: the only format option is 'u'");
        }
        return it;
    }
    auto format(const argparse::ArgumentParser &parser, std::format_context &context) const
    {
        return std::format_to(context.out(), "{}", m_Usage ? parser.format_usage() : parser.format_help());
    }
};

/** @brief "{}" is 4 GiB, "{:e}" the exact text 4GiB, "{:b}" the number of bytes. */
template <>
struct std::formatter<argparse::ByteSize>
{
    char m_Style = 'h';

    constexpr std::format_parse_context::iterator parse(std::format_parse_context &context)
    {
        auto it = context.begin();
        if (it != context.end() && (*it == 'e' || *it == 'b'))
        {
            m_Style = *it;
            ++it;
        }
        if (it != context.end() && *it != '}')
        {
            throw std::format_error("argparse::ByteSize: the format options are 'e' and 'b'");
        }
        return it;
    }
    auto format(const argparse::ByteSize &size, std::format_context &context) const
    {
        if (m_Style == 'b')
        {
            return std::format_to(context.out(), "{}", size.bytes);
        }
        return std::format_to(context.out(), "{}", m_Style == 'e' ? size.exact() : size.human());
    }
};

#endif // ARGPARSE_HAS_FORMAT

#endif // DJOEZEKE_ARGPARSE_ARGPARSE_H

/**
 * LICENSE: MIT License
 *
 * Copyright (c) 2025 Sackey Ezekiel Etrue
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
