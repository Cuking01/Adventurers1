"""Executable tests for advtsc. All artifacts live in the test's private directory."""

from collections import Counter
from pathlib import Path
import argparse
import subprocess
import tempfile

from cases import CASES, COPY_BOUNDS, INVALID_INDICES
from rejected import SYNTAX, TYPES

ROOT = Path(__file__).resolve().parents[2]
LEVELS = ("-O0", "-O1", "-O2")


def invoke(*args, error=None):
    run = subprocess.run([compiler, *args], capture_output=True, cwd=directory, text=True, timeout=30)
    if error is None:
        assert run.returncode == 0, (args, run.stderr)
    else:
        assert run.returncode == 1 and error in run.stderr, (args, run.stderr)
    return run.stdout.splitlines()


def expect(source, expected, *args, debug_stack=0):
    (directory / 'test.ts').write_text(source, encoding="utf-8")
    for level in LEVELS:
        stack = ("--stack-words", str(debug_stack)) if level == "-O0" and debug_stack else ()
        actual = invoke(level, "--run", "test.ts", *stack, *args)
        assert actual == expected.split(), (level, source, actual, expected)


def reject(source, error):
    (directory / 'bad.ts').write_text(source, encoding="utf-8")
    invoke('bad.ts', error=error)


def host_intrinsics():
    expect("""
        function main() {
            const nan: u64 = 0x7ff800000000beef;
            if (__bits(__float(nan)) !== nan) return 0;
            if (__bits(-0) !== 0x8000000000000000) return 0;
            if (__float(__bits(-0.25)) !== -0.25) return 0;
            return 42;
        }
    """, "42")
    for kind in ('number[]', 'i64[]', 'string[]', '(u64 | null)[]', 'readonly u64[]',
                 'ReadonlyArray<u64>', 'u64[] | null', '[u64, u64]'):
        reject('function f(buf: ' + kind + ') { __builtin_sys(0, buf); }', 'mutable u64[]')
    reject('function f(id: number) { __builtin_sys(id, []); }', 'SYS id must be u64')
    reject('function f() { __builtin_sys(0, [], 3); }', 'expected __builtin_sys')
    reject('function f(n: u64) { __bits(n); }', 'bit-cast input must be number')
    reject('function f(n: number) { __float(n); }', 'bit-cast input must be u64')
    reject('function f() { __float(); }', 'one bit-cast argument')


def syntax_boundaries():
    for group in (SYNTAX, TYPES):
        for source, expected in group.values():
            reject(source, expected)
    # advtsc requires every ordinary let to be initialized. Only the
    # iteration binding of for-of receives its value from the loop.
    for source in ('let a:number,b=1;', 'let a=1,b:number;', 'for(let i=0,n:number;i<3;i++){}'):
        reject('function f(){' + source + '}', 'binding requires an initializer')
    reject('function f(){let a=1,b=2;return (a,b);}', "expected ')'")
    reject('function f(){for(let i=0,j=2;i<j;++i,){} }', 'expected expression')
    expect("""
        function main() {
            const values = {if: 20, delete: 10};
            const undefined = 12;
            return values.if + values.delete + undefined;
        }
    """, "42")
    expect("""
        function score(a: boolean|null){return (a??true) && true;}
        function main(){return score(null)?42:0;}
    """, "42")
    expect("""
        class A {constructor(public value?:number){}}
        class B extends A {}
        function main(){return (new B().value??20)+new B(22).value!;}
    """, "42")
    expect("""
        function main() {
            let x:number|string='x';
            const n = x.length;
            x=41;
            return x+n;
        }
    """, "42")
    expect("""
        function main(){
            if (1e-400!==0 || 1e400!==Infinity || 1/(-1e-400)!==-Infinity) return -1;
            return 42;
        }
    """, "42")
    expect("""
        function f(n:number):number{switch(n){case 0:n++;default:return n;}}
        function g(n:number):number{do{return n;}while(true);}
        function h(n:number):number{while(true){if(n)return n;}}
        function main(){return f(0)+g(20)+h(21);}
    """, "42")


def modules():
    example = ROOT / 'examples/ts/forward.ts'
    invoke('-c', example, '-o', 'forward.o')
    for level in LEVELS:
        assert invoke(level,'--run','--repeat','3','forward.o')==['42','43','44']
    (directory/'log.ts').write_text("export let n=0; export function append(x:number){n=n*10+x;}")
    (directory/'one.ts').write_text("import {append} from './log';append(1);export type Amount=number;")
    (directory/'two.ts').write_text("import {append} from './log';append(2);")
    expect("""
        import type {Amount} from './one';
        import './two';
        import './one';
        import {n} from './log';
        function calculate():Amount{return n;}
        export {calculate as decide};
    """, "21")
    (directory/'opaque.ts').write_text("export class C{x=1;} export const bad=[1][3];")
    (directory/'bridge.ts').write_text("export type {C as Entity} from './opaque';")
    expect("""
        import {type Entity} from './bridge';
        function get(value:Entity|null){return value?.x??42;}
        function main(){return get(null);}
    """, "42")
    reject("import {Entity} from './bridge';function main(){return new Entity().x;}",'type-only import')
    reject("import type {C} from './opaque'; class B extends C {}",'type-only import')
    reject("import type {C} from './opaque';function f(x:C){return x instanceof C;}",'type-only import')
    (directory / 'active.ts').write_text('class Player { score(){return 42;} } export default Player;')
    (directory / 'relay.ts').write_text('import Local from "./active"; export default Local;')
    expect("""
        import type Player from "./active";
        import Live from "./relay";
        function read(x:Player|null){return x?.score()??0;}
        function main(){return read(new Live());}
    """, "42")
    (directory / 'typed.ts').write_text('import type Local from "./active"; export default Local;')
    reject('import Live from "./typed";function main(){return new Live().score();}', 'type-only import')
    reject("export {missing};", 'no export named')
    reject("export {n,n} from './log';", 'duplicate export')
    (directory/'named.ts').write_text("""
        let n=20;
        export default n;
        export {n as current};
        export function update(){n+=2;}
    """)
    expect("""
        import initial, {current,update} from './named';
        export function decide(){
            update();
            return initial+current;
        }
    """, "42 44 46", "--repeat", "3")
    (directory / 'dual.ts').write_text("""
        interface Amount { n:number }
        let Amount=20;
        export default Amount;
        Amount=22;
    """)
    expect("""
        import Amount from "./dual";
        function main(){const item:Amount={n:22};return Amount+item.n;}
    """, "42")
    (directory/'entry.ts').write_text("export default function(x:number){return 40+x;}")
    expect("export {default as decide} from './entry';", "42", "--arg", "2")
    (directory/'coord.ts').write_text("export default interface Coord{x:number}")
    (directory/'unit.ts').write_text("export default class {constructor(public x:number){}}")
    expect("""
        import type Coord from "./coord";
        import Unit from "./unit";
        function main(){
            const a:Coord=new Unit(42);
            return a.x;
        }
    """, "42")
    reject("import type Unit from './unit';function f(){return new Unit(2);}", "type-only import")
    reject("export default 1;export default 2;", 'duplicate export')
    example = ROOT / 'examples/ts/live.ts'
    invoke('-c', example, '-o', 'live.o')
    for level in LEVELS:
        assert invoke(level, '--run', '--repeat', '3', 'live.o') == ['42', '43', '44']
    (directory / 'state.ts').write_text("""
        export type Rank = number;
        export const Rank = 32;
        export let n = 1;
        export function update() {n+=4;}
        export const [a,b] = [2,3];
    """, encoding='utf-8')
    expect("""
        import {Rank, n as count, update, a, b} from './state';
        function main(){
            const offset: Rank = Rank;
            update();
            return count + a + b + offset;
        }
    """, "42")
    reject("import {n} from './state'; function main(){++n;return n;}", 'imported binding')
    reject("import {n} from './state'; const n=0; function main(){return n;}", 'duplicate binding')
    reject("import {n,update as n} from './state';", 'duplicate import')
    (directory/'proxy.ts').write_text("""
        import {n as counter, Rank} from "./state";
        export {counter as current, Rank};
        export {update as step} from "./state";
    """)
    expect("""
        import {Rank, current, step} from './proxy';
        function main(){
            const value:Rank=Rank;
            step();
            return value+2*current;
        }
    """, "42")
    reject("import {current} from './proxy';function main(){++current;}", 'imported binding')
    (directory / 'cycle.ts').write_text("import './bad';", encoding='utf-8')
    reject("import './cycle'; function main(){return 0;}", 'cyclic')


