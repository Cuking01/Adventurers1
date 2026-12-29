"""Compare the common language subset with a strict TypeScript + JS execution."""

import argparse
from pathlib import Path
import subprocess
import tempfile


def execute(*args, cwd):
    result = subprocess.run(args, cwd=cwd, text=True, capture_output=True, timeout=60)
    if result.returncode:
        raise RuntimeError(f'{args} failed\n{result.stdout}\n{result.stderr}')
    return result.stdout.splitlines()


def check(compiler, tsc, node, sources, tmp):
    # Type-check all sources in one invocation and execute in fresh Node
    # processes to avoid sharing modules across independent tests.
    execute(tsc, '--strict', '--skipLibCheck', '--target', 'es2020', '--module', 'commonjs',
            '--outDir', tmp, *[path for path, *_ in sources], cwd=tmp)
    for path, arguments, count in sources:
        module = tmp / (path.stem + '.js')
        code = ('const m = require(process.argv[1]); if (m.init) m.init(); const f = m.decide; '
                'const args = process.argv.slice(2).map(Number); '
                f'for (let i=0; i<{count}; i++) console.log(f(...args));')
        oracle = execute(node, '-e', code, str(module), *arguments, cwd=tmp)
        vm_args = [v for value in arguments for v in ('--arg', value)]
        for level in ('-O0', '-O1', '-O2'):
            stack = ["--stack-words", "1536"] if level == "-O0" and path.stem == "collections" else []
            actual = execute(compiler, level, *stack, '--run', path, '--repeat', str(count), *vm_args, cwd=tmp)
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
             (examples / 'nullable.ts', [], 3), (examples / 'union.ts', [], 3),
             (examples / 'switch.ts', [], 3), (examples / 'generics.ts', [], 3),
             (examples / 'collections.ts', [], 2)]
    with tempfile.TemporaryDirectory(prefix='advtsc-diff-') as directory:
        check(args.compiler.resolve(), args.tsc, args.node, cases, Path(directory))
