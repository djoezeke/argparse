// ===================================================================
// Copyright © 2025 Sackey Ezekiel Etrue
// Distributed under the terms of the MIT license.
// ===================================================================
//
// The macros of argparse that a program still needs after `import argparse;`.
//
// A C++20 module cannot export macros, so ARGPARSE_ENUM_NAMES, which expands to a
// specialization of argparse::enum_names, lives here as well. This header declares nothing
// and includes only three small standard headers, so it costs next to nothing:
//
//     import argparse;
//     #include <argparse/macros.hpp>
//
//     enum class Color { Red, Green };
//     ARGPARSE_ENUM_NAMES(Color, {"red", Color::Red}, {"green", Color::Green})
//
// If <argparse/argparse.hpp> is included too, in either order, this header does nothing: the
// definition is the same one. scripts/gen_module_exports.py --check keeps the two copies equal.
//
#ifndef DJOEZEKE_ARGPARSE_MACROS_H
#define DJOEZEKE_ARGPARSE_MACROS_H

#include <string>
#include <utility>
#include <vector>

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

#endif // DJOEZEKE_ARGPARSE_MACROS_H