def defaults():
    example = ROOT / 'examples/ts/rest.ts'
    for level in LEVELS:
        stack = ["--stack-words", "1536"] if level == "-O0" else []
        assert invoke(level, '--run', example, '--repeat', '3', *stack) == ['42'] * 3
    expect("""
        function gather<T>(start:T,...tail:T[]) {
            return [start,...tail];
        }
        function main(){
            let events=0;
            const take=(x:number)=>{events=events*10+x; return x;};
            const sum=(...[x,...ys]:number[])=>x+ys.reduce((a,b)=>a+b,0);
            const value=sum(take(1),...[take(2),take(3)],take(4));
            if(events!==1234 || value!==10 || gather(7).length!==1)return -1;
            const items=(...xs:readonly number[])=>xs[0]+xs[1];
            return items(...gather(40,2));
        }
    """, "42", debug_stack=1536)
    expect("""
        interface Box{value:number}
        function add(head:Box,...xs:Box[]) {
            gc.collect();
            return xs.reduce((a,b)=>a+b.value,head.value);
        }
        function main(){
            const items=[{value:20},{value:21}];
            return add({value:1},...items);
        }
    """, "42", debug_stack=1536)
    reject("function main(){const f=(x:number[])=>x[0]; return f(...[1]);}", "spread requires a rest")
    reject("function main(){return Array.from(...[[1,2]]).length;}", "spread requires a rest")
    reject("function main(){return Number.isFinite(...[1,2]);}", "spread requires a rest")
    reject("function main(){const x=[1]; return x.map((...args:number[])=>args[0]);}", "invalid array callback")
    example = ROOT / 'examples/ts/defaults.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example, '--repeat', '3') == ['42'] * 3
    expect("""
        function dep() { return 41; }
        function score(x: number|null = dep(), y=1) { return (x ?? 0) + y; }
        function main() {
            const x: (n?: number)=>number = n=>n ?? 0;
            return score(null) + score(undefined,0) + x();
        }
    """, "42")
    expect("""
        class Hero {
            constructor(public hp=40) {}
            score(x:number=this.hp,y:number=x+2) { return y; }
        }
        function main() { return new Hero().score(); }
    """, "42")
    expect("""
        function take(x=2, y:number) { return x + y; }
        function main() { return take(undefined,40); }
    """, "42")
    # Keep the cost test independent of the optimizer. A direct helper
    # takes one cell per scalar, even for the language-specific u64 type.
    expect("""
        function query(x: u64 = 40, y: u64 = 2): u64 { return x + y; }
        function main() { return query(undefined, 2); }
    """, "42")
    ir = '\n'.join(invoke('-O0', '--emit-ir', 'test.ts'))
    params = ir.split(' query -> ', 1)[1].split('b0(', 1)[1].split(')', 1)[0]
    assert params.count(':') == 2 and params.count(':u64') == 2, params
    # The callback escapes after the small-program specialization limit.
    # Its indirect caller must still use the regular optional ABI.
    expect('function take(x: number = 21) { return x; } function main(){let sum = take();' +
           'sum += 0;' * 180 + 'const alias = take; return sum + alias();}', '42', debug_stack=1536)
    reject('function f(x=2,y:number){return x+y;}function main(){return f();}', 'wrong number')


def patterns():
    example = ROOT / 'examples/ts/binding.ts'
    for level in LEVELS:
        assert invoke(level,'--run',example,'--repeat','3')==['42']*3
    expect("""
        interface Player { name:string; pos:{n:number}; bonus?:number }
        function take({pos:{n}, bonus=1, ...metadata}: Player, extra:number=n+bonus){
            gc.collect();
            return ()=>metadata.name.length+extra;
        }
        function main(){
            const fn=take({pos:{n:40},name:"x"});
            gc.collect();
            return fn();
        }
    """,'42')
    expect("""
        function item<T>({value}:{value:T}){ return value; }
        const read=({n}:{n:number}):number=>n;
        class Box { n:number; constructor({value}:{value:number}){ this.n=value; } }
        function main(){return read(new Box({value:item<number>({value:42})}));}
    """,'42')
    example = ROOT / 'examples/ts/literals.ts'
    for level in LEVELS:
        assert invoke(level,'--run',example,'--repeat','3')==['42']*3
    expect("""
        interface Named { label:string; score:number }
        function copy(x:Named) {
            const result = {...x, label:x.label.length};
            gc.collect();
            return result.score + result.label;
        }
        function main(){
            return copy({label:'abc', score:17})+copy({score:20,label:'ab'});
        }
    """,'42')
    expect("""
        class Unit { private secret=5; constructor(public hp=40){} }
        function main(){
            let hits=0;
            const make=()=>{++hits;return new Unit();};
            const data={...make(),...make()};
            gc.collect();
            return data.hp+hits;
        }
    """,'42')
    expect("""
        function main(){
            const frozen={x:1,nested:[1,2]} as const;
            const mutable={x:1,nested:[1,2]};
            mutable.x=40;
            return mutable.x+frozen.nested[1];
        }
    """,'42')
    reject("function main(){const x={...42};}","object spread")
    example = ROOT / 'examples/ts/patterns.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example) == ['42']
    expect("""
        let reads=0;
        let fallbacks=0;
        class Source {
            get n():number|undefined {++reads;return 40;}
            get next():number|undefined {++reads;return undefined;}
        }
        function main(){
            const {n= ++fallbacks,next= ++fallbacks}=new Source();
            return n + next + reads - fallbacks;
        }
    """, "42")
    expect("""
        interface Source { n?:number|null; score?:number }
        function read(value:Source) {
            const {n=10, score:base=2}=value;
            return n===null ? base : n+base;
        }
        function main(){
            let [x,y]=[10,20];
            x+=y;
            return read({n:null}) + read({score:0}) + x;
        }
    """, "42")
    reject("function main(){const {x:n, y:n}={x:0,y:1};return n;}", "duplicate binding")
    reject("function main(){const {x}={y:2};return x;}", "no property")


def projection_guards():
    # Optional access accepts a new nullish receiver. It cannot access a
    # member of an incompatible class or union arm through an old offset.
    for source in ("""
        class Unit { id=1; }
        class Mage extends Unit { mp=42; }
        function read(x:Unit|null) {
            const replace=()=>{x=new Unit();};
            if (!(x instanceof Mage)) return -1;
            replace();
            return x?.mp??42;
        }
        function main(){return read(new Mage());}
    """, """
        type Action={kind:"hit";power:number}|{kind:"wait";turns:number};
        function read(x:Action|null) {
            const replace=()=>{x={kind:"wait",turns:1};};
            if (x?.kind!=="hit") return -1;
            replace();
            return x?.power??42;
        }
        function main(){return read({kind:"hit",power:1});}
    """, """
        type Action={kind:"hit";score:number|null}|{kind:"wait";score:string|null};
        function read(x:Action) {
            const replace=()=>{x={kind:"wait",score:null};};
            if (x.kind!=="hit" || x.score===null) return -1;
            replace();
            return x.score===null?42:0;
        }
        function main(){return read({kind:"hit",score:1});}
    """, """
        class First { score:number|null=1; }
        class Other { get score():number|null {return [42][8];} }
        function read(x:First|Other) {
            const replace=()=>{x=new Other();};
            if (!(x instanceof First)) return -1;
            replace();
            return x.score??42;
        }
        function main(){return read(new First());}
    """, """
        function measure(x:number){return x+1;}
        function read(x:number|null) {
            const clear=()=>{x=null;};
            if (x===null) return -1;
            clear();
            return measure(x);
        }
        function main(){return read(1);}
    """):
        (directory / 'stale.ts').write_text(source, encoding='utf-8')
        for level in LEVELS:
            invoke(level, '--run', 'stale.ts', error='code 20')


def scalar_cases():
    for case in CASES:
        if case.path.name not in ('sequence.ts', 'numbers.ts', 'remainder.ts', 'paths.ts',
                                  'maybeview.ts', 'recheck.ts', 'copy-views.ts', 'optional-index.ts',
                                  'change.ts', 'copy-sequence.ts', 'iteration.ts', 'iterator-exit.ts',
                                  'iterator-map.ts', 'iterator-sequence.ts', 'declarations.ts',
                                  'target-guards.ts', 'guard-parameters.ts'):
            continue
        for level, stack in zip(LEVELS, case.stack):
            flags = ('--stack-words', str(stack)) if stack else ()
            if case.words is not None:
                flags += ('--words', str(case.words))
            actual = invoke(level, '--run', case.path, '--repeat', str(len(case.results)),
                            '--budget', str(case.budget), *flags)
            assert actual == list(map(str, case.results)), (case.path, level, actual)
    invoke('-c', COPY_BOUNDS, '-o', 'copy-bounds.o')
    for level in LEVELS:
        invoke(level, 'copy-bounds.o', '-o', 'copy-bounds.advm')
        for index in INVALID_INDICES:
            invoke('--run', 'copy-bounds.advm', '--arg', str(index), error='code 17')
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



