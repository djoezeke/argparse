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
"""
import concurrent.futures, os, re, shlex, subprocess, sys, tempfile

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


def check(example):
    number, line, info, code, expected = example
    if only and number not in only:
        return number, True, ''
    std = 11
    m = re.search(r'std=(\d+)', info)
    if m:
        std = int(m.group(1))
    args = []
    m = re.search(r'args="([^"]*)"', info)
    if m:
        args = shlex.split(m.group(1))
    src = os.path.join(work, 'ex%d.cpp' % number)
    open(src, 'w', encoding='utf-8').write(code)
    problems = []
    # the standard the example is written for, on both compilers; the program runs from g++
    for cxx in ('g++', 'clang++'):
        exe = os.path.join(work, 'ex%d_%s' % (number, cxx.replace('+', 'p')))
        flags = ['-std=c++%d' % std, '-O1', '-Wall', '-Wextra', '-Werror', '-I' + inc]
        out = run([cxx] + flags + [src, '-o', exe])
        if out.returncode != 0:
            problems.append('%s c++%d build failed:\n%s' % (cxx, std, out.stderr[:1500]))
            continue
        if 'compile' in info.split():
            continue
        proc = run([exe] + args, cwd=work, timeout=30)
        got = proc.stdout
        if proc.returncode != 0:
            problems.append('%s: exit code %d\n%s%s' % (cxx, proc.returncode, got, proc.stderr))
        elif show and cxx == 'g++':
            print('--- example %d (line %d)\n%s' % (number, line, got.rstrip('\n')))
        elif expected is not None and got.rstrip() != expected.rstrip():
            problems.append('%s: output differs\n--- expected\n%s\n--- got\n%s' % (cxx, expected, got))
    # the newest standard with g++, syntax only
    if not quick and not problems:
        for newest in (23,):
            if newest > std:
                flags = ['-std=c++%d' % newest, '-fsyntax-only', '-Wall', '-Wextra', '-Werror', '-I' + inc]
                out = run(['g++'] + flags + [src])
                if out.returncode != 0:
                    problems.append('g++ c++%d build failed:\n%s' % (newest, out.stderr[:1500]))
    return number, not problems, '\n'.join(problems)


bad = 0
with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
    for number, ok, message in pool.map(check, examples):
        if not ok:
            bad += 1
            print('EXAMPLE %d (line %d) FAILED\n%s\n' % (number, examples[number - 1][1], message))
print('%d examples, %d failed' % (len(examples), bad))
sys.exit(1 if bad else 0)
