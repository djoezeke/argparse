#!/usr/bin/env python3
"""Generate (or check) the export list of modules/argparse.cppm.

A C++20 module that wraps a header must name every entity it re-exports: there is no
`export using namespace`. This script asks Clang for the public names declared directly in
`namespace argparse` (and the public nested namespaces `cx` and `validators`), takes the union
over several standard/feature configurations, and rewrites the block of the module interface
unit that sits between the GENERATED markers.

    scripts/gen_module_exports.py            rewrite modules/argparse.cppm in place
    scripts/gen_module_exports.py --check    exit 1 if the file is out of date (for CI)

Needs clang++ (16 or newer) only when run; the generated .cppm is plain C++.
"""
import json
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CPPM = os.path.join(ROOT, "modules", "argparse.cppm")
BEGIN = "// --- BEGIN GENERATED EXPORTS (scripts/gen_module_exports.py) ---"
END = "// --- END GENERATED EXPORTS ---"

# Nested namespaces that are public API; every other nested namespace (detail, detail_cx,
# cx::schema_error, ...) is an implementation detail and stays out.
PUBLIC_NESTED = {"cx", "validators"}
SKIP_KINDS = ("CXXMethodDecl", "CXXConstructorDecl", "CXXDestructorDecl", "CXXConversionDecl",
              "FriendDecl", "StaticAssertDecl", "EmptyDecl")

# Configurations whose union is exported. A name that exists in only one of them (for example
# the std::expected stand-in, or the concepts) is still safe to re-export from a C++20+ module,
# because `using` of a name that this module's build does not declare would fail to compile and
# the build would tell us.
CONFIGS = [
    (["-std=c++20"], []),
    (["-std=c++23"], []),
    (["-std=c++23"], ["-DARGPARSE_NO_STD_EXPECTED"]),
    (["-std=c++20"], ["-DARGPARSE_WITH_RANGES", "-DARGPARSE_WITH_FORMAT"]),
]


def find_clang():
    for name in ("clang++-19", "clang++-18", "clang++-17", "clang++-16", "clang++"):
        if shutil.which(name):
            return name
    sys.exit("gen_module_exports.py: clang++ not found")


def dump(clang, std, extra):
    cmd = [clang] + std + extra + ["-fsyntax-only", "-Xclang", "-ast-dump=json", "-x", "c++",
                                   "-I", os.path.join(ROOT, "include"), "-"]
    res = subprocess.run(cmd, input="#include <argparse/argparse.hpp>\n",
                         capture_output=True, text=True)
    if res.returncode:
        sys.exit("clang failed for %s:\n%s" % (" ".join(std + extra), res.stderr[:3000]))
    return json.loads(res.stdout)


def namespaces(node, name):
    for child in node.get("inner", []):
        if child.get("kind") == "NamespaceDecl":
            if child.get("name") == name and not node.get("name"):
                yield child
        elif child.get("kind") == "LinkageSpecDecl":
            for sub in namespaces(child, name):
                yield sub


def collect(ns, prefix, out):
    # A definition written outside its class (`ArgumentParser::add_argument(...)`, a nested class
    # defined as `struct Outer::Inner {...}`) shows up as a direct child of the namespace too, but
    # its previous declaration lives inside the class. Those are members, not namespace names.
    here = {d.get("id") for d in ns.get("inner", [])}
    for decl in ns.get("inner", []):
        kind, name = decl.get("kind"), decl.get("name")
        prev = decl.get("previousDecl")
        if prev is not None and prev not in here:
            continue
        if kind == "UsingDecl" and name:  # `using std::optional;` re-exports as argparse::optional
            out.add(prefix + name.split("::")[-1])
            continue
        if kind in SKIP_KINDS or decl.get("isImplicit") or not name:
            continue
        if kind == "NamespaceDecl":
            if prefix == "" and name in PUBLIC_NESTED:
                collect(decl, name + "::", out)
            continue
        if kind.endswith("PartialSpecializationDecl") or kind.endswith("SpecializationDecl"):
            continue
        if kind in ("UsingShadowDecl",):
            continue
        out.add(prefix + name)