def managed_cases(advcc):
    example = ROOT / 'examples/ts/combat.ts'
    invoke('-c', example, '-o', 'combat.o')
    for level in LEVELS:
        for bits in ('16', '32'):
            lib = '-lgc' + bits
            invoke(level, 'combat.o', lib, '-o', 'combat.advm')
            actual = invoke('--run', '--repeat', '3', 'combat.advm')
            assert actual == ['141', '132', '123'], (level, lib, actual)
            if advcc:
                program = Path(__file__).with_name('gc.cpp')
                for entry, words in (('decide', '1024'), ('chain', '4096'), ('fragments', '1024'),
                                     ('recycled', '1024'), ('frontier', '1024'), ('span', '1024'),
                                     ('retry', '1024')):
                    run = subprocess.run([advcc, level, '--run', '--words', words, '--budget', '3000000',
                                          '--entry', entry, '--repeat', '2', '-L', compiler.parent / 'lib',
                                          program, lib], capture_output=True, text=True, timeout=30)
                    assert run.returncode == 0 and run.stdout.split() == ['42', '42'], (
                        level, lib, entry, run.stdout, run.stderr)
    invoke('--run', '--words', '65537', 'combat.o', '-lgc16', error='code 16')
    assert invoke('--run', '--words', '65536', 'combat.o', '-lgc16') == ['141']
    assert invoke('--run', '--words', '70000', 'combat.o', '-lgc32') == ['141']
    stress = {case.path.stem: case for case in CASES
              if case.path.stem in ('roots', 'escape', 'graph', 'aliasing')}
    assert len(stress) == 4
    for name, case in stress.items():
        invoke('-c', case.path, '-o', name + '.o')
    invoke('-c', Path(__file__).with_name('retention.ts'), '-o', 'retention.o')
    invoke('-c', Path(__file__).with_name('high.ts'), '-o', 'high.o')
    for opt, level in enumerate(LEVELS):
        for lib in ('-lgc16', '-lgc32'):
            for name, case in stress.items():
                image = name + '.advm'
                invoke(level, name + '.o', lib, '--stack-words', str(case.stack[opt]), '-o', image)
                sizes = [case.words]
                if name == 'aliasing':
                    sizes.extend([4096, 65536 if lib == '-lgc16' else 70000])
                for words in sizes:
                    actual = invoke('--run', image, '--words', str(words), '--repeat', str(len(case.results)),
                                    '--budget', str(case.budget))
                    assert actual == list(map(str, case.results)), (name, level, lib, words, actual)
            actual = invoke(level, 'retention.o', lib, '--run', '--words', '4096',
                            '--stack-words', '1536', '--budget', '1000000')
            assert actual == ['42'], (level, lib, actual)
            invoke('--run', 'roots.advm', '--words', '4096', '--budget', '10000',
                   '--init-budget', '100000', error='budget exhausted')
        actual = invoke(level, 'high.o', '-lgc32', '--run', '--words', '70000', '--init-budget', '5000000')
        assert actual == ['42'], (level, actual)
    expect('''
        interface Target {hp: number}
        function choose(x: Target, y: Target, n: boolean): Target {
            gc.collect();
            return n ? x : y;
        }
        function main() {
            const a = {mp: 10, hp: 42};
            const b = {hp: 1};
            const x: Target = choose(a, b, true);
            x.hp++;
            gc.collect();
            return a.hp;
        }
    ''', '43')
    expect('''
        function main() {
            let a: number[] = [];
            for (let i = 0; i < 10; i++) a.push(i);
            let b = { a: a };
            for (let i = 0; i < 40; ++i) {
                const v = new Array<number>(24);
                v[1] = 83;
                if (v[1] !== 83 || v[0] !== 0) return -1;
            }
            gc.collect();
            return b.a.length + b.a[9];
        }
    ''', '19 19', '--words', '1024', '--budget', '500000', '--repeat', '2')
    expect('''
        function main() {
            const a = [22];
            a[0] += a.push(3,4);
            gc.collect();
            return a[0] + a[2];
        }
    ''', '29')
    reject('interface T {readonly hp:number} function bad(t:T){ t.hp++; }', 'readonly')
    reject('interface T {hp:number} function bad(){ let t:T = {mp:4}; }', 'cannot assign')
    reject('interface T {hp:number} function bad(){ let xs:T[] = new Array<T>(42); }', 'non-null')
    reject('interface T {hp:number} function bad(){ const a=[{hp:2,id:3}]; let t:T[]=a; }', 'cannot assign')
    for source in ('[1][4]', '[2][0.5]', 'new Array<number>(50000).length'):
        (directory / 'trap.ts').write_text('function main() {return ' + source + ';}')
        invoke('--run', 'trap.ts', error='trap')


def text_math():
    reject("function main(){return [1,2].join().length;}", "join requires string")
    example = ROOT / 'examples/ts/textops.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example, '--repeat', '3', '--stack-words', '1536') == ['42'] * 3
    expect(r'''
        function main() {
            const text='冰🌞';
            if (text.at(-1)!=='🌞' || text.codePointAt(1)!==127774) return -1;
            if ('\u0085a\u0085'.trim()!=='\u0085a\u0085') return -2;
            if ('a'.repeat(-0.7)!=='' || 'b'.repeat(NaN)!=='') return -3;
            if ('abc'.lastIndexOf('a',-1)!==0 || 'ab'.lastIndexOf('abc')!==-1) return -4;
            const words:string[]=['x','y'];
            if (words.join(undefined)!=='x,y' || words.join('')!=='xy') return -5;
            const empty:string[]=[];
            if (empty.join()!=='' || words.join(' ').trim()!=='x y') return -6;
            if (text.split('').length!==2 || text.split('')[1]!=='🌞') return -7;
            if (text.padStart(3,'🌞!')!=='🌞冰🌞' || text.replaceAll('',':')!==':冰:🌞:') return -8;
            if ('a\0b'.replace('\0', '🌞')!=='a🌞b' || 'a\0b'.split('\0').join('')!=='ab') return -9;
            return 42;
        }
    ''', '42', debug_stack=1536)
    example = ROOT / 'examples/ts/predicates.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example, '--repeat', '3') == ['42'] * 3
    expect("""
        function compare(x:string|number|null|undefined,y:string|number|null|undefined){
            return Object.is(x,y);
        }
        function main(){
            if(compare(undefined,null) || compare(1,'1') || !compare(null,null)) return -1;
            if(!compare('x'+'x','xx') || compare(-0,0) || !compare(NaN,NaN)) return -2;
            const a=[1];
            if(!Object.is(a,a) || Object.is(a,[1]) || Object.is(a,'1')) return -3;
            return 42;
        }
    """, '42')
    expect("""
        function main(){
            const a:[number,string]=[40,'hi'];
            if (!Array.isArray(a) || Array.isArray(null)) return -1;
            if (Number.isInteger(Number.NaN) || Number.isFinite(Number.NEGATIVE_INFINITY)) return -2;
            if (Math.sign(Number.MIN_VALUE)!==1 || Math.sign(-Infinity)!==-1) return -3;
            if (!Number.isSafeInteger(Number.MIN_SAFE_INTEGER) || Number.isSafeInteger(1.5)) return -4;
            if (Number.isSafeInteger(Number.MAX_VALUE) || !Number.isInteger(Number.MAX_VALUE)) return -5;
            return a[0]+a[1].length;
        }
    """, '42')
    expect(r'''
        function main() {
            const t = "A\u{1F31E}冰\x00!";
            let count = 0;
            for (const c of t) {
                if (c === '\0') break;
                ++count;
            }
            if (t[1] !== '\ud83c\udf1e' || t[1] !== String.fromCodePoint(127774)) return -1;
            if (t.slice(-2) !== "\0!" || !t.includes('冰') || t.charAt(-1) !== '') return -2;
            if (t.length !== 5 || t.charCodeAt(3) !== 0 || !Number.isNaN(t.charCodeAt(20))) return -3;
            if (t.substring(3,1) !== '🌞冰' || t.indexOf('A', 1) !== -1) return -4;
            if (!t || !!'' || !('a' < 'b') || !('\\' > '"')) return -5;
            return count;
        }
    ''', '3')
    expect('''
        function main() {
            if (Math.round(-2.5) !== -2 || Math.floor(-0.5) !== -1 || Math.ceil(-0.5) !== 0) return -1;
            if (Math.sqrt(16) !== 4 || Math.abs(-2) !== 2 || Math.max() !== -Infinity) return -2;
            if (!Number.isNaN(Math.min(1,NaN)) || Number.isFinite(Infinity)) return -3;
            if (Number.isInteger(NaN) || !Number.isInteger(7) || Number.isInteger(7.4)) return -4;
            if (!Number.isNaN(1%0) || !Number.isNaN(Infinity%2) || 1%Infinity !== 1) return -5;
            if (1 / (-10%5) !== -Infinity || 1 / Math.round(-0.25) !== -Infinity) return -6;
            return -12345.5 % 10 + Math.trunc(0.5) + Math.min(9, 4, 7);
        }
    ''', '-1.5')
    expect('''
        function main() {
            const values: Array<Array<number>> = [[1, 2], [3, 4]];
            let sum = 0;
            for (const row of values) for (let v of row) sum += v;
            return sum;
        }
    ''', '10')
    reject('function main() { const s="x"; s[0]="y"; }', 'immutable')
    reject('function main() { return string(3); }', 'unsupported conversion')
    reject(r'function main() { return "\ud800".length; }', 'Unicode')
    reject(r'function main() { return "\xF".length; }', 'escape')
    reject('function main() { return Math.sqrt("2"); }', 'cannot assign')
    for value in ('"x"[1]', 'String.fromCodePoint(0xD800)', '"x".repeat(-1)',
                  '"".repeat(Infinity)', '"a".repeat(4294967296)', '"x".padStart(Infinity)',
                  '"".padEnd(4294967295, "a")', '"x".padStart(65536)'):
        (directory/'trap.ts').write_text('function main() { return ' + value + '.length; }')
        invoke('--run', 'trap.ts', error='trap')


def parameter_predicates():
    # The toolchain also builds separately from the game and its SDK.
    if (ROOT.parent / 'sdk/ts/team.ts').is_file():
        for level in LEVELS:
            assert invoke(level, '--run', ROOT / 'tests/ts/guard-sdk.ts', '--stack-words', '1536',
                          '--repeat', '3') == ['42'] * 3
    # An untyped parameter list can have an explicit return type. Keep
    # the colon after a grouped conditional arm for the conditional.
    expect("""
        function read(flag: boolean) {
            const f = (value: number) => value + 1;
            const selected: (n:number)=>number = flag ? (f) : n => n - 1;
            const items = [21, 0].filter((x, i): boolean => i === 0);
            return items.map((x): number => selected(x))[0];
        }
        function main(){return read(true) + read(false);}
    """, "42")
    (directory / 'query.ts').write_text("""
        export class Unit { hp = 42; }
        type Slot = Unit | undefined;
        export interface Query { occupied(i: number, unit: Slot): unit is Unit; }
        export class Rule implements Query {
            occupied(index: number, target: Slot): target is Unit {return target !== undefined;}
        }
    """, encoding='utf-8')
    expect("""
        import {Query, Unit, Rule} from './query';
        const rule: Query = new Rule();
        export function decide(){
            const units: (Unit|undefined)[] = [undefined, new Unit()];
            return units.find((x,i) => rule.occupied(i,x))?.hp ?? 0;
        }
    """, "42")
    # A declared type guard must always test the claimed parameter. The
    # index argument and the source array cannot prove an element's type.
    reject('function f(x?:number):x is number{return x!==undefined;}', 'type predicate requires')
    reject('function f(x:number|undefined=1):x is number{return x!==undefined;}', 'type predicate requires')
    reject('function f(x:number|null,y:number|null):x is number{return y!==null;}',
           'type predicate does not match')
    reject('class Rule{has(x:number|undefined):x is number{return true;}}',
           'type predicate does not match')
    reject('function f(xs:(number|undefined)[]){return xs.find<number>('
           '(x,i):x is number=>x!==undefined&&i>0);}', 'type predicate does not match')
    reject('function f(xs:(string|number)[]){return xs.filter<string>('
           '(x,i):x is string=>x==="one");}', 'type predicate does not match')
    reject('function f(x:number|undefined, flag:boolean): x is number{return x!==undefined;}'
           'function test(x:number|undefined,y:number|undefined){if(f(x,(x=y)===undefined))return x+1;}',
           'possibly null or undefined')
    # A predicate annotation and an exact inferred guard have the same
    # representation. Neither should insert an adapter or an extra check.
    source = """
        function select(xs: readonly (number|undefined)[]){
            return xs.filter<NUMBER>((x, i)GUARD => x !== undefined);
        }
        function main(){return select([42,undefined])[0];}
    """
    for level in LEVELS:
        versions = []
        for program in (source.replace('NUMBER', 'number').replace('GUARD', ': x is number'),
                        source.replace('<NUMBER>', '').replace('GUARD', '')):
            (directory / 'filter.ts').write_text(program, encoding='utf-8')
            lines = invoke(level, '-S', 'filter.ts')
            versions.append(Counter(words[1] for words in map(str.split, lines)
                                    if len(words) > 1 and words[0].isdigit()))
            assert invoke(level, '--run', 'filter.ts') == ['42']
        assert versions[0] and versions[0] == versions[1], 'predicate syntax affected opcode counts'


