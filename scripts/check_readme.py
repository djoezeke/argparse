"""Compile and run every ```cpp example in a Markdown file against a header.

usage: doctest.py README.md INCLUDE_DIR [--show] [--quick] [--only N,M]

An example is a fenced block whose info string starts with `cpp`:

    ```cpp                      a complete program, built as C++11
    ```cpp std=17               needs C++17 or later (also 20, 23)
    ```cpp args="-j 8 -o out"   run with these command-line arguments
    ```cpp compile              build it but do not run it

A fenced block with the info string `output` right after it is the exact text the
program must print (trailing spaces and the final newline are ignored). Every example
is built with -Wall -Wextra -Werror on g++ and clang++ at its own standard, and
the ones that fit also on the newest standard with g++; the program must exit 0.
--show prints what each program printed instead of comparing, --quick skips the extra builds.

More words in the info string, for examples that need more than the default compilers:

    gxx=g++-14  clangxx=clang++-19   use these compilers instead of g++ and clang++ (clangxx=none: skip clang)
    flags="-DNAME -O2"               extra compiler flags
    reflect                          C++26 static reflection: built (-std=c++26 -freflection, reflection
                                     switched on) with the compiler named by $ARGPARSE_P2996_CXX, which also
                                     needs its libraries on LD_LIBRARY_PATH; skipped when that is not set
    module                           uses `import argparse;`: modules/argparse.cppm is compiled with
                                     $ARGPARSE_DOC_MODULE_CXX (default clang++-19) at C++23 and linked in
"""
import concurrent.futures, os, re, shlex, subprocess, sys, tempfile, threading

md, inc = sys.argv[1], sys.argv[2]
show = '--show' in sys.argv
quick = '--quick' in sys.argv
only = None
if '--only' in sys.argv:
    only = {int(x) for x in sys.argv[sys.argv.index('--only') + 1].split(',')}

text = open(md, encoding='utf-8', newline='').read().replace('\r\n', '\n')
lines = text.split('\n')
examples = []  # (number, line, info, code, expected or None)
i = 0
while i < len(lines):
    m = re.match(r'^```(\S.*)$', lines[i])
    if m and m.group(1).startswith('cpp'):
        info = m.group(1)
        start = i + 1
        j = start
        while not lines[j].startswith('```'):
            j += 1
        code = '\n'.join(lines[start:j]) + '\n'
        expected = None
        k = j + 1
        while k < len(lines) and lines[k].strip() == '':
            k += 1
        if k < len(lines) and lines[k].strip() == '```output':
            e = k + 1
            while not lines[e].startswith('```'):
                e += 1
            expected = '\n'.join(lines[k + 1:e])
            j = e
        examples.append((len(examples) + 1, start, info, code, expected))
        i = j + 1
    else:
        i += 1

work = tempfile.mkdtemp(prefix='doctest_')


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


module_lock = threading.Lock()
module_bmi = {}


def module_flags(cxx):
    """Builds modules/argparse.cppm once per compiler; returns the flags and objects a consumer needs."""
    with module_lock:
        if cxx not in module_bmi:
            pcm = os.path.join(work, 'argparse_module.pcm')
            cppm = os.path.join(inc, '..', 'modules', 'argparse.cppm')
            out = run([cxx, '-std=c++23', '-I' + inc, '--precompile', cppm, '-o', pcm])
            module_bmi[cxx] = (None if out.returncode else pcm, out.stderr[:1500])
    pcm, err = module_bmi[cxx]
    if pcm is None:
        raise RuntimeError('building the module failed:\n' + err)
    return ['-fmodule-file=argparse=' + pcm], [pcm]


def check(example):
    number, line, info, code, expected = example
    if only and number not in only:
        return number, True, ''
    words = info.split()
    std = 11
    m = re.search(r'std=(\d+)', info)
    if m:
        std = int(m.group(1))
    args = []
    m = re.search(r'args="([^"]*)"', info)
    if m:
        args = shlex.split(m.group(1))
    extra = []
    m = re.search(r'flags="([^"]*)"', info)
    if m:
        extra = shlex.split(m.group(1))
    gxx, clangxx = 'g++', 'clang++'
    m = re.search(r'gxx=(\S+)', info)
    if m:
        gxx = m.group(1)
    m = re.search(r'clangxx=(\S+)', info)
    if m:
        clangxx = m.group(1)
    compilers = [gxx] + ([] if clangxx == 'none' else [clangxx])
    src = os.path.join(work, 'ex%d.cpp' % number)
    open(src, 'w', encoding='utf-8').write(code)
    problems = []
    if 'reflect' in words:
        # reflection needs a compiler that implements P2996: one compiler, its own flags, no extra passes
        compilers = [os.environ.get('ARGPARSE_P2996_CXX', '')]
        if not compilers[0]:
            return number, True, 'skipped'
        std = 26
        extra = extra + ['-freflection', '-DARGPARSE_WITH_REFLECTION']
        quick_only = True
    else:
        quick_only = False
    if 'module' in words:
        compilers = [os.environ.get('ARGPARSE_DOC_MODULE_CXX', 'clang++-19')]
        std = 23
        quick_only = True
    # the standard the example is written for, on each compiler; the program runs from every one
    for cxx in compilers:
        exe = os.path.join(work, 'ex%d_%s' % (number, cxx.replace('+', 'p').replace('/', '_')))
        flags = ['-std=c++%d' % std, '-O1', '-Wall', '-Wextra', '-Werror', '-I' + inc] + extra
        objects = []
        if 'module' in words:
            try:
                more, objects = module_flags(cxx)
            except RuntimeError as error:
                problems.append(str(error))
                continue
            flags += more
        out = run([cxx] + flags + [src] + objects + ['-o', exe])
        if out.returncode != 0:
            problems.append('%s c++%d build failed:\n%s' % (cxx, std, out.stderr[:1500]))
            continue
        if 'compile' in info.split():
            continue
        proc = run([exe] + args, cwd=work, timeout=30)
        got = proc.stdout
        if proc.returncode != 0:
            problems.append('%s: exit code %d\n%s%s' % (cxx, proc.returncode, got, proc.stderr))
        elif show and cxx == compilers[0]:
            print('--- example %d (line %d)\n%s' % (number, line, got.rstrip('\n')))
        elif expected is not None and got.rstrip() != expected.rstrip():
            problems.append('%s: output differs\n--- expected\n%s\n--- got\n%s' % (cxx, expected, got))
    # the newest standard with g++, syntax only
    if not quick and not quick_only and not problems:
        for newest in (23,):
            if newest > std:
                flags = ['-std=c++%d' % newest, '-fsyntax-only', '-Wall', '-Wextra', '-Werror', '-I' + inc] + extra
                out = run([gxx] + flags + [src])
                if out.returncode != 0:
                    problems.append(gxx + ' c++%d build failed:\n%s' % (newest, out.stderr[:1500]))
    return number, not problems, '\n'.join(problems)


bad = 0
with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
    for number, ok, message in pool.map(check, examples):
        if not ok:
            bad += 1
            print('EXAMPLE %d (line %d) FAILED\n%s\n' % (number, examples[number - 1][1], message))
print('%d examples, %d failed' % (len(examples), bad))
sys.exit(1 if bad else 0)