def macro_block(path):
    """The ARGPARSE_ENUM_NAMES definition (from the CAT helpers to the closing #endif), whitespace-normalized."""
    text = open(path, encoding="utf-8").read()
    start = text.index("#ifndef ARGPARSE_ENUM_NAMES")
    stop = text.index("\n#endif", start)
    body = text[start:stop].split("\n", 1)[1]           # drop the #ifndef line (its comment may differ)
    return " ".join(body.split())


def check_macros():
    """<argparse/macros.hpp> repeats the macro that the main header defines; the two must not drift."""
    a = macro_block(os.path.join(ROOT, "include", "argparse", "argparse.hpp"))
    b = macro_block(os.path.join(ROOT, "include", "argparse", "macros.hpp"))
    if a != b:
        sys.exit("include/argparse/macros.hpp differs from the macro block in argparse.hpp")


def check_reflection_exports():
    """The hand-written reflection block of the module must name every public item of argparse::attr."""
    import re
    header = open(os.path.join(ROOT, "include", "argparse", "argparse.hpp"), encoding="utf-8").read()
    start = header.index("namespace attr\n")
    stop = header.index("} // namespace attr", start)
    body = header[start:stop]
    body = body[body.index("} // namespace detail_attr") + len("} // namespace detail_attr"):]
    wanted = set(re.findall(r"^\s*struct (\w+)", body, re.M))
    wanted |= set(re.findall(r"consteval \w+ (\w+)\(", body))
    wanted |= set(re.findall(r"inline constexpr \w+ (\w+)\{\}", body))
    text = open(CPPM, encoding="utf-8").read()
    have = set(re.findall(r"using ::argparse::attr::(\w+);", text))
    if wanted != have:
        sys.exit("modules/argparse.cppm attr exports differ from argparse.hpp: missing %s, extra %s"
                 % (sorted(wanted - have), sorted(have - wanted)))
    for name in ("reflect_cli", "reflect_parse", "reflect_parse_or_exit", "reflected_enum_names"):
        if "using ::argparse::%s;" % name not in text:
            sys.exit("modules/argparse.cppm does not export %s" % name)


def main():
    if "--check" in sys.argv:
        check_macros()  # cheap, so fail fast before asking clang for anything
        check_reflection_exports()
    clang = find_clang()
    names = set()
    for std, extra in CONFIGS:
        tu = dump(clang, std, extra)
        for ns in namespaces(tu, "argparse"):
            collect(ns, "", names)
    names.discard("")
    top = sorted(n for n in names if "::" not in n)
    nested = {}
    for n in names:
        if "::" in n:
            scope, _, leaf = n.rpartition("::")
            nested.setdefault(scope, []).append(leaf)

    lines = [BEGIN, "export namespace argparse", "{"]
    lines += ["    using ::argparse::%s;" % n for n in top]
    for scope in sorted(s for s in nested if s in PUBLIC_NESTED):
        leaves = sorted(l for l in nested[scope] if l)
        lines += ["", "    namespace %s" % scope, "    {"]
        lines += ["        using ::argparse::%s::%s;" % (scope, l) for l in leaves if l]
        lines += ["    }"]
    lines += ["}", END]
    block = "\n".join(lines)

    text = open(CPPM, encoding="utf-8").read()
    start, stop = text.index(BEGIN), text.index(END) + len(END)
    new = text[:start] + block + text[stop:]
    if "--check" in sys.argv:
        if new != text:
            sys.exit("modules/argparse.cppm is out of date; run scripts/gen_module_exports.py")
        print("modules/argparse.cppm export list is current (%d names); macros.hpp matches" % len(names))
        return
    open(CPPM, "w", encoding="utf-8").write(new)
    print("wrote %s (%d names)" % (CPPM, len(names)))


if __name__ == "__main__":
    main()