def callbacks():
    parameter_predicates()
    expect("""
        function present<T>(x:T|undefined):x is T{return x!==undefined;}
        function score(x:number|undefined){return present<number>(x)?x:0;}
        function main(){return score(42)+score(undefined);}
    """, "42")
    # The source language permits an unproved assertion. The VM front
    # end accepts only predicates whose body proves the selected type.
    reject('function f(x:string|number): x is string{return typeof x==="number";}',
           'type predicate does not match')
    reject('function f(x:number|null): x is number{return !!x;}', 'type predicate does not match')
    reject('function f(x:number|string|boolean): x is number{'
           'return typeof x==="number"||typeof x==="string";}', 'type predicate does not match')
    # Adapted from the Microsoft TypeScript tests under Apache-2.0.
    # See corpus/typescript for source blobs and license.
    for order in ('one:two', 'two:one'):
        reject('function f(c:boolean){const two:{a:string}={a:"two"};'
               'const one:{readonly a:string}={a:"one"};const alias=c?'+order+';'
               'alias.a="x";}', 'readonly')
    example = ROOT / 'examples/ts/filter.ts'
    for level in LEVELS:
        stack = ["--stack-words", "1536"] if level == "-O0" else []
        assert invoke(level, '--run', example, '--repeat', '3', *stack) == ['42'] * 3
    expect("""
        interface A{n:number}
        function main(){
            let values:(A|undefined)[]=[{n:22},undefined,{n:20}];
            const kept=values.filter(v=>v!==undefined);
            values=[];
            gc.collect();
            return kept[0].n+kept[1].n;
        }
    """, "42")
    example = ROOT / 'examples/ts/functions.ts'
    for level in LEVELS:
        stack = ["--stack-words", "1536"] if level == "-O0" else []
        assert invoke(level, '--run', example, '--repeat', '3', *stack) == ['42'] * 3
    expect("""
        function main(){
            let saved:(n:number)=>number=n=>n;
            const state={score:40};
            const first=(function count(n:number):number{
                saved=count;
                gc.collect();
                return n===0?state.score:count(n-1)+1;
            })(1);
            gc.collect();
            if(first!==41)return -1;
            return saved(2);
        }
    """, "42", debug_stack=1536)
    expect("""
        function main(){
            const f=function shadow(shadow:number):number{return shadow;};
            const g=function local(x:number){return x*2;};
            return f(g(21));
        }
    """, "42")
    reject("function main(){const x=function recurse(){return recurse();};return x();}",
           "requires a return type")
    reject("class A{n=1;f(){return function(){return this.n;};}}", "dynamic this")
    example = ROOT / 'examples/ts/immediate.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example, '--repeat', '3') == ['42'] * 3
    expect("""
        interface Stat { value:number }
        function make(target: Stat) {
            let count = 0;
            const get = (()=>[1,2].map(n=>{
                gc.collect();
                return ()=>target.value + n + ++count;
            }))();
            return get[1];
        }
        function main(){
            const read = make({value:39});
            gc.collect();
            return read();
        }
    """, '42')
    expect("""
        function inc(n:number){return n+1;}
        function main(){
            const read = inc;
            const mapped = [40].map(inc);
            return read(mapped[0]);
        }
    """, '42')
    example = ROOT / 'examples/ts/captures.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example, '--repeat', '3') == ['36', '72', '108']
    expect("""
        interface NumberRef { n:number }
        function make(a:NumberRef, b:number|undefined) {
            let n=5;
            const freeze=()=>()=>a.n+(b??0)+ ++n;
            const read=freeze();
            return {read:read,bump:()=>++n};
        }
        function main(){
            const pair=make({n:20},10);
            gc.collect();
            pair.bump();
            return pair.read()+5;
        }
    """, "42")
    expect("""
        function main(){
            let x=1;
            const get=()=>x;
            x=40;
            gc.collect();
            return get()+2;
        }
    """, "42")
    expect("""
        function view(xs:readonly {n:number}[]) {
            const index=1;
            return ()=>++xs[index].n;
        }
        function main(){
            const get=view([{n:1},{n:41}]);
            gc.collect();
            return get();
        }
    """, "42")
    expect("""
        interface Counter {
            inc: () => number;
            read: () => number;
        }
        function pair(initial:number): Counter {
            let total = initial;
            return {inc: () => ++total, read: () => total};
        }
        function main(){
            const a = pair(10);
            const b = pair(20);
            gc.collect();
            a.inc(); b.inc(); b.inc();
            return a.read() + b.read();
        }
    """, "33")
    expect("""
        const sum = (n:number) => (m:number) => () => n += m;
        function main() {
            const then = sum(4)(10);
            then();
            gc.collect();
            return then();
        }
    """, '24')
    expect("""
        function main(){
            let calls = 0;
            const input = [1, 2, 3];
            const row = input.map((n, i, arr) => { arr.push(9); ++calls; return n+i; });
            const ix = row.findIndex(n => n===3);
            return input.length*100 + calls*10 + ix;
        }
    """, '631')
    expect("""
        interface Target { n:number; }
        function first(x:Target):Target { return x; }
        function main(){
            const xs: Target[] = [{ n:2 }, { z:4, n:8 }];
            const ys = xs.filter((x,i) => {
                xs[i] = { n:0 };
                gc.collect();
                return x.n>2;
            }).map(first);
            const f = first;
            if (f !== first) return -1;
            return ys.reduce((t,u) => u, {n:7} as Target).n;
        }
    """, '8')
    expect("""
        class A {
            constructor(public n:number) {}
            get() { return (x:number) => this.n += x; }
        }
        function main(){
            const a = new A(4).get();
            gc.collect();
            return a(38);
        }
    """, '42')
    reject('function main() { const f = x => x; }', 'contextual signature')
    reject('function main() { [1,2].filter(2); }', 'callback')
    reject('function main() { const f = (n:number) => n; f(true); }', 'cannot assign')
    reject('function main() { const f = (n:number) => n; f(); }', 'wrong number')


