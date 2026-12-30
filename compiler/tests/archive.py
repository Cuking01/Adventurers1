"""Exercise the public compiler and archiver together, with no checkout-relative paths."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib


def call(*args, error=None):
    p = subprocess.run(args, capture_output=True, text=True, timeout=30)
    if error is None:
        assert p.returncode == 0, (args, p.stdout, p.stderr)
    else:
        assert p.returncode == 1 and error in p.stderr, (args, p.returncode, p.stderr)
    return p.stdout.strip()


def check_binary(cc, ar, file, magic):
    data = Path(file).read_bytes()
    major, minor, patch = (0, 0, 7) if magic == b"ADVO" else (0, 0, 1)
    version = (major << 24) | (minor << 16) | patch
    assert struct.unpack('<4sIQII', data[:24]) == (magic, version, len(data)-24, zlib.crc32(data[24:]), 0)
    corrupt = Path('bad' + Path(file).suffix)
    command = [cc, '--check', corrupt] if magic == b'ADVO' else [ar, 't', corrupt]
    for shift in (0, 8, 16, 24):
        corrupt.write_bytes(data[:4] + struct.pack('<I', version ^ (1 << shift)) + data[8:])
        call(*command, error='version')
    for bad, reason in [(data[:8], 'truncated'), (b'NOPE'+data[4:], 'magic'),
                        (data[:-1], 'truncated'), (data+b'!', 'trailing'),
                        (data[:-1]+bytes([data[-1] ^ 1]), 'checksum'),
                        (data[:20]+b'ABCD'+data[24:], 'reserved')]:
        corrupt.write_bytes(bad)
        call(*command, error=reason)
    body = b'\xff'*4 + data[28:]
    corrupt.write_bytes(data[:16] + struct.pack('<II', zlib.crc32(body), 0) + body)
    call(*command, error='vector length')


def test(cc, ar):
    inc = Path('公共 接口')
    lib = Path('静态 库')
    inc.mkdir()
    lib.mkdir()
    (inc/'api.h').write_text('int run(); int missing(); extern int unused;')
    sources = {
        'start.cpp': '#include <api.h>\nint run(); int decide(){return run();}',
        'inner.cpp': 'int base(); int inner(){return base()+2;}',
        'outer.cpp': 'int inner(); int run(){return inner();}',
        'base.cpp': 'int base(){return 40;}',
        'unused.cpp': 'int missing(); int other(){return missing();} int decide(){return 0;}',
    }
    for name, text in sources.items():
        Path(name).write_text(text)
    call(cc, '-c', '-I', inc, *sources)
    call(cc, '-O2', '-c', '-I'+str(inc), 'start.cpp', '-o', 'copy.o')
    assert Path('start.o').read_bytes() == Path('copy.o').read_bytes()
    a, b = lib/'liba.a', lib/'libb.a'
    call(ar, 'rcs', a, 'inner.o', 'outer.o', 'unused.o')
    call(ar, 'rcs', b, 'base.o')
    check_binary(cc, ar, 'start.o', b'ADVO')
    check_binary(cc, ar, a, b'ADVA')
    assert call(ar, 't', a).splitlines() == ['inner.o', 'outer.o', 'unused.o']
    call(ar, 'x', a, 'absent.o', error='unknown member')
    Path('inner.o').rename('original.o')
    call(ar, 'x', a, 'inner.o')
    assert Path('inner.o').read_bytes() == Path('original.o').read_bytes()
    for opt in ['-O0', '-O1', '-O2']:
        images = []
        for inputs in [['-I', inc, *list(sources)[:4]], ['start.o', 'inner.o', 'outer.o', 'base.o'],
                       ['start.o', a, b], ['start.o', '-L'+str(lib), '-la', '-lb'],
                       ['start.cpp', '-I', inc, '-L', lib, '-l', 'a', '-l', 'b']]:
            assert call(cc, opt, '--run', '-o', 'out.advm', *inputs) == '42'
            images.append(Path('out.advm').read_bytes())
        assert len(set(images)) == 1, opt
        call(cc, opt, '--check', 'start.o', b, a, error='undefined reference')
    call(cc, '--check', 'start.o', a, 'base.cpp', error='precede')
    call(cc, '--check', 'start.o', a, 'base.o', error='precede')
    call(cc, '--check', 'start.o', '-L', lib, a, '-la', error='duplicate library')
    call(cc, '--check', 'start.o', '-lno_such_library', error='cannot find')
    Path('base.cpp').write_text('int base(){return 55;}')
    call(cc, '-c', 'base.cpp')
    call(ar, 'rcs', b, 'base.o')
    assert call(cc, '--run', 'start.o', a, b) == '57'
    Path('protected.o').write_text('keep me')
    call(cc, '-c', 'base.cpp', '-o', 'protected.o', error='magic')
    assert Path('protected.o').read_text() == 'keep me'

    # A transitive reference discovers first.o last. Archive position still
    # decides dynamic initialization order. Static data from the first input
    # must already be visible to the last library.
    order = {
        'driver': 'int step(int); int run(); int trace=1; int a=step(5);'
                  'void init(){step(6);} int decide(){return trace+run();}',
        'worker': 'extern int trace; int step(int x){return trace=10*trace+x;} int b=step(4);',
        'first': 'int step(int); int c=step(3); int nested(){return 0;}',
        'second': 'int step(int); int nested(); int base(); int d=step(2);'
                  'int run(){return nested()+base();}',
        'last': 'int step(int); int e=step(1); int base(){return 0;}',
    }
    for name, source in order.items():
        Path(name+'.cpp').write_text(source)
    call(cc, '-c', *(name+'.cpp' for name in order))
    call(ar, 'rcs', 'libmiddle.a', 'first.o', 'second.o')
    call(ar, 'rcs', 'liblast.a', 'last.o')
    for opt in ('-O0', '-O1', '-O2'):
        assert call(cc, opt, '--run', 'driver.cpp', 'worker.o', '-L.', '-lmiddle', '-llast') == '1123456'
    Path('heap.cpp').write_text('#include <new>\nint* p=new int(2); int decide(){return ++*p;}')
    Path('plain.cpp').write_text('#include <new>\nint decide(){return 7;}')
    call(cc, '-c', 'heap.cpp', 'plain.cpp')
    call(cc, '--check', 'heap.o', error='undefined reference')
    call(cc, '--check', 'heap.o', '-nostdlib', '-lnew', error='cannot find')
    assert call(cc, '--run', '--repeat', '2', 'heap.o', '-lnew').splitlines() == ['3', '4']
    for name, flags in [('plain', []), ('linked', ['-lnew'])]:
        call(cc, 'plain.o', *flags, '-o', name+'.advm')
    assert Path('plain.advm').read_bytes() == Path('linked.advm').read_bytes()

    def pair(first, second, expected=None, error=None):
        Path('a.cpp').write_text(first)
        Path('b.cpp').write_text(second)
        call(cc, '-c', 'a.cpp', 'b.cpp')
        for opt in ['-O0', '-O2']:
            output = call(cc, opt, '--run', '--repeat', '2', 'a.o', 'b.o', error=error)
            if expected is not None:
                assert output.splitlines() == expected.split(), (first, second, output)

    # The binding refers to an array defined by a different object. The
    # backing object for a copy has its own identity and relocation.
    pair('int pad = 1; int row[3]={3,5,7}; int* pick(); int own();'
         'int decide(){int& n=*pick();++n;return n*100+row[1]*10+own();}',
         'extern int row[3]; auto& [a,b,c]=row; auto [x,y,z]=row;'
         'int* saved=&b; int* pick(){return saved;} int own(){return y;}', '665 775')
    pair('struct P{int n;}; auto [x]=P{1}; int decide(){return x;}',
         'struct P{int n;}; auto [x]=P{2};', error='multiple definitions')
    pair('namespace { int row[2]={2,3}; auto& [x,y]=row; } '
         'int next();int decide(){return ++x*10+next();}',
         'namespace { int row[2]={4,5}; auto& [x,y]=row; } int next(){return ++x;}', '35 46')

    # As in Clang 18, the address of a subobject of the hidden copy can
    # be constant even though reading its value cannot. GCC 13 rejects it.
    pair('int* start(); int* end(); int pad=8; int decide(){return ++*end()*10+*start()+pad;}',
         'int row[3]={1,2,3}; auto [x,y,z]=row;'
         'constexpr auto p=&x; constexpr auto q=&z; static_assert(q-p==2);'
         'int* start(){return p;} int* end(){return q;}', '49 59')

    # The same structural argument appears in different global slots.
    # Independent templates refer to the same parameter object. A sibling
    # with a different field value must select a distinct overload.
    coordinates = 'struct Cell { int x,y; }; template<Cell P> struct Tag {};'
    pair(coordinates + 'template<Cell P> const Cell* first(){return &P;}'
         'const Cell* get(Tag<Cell{4,2}>); int pick(Tag<Cell{4,2}>); int pick(Tag<Cell{2,4}>);'
         'int decide(){const Cell* p=first<Cell{4,2}>();'
         'return p==get({}) && p!=first<Cell{2,4}>() ? pick(Tag<Cell{4,2}>{})+pick(Tag<Cell{2,4}>{}):0;}',
         coordinates + 'int padding[3]; template<Cell P> const Cell* second(){return &P;}'
         'int pick(Tag<Cell{2,4}>){return 12;} int pick(Tag<Cell{4,2}>){return 30;}'
         'const Cell* get(Tag<Cell{4,2}>){return second<Cell{4,2}>();}', '42 42')

    # The defining object need not include <typeinfo>. The secondary vptr
    # resolves to the same nominal identity as a query in the other object.
    info = '#include <typeinfo>\n'
    polymorphic = ('struct A { virtual int hit(){return 1;} };'
                   'struct B { virtual int hit(){return 2;} };'
                   'struct D : A, B { int hit() override {return 42;} };')
    pair(info + polymorphic + 'B* make(); int decide(){auto p=make();'
         'return typeid(*p)==typeid(D)?p->hit():0;}',
         polymorphic + 'D instance; B* make(){return &instance;}', '42 42')
    # A forward declaration suffices behind a pointer. Ordering template
    # instantiations differently in each TU must not affect the symbol key.
    tags = 'template<class T,int N> struct Tag {};'
    pair(info + tags + 'struct A; const std::type_info& get();'
         'constexpr auto* expected=&typeid(Tag<A*,2>);'
         'int decide(){return typeid(A*)!=typeid(Tag<int,5>) && &get()==expected?42:0;}',
         info + tags + 'struct A {int n;}; Tag<unsigned,7> other;'
         'const std::type_info& get(){return typeid(const Tag<A*,2>&);}', '42 42')
    private = info + 'namespace { struct Hidden {}; }'
    pair(private + 'const std::type_info& get(); int decide(){return get()!=typeid(Hidden);}',
         private + 'const std::type_info& get(){return typeid(Hidden);}', '1 1')
    pair(info + 'const std::type_info& get(); int decide(){struct Tag{};return get()!=typeid(Tag);}',
         info + 'const std::type_info& get(){struct Tag{};return typeid(Tag);}', '1 1')
    pair(info + polymorphic + 'int decide(){B* p=nullptr; return typeid(*p)==typeid(D);}',
         '', error='(trap) code 13')
    Path('invalid.cpp').write_text(info + 'struct A; int f(){return typeid(A)==typeid(int);}')
    call(cc, '-c', 'invalid.cpp', error='typeid requires a complete class type')
    Path('invalid.cpp').write_text(info + 'struct A; int f(A& a){return typeid(a)==typeid(int);} struct A{};')
    call(cc, '-c', 'invalid.cpp', error='typeid requires a complete class type')
    Path('invalid.cpp').write_text(info + 'int f(){auto v=typeid(int);return 0;}')
    call(cc, '-c', 'invalid.cpp', error='deleted')
    Path('tables.cpp').write_text(info + polymorphic + 'D instance;'
                                  'int decide(){return typeid(instance)==typeid(D);}')
    call(cc, '-c', 'tables.cpp')
    call(cc, '-c', 'tables.cpp', '-o', 'again.o')
    assert Path('tables.o').read_bytes() == Path('again.o').read_bytes()
    Path('static.cpp').write_text(info + 'static_assert(typeid(int)==typeid(const int&));'
                                  'static_assert(typeid(int)!=typeid(unsigned));'
                                  'int decide(){return 42;}')
    stats = subprocess.run([cc, '--run', '--stats', 'static.cpp'], capture_output=True, text=True,
                           timeout=30, check=True)
    assert stats.stdout.strip() == '42' and ', globals 0\n' in stats.stderr

    # The first direct typedef name gives this unnamed enum its linkage name.
    command = "namespace Game{typedef enum : unsigned{Wait=0,Cast=42} Action;}"
    pair("using Extra=int;" + command + " Game::Action select(); int score(Game::Action);"
         "int decide(){return score(select());}",
         command + " Game::Action select(){return Game::Cast;} int score(Game::Action a){return a;}",
         "42 42")
    # A declaration commits to the representation. A genuine empty
    # definition also commits to the absence of enumerators.
    pair("enum E:unsigned; E pick(E); int decide(){return pick(E{41u});}",
         "enum E:unsigned{first=41,second}; E pick(E e){return e==first?second:first;}", "42 42")
    pair("enum class E; E pass(E); int decide(){return int(pass(E{42}));}",
         "enum class E; E pass(E e){return e;}", "42 42")
    pair("enum class E {}; int decide(){return 0;}", "enum class E {item};",
         error="incompatible definition")
    pair("enum E:unsigned; int decide(){return 0;}", "enum E:int;",
         error="incompatible definition")
    # Instantiating a different specialization first must not change the ABI.
    nested = "template<class T>struct S{enum class Kind{hit=42};};"
    pair(nested + "using Extra=S<unsigned>; Extra extra; using P=S<int>; int read(P::Kind);"
         "int decide(){return read(P::Kind::hit);}",
         nested + "using P=S<int>; int read(P::Kind v){return int(v);}", "42 42")
    point = "namespace Game{typedef struct{int x,y;} Point,*Ptr;}"
    pair("enum {Other};" + point + " int score(Game::Point); int decide(){return score({4,2});}",
         point + " int score(Game::Point p){Game::Ptr q=&p;return q->x*10+p.y;}", "42 42")
    # Block-local types with the same spelling may have different layouts.
    pair("int bonus(); int decide(){struct Score{int base;};return Score{40}.base+bonus();}",
         "int bonus(){struct Score{int base,extra;};return Score{0,2}.extra;}", "42 42")
    layout = "struct E{}; struct D:E{int n;}; "
    pair(layout + "int get(D*); int decide(){D d{}; d.n=42; return get(&d);}",
         layout + "int get(D* d){return d->n;}", "42 42")
    pair("struct E{}; struct D:E{const E e;}; int decide(){return sizeof(D);}", "", "2 2")
    packed = "struct H{unsigned left:21,right:21,parent:21; bool red:1;}; "
    pair(packed + "static_assert(sizeof(H)==1); int get(H); int decide(){return get({1,2,3,true});}",
         packed + "int get(H h){return h.left+h.right*10+h.parent*100+h.red*1000;}", "1321 1321")
    # Different packing can have the same total size and cell offsets.
    pair(packed + "extern H h; int decide(){return h.left;}",
         packed.replace("left:21", "left:20") + "H h;", error="incompatible")
    pair("struct H{int :3, x:4;}; extern H h; int decide(){return h.x;}",
         "struct H{int :2, x:4;}; H h;", error="incompatible")
    pair("struct H{int a:33,b:32; int :0, c:3;}; int decide(){return sizeof(H);}", "", "3 3")
    # Clang 18 has no codegen for a conditional lvalue selecting different bit ranges.
    parts = "struct Parts{unsigned lo:4, hi:6; unsigned full;}; "
    pair(parts + "void change(Parts&, int); int decide(){Parts p{2,4,7};"
         "for(int i=0;i<3;++i)change(p,i); return p.lo*100+p.hi*10+p.full;}",
         parts + "void change(Parts& p,int i){(i==0?p.full:(i==1?p.lo:p.hi))+=1;}", "358 358")
    # Script argument order is left-to-right, unlike native C++.
    pair(parts + "int diff(const unsigned&, unsigned); int decide(){Parts p{1};return diff(p.lo,++p.lo);}",
         "int diff(const unsigned& a, unsigned b){return 10*a+b;}", "12 12")
    empty = "struct E{}; struct D{int n; [[no_unique_address]] E value;}; "
    pair(empty + "int get(D); int decide(){return get({42,{}});}",
         empty + "static_assert(sizeof(D)==1); int get(D d){return d.n;}", "42 42")
    pair('int f(); extern int n; int decide(){return sizeof(f())+sizeof(n);}', '', '2 2')
    # Unused inline definitions receive normal semantic checks but do not
    # force imports, even through another inline function or an inline method.
    header = ('int absent(); extern int hidden; inline int helper(){return absent()+hidden;}'
              'struct View { int value() const {return helper();} };'
              'constexpr int optional(int n){return n?absent():7;}')
    pair(header + 'int decide(){return sizeof(helper())+sizeof(View{}.value());}', '', '2 2')
    closure = 'int absent(); inline int helper(){return [](){return absent();}();}'
    pair(closure + 'int decide(){return 42;}', '', '42 42')
    pair(closure, 'int helper(); int decide(){return helper();}', error='undefined reference')
    pair(closure, 'int absent(){return 42;} int helper(); int decide(){return helper();}', '42 42')
    pair(header, 'int helper(); int decide(){return helper();}', error='undefined reference')
    pair(header, 'int hidden=25; int absent(){return 17;} int helper();'
         'int (*saved)()=helper; int decide(){return saved();}', '42 42')
    pair(header + 'int n=helper(); int decide(){return n;}', '', error='undefined reference')
    pair(header + 'void init(){helper();} int decide(){return 0;}', '', error='undefined reference')
    pair('int absent(); int strong(){return absent();} int decide(){return 1;}', '',
         error='undefined reference')
    Path('inline.hpp').write_text('int hidden(); inline int helper(){return hidden();}')
    Path('inline.cpp').write_text('#include "inline.hpp"\nint decide(){return 9;}')
    Path('active.cpp').write_text('#include "inline.hpp"\nint worker(); int decide(){return worker();}')
    Path('worker.cpp').write_text('int helper(); int worker(){return helper();}')
    Path('provider.cpp').write_text('int hidden(){return 42;}')
    Path('poison.cpp').write_text('int hidden(){return 0;} int decide(){return -1;}')
    call(cc, '-c', 'inline.cpp', 'active.cpp', 'worker.cpp', 'provider.cpp', 'poison.cpp')
    call(ar, 'rcs', 'inline.a', 'provider.o', 'worker.o')
    call(ar, 'rcs', 'poison.a', 'poison.o')
    for opt in ['-O0', '-O1', '-O2']:
        # A dependency of an existing inline can become live while searching the archive.
        assert call(cc, opt, '--run', 'active.o', 'inline.a') == '42'
        assert call(cc, opt, '--run', 'inline.o', 'poison.a') == '9'
        assert call(cc, opt, '--run', '--entry', 'helper', 'inline.o', 'inline.a') == '42'
    pair('struct C{static int n;}; int decide(){return C::n++;}',
         'struct C{static int n;}; int C::n=42;', '42 43')
    pair('extern int n; int decide(){return n;}', 'extern int n=42;', '42 42')
    pair('extern int a[]; int decide(){return a[2];}', 'int a[]={7,8,9};', '9 9')
    pair('extern int a[2]; int decide(){return a[1];}', 'int a[]={7,8,9};', error='incompatible')
    pair('extern int a[]; int decide(){return a[1];}', 'int a;', error='incompatible')
    pair('struct W; W* get(); int decide(){return get()!=nullptr;}',
         'struct W{int n;}; W w; W* get(){return &w;}', '1 1')
    pair('int f(int); int f(bool); int decide(){return f(3)+f(true);}',
         'int f(bool b){return b;} int f(const int n){return n;}', '4 4')
    pair('namespace {int x;} int f(); int decide(){return ++x*10+f();}',
         'namespace {int x;} int f(){return ++x;}', '11 22')
    pair('int data=1; int mark(int i){return data=data*10+i;} int a=mark(1);'
         'inline int mid=mark(2); int b=mark(3); int decide(){return data;}',
         'int mark(int); int c=mark(4); inline int mid=mark(2); int d=mark(5);'
         'void init(){mark(6);}', '1425136 1425136')
    shared = 'inline int inc(){static int a[5000]; return ++a[0];}'
    pair(shared+'int f(); int decide(){return 10*inc()+f();}', shared+'int f(){return inc();}', '12 34')
    tpl = 'template<int I> int inc(){static int n; return ++n;}'
    pair(tpl+'int f(); int decide(){return inc<1>()*10+f();}',
         tpl+'int f(){inc<2>(); return inc<1>();}', '12 34')
    pair('template<class T>T shift(T); int decide(){return shift(40);}',
         'template<class U>U shift(U n){return n+2;} template int shift(int);', '42 42')
    pair('template<class T>T shift(T); int decide(){return shift(40);}',
         'int shift(int n){return n+2;}', error='undefined')
    shared = 'template<int I> int id(){static int n;return ++n+I;}'
    pair(shared+'extern template int id<10>(); int f(); int decide(){return id<10>()*100+f();}',
         shared+'template int id<10>(); int f(){return id<10>();}', '1112 1314')
    pair('int decide(){auto p=new int(4);int x=*p;delete p;return x;}',
         'int cell; void* operator new(unsigned n){return &cell;} void operator delete(void* p){}', '4 4')
    pair('int f(); int decide(){return f();}', 'int f(bool b){return b;}', error='undefined')
    pair('int f(); int decide(){return f();}', 'bool f(){return true;}', error='incompatible')
    pair('extern int n; int decide(){return n;}', 'bool n;', error='incompatible')
    pair('int n; int decide(){return n;}', 'int n;', error='multiple definitions')
    pair('int decide(){return 1;}', 'int decide(){return 2;}', error='multiple definitions')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--advcc', required=True, type=Path)
    parser.add_argument('--advar', required=True, type=Path)
    args = parser.parse_args()
    cwd = Path.cwd()
    with tempfile.TemporaryDirectory() as work:
        try:
            os.chdir(work)
            test(cwd / args.advcc, cwd / args.advar)
        finally:
            os.chdir(cwd)
