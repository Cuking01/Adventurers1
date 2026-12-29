"""Compare the common language subset with a strict TypeScript + JS execution."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from cases import CASES, COPY_BOUNDS, INVALID_INDICES
from rejected import SYNTAX, TYPES


def execute(*args, cwd):
    result = subprocess.run(args, cwd=cwd, text=True, capture_output=True, timeout=60)
    if result.returncode:
        raise RuntimeError(f'{args} failed\n{result.stdout}\n{result.stderr}')
    return result.stdout.splitlines()


def check_diagnostics(tsc, tmp):
    for group in (SYNTAX, TYPES):
        paths = []
        for name, (source, _) in group.items():
            path = tmp / (name + '.ts')
            path.write_text('export ' + source, encoding='utf-8')
            paths.append(path)
        run = subprocess.run([tsc, '--noEmit', '--pretty', 'false', '--strict', '--skipLibCheck',
                              '--target', 'es2020', '--lib', 'es2023', '--module', 'commonjs', *paths],
                             text=True, capture_output=True, cwd=tmp, timeout=60)
        missing = [path.name for path in paths if path.name + '(' not in run.stdout]
        assert run.returncode and not missing, (missing, run.stdout, run.stderr)


def check(compiler, tsc, node, sources, tmp):
    # Type-check all sources in one invocation and execute in fresh Node
    # processes to avoid sharing modules across independent tests.
    paths = [case.path for case in sources] + [COPY_BOUNDS]
    base = Path(os.path.commonpath([path.parent for path in paths]))
    # GC scheduling and accounting are VM-specific. This test compares only
    # the program-visible state, so JS can use a no-op collection request.
    declaration = tmp / 'runtime.d.ts'
    declaration.write_text('declare const gc: {collect(): number};', encoding='utf-8')
    execute(tsc, '--strict', '--skipLibCheck', '--target', 'es2020', '--lib', 'es2023', '--module', 'commonjs',
            '--rootDir', base, '--outDir', tmp, declaration, *paths, cwd=tmp)
    bounds = tmp / COPY_BOUNDS.relative_to(base).with_suffix('.js')
    code = ('const m = require(process.argv[1]); for (const arg of process.argv.slice(2)) {'
            'try { m.decide(Number(arg)); } catch (e) { if (e instanceof RangeError) continue; throw e; }'
            'throw new Error("expected RangeError at input " + arg); }')
    execute(node, '-e', code, str(bounds), *map(str, INVALID_INDICES), cwd=tmp)
    for case in sources:
        path = case.path
        count = len(case.results)
        module = tmp / path.relative_to(base).with_suffix('.js')
        code = ('globalThis.gc = {collect: ()=>0}; '
                'const m = require(process.argv[1]); if (m.init) m.init(); const f = m.decide; '
                'const args = process.argv.slice(2).map(Number); '
                f'for (let i=0; i<{count}; i++) console.log(f(...args));')
        oracle = execute(node, '-e', code, str(module), *case.args, cwd=tmp)
        expected = [str(value) for value in case.results]
        assert oracle == expected, (path, 'Node', oracle, expected)
        vm_args = [v for value in case.args for v in ('--arg', value)]
        if case.budget is not None:
            vm_args += ['--budget', str(case.budget)]
        if case.words is not None:
            vm_args += ['--words', str(case.words)]
        for level, stack in enumerate(case.stack):
            flags = ['--stack-words', str(stack)] if stack else []
            actual = execute(compiler, f'-O{level}', *flags, '--run', path, '--repeat', str(count),
                             *vm_args, cwd=tmp)
            assert actual == oracle, (path, level, actual, oracle)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('compiler', type=Path)
    parser.add_argument('--tsc', default='tsc')
    parser.add_argument('--node', default='node')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='advtsc-diff-') as directory:
        check(args.compiler.resolve(), args.tsc, args.node, CASES, Path(directory))
        check_diagnostics(args.tsc, Path(directory))