def specialized_loops():
    def copies(path, name='run'):
        # Inspect the checked, unoptimized bodies, independent of inlining.
        result = []
        keep = False
        for line in invoke('-O0', '--emit-ir', path):
            if line.startswith('f') and ' -> ' in line:
                keep = line.split()[1].split('$view#')[0] == name
                if keep:
                    result.append(0)
            elif keep and 'call.indirect' in line:
                result[-1] += 1
        return result

    fixture = ROOT / 'tests/ts/volley.ts'
    assert copies(fixture, 'volley') == [0, 0]
    # No extra copy for a single origin, even with a heap-allocated closure
    # and collection in the resolved class implementation.
    stress = ROOT / 'tests/ts/specialize.ts'
    assert copies(stress, 'volley') == [0]
    assert copies(stress, 'fire') == [0]
    for source, answer, flags in (
            (fixture, '943895', []),
            (stress, '42', ['--words', '2000', '--stack-words', '1536', '--budget', '500000'])):
        objects = []
        for level in LEVELS:
            invoke(level, '-c', source, '-o', 'views.o')
            objects.append((directory / 'views.o').read_bytes())
        assert objects[0] == objects[1] == objects[2]
        for level in LEVELS:
            for gc in ('-lgc16', '-lgc32'):
                args = (level, gc, *flags, '--run', '--repeat', '3')
                assert invoke(*args, source, '-o', 'src.advm') == [answer] * 3
                assert invoke(*args, 'views.o', '-o', 'obj.advm') == [answer] * 3
                assert (directory / 'src.advm').read_bytes() == (directory / 'obj.advm').read_bytes()

    types = """
        interface Unit { hp:number; hit():number; }
        class A { hp=1; hit(){return 2;} }
        class B { pad=90; hp=10; hit(){return 3;} }
        class C extends A { override hit(){return 5;} }
        class D { hp=30; hit(){return 4;} }
        function asBase(x:A):A{return x;}
        function hide(x:Unit):Unit{return x;}
    """
    loop = """
        function run(x:Unit){
            for(let i=0;i<2;++i)x.hp+=x.hit();
            return x.hp;
        }
    """
    header = types + loop
    for body, expected, dispatch in (
            ('return run(new A())+run(hide(new B()));', '21', [1]),
            ('const f=run;return run(new A())+f(new B());', '21', [1]),
            ('const a:Unit[]=[new B()];return run(new A())+a.map(run)[0];', '21', [1]),
            ('return run(new A())+run(asBase(new C()));', '16', [1]),
            ('return run(new A())+run(new B())+run(new D());', '59', [1]),
            ('return run(asBase(new C()))+run(new B());', '27', [0, 0]),
            ('return run(new A())+run(new B())+run(new A());', '26', [0, 0])):
        expect(header + 'function main(){' + body + '}', expected)
        assert copies('test.ts') == dispatch, body

    # '$' is legal in an entry name. Keep generated labels distinct in IR
    # as well as preserving the user's entry in the linked program.
    expect(header + """
        function main(){return run(new A())+run(new B());}
        function run$view9(){return 42;}
    """, '42', '--entry', 'run$view9')
    assert copies('test.ts') == [0, 0]
    assert copies('test.ts', 'run$view9') == [0]

    # A captured, reassigned formal cannot be pinned to the incoming class.
    expect(types + """
        function run(x:Unit){
            const swap=()=>{x=new B();};
            for(let i=0;i<2;++i){
                if(i===1)swap();
                x.hp+=x.hit();
                gc.collect();
            }
            return x.hp;
        }
        function main(){return run(new A());}
    """, '13')
    assert copies('test.ts') == [2]  # swap callback and virtual call

    # Both module initialization and an ordinary body call a shared helper.
    (directory / 'worker.ts').write_text('interface Unit{hp:number;hit():number;}\nexport ' +
                                         loop.strip(), encoding='utf-8')
    expect(types + """
        import {run} from './worker';
        const result=run(new A());
        function main(){return result+run(new B());}
    """, '21')
    assert copies('test.ts') == [0, 0]

    # No extra version for an expensive loop. Multiple eligible functions
    # share one module cap, even when each admits only two receiver classes.
    expect(types + loop.replace('return x.hp;', 'gc.collect();return x.hp;') +
           'function main(){return run(new A())+run(new B());}', '21')
    assert copies('test.ts') == [1]
    repeated = ''.join(loop.replace('run', f'run{i}') for i in range(3))
    calls = '+'.join(f'run{i}(new A())+run{i}(new B())' for i in range(3))
    expect(types + repeated + 'function main(){return ' + calls + ';}', '63')
    assert [copies('test.ts', f'run{i}') for i in range(3)] == [[0, 0], [0, 0], [1]]

    # Even one more version can take an O0 image above the static limit.
    expect(header + 'function main(){' + 'gc.collect();' * 150 +
           'return run(new A())+run(new B());}', '21', '--budget', '2000000')
    assert copies('test.ts') == [1]


def readonly_arrays():
    example = ROOT / 'examples/ts/invariant.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example, '--repeat', '3')==['194']*3
    expect("""
        interface Counter{n:number; step():number}
        class A{n=1;step(){return 1;}}
        class B{pad=99;n=2;step(){return 2;}}
        function work(a:Counter,b:Counter){
            let current:Counter=a;
            const flip=()=>{current=b;};
            for(let i=0;i<4;++i){
                if(i===2)flip();
                current.n+=current.step();
                gc.collect();
            }
            return a.n*10+b.n;
        }
        function main(){return work(new A(),new B());}
    """, "36")
    expect("""
        interface Score {n:number}
        function work(a:Score,b:Score){
            const update=()=>{++a.n;gc.collect();};
            let sum=0;
            for(let i=0;i<4;++i) {
                const v:Score=i<2?a:b;
                update();
                sum+=v.n;
            }
            return sum;
        }
        function main(){return work({n:1},{pad:23,n:20});}
    """, "45")
    example = ROOT / 'examples/ts/uniform.ts'
    ir = '\n'.join(invoke('-O0', '--emit-ir', example))
    assert 'call.indirect' not in ir, ir
    for level in LEVELS:
        assert invoke(level, '--run', example) == ['850']
    expect("""
        interface A { x: number }
        interface B extends A { y: number }
        function values(xs: readonly B[]): readonly A[] { return xs; }
        function sum(xs: ReadonlyArray<A>) {
            let n=0;
            for (const v of xs) n+=v.x;
            return n;
        }
        function main(){
            const raw = [{ y:2, x:1 },{ y:4, x:3 }];
            const pair: B[] = [raw[0], { x:5, y:4 }];
            const a=values(raw); const b=values(pair);
            a[0].x=7;
            gc.collect();
            return sum(a)*100+sum(b);
        }
    """, '1012')
    reject('function main() { const xs:readonly number[] = [1]; xs.push(3); }', 'readonly')
    reject('function main() { const xs:readonly number[] = [1]; xs[0]++; }', 'readonly')
    reject('function main() { const xs:readonly number[] = [1]; let ys:number[]=xs; }', 'cannot assign')
    reject('function main() { const xs:i64[] = [1]; let ys:readonly number[]=xs; }', 'cannot assign')
    # Method bodies may be shared while unrelated object layouts still
    # require indirect offsets. Include classes through erased base types.
    expect("""
        interface Counter { n:number; read():number; }
        class Base { constructor(public n:number) {} read(){return this.n;} }
        class Child extends Base { override read(){return this.n+10;} }
        class Other { a=22; n=2; read(){return this.a;} }
        function view(a:Base):Counter { return a; }
        function get(list:readonly Counter[]){
            const a=list[0]; ++a.n;
            return a.read()+list[1].read();
        }
        function main(){
            const a:Base = new Child(9);
            const b=new Other();
            const list:Counter[]=[view(a),b];
            return get(list);
        }
    """, "42")
    # A single object layout can occur in both one-cell and two-cell arrays.
    expect("""
        interface Counter { n:number }
        function get(list:readonly Counter[]) {return ++list[1].n;}
        function main(){
            const a={n:1}; const b={n:19};
            const list:Counter[]=[a,b];
            const direct=[a,b]; return get(direct) + get(list) + a.n;
        }
    """, "42")


def optional_values():
    example = ROOT / 'examples/ts/chain.ts'
    for level in LEVELS:
        assert invoke(level,'--run',example,'--repeat','3')==['42']*3
    expect("""
        function read(x:{a:string|null; value:number}|undefined) {
            if(x?.a===null) return x.value;
            if(x?.a!==undefined && x.a!==null)return x.value+x.a.length;
            return 0;
        }
        function main(){
            return read(undefined)+read({a:null,value:20})+read({a:'hi',value:20});
        }
    """, '42')
    expect("""
        function check(x:{v:number[]|string}|null) {
            if(Array.isArray(x?.v))return x.v[0];
            return 0;
        }
        function main(){return check({v:[42]})+check(null)+check({v:'a'});}
    """, '42')
    example = ROOT / 'examples/ts/logical.ts'
    for level in LEVELS:
        assert invoke(level,'--run',example,'--repeat','3')==['42']*3
    expect("""
        function main(){
            const values:(number|undefined)[]=[undefined,20];
            let i=0;
            const append=()=>{values.push(9);values.push(4);gc.collect();return 22;};
            const first=(values[i++] ??= append());
            const second=(values[i++] ||= append());
            if(values.length!==4 || i!==2 || first!==22 || second!==20) return -1;
            return values[0]!+values[1]!;
        }
    """,'42')
    expect("""
        function main(){
            let calls=0;
            let done=false;
            const add=()=>{++calls;return true;};
            done &&= add();
            done ||= add();
            done ??= add();
            return done && calls===1 ? 42 : -1;
        }
    """,'42')
    expect("""
        function choose(x:boolean) {
            const y=x && 42;
            return typeof y==="number" ? y : 0;
        }
        function main(){return choose(true)+choose(false);}
    """,'42')
    expect("""
        function main(){
            let x:number|undefined=undefined;
            let y:number|null=null;
            y ??= x ??= 21;
            return (x??0)+y;
        }
    """,'42')
    expect("""
        interface Data { entry?: { score:number|null } }
        function update(x:Data){
            const absent:null=null;
            if (!x.entry || x.entry.score===absent) return -1;
            x.entry.score++;
            x.entry.score+=1;
            const sum=x.entry.score;
            x.entry.score=null;
            if(x.entry.score!==null) return -2;
            x.entry={score:sum};
            return x.entry.score ?? -3;
        }
        function main(){return update({entry:{score:40}});}
    """,'42')
    expect("""
        function update(x:[number|null,string]) {
            if(x[0]===null) return -1;
            const old=x[0]++;
            if(x[0]!==42) return -2;
            x[0]=null;
            return old+x[1].length;
        }
        function main(){return update([41,'a']);}
    """,'42')
    expect("""
        interface Data { entry?: { score:number|null } }
        function update(x:Data){
            if (x.entry && x.entry.score!==null) {
                const y=x;
                y.entry=undefined;
                return x.entry.score;
            }
            return -1;
        }
        function main(){return update({});}
    """,'-1')
    (directory / 'stale.ts').write_text("""
        interface Data { score:number|null }
        function update(x:Data) {
            if(x.score!==null) {
                const y=x;
                y.score=null;
                return x.score+1;
            }
            return -1;
        }
        function main(){return update({score:41});}
    """, encoding="utf-8")
    for level in LEVELS:
        invoke(level,'--run','stale.ts',error='code 20')
    expect("""
        function main() {
            let item:number|null = 3;
            let sum = 0;
            while (item != null) {
                sum+=item;
                item = item>0 ? item-1 : null;
            }
            return sum;
        }
    ""","6")
    expect("""
        interface Unit { hp:number; bonus?:number; }
        function score(unit:Unit|null|undefined):number {
            if (unit === null) return 2;
            if (unit === undefined) return 3;
            return unit.hp + (unit.bonus ?? 0);
        }
        function main() {
            const u:Unit = {hp:42};
            const list:(Unit|null)[]=[null, u];
            return score(list.pop()) + score(list.pop()) + score(list.pop());
        }
    """, "47")
    expect("""
        function check(s:string|null) { return s ? s.length : 0; }
        function main(){
            const data:(number|null|undefined)[]=[0,null,undefined,-2];
            if (data[1]===data[2] || data[1]!=data[2] || data[1]!==null) return -1;
            let total=0;
            for(const x of data) {
                if (x != null && x<0) total-=x;
                total+=x??10;
            }
            return total + check('') + check(null)+check("hi");
        }
    """, "22")
    expect("""
        let n=0;
        function bump() { return ++n; }
        function call(f:((x:number)=>number)|undefined) {return f?.(bump())??0;}
        function main(){
            const xs=new Array<number|undefined>(3);
            if (xs[0]!==undefined) return -1;
            return call(undefined)+call(x=>x+40)+n;
        }
    ""","42")
    expect("""
        class Node {
            next: Node | null = null;
            constructor(public x:number) {}
        }
        function sum(node:Node|null) {
            let value=0;
            while(node) { value+=node.x; node=node.next; }
            return value;
        }
        function main(){
            const n = new Node(20);
            n.next = new Node(22);
            gc.collect();
            return sum(n);
        }
    ""","42")
    reject('function f(t:number|null) {return t+1;}', 'possibly null')
    reject('function f(t:string|null){return t.length;}', 'no property')
    reject('function f() {const t:number=null;}', 'cannot assign')
    reject('type A=B; type B=A;', 'cyclic')
    reject('function f(){ const x = new Array<number|null>(1); }', 'non-null')
    (directory/'trap.ts').write_text('function get(v:number|null){return v!;} function main(){return get(null);}')
    invoke('--run', 'trap.ts', error='trap')


