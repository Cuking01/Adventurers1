"""Compare the common language subset with a strict TypeScript + JS execution."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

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
                              '--target', 'es2020', '--module', 'commonjs', *paths],
                             text=True, capture_output=True, cwd=tmp, timeout=60)
        missing = [path.name for path in paths if path.name + '(' not in run.stdout]
        assert run.returncode and not missing, (missing, run.stdout, run.stderr)


def check(compiler, tsc, node, sources, tmp):
    # Type-check all sources in one invocation and execute in fresh Node
    # processes to avoid sharing modules across independent tests.
    paths = [path for path, *_ in sources]
    base = Path(os.path.commonpath([path.parent for path in paths]))
    # GC scheduling and accounting are VM-specific. This test compares only
    # the program-visible state, so JS can use a no-op collection request.
    declaration = tmp / 'runtime.d.ts'
    declaration.write_text('declare const gc: {collect(): number};', encoding='utf-8')
    execute(tsc, '--strict', '--skipLibCheck', '--target', 'es2020', '--lib', 'es2023', '--module', 'commonjs',
            '--rootDir', base, '--outDir', tmp, declaration, *paths, cwd=tmp)
    for path, arguments, count in sources:
        module = tmp / path.relative_to(base).with_suffix('.js')
        code = ('globalThis.gc = {collect: ()=>0}; '
                'const m = require(process.argv[1]); if (m.init) m.init(); const f = m.decide; '
                'const args = process.argv.slice(2).map(Number); '
                f'for (let i=0; i<{count}; i++) console.log(f(...args));')
        oracle = execute(node, '-e', code, str(module), *arguments, cwd=tmp)
        vm_args = [v for value in arguments for v in ('--arg', value)]
        for level in ('-O0', '-O1', '-O2'):
            flags = []
            if path.stem == 'roots':
                flags = ['--stack-words', '1536', '--budget', '3000000', '--words', '4096']
            elif path.parent.name == 'test262':
                flags = ['--stack-words', '1536', '--budget', '500000']
            elif path.stem == 'ordering':
                flags = ['--budget', '500000']
                if level == '-O0':
                    flags += ['--stack-words', '1536']
            elif level == '-O0' and path.stem in ('collections', 'arrays'):
                flags = ['--stack-words', '1536']
            actual = execute(compiler, level, *flags, '--run', path, '--repeat', str(count), *vm_args, cwd=tmp)
            assert actual == oracle, (path, level, actual, oracle)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('compiler', type=Path)
    parser.add_argument('--tsc', default='tsc')
    parser.add_argument('--node', default='node')
    args = parser.parse_args()
    examples = Path(__file__).resolve().parents[2] / 'examples/ts'
    cases = [(examples / 'lineup.ts', ['25'], 3), (examples / 'combat.ts', [], 3),
             (examples / 'inheritance.ts', [], 3), (examples / 'labels.ts', [], 2),
             (examples / 'callbacks.ts', [], 3), (examples / 'views.ts', [], 3),
             (examples / 'uniform.ts', [], 3),
             (examples / 'arrays.ts', [], 3),
             (examples / 'captures.ts', [], 3),
             (examples / 'ordering.ts', [], 3),
             (examples / 'nullable.ts', [], 3), (examples / 'union.ts', [], 3),
             (examples / 'switch.ts', [], 3), (examples / 'generics.ts', [], 3),
             (examples / 'collections.ts', [], 2), (Path(__file__).resolve().with_name('roots.ts'), [], 3)]
    corpus = Path(__file__).resolve().parent / 'corpus' / 'test262'
    cases.extend((path, [], 2) for path in sorted(corpus.glob('*.ts')))
    with tempfile.TemporaryDirectory(prefix='advtsc-diff-') as directory:
        check(args.compiler.resolve(), args.tsc, args.node, cases, Path(directory))
        check_diagnostics(args.tsc, Path(directory))
