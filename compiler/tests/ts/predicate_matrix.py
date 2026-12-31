"""Check each predicate parameter position and dispatch form against strict tsc and Node."""

import argparse
from itertools import product
from pathlib import Path
from random import Random
import tempfile

from differential import execute


# Parameter domain, the two partitions, the test, and a witness for each outcome.
SAMPLES = (
    ('number|undefined', 'number', 'undefined', 'x !== undefined', '0', 'undefined'),
    ('number|null', 'number', 'null', 'x !== null', '42', 'null'),
    ('number|null|undefined', 'number', 'null|undefined', 'x != null', '0', 'undefined'),
    ('number|string', 'number', 'string', 'typeof x === "number"', '42', '"skip"'),
    ('"go"|"wait"|"skip"', '"go"', '"wait"|"skip"', 'x === "go"', '"go"', '"skip"'),
    ('"go"|"wait"|"skip"', '"go"|"skip"', '"wait"', 'x !== "wait"', '"skip"', '"wait"'),
)
FORMS = ('function', 'arrow', 'alias', 'method', 'interface')


def sample(rng, n, form, position):
    domain, positive, negative, test, yes, no = SAMPLES[n]
    parameters = ['i:number', 'n:number']
    arguments = ['0', '5']
    parameters.insert(position, f'x:Input{n}')
    arguments.insert(position, 'x')
    if rng.choice((True, False)):
        test = f'!(!({test}))'
    body = rng.choice((f'return {test};', f'const ok = {test}; return ok;'))
    annotated = form in ('method', 'interface') or rng.choice((True, False))
    signature = '(' + ','.join(parameters) + ')' + (f':x is {positive}' if annotated else '')
    name = f'is{n}'
    if form == 'function':
        declaration = f'function {name}{signature}{{{body}}}'
    elif form == 'arrow':
        declaration = f'const {name} = {signature} => {{{body}}};'
    elif form == 'alias':
        declaration = f'const f{n} = function {signature}{{{body}}}; const {name} = f{n};'
    else:
        declaration = f'class C{n} {{ accept{signature}{{{body}}} }}'
        if form == 'interface':
            declaration += f'interface Q{n} {{ accept{signature}; }}'
        view = f':Q{n}' if form == 'interface' else ''
        declaration += f'const q{n}{view} = new C{n}();'
        name = f'q{n}.accept'
    call = name + '(' + ','.join(arguments) + ')'
    callback = rng.choice(('x', '(x,i)', '(x,i,rows)'))
    return f"""
        type Input{n} = {domain};
        {declaration}
        function read{n}(x: Input{n}) {{
            if ({call}) {{ const accepted: {positive} = x; return 1; }}
            const rejected: {negative} = x;
            return 0;
        }}
        function select{n}() {{
            const rows: readonly Input{n}[] = [{yes}, {no}, {yes}];
            const kept: ({positive})[] = rows.filter({callback} => {call});
            if (kept.length !== 2 || kept[1] !== {yes}) return false;
            return read{n}({yes}) === 1 && read{n}({no}) === 0;
        }}
    """


def check(args, tmp):
    rng = Random(args.seed)
    files = []
    for form, position in product(FORMS, range(3)):
        path = tmp / f'{form}-{position}.ts'
        rows = range(len(SAMPLES))
        declarations = ''.join(sample(rng, n, form, position) for n in rows)
        checks = ''.join(f'if(!select{n}()) return -{n+1};\n' for n in rows)
        path.write_text(declarations + 'export function decide(){\n' + checks + 'return 42;}\n', encoding='utf-8')
        files.append(path)
    execute(args.tsc, '--strict', '--skipLibCheck', '--target', 'es2020', '--lib', 'es2023',
            '--module', 'commonjs', *files, cwd=tmp)
    node = ('for (const path of process.argv.slice(1)) {const f = require(path).decide;'
            'for (let i=0; i<3; i++) console.log(f());}')
    expected = execute(args.node, '-e', node, *(p.with_suffix('.js') for p in files), cwd=tmp)
    for i, path in enumerate(files):
        oracle = expected[3*i:3*i+3]
        assert oracle == ['42']*3, (args.seed, path.name, 'Node', oracle)
        for level, collector in product(('-O0', '-O1', '-O2'), ('-lgc16', '-lgc32')):
            actual = execute(args.compiler.resolve(), '--run', '--repeat', '3', '--stack-words', '1536',
                             '--budget', '500000', level, path, collector, cwd=tmp)
            assert actual == oracle, (args.seed, path.name, level, collector, actual, oracle)
    print(f'{len(files)*len(SAMPLES)} predicate cases, seed {args.seed}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('compiler', type=Path)
    parser.add_argument('--tsc', default='tsc')
    parser.add_argument('--node', default='node')
    parser.add_argument('--seed', type=int, default=20270101)
    with tempfile.TemporaryDirectory(prefix='advtsc-predicates-') as directory:
        check(parser.parse_args(), Path(directory))