def union_types():
    expect("""
        type A = {kind:'a'; a:number}
        type B = {kind:'b'; b:number}
        function apply(value:A|B):number {
            gc.collect();
            if (value.kind === 'b') return value.b;
            return value.a;
        }
        function main(){
            const left:A = {kind:'a',a:17};
            const right:B = {b:25,kind:'b'};
            const pair:(A|B)[]=[left,right];
            gc.collect();
            return apply(pair[0]) + apply(pair[1]);
        }
    ""","42")
    expect("""
        type Value = number|string|boolean|undefined;
        function rank(value:Value):number {
            if(typeof value === 'string') return value.length;
            if(typeof value === 'number') return value*2;
            if(typeof value === 'boolean') return value ? 3 : 1;
            return 4;
        }
        function main(){
            const xs:Value[]=[true,"hi",undefined,10,0,false];
            return xs.map(rank).reduce((acc,n)=>acc+n,0);
        }
    ""","30")
    expect("""
        type Choice = 'yes' | 'no';
        function main(){
           const values:Choice[]=['yes','no','yes'];
           const a = values[0];
           const b = values[2];
           if (a !== b || a === values[1]) return -1;
           return values.filter(x=>x==='yes').length;
        }
    ""","2")
    expect("""
        function main(){
            const xs: (number|string)[]=[0, '', 'yes', 1];
            return xs.filter(x=>x).length;
        }
    ""","2")
    reject("type A='left'|'right'; function f(){const a:A='other';}",'cannot assign')
    reject('function f(v:number|string) { return v+1; }', 'narrow')
    reject('function f(v:number|string) { return v.length; }', 'no property')
    reject("interface A {kind:'a'} function f(v:A){v.kind='b';}",'cannot assign')


def switches():
    expect("""
        function take<T>(list:T[]) {
            let count=0;
            first:second:for(const item of list) {
                for(let k=0;k<3;k++) {
                    count++;
                    if(k===0)continue first;
                    break second;
                }
            }
            return count;
        }
        function score():number {
            a:do{
                for(;;){if(take([1,2])===2)return 40;continue a;}
            }while(true);
        }
        function main(){return score()+take([false,true]);}
    """, "42")
    expect("""
        let calls=0;
        function read(n:number){++calls;return n;}
        function main() {
            let sum=0;
            for(let i=0;i<5;++i){
                switch(read(i)){
                  case 0: continue;
                  case 1:
                  case 2: sum+=2;break;
                  default: sum+=3;
                  case 4: sum+=4;
                }
                sum+=10;
            }
            return calls*100+sum;
        }
    ""","555")
    expect("""
        function main(){
            const items=[{p:2, v:5},{v:6,p:3}];
            for(const obj of items){obj.p+=2;gc.collect();}
            return items[0].p*10+items[1].p;
        }
    ""","45")
    expect("""
        function main(){
            const items=[2,'abc',3];
            return items.reduce((n:number,item)=>typeof item==='string' ? n+item.length : n+item,0);
        }
    ""","8")
    reject('function main(){switch(1){default:break;default:break;}}','duplicate default')
    reject('function main(){switch(1){case 1:continue;}}','outside loop')


def generics():
    example = ROOT / 'examples/ts/utility.ts'
    for level in LEVELS:
        assert invoke(level,'--run',example,'--repeat','3')==['42']*3
    expect(r'''
        type Key="\u51b0"|"wind speed";
        type Data=Record<Key,number>;
        type Row<T> = Readonly<[T,Data]>;
        function sum(xs:Row<number>):Row<number>[0]{
            const [n,cell]=xs;
            const x:Data[keyof Data]=cell["冰"];
            return n+x+cell["wind speed"];
        }
        function main(){
            const values:Data={"冰":11,"wind speed":30};
            values["\u51b0"]++;
            return sum([0,values]);
        }
    ''', '42')
    expect("""
        type Value<T>=T[];
        function main(){
            const cells:Readonly<Value<number>>=[1,2,3];
            const x:Value<number>[number]=cells[2];
            const y:[string,number][number]=39;
            return typeof y==="number"?x+y:0;
        }
    """, '42')
    reject('type T=Record<string, number>;', 'finite set')
    reject('type T=Exclude<number,number>;', 'requires never')
    reject('type T=Parameters<(...xs:number[])=>void>;', 'fixed arity')
    expect("""
        type Node<T> = { data:T; next: Node<T>|null };
        function size<T>(n:Node<T>|null):number {
            if (n === null) return 0;
            return size<T>(n.next)+1;
        }
        function main(){
            const n:Node<number>={data:4,next:{data:6,next:null}};
            gc.collect();
            return size<number>(n);
        }
    ""","2")
    expect("""
        function first<T>(list:T[]):T { return list[0]; }
        function unwrap<T>(item:T):()=>T {
            return ()=>{gc.collect();return item;};
        }
        function main(){
            const xs=[1,2,3];
            return first(xs)+unwrap("hi")().length + unwrap(first(xs))();
        }
    ""","4")
    expect("""
        interface A {x:number}
        function main(){
            const xs=[1,2,3];
            const ys=xs.map<A>(n=>({x:n}));
            return ys.reduce<number>((n,a)=>n+a.x,0);
        }
    ""","6")
    reject('function f<T extends {hp:number}>(x:T){return x.hp;} function main(){return f({mp:2});}',
           'cannot assign')
    reject('function f<T>(x:T){return x;} function main(){return f<number>(true);}', 'cannot assign')
    reject('function f(){return 1;} function main(){return f<number>();}', 'not a generic')
    reject('function f<T>(x:T){return x;} function main(){return f<number,string>(3);}', 'too many')
    reject('function f<T>():number{return 2;} function main(){return f();}', 'cannot infer')


