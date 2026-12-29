"""Executable tests for advtsc. All artifacts live in the test's private directory."""

from pathlib import Path
import argparse
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LEVELS = ("-O0", "-O1", "-O2")


def invoke(*args, error=None):
    run = subprocess.run([compiler, *args], capture_output=True, cwd=directory, text=True, timeout=30)
    if error is None:
        assert run.returncode == 0, (args, run.stderr)
    else:
        assert run.returncode == 1 and error in run.stderr, (args, run.stderr)
    return run.stdout.splitlines()


def expect(source, expected, *args):
    (directory / 'test.ts').write_text(source)
    for level in LEVELS:
        actual = invoke(level, "--run", "test.ts", *args)
        assert actual == expected.split(), (level, source, actual, expected)


def reject(source, error):
    (directory / 'bad.ts').write_text(source)
    invoke('bad.ts', error=error)


def scalar_cases():
    example = ROOT / 'examples/ts/lineup.ts'
    invoke("-c", example, "-o", "example.o")
    for level in LEVELS:
        invoke(level, 'example.o', '-o', 'example.advm')
        invoke(level, example, '-o', 'direct.advm')
        assert (directory / 'example.advm').read_bytes() == (directory / 'direct.advm').read_bytes()
        assert invoke('--run', 'example.advm', '--arg', '25', '--repeat', '3') == ['17', '18', '19']
    assert 'FADD' in '\n'.join(invoke('-S', 'direct.advm'))
    invoke('--emit-ir', example)
    invoke('--run', 'example.advm', '--arg', '25', '--budget', '1', '--init-budget', '1000',
           error='budget exhausted')
    expect('''
        function fib(v: i64): i64 {
            if (v <= 1) return v;
            return fib(v - 1) + fib(v - 2);
        }
        function decide(x: number) {
            let acc = 0;
            for (let i: i64 = 0; i < 7; ++i) {
                if (i === 3) continue;
                acc += fib(i);
            }
            return acc * 0.25 + x;
        }
    ''', '4.75', '--arg', '0.25')
    expect('''
        let n = 0;
        function bump(): boolean { ++n; return true; }
        function main() {
            const a = false && bump();
            const b = true || bump();
            const c = (0/0) ? bump() : false;
            if (a || !b || c) return 199;
            if (-0) return 200;
            return n;
        }
    ''', '0')
    expect('''
        function main() {
            let i = 0;
            let value = 0;
            do {
                if (++i === 4) break;
                value += i * 2;
            } while (true);
            while (i > 0) value += i--;
            return value;
        }
    ''', '22')
    expect('function main(): u64 { let x: u64 = 0xffff_ffff_ffff_ffff; return x + 42; }', '41')
    expect('function main(): i64 { return -9223372036854775808; }', '-9223372036854775808')
    expect('function main(): boolean { return false || (2 <= 3 && 3 !== 4); }', '1')
    expect('function main(): number { return 10 / 4; }', '2.5')
    expect('function main(): i64 { return 10 / 4; }', '2')
    expect('function main(): i64 { return i64(10 / 4) + i64(true); }', '3')
    expect('function main(): i64 { return ((1 << 35) >> 33) ^ 5; }', '1')
    expect('function main(): i64 { let n: i64 = 2; return n++ + n++; }', '5')
    expect('function main(n: i64): i64 { return n === 0 ? 42 : 7/n; }', '42', '--arg', '0')
    reject('function main() { const x = 1; ++x; }', 'const binding')
    reject('function main() { let n: i64 = 0.5; }', 'cannot assign')
    reject('function main() { return 0x; }', 'invalid')
    reject('function main(): number { if (false) return 2; }', 'fall through')
    reject('function main() { let x: u64 = 3; let y: i64 = 4; return x + y; }', 'mixed signed')
    reject('function main() { return unknownVariable; }', 'unknown binding')
    reject('function main() { break; }', 'outside loop')
    reject('function main() { return main(); }', 'recursive')
    reject("import { score } from './missing';", 'cannot find module')
    reject('function main() { return ' + '(' * 500 + '3' + ')' * 500 + '; }', 'nesting limit')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('compiler', type=Path)
    compiler = parser.parse_args().compiler.resolve()
    with tempfile.TemporaryDirectory(prefix='advtsc-') as tmp:
        directory = Path(tmp)
        scalar_cases()
