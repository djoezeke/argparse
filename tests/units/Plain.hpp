// A tiny check harness shared by the plain (non-Catch2) tests; it builds as C++11.
#ifndef ARGPARSE_TESTS_PLAIN_HPP
#define ARGPARSE_TESTS_PLAIN_HPP

#include <cstdio>
#include <string>
#include <vector>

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

#define CHECK_THROWS_AS(expr, type)                                                      \
    do                                                                                   \
    {                                                                                    \
        ++g_checks;                                                                      \
        bool thrown_ = false;                                                            \
        try                                                                              \
        {                                                                                \
            expr;                                                                        \
        }                                                                                \
        catch (const type &)                                                             \
        {                                                                                \
            thrown_ = true;                                                              \
        }                                                                                \
        catch (...)                                                                      \
        {                                                                                \
        }                                                                                \
        if (!thrown_)                                                                    \
        {                                                                                \
            ++g_failures;                                                                \
            std::fprintf(stderr, "FAIL %s:%d: %s did not throw %s\n", __FILE__,          \
                         __LINE__, #expr, #type);                                        \
        }                                                                                \
    } while (0)

static inline bool contains(const std::string &text, const std::string &part)
{
    return text.find(part) != std::string::npos;
}

static inline int finish(const char *name)
{
    std::fprintf(stderr, "%s: %d checks, %d failures\n", name, g_checks, g_failures);
    return g_failures ? 1 : 0;
}

#endif