def arrays():
    # Even a non-escaping buffer can be accessed during module initialization.
    for read in ('cells[0]', 'cells.length'):
        (directory/'early.ts').write_text(f"""
            const first = read();
            const cells: number[] = [42];
            function read(): number {{ return {read}; }}
            function main() {{ return first; }}
        """)
        for level in LEVELS:
            invoke(level, '--run', 'early.ts', error='(trap) code 18')
    # A use outside the declaring and reading modules may resize the buffer.
    (directory/'buffer.ts').write_text("export const cells: number[] = [1, 2];")
    (directory/'resize.ts').write_text("""
        import {cells} from './buffer';
        export function shorten() { cells.pop(); }
    """)
    (directory/'observe.ts').write_text("""
        import {cells} from './buffer';
        import {shorten} from './resize';
        function main() { shorten(); return cells[1]; }
    """)
    for level in LEVELS:
        invoke(level, '--run', 'observe.ts', error='(trap) code 17')
    example = ROOT / 'examples/ts/from.ts'
    for level in LEVELS:
        stack = ["--stack-words", "1536"] if level == "-O0" else []
        assert invoke(level, '--run', example, '--repeat', '3', *stack) == ['42'] * 3
    expect("""
        interface Stats{n:number}
        function main(){
            const xs:Stats[]=[{n:10}];
            const ys=Array.from<Stats,Stats>(xs,(x,i)=>{
                if(i<2)xs.push({n:x.n+1});
                gc.collect();
                return {n:x.n+3};
            });
            gc.collect();
            return ys[0].n+ys[1].n+ys[2].n;
        }
    """, "42", debug_stack=1536)
    expect("""
        function main(){
            const dense=Array.from({length:4});
            if(dense.length!==4 || dense[0]!==undefined)return -1;
            const shape={length:1};
            const make=()=>{shape.length=2;return (v:undefined,i:number)=>21;};
            const values=Array.from(shape,make());
            if(Array.from({length:-Infinity}).length!==0 || Array.from({length:NaN}).length!==0)return -2;
            return values[0]+values[1];
        }
    """, "42")
    reject("function main(){return Array.from<number>({length:10});}", "cannot assign")
    reject("function main(){return Array.from([1],x=>{});}", "must return a value")
    example = ROOT / 'examples/ts/varargs.ts'
    for level in LEVELS:
        stack = ["--stack-words", "1536"] if level == "-O0" else []
        assert invoke(level, '--run', example, '--repeat', '3', *stack) == ['42'] * 3
    expect("""
        interface Stat {n:number}
        function copy(xs:readonly Stat[]) {
            const ys:Stat[]=[];
            ys.push(...xs);
            ys.unshift(...ys);
            const old=ys.splice(1,1,...ys);
            const saved=old[0];
            gc.collect();
            saved.n++;
            return ys[0].n+ys[2].n;
        }
        function main(){return copy([{n:20, label:"ok"}]);}
    """, '42', debug_stack=1536)
    expect("""
        function main(){
            const keys=new Set<number>([4,11,2]);
            const data:number[]=[];
            data.push(...keys);
            data.unshift(...data,data.length+10);
            if(data[3]!==13||data.length!==7)return -1;
            return Math.max(...keys,...data,10)+Math.min(...keys)+27;
        }
    """, '42', debug_stack=1536)
    expect("""
        function main(){
            const kv=new Map<number,string>();
            kv.set(41,'x');
            const keys=new Set<number>([1,1,2]);
            const snapshot=Array.from(kv);
            const values=[...keys];
            gc.collect();
            if(values.length!==2||snapshot[0][1]!=='x')return -1;
            return snapshot[0][0]+values[0];
        }
    """,'42',debug_stack=1536)
    expect("""
        function main(){
            const tuple:[number,string,string]=[40,'a','b'];
            const [score,...names]=tuple;
            const [,,...nothing]=[1];
            return score+names[0].length+names[1].length+nothing.length;
        }
    """,'42')
    expect("""
        interface Stat {value:number}
        function collect(xs:readonly Stat[]){
            const ys=xs.concat([...xs], {value:1});
            gc.collect();
            ys[0].value++;
            return ys[1].value+ys[2].value;
        }
        function main() { return collect([{key:"x",value:40}]); }
    """,'42')
    example = ROOT / 'examples/ts/spread.ts'
    for level in LEVELS:
        assert invoke(level,'--run',example,'--stack-words','1536','--budget','500000')==['42']
    expect("""
        interface Point { n:number }
        function spread(values:readonly Point[]) {
            const copied=[...values, ...Array.from(values)];
            gc.collect();
            copied[0].n++;
            return copied[1].n+values[0].n;
        }
        function main() {
            return spread([{x:2,n:20}]);
        }
    """,'42')
    expect("""
        function main() {
            const [first, ...tail]="ab";
            const items = [20,21].flatMap(x=>{
                gc.collect();
                return [{n:x}];
            });
            if(first!=='a'||tail[0]!=='b') return -1;
            gc.collect();
            return items[0].n+items[1].n+tail.length;
        }
    """,'42')
    reject("function main(){return [...42].length;}", "spread requires")
    reject("function main(){const [...tail,other]=[1,2];}", "rest binding")
    reject("function main(){return [1,2].concat(['x']);}", "cannot assign")
    example = ROOT / 'examples/ts/arrays.ts'
    for level in LEVELS:
        stack = ("--stack-words", "1536") if level == "-O0" else ()
        assert invoke(level, *stack, "--run", example) == ["42"]
    expect("""
        function main(){
            const xs = [NaN, -0, 4, 3, 4];
            if (!xs.includes(NaN) || xs.indexOf(NaN)!==-1 || xs.lastIndexOf(NaN)!==-1) return -1;
            if (xs.indexOf(0)!==1 || xs.lastIndexOf(4,-1.5)!==4) return -2;
            if (xs.indexOf(4,-2)!==4 || xs.lastIndexOf(4,-6)!==-1) return -3;
            if (xs.includes(4,Infinity) || xs.at(-6)!==undefined || xs.at(Infinity)!==undefined) return -4;
            if (!Number.isNaN(xs.at(NaN)!) || xs.at(-1.8)!==4 || xs.at(-2)!==3) return -5;
            if (xs.slice(-Infinity,Infinity).length!==5 || xs.slice(4,2).length!==0) return -6;
            return 42;
        }
    """, "42", debug_stack=1536)
    expect("""
        interface Cell { n:number; }
        function trim(xs:readonly Cell[]){return xs.slice(-3,-1);}
        function main(){
            const concrete=[{n:1},{n:2},{n:3}];
            const paired:Cell[]=[concrete[0],{x:1,n:7},concrete[2]];
            const a=trim(concrete);
            const b=trim(paired);
            gc.collect();
            a[0].n=10;
            const old = b.splice(0,1,{n:15},{n:5});
            b.reverse();
            const head=b.shift()!;
            gc.collect();
            if (old[0]!==concrete[0] || !b.includes(b[0])) return -1;
            return head.n + b[0].n + b[1].n + old[0].n + 5;
        }
    """, "42", debug_stack=1536)
    expect("""
        function main(){
            const items:(string|number|null)[]=[8,NaN,null,'x'];
            if(!items.includes(NaN) || items.indexOf(NaN)!==-1 || items.indexOf(null)!==2) return -1;
            if(items.lastIndexOf('x')!==3 || items.includes('y')) return -2;
            items.copyWithin(0,1);
            if(items.indexOf(null)!==1||items.indexOf('x')!==2) return -3;
            items.splice(0);
            if(items.shift()!==undefined || items.unshift()!==0) return -4;
            return 42;
        }
    """, "42", debug_stack=1536)
    expect("""
        function main(){
            const a:number[] = [1];
            seed(a);
            const removed=a.splice(-1,1,a.push(8));
            if(removed[0]!==8 || a.at(-1)!==4) return -1;
            const b = a.splice(0,Infinity);
            if(a.length!==0 || a.at(0)!==undefined) return -2;
            return b[1] + b[2] + b[3];
        }
        function seed(a:number[]){a.push(18,20);}
    """, "42", debug_stack=1536)
    reject('function f(x:readonly number[]){x.reverse();}', 'readonly')
    reject('function f(x:readonly number[]){x.fill(1);}', 'readonly')
    reject('function f(x:number[]){x.splice(0,1,"s");}', 'cannot assign')
    reject('function f(x:number[]){x.includes(true);}', 'cannot assign')


def ordering():
    example = ROOT / 'examples/ts/ordering.ts'
    for level in LEVELS:
        stack = ("--stack-words", "1536") if level == "-O0" else ()
        actual = invoke(level, *stack, "--run", example, "--budget", "500000")
        assert actual == ['42'], (level, actual)
    expect("""
        function main(){
            const a=[3,1,2];
            let calls=0;
            const b=a.sort((u,v)=>{
                if(++calls===1){a.pop(); a.pop();}
                gc.collect();
                return u-v;
            });
            if(a!==b || a.length!==3 || a.reduce((n,x)=>n*10+x)!==123)return -1;
            return a.reduceRight((n,x)=>n-x,48);
        }
    """, "42", "--budget", "500000", debug_stack=1536)
    expect("""
        function main(){
            const a:(number|undefined)[]=[undefined,3,undefined,2];
            let invalid=0;
            const sorted=a.toSorted((x,y)=>{
                if(x===undefined || y===undefined){++invalid;return 0;}
                return x-y;
            });
            if(invalid || sorted[0]!==2 || sorted[1]!==3 || sorted[2]!==undefined) return -1;
            if(a.findLastIndex(x=>x===undefined)!==2) return -2;
            return [42].reduce((n,x)=>n+x);
        }
    """, "42", "--budget", "500000", debug_stack=1536)
    reject("function f(a:number[]){a.sort();}", "comparator")
    reject("function f(a:readonly number[]){a.sort((x,y)=>x-y);}", "readonly")
    reject("function f(a:number[]){a.sort((x,y)=>true);}", "cannot assign")
    (directory / 'empty.ts').write_text(
        'function main(){const xs:number[]=[];return xs.reduce((x,y)=>x+y);}')
    for level in LEVELS:
        invoke(level, '--run', 'empty.ts', error='code 21')


def collections():
    expect(r'''function main(){const items=[42,10];return items["\u0073ort"]((a,b)=>a-b)[1];}''',
           "42", debug_stack=1536)
    corpus = Path(__file__).resolve().parent / 'corpus'
    for path in sorted(corpus.glob('*/*.ts')):
        for level in LEVELS:
            actual = invoke(level, '--stack-words', '1536', '--budget', '500000', '--run', path)
            assert actual == ['42'], (level, path, actual)
    expect("""
        type Key = number | string | null;
        function test(key: Key) {
            const table = new Map<Key, number>();
            table.set(key, -0);
            if (1 / table.get(key)! !== -Infinity) return -1;
            const stored = table.keys()[0];
            if (typeof stored !== 'number' || 1 / stored !== Infinity) return -2;
            if (typeof key !== 'number' || 1 / key !== -Infinity) return -3;
            table.set(null, 11);
            table.set("hello", 31);
            return table.get(null)! + table.get("hello")!;
        }
        function main(){return test(-0);}
    """, "42", debug_stack=1536)
    expect("""
        function main(){
            const items = new Map([['a',1],['b',2],['a',4]]);
            if (items.size!==2 || items.get('a')!==4 || !items.delete('a')) return -1;
            if (items.has('a') || items.delete('a') || items.get('a')!==undefined) return -2;
            items.set('a',5);
            const [first,second]=items.keys();
            if (first!=='b' || second!=='a') return -3;
            const [key,n] = items.entries()[1];
            items.clear();
            gc.collect();
            return n+items.size+key.charCodeAt(0);
        }
    ""","102",debug_stack=1536)
    expect("""
        function main() {
            const s=new Set<number>();
            s.add(NaN).add(NaN).add(-0).add(0);
            if (!s.has(NaN) || s.size!==2) return -1;
            let sum=0;
            s.forEach(v=>{ if (Number.isNaN(v)) {s.clear();s.add(42);} else sum+=v; });
            return sum;
        }
    ""","42",debug_stack=1536)
    expect("""
        interface Box { data:number[] }
        function main(){
            const map=new Map<number,Box>();
            for(let i=0; i<10; ++i) map.set(i,{data:[i]});
            for(let i=0; i<9; ++i) map.delete(i);
            gc.collect();
            return map.get(9)!.data[0]+map.size;
        }
    ""","10","--budget","500000",debug_stack=1536)
    reject("function main(){const s=new Set([1]);return s.data.size;}","private")
    reject("function main(){const s=new Set([1]);s.size=0;}","assignable")
    reject("function main(){const p:[string,number]=['x',1];return p[2];}","tuple index")


def reachability():
    # Both paths introduce the same two-arm union in opposite orders.
    # The host deque can put x and y in different address orders depending
    # on how many unrelated locals were checked before this function.
    body = """
        type V = number|string|boolean;
        function pick(flag:boolean){
            let x:V="";let y:V="";
            if(flag){x=41;y=false;}else{x=true;y=42;}
            return (typeof x==="number"?x:0)+(typeof y==="number"?y:0);
        }
        function main(){return pick(false);}
    """
    expect(body, "42")
    versions = set()
    for count in (0, 1, 7, 8, 9, 10, 15, 31, 63):
        locals_ = ''.join(f'let v{i}={i};' for i in range(count))
        source = 'function skipped(){' + locals_ + 'return 1;}' + body
        (directory / 'test.ts').write_text(source, encoding='utf-8')
        ir = '\n'.join(invoke('-O0', '--emit-ir', 'test.ts'))
        versions.add(ir.split(' pick -> ', 1)[1].split(' main -> ', 1)[0])
    assert len(versions) == 1, "union dispatch depends on host allocation order"
    # A static literal and a leaf accepting that reference need no GC
    # archive or compact-address initialization even at -O0.
    expect('function size(s:string){return s.length+40;}function main(){return size("ok");}',
           "42", "--words", "70000")
    ir = '\n'.join(invoke('-O0', '--emit-ir', 'test.ts'))
    assert '__ts_push' not in ir and '__ts_pop' not in ir, ir
    # Reverse edges matter both ways: mutually recursive pure functions
    # need no stack map, but a single collecting descendant anchors its
    # callers, including the only remaining reference to a replaced global.
    expect("""
        function main(){return even("ok",3)+40;}
        function odd(s:string,i:number):number{return i===0?s.length:even(s,i-1);}
        function even(s:string,i:number):number{return i===0?s.length:odd(s,i-1);}
    ""","42","--words","70000")
    for lib in ('-lgc16','-lgc32'):
        expect("""
            interface Box{value:number}
            let active:Box={value:41};
            const other:Box={value:0};
            function main(){
                const held=active;
                active=other;
                return recurse(3)+held.value;
            }
            function recurse(n:number):number{return next(n);}
            function next(n:number):number{
                if(n)return recurse(n-1);
                gc.collect();
                const replace={value:77};
                return replace.value-76;
            }
        ""","42",lib,debug_stack=1536)
    source = """
        class Thing {
            constructor(public value:number) {}
            unused(){return this.value+1;}
            read(){return this.value;}
        }
        function select(){return 12;}
        function main(){return new Thing(42).read();}
    """
    expect(source, "42")
    expect(source, "12", "--entry", "select")
    ir = '\n'.join(invoke("-O0", "--emit-ir", "test.ts"))
    assert "Thing.read" in ir and "Thing.unused" not in ir, ir
    expect("""
        interface Item { value(): number }
        class A { value(){return 2;} }
        class B { value(){return 4;} }
        function read(item: Item) { return item.value(); }
        const f = read;
        const x = f(new A());
        function main(){ return f(new B())*10 + x; }
    """, "42")


def classes():
    example = ROOT / 'examples/ts/variance.ts'
    for level in LEVELS:
        stack = ["--stack-words", "1536"] if level == "-O0" else []
        assert invoke(level, '--run', example, '--repeat', '3', *stack) == ['42'] * 3
    # Writable fields are invariant. Signature and readonly conversions
    # also cannot reinterpret a table or change a field's width.
    reject("class A{x=0;}class B extends A{y=1;}interface T{a:A}"
           "function f(a:B){const item={a};const view:T=item;}", "cannot assign")
    reject("interface A{x:number;y:number}interface B{y:number}interface T{readonly a:B}"
           "function f(a:A){const item={a};const view:T=item;}", "cannot assign")
    reject("interface T{readonly a:number|undefined}function f(){const item={a:1};"
           "const view:T=item;}", "cannot assign")
    reject("interface A{x:number}class B{x=1;}interface T{readonly xs:readonly (A|null)[]}"
           "function f(xs:B[]){const raw={xs};const view:T=raw;}", "cannot assign")
    reject("class A{x=0;}class B extends A{y=1;}class P{f(x:A){return x.x;}}"
           "class Q extends P{override f(x:B){return x.y;}}", "override signature mismatch")
    example = ROOT / 'examples/ts/dispatch.ts'
    for level in LEVELS:
        stack = ["--stack-words", "1536"] if level == "-O0" else []
        assert invoke(level, '--run', example, '--repeat', '3', *stack) == ['42'] * 3
    expect("""
        class A { get run(){return (n:number)=>n*2;} }
        class B extends A { override get run(){return (n:number)=>n;} test(){return super.run(21);} }
        function main(){return new B().test();}
    """, "42", debug_stack=1536)
    expect("""
        function score(n:number) {
            switch(n) {
                case 1: {const value=2;return value;}
                default: {const value=40;return value;}
            }
        }
        function main(){return score(1)+score(2);}
    """, "42")
    example = ROOT / 'examples/ts/classguard.ts'
    for level in LEVELS:
        assert invoke(level,'--run',example,'--repeat','3')==['42']*3
    expect("""
        class A { n=1; }
        class B extends A { extra=41; }
        function check(value:A|null){
            if(!value) return -1;
            if(value instanceof B) value.n+=value.extra;
            return value.n;
        }
        function main(){return check(new B());}
    """, '42')
    expect("""
        class Base { constructor(public n:number){} }
        class Derived extends Base { x=2; }
        function check(v:Base|string){
            if(v instanceof Derived) return v.x+v.n;
            return -1;
        }
        function main(){return check(new Derived(40));}
    """,'42')
    (directory/'stale.ts').write_text("""
        class Base { n=10; }
        class Derived extends Base { x=42; }
        function check(v:Base){
            const reset=()=>{v=new Base();};
            if(v instanceof Derived){reset();return v.x;}
            return -1;
        }
        function main(){return check(new Derived());}
    """, encoding='utf-8')
    for level in LEVELS:
        invoke(level,'--run','stale.ts',error='code 20')
    # Two mask words, identity checks above and below the boundary.
    many = 'class Base{}' + ''.join(f'class C{i} extends Base{{}}' for i in range(68))
    many += 'function check(x:Base){let total=0;'
    many += ''.join(f'if(x instanceof C{i}) total+={i};' for i in range(68))
    many += 'return total;} function main(){return check(new C64())+check(new C3());}'
    expect(many,'67',debug_stack=1536)
    example = ROOT / 'examples/ts/inheritance.ts'
    for level in LEVELS:
        assert invoke(level, '--run', example, '--repeat', '2') == ['66', '66']
    expect('''
        interface Holder { item: Live; get(): Live }
        interface Live { hp: number }
        class Box {
            constructor(public item: Live) {}
            get(): Live {
                gc.collect();
                return this.item;
            }
        }
        function run(holder: Holder) { return holder.get().hp; }
        function main() { return run(new Box({hp:42})); }
    ''', '42')
    expect('''
        interface Gain { get(): number }
        class A { constructor(public n:number) {} get(){return this.n;} }
        class B extends A {}
        class C extends B { override get() {return super.get()+1;} }
        const value: Gain = new C(21);
        function main() { const other:A = new B(20); return value.get()+other.get(); }
    ''', '42')
    source = '''
        class A { constructor(){ this.check(); } check() {} }
        class B extends A {
            data: number[] = [1];
            override check() { this.data[0] = 1; }
        }
        function main() { return new B().data[0]; }
    '''
    (directory / 'trap.ts').write_text(source, encoding="utf-8")
    for level in LEVELS:
        invoke(level, '--run', 'trap.ts', error='trap')
    reject('class A { constructor(public readonly hp:number) {} } function main(){new A(1).hp=2;}', 'readonly')
    reject('interface A { f(): number; } class B implements A { f(): void {} }', 'cannot assign')
    reject('class A { n: number[]; }', 'initializer')
    reject('class A { f(x: number) {} } class B extends A { f(x: boolean) {} }', 'override signature')
    reject('class A {} class B extends A { constructor() {} }', 'super()')
    reject('class A { constructor(x:number) {} } class B extends A { x=1; constructor(){super(this.x);} }',
           'before calling super')
    reject('class A { override f() {} }', 'no method to override')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('compiler', type=Path)
    parser.add_argument('--advcc', type=Path)
    args = parser.parse_args()
    compiler = args.compiler.resolve()
    with tempfile.TemporaryDirectory(prefix='advtsc-') as tmp:
        directory = Path(tmp)
        host_intrinsics()
        scalar_cases()
        projection_guards()
        syntax_boundaries()
        modules()
        patterns()
        defaults()
        classes()
        callbacks()
        arrays()
        ordering()
        collections()
        reachability()
        generics()
        switches()
        union_types()
        optional_values()
        specialized_loops()
        readonly_arrays()
        text_math()
        managed_cases(args.advcc.resolve() if args.advcc else None)
