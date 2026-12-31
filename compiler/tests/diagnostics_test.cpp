#include "advcc/image.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using namespace advcc;

struct Invalid {
    std::string_view source;
    std::string_view message;
    unsigned line = 1;
    std::string_view file = "bad.cpp";
};

void reject(const CompileOptions& options, const Invalid& test) {
    try {
        (void)compile({"bad.cpp", std::string(test.source)}, options);
    } catch (const Error& error) {
        const auto& at = error.location;
        if (at.file == test.file && at.line == test.line && at.column > 0 &&
            std::string_view(error.what()).contains(test.message))
            return;
        throw std::runtime_error("unexpected diagnostic for " + std::string(test.source) + "\n" + at.file +
                                 ":" + std::to_string(at.line) + ":" + std::to_string(at.column) + " " +
                                 error.what());
    }
    throw std::runtime_error("expected a diagnostic for " + std::string(test.source));
}

// These inputs should fail in the front end, before IR verification or code generation.
constexpr Invalid cases[] = {
    {"int main(){return typeid(int)==typeid(unsigned);}", "typeid requires <typeinfo>"},
    {"struct A{A(int){}};struct B:A{using A::A;};struct C:B{using A::A;};int main(){return 0;}",
     "an inherited constructor must name a direct base"},
    {"struct B{protected:B(int){}};struct D:B{using B::B;};int main(){D a(3);return 7;}",
     "inaccessible function"},
    {"struct B{B(int)=delete;};struct D:B{using B::B;};int main(){D a(4);return 0;}",
     "use of deleted function"},
    {"struct B{B(int){}};struct D:B{using B::B;using B::B;};int main(){return 0;}",
     "duplicate inherited constructor declaration"},
    {"struct A{A(){}A(int){}};struct B{B(){}B(int){}};struct D:A,B{using B::B;using A::A;};"
     "int main(){D a(3);return 2;}",
     "ambiguous call"},
    {"struct B{B(int){}};struct A{A(int){}};struct D:A,B{using B::B;};int main(){D a(2);return 0;}",
     "implicitly deleted inherited constructor"},
    {"struct B{B(int){}};struct D:B{using B::B;int& x;};int main(){D a(2);return 0;}",
     "implicitly deleted inherited constructor"},
    {"struct B{B(int){}};struct D:B{using B::B;const int x;};int main(){D a(2);return 0;}",
     "implicitly deleted inherited constructor"},
    {"struct B{explicit B(int){}};struct D:B{using B::B;};int main(){D a=3;return 3;}",
     "explicit constructor in copy initialization"},
    {"struct X{X()=default;X(const X&)=default;X(X&&)=delete;};"
     "int main(){X a;X b=static_cast<X&&>(a);}",
     "use of deleted function"},
    {"struct X{X& operator=(const X&)=default;X& operator=(X&&)=delete;};"
     "int main(){X a,b;b=static_cast<X&&>(a);}",
     "use of deleted function"},
    {"struct X{X()=default;X(const X&)=delete;X(X&&)=delete;};struct Box{X x;};"
     "int main(){Box a;Box b=static_cast<Box&&>(a);}",
     "use of deleted function"},
    {"struct X{X& operator=(const X&)=delete;X& operator=(X&&)=delete;};struct Box{X x;};"
     "int main(){Box a,b;b=static_cast<Box&&>(a);}",
     "use of deleted function"},
    {"struct Key{int n; Key(int v):n(v){} private: Key(const Key&)=default; public:static int run();};"
     "struct Box{Key key;};int Key::run(){Box a{{3}};Box b=a;return b.key.n;}int main(){return Key::run();}",
     "inaccessible function"},
    {"struct Key{int n; Key(int v):n(v){} friend struct Box; private: Key(const Key&)=default;};"
     "struct Box{Key key;};int main(){Box a{{3}};Box b=a;Key bad=b.key;return bad.n;}",
     "inaccessible function"},
    {"struct Key{int n; private: Key& operator=(const Key&)=default; public:static int run();};"
     "struct Box{Key key;};int Key::run(){Box a{{3}},b{{4}};b=a;return b.key.n;}int main(){return "
     "Key::run();}",
     "inaccessible function"},
    {"struct Key{private:~Key()=default;public:static int run();};struct Box{Key key;};"
     "int Key::run(){Box box{{}};return 1;}int main(){return Key::run();}",
     "inaccessible function"},
    {"struct Key{friend struct Box;private:~Key()=default;};struct Box{Key key;};"
     "int main(){{Box b;}Key bad;return 0;}",
     "inaccessible function"},
    {"constexpr auto z{};int main(){return z;}", "direct auto initialization requires one expression"},
    {"constexpr auto z{{2}};int main(){return z;}", "direct auto initialization requires one expression"},
    {"int main(){auto z{1,2};return z;}", "direct auto initialization requires one expression"},
    {"struct X{X(int){} explicit X(const X&){} };int main(){X a(4);auto b=a;}", "no matching call"},
    {"struct X{int n;constexpr X(int i):n(i){}explicit constexpr X(const X& x):n(x.n){}};"
     "constexpr X a(4);constexpr auto b=a;int main(){return b.n;}",
     "no matching call"},
    {"struct A{int operator-(int)const;};int operator-(const A&,int);int main(){return A{}-1;}",
     "ambiguous call to 'operator-'"},
    {"struct A{int operator-(double);};int operator-(const A&,int);int main(){A a;return a-1;}",
     "ambiguous call to 'operator-'"},
    {"struct A{int operator-(double)const;};int operator-(const A&,int)=delete;int main(){return A{}-1;}",
     "deleted function"},
    {"struct A{private:int operator-(int)const;};int operator-(const A&,double);int main(){return A{}-1;}",
     "inaccessible function"},
    {"struct A{int operator-(int)const;};int operator-(const A&,int);constexpr int f(){return A{}-1;}"
     "static_assert(f());int main(){}",
     "ambiguous call to 'operator-'"},
    {"struct A{constexpr A& operator->(){return *this;} int n;};constexpr int f(){A a{1};return a->n;}"
     "static_assert(f());int main(){}",
     "recursive operator->"},
    {"struct A{int n;constexpr operator A*(){return this;}};constexpr int f(){A a{1};return a->n;}"
     "static_assert(f());int main(){}",
     "expected a pointer before"},
    {"struct A{int n;};struct P{constexpr A* operator->()const{return nullptr;}};"
     "static_assert(P{}->n);int main(){}",
     "null pointer"},
    {"using Ref=int&;constexpr int f(){const int n=3;int& v=Ref(n);v=4;return n;}static_assert(f());int "
     "main(){}",
     "modification of const variable"},
    {"template<class T>operator T(){return T();}int main(){}",
     "conversion function template requires a class"},
    {"struct S{template<class T>operator T(T);};int main(){}", "conversion function cannot take parameters"},
    {"struct S{template<class T>virtual operator T();};int main(){}",
     "invalid conversion template specifier"},
    {"struct S{template<class T>static operator T();};int main(){}", "invalid conversion template specifier"},
    {"struct S{template<class T>int operator T();};int main(){}", "invalid conversion template specifier"},
    {"struct S{template<class T>operator auto();};int main(){}", "invalid conversion template type"},
    {"struct S{template<class T>operator int();};int main(){return S{};}", "no matching conversion"},
    {"struct S{template<class T>operator T&();};int main(){return S{}.operator int();}",
     "no matching conversion function"},
    {"struct S{template<class T>operator T();};int main(){return S{}.operator int(1);}",
     "invalid conversion function call"},
    {"struct S{template<class T>operator T()const;template<class T>operator T&()const;};int main(){return "
     "S{};}",
     "ambiguous conversion"},
    {"struct S{template<class T>operator T()=delete;};int main(){return S{};}", "deleted function"},
    {"using Ref=int&;int main(){return Ref();}", "reference cast requires one expression"},
    {"struct P{explicit constexpr P(int){}};constexpr int f(P p={5}){return 1;}static_assert(f());int "
     "main(){}",
     "explicit constructor in copy-list initialization"},
    {"constexpr int f(int p={3.5}){return p;}static_assert(f());int main(){}", "narrowing conversion"},
    {"struct P{explicit P(int){}};int f(P p={5}){return 1;}int main(){return f();}",
     "explicit constructor in copy-list initialization"},
    {"int f(int p={3.5}){return p;}int main(){return f();}", "narrowing conversion"},
    {"union U{int x,y;};constexpr U u{1};static_assert(u.y==1);int main(){}", "inactive union member"},
    {"union U{int x,y;};constexpr U u{1};constexpr auto p=&u.y;static_assert(*p==1);int main(){}",
     "read of inactive union member"},
    {"union U{int x,y;};constexpr int f(){U u{1};int& r=u.x;u.y=3;return r;}static_assert(f()==3);int "
     "main(){}",
     "inactive union member"},
    {"union U{int x,y;};constexpr int f(){U u{1};int& r=u.x;u.y=3;r=5;return u.y;}static_assert(f()==5);int "
     "main(){}",
     "through inactive union member"},
    {"union U{int x,y;};constexpr int f(){U u{1};int* p=&u.x;u.y=3;return *p;}static_assert(f()==3);int "
     "main(){}",
     "inactive union member"},
    {"union U{int x,y[3];};constexpr int f(){U u{1};u.y[1]=1;int* p=u.y+1;u.x=3;return "
     "*p;}static_assert(f()==0);int main(){}",
     "inactive union member"},
    {"union U{int x,y;};constexpr int f(){U u{1};u.y+=2;return u.y;}static_assert(f()==3);int main(){}",
     "inactive union member"},
    {"struct P{int x,y;};union U{int id;P p;};constexpr int f(){U u{1};u.p.y=3;return "
     "u.p.x;}static_assert(f()==0);int main(){}",
     "uninitialized variable"},
    {"struct P{int x;};union U{int id;P p;};constexpr int f(){U u{1};auto p=u.p;return "
     "p.x;}static_assert(f()==1);int main(){}",
     "copy of inactive union member"},
    {"struct P{int p;};union U{P p;int n;};constexpr int f(){U u{{1}};P* q=&u.p;u.n=7;q->p=5;return "
     "u.n;}static_assert(f()==5);int main(){}",
     "through inactive union member"},
    {"union U{int x,y;};constexpr int f(){U u{1},v{.y=3};u=v;return u.x;}static_assert(f()==3);int main(){}",
     "inactive union member"},
    {"union U{int x,y;};constexpr U u{1};static_assert(u.*&U::x==1);int main(){}",
     "union field requires a named access"},
    {"union U{int x,y;};constexpr int f(){U u{1};auto [a,b]=u;return a;}static_assert(f()==1);int main(){}",
     "cannot decompose a union"},
    {"union {int x;};int main(){}", "anonymous unions"},
    {"union X;struct X{int n;};int main(){}", "conflicting union"},
    {"union X{int n;};struct X x;int main(){}", "conflicting union"},
    {"struct X;union X{int n;};int main(){}", "conflicting union"},
    {"template<class T> union X;template<class T> struct X{T n;};int main(){}", "conflicting class template"},
    {"struct S{};union U:S{int n;};int main(){}", "union cannot have base"},
    {"union U{int n;};struct S:U{};int main(){}", "derive from a union"},
    {"union U{virtual int read(){return 0;}};int main(){}", "union cannot have virtual"},
    {"void f(this int);int main(){}", "explicit object parameter requires a non-static"},
    {"struct A{static int f(this A);};int main(){}", "explicit object parameter requires a non-static"},
    {"struct A{virtual int f(this A&);};int main(){}", "explicit object parameter requires a non-static"},
    {"struct A{int f(int,this A);};int main(){}", "explicit object parameter must be first"},
    {"struct A{int f(this int);};int main(){}", "invalid explicit object parameter type"},
    {"struct A{int f(this A& x=0);};int main(){}", "explicit object parameter cannot have a default"},
    {"struct A{int f(this A&)const;};int main(){}", "invalid const qualifier"},
    {"struct A{int f(this A&)&;};int main(){}", "ref-qualifier requires a non-static"},
    {"struct A{int f(this A x){return 1;}};int main(){return A::f(A{});}", "requires a receiver"},
    {"int main(){auto x=[](this auto& self)mutable{return 1;};}", "explicit object lambda cannot be"},
    {"int main(){auto order=2<=>3;}", "three-way comparison requires <compare>"},
    {"struct A{auto operator<=>(const A&) const=default;};int main(){}",
     "defaulted three-way comparison requires <compare>"},
    {"struct A{auto operator<=>(A&)=default;};int main(){}", "requires const operands"},
    {"struct A{int operator<=>()const;};int main(){}", "three-way comparison requires two operands"},
    {"struct A{int operator<=>(int=1)const;};int main(){}", "cannot have a default argument"},
    {"int operator<=>(int,int);int main(){}", "requires a class or enum operand"},
    {"struct A{int operator==(int)const;};int main(){return 1==A{};}",
     "rewritten operator== must return bool"},
    {"struct A{};bool& operator==(A,int);int main(){return A{}!=2;}",
     "rewritten operator== must return bool"},
    {"struct A{auto operator==(int)const{return 3;}};int main(){return A{}!=1;}",
     "rewritten operator== must return bool"},
    {"struct A{bool operator==(int)const;bool operator!=(int)const;};int main(){return 3==A{};}",
     "no matching call to 'operator=='"},
    {"struct A{};bool operator==(A,int);bool operator!=(A,int)=delete;int main(){return 3!=A{};}",
     "no matching call to 'operator!='"},
    {"struct A{};template<class T>bool operator==(A,T){return true;}"
     "template<class U>bool operator!=(A,U){return false;}int main(){return 3==A{};}",
     "no matching call to 'operator=='"},
    {"struct A{int operator==(int)const;};\nusing Result=decltype(1==A{});",
     "rewritten operator== must return bool", 2},
    {"struct A{int operator==(int)const;};struct B{typedef decltype(A{}!=1) R;};",
     "rewritten operator== must return bool"},
    {"struct A{bool operator==(double)const;};struct B{bool operator==(int)const;};"
     "bool operator==(A,B);bool operator==(B,A)=delete;int main(){return B{}==A{};}",
     "use of deleted function"},
    {"int f(void*);int f(const void*);int main(){return f(nullptr);}", "ambiguous call"},
    {"int f(int*&);int main(){int buf[3]{}; return f(buf);}", "no matching call"},
    {"constexpr int n=3;constexpr const void* p=&n;static_assert(*p==3);int main(){}", "expected a pointer"},
    {"union U{int& ref;};int main(){}", "union cannot have a reference member"},
    {"struct R{int& ref;};union U{R records[2];};int main(){U u;}", "deleted default union constructor"},
    {"struct R{~R(){}};union U{R r;};int main(){U u;}", "union destructor"},
    {"struct R{~R(){}};union U{int i;R r;~U()=default;};int main(){U u{3};}", "union destructor"},
    {"struct Dead{~Dead()=delete;};struct Owner{Dead d;~Owner();};Owner::~Owner()=default;",
     "out-of-class defaulted destructor would be deleted"},
    {"struct R{int x=9;};union U{R r;};int main(){U u;}", "deleted default union constructor"},
    {"struct R{R(){}};union U{int i;R values[2];U()=default;};int main(){U u;}",
     "deleted default union constructor"},
    {"struct R{R(const R&){}};union U{int i;R r;};int main(){U a{1};U b=a;}",
     "implicitly deleted copy operation"},
    {"struct R{R& operator=(const R&){return *this;}};struct N{R r[2];};union U{int i;N n;};"
     "int main(){U a{1};U b{2};b=a;}",
     "prevents copy assignment"},
    {"struct R{virtual int f(){return 0;}};union U{int i;R r;};int main(){U a{1};U b=a;}",
     "implicitly deleted copy operation"},
    {"struct R{int x;constexpr R():x(9){}};union U{int i;R r;};constexpr int f(){U u{3};u.r.x=7;"
     "return u.r.x;}static_assert(f()==7);int main(){}",
     "requires explicit construction"},
    {"union U{int a=1,b=2;};int main(){}", "multiple default union"},
    {"union U{int a,b;U():a(1),b(2){}};int main(){U u;}", "initialize multiple union"},
    {"union U{int a,b;};int main(){U u{1,2};}", "too many aggregate"},
    {"union U{int a,b;};int main(){U u{.a=1,.b=2};}", "designator"},
    {"union U{int a,b;};int main(){U u{.c=1};}", "designator"},
    {"union U{int a,b;};int main(){U u{1};auto [a,b]=u;}", "cannot decompose a union"},
    {"union U{int a;const int b;};int main(){U a{2},b{3};a=b;}", "member prevents copy assignment"},
    {"struct V{const int& n;};constexpr V make(){return V{3};}static_assert(make().n==3);int main(){}",
     "dangling pointer"},
    {"struct V{const int& n;};constexpr int f(){V v(3);return v.n;}static_assert(f()==3);int main(){}",
     "dangling pointer"},
    {"struct V{const int& n;};constexpr int f(){const int* p;{V v{3};p=&v.n;}return "
     "*p;}static_assert(f()==3);int main(){}",
     "dangling pointer"},
    {"struct V{const int& n;};constexpr int f(){const int& n=V{3}.n;return n;}static_assert(f()==3);int "
     "main(){}",
     "dangling constexpr reference"},
    {"struct V{const int& n;};constexpr const int& via(const int&n){return n;}constexpr int f(){V "
     "v{via(3)};return v.n;}static_assert(f()==3);int main(){}",
     "dangling pointer"},
    {"struct R{int&& n;};int main(){R r{3};R other=r;return other.n;}",
     "cannot copy an rvalue reference member"},
    {"struct R{int&& n;};constexpr int f(){R r{3};R other=r;return other.n;}static_assert(f()==3);int "
     "main(){}",
     "cannot copy an rvalue reference member"},
    {"struct R{int&& n;};constexpr int f(){int n=3;R r{n};return r.n;}static_assert(f()==3);int main(){}",
     "cannot bind rvalue reference to lvalue"},
    {"namespace N{struct R{};}int* begin(N::R&);int* end(N::R&);int main(){N::R r;for(int x:r){}}",
     "range requires a begin/end pair"},
    {"struct R{int* begin();};int* end(R&);int main(){R r;for(int x:r){}}",
     "range requires a begin/end pair"},
    {"struct R{int begin,end;};int* begin(R&);int* end(R&);int main(){R r;for(int x:r){}}",
     "expression is not callable"},
    {"struct R{private:int* begin();int* end();};int* begin(R&);int* end(R&);int main(){R r;for(int x:r){}}",
     "inaccessible function"},
    {"struct R{int* begin()=delete;int* end();};int* begin(R&);int* end(R&);int main(){R r;for(int x:r){}}",
     "use of deleted function"},
    {"struct R{int* begin()&&;int* end()&&;};int main(){for(int x:R{}){}}", "no matching call"},
    {"struct R{enum{begin,end};};int* begin(R&);int* end(R&);int main(){R r;for(int x:r){}}",
     "range member is not callable"},
    {"struct B{int& x;};constexpr B f(){int n=3;return {n};}static_assert(f().x==3);int main(){}",
     "dangling pointer in constant expression"},
    {"struct B{int& x;};constexpr int f(){int x=3,y=4;B a{x},b{y};a=b;return x;}static_assert(f()==4);int "
     "main(){}",
     "assignment to a reference member"},
    {"struct B{int& x;};constexpr int f(){const int x=3;B a{x};return a.x;}static_assert(f()==3);int "
     "main(){}",
     "constexpr reference element requires a matching lvalue"},
    {"struct T{mutable int n;};constexpr T v{3};static_assert(v.n==3);int main(){}",
     "read of mutable member"},
    {"struct T{mutable int n;};constexpr T v{3};constexpr int& n=v.n;constexpr int x=n;int main(){}",
     "read of mutable member"},
    {"struct T{mutable int n;};constexpr T v{3};constexpr auto p=&T::n;constexpr int x=v.*p;int main(){}",
     "read of mutable member"},
    {"struct T{mutable int n;};struct D:T{int v;};constexpr D d{{3},4};constexpr int x=d.n;int main(){}",
     "read of mutable member"},
    {"struct T{mutable int n[2];};constexpr T v[]{{{1,2}},{{3,4}}};"
     "constexpr int* p=&v[1].n[1];static_assert(*p==4);int main(){}",
     "read of mutable member"},
    {"struct T{int n;};struct A{mutable T t;};constexpr A v{{2}};constexpr int n=v.t.n;int main(){}",
     "read of mutable member"},
    {"struct T{mutable int n;};constexpr T v{3};constexpr auto copy=v;int main(){}",
     "read of mutable member"},
    {"union U{mutable int n;int fixed;};constexpr U u{.fixed=4};constexpr U v=u;int main(){}",
     "copy of union with mutable members"},
    {"struct T{mutable int& n;};int main(){}", "mutable requires"},
    {"struct T{mutable const int n;};int main(){}", "mutable requires"},
    {"struct T{static mutable int n;};int main(){}", "mutable requires"},
    {"struct T{mutable void f();};int main(){}", "mutable requires"},
    {"mutable int n;int main(){}", "mutable requires"},
    {"struct V{const int& x;};constexpr V v(3);int main(){}", "reference element cannot escape"},
    {"struct V{const int& x;};constexpr V make(){return {3};}constexpr V v=make();int main(){}",
     "reference element cannot escape"},
    {"struct V{const int& x;};constexpr const int& f(const int& n){return n;}constexpr V v{f(3)};int "
     "main(){}",
     "reference element cannot escape"},
    {"struct V{const int& x;constexpr V(const int& n):x(n){}};constexpr V v{3};int main(){}",
     "reference element cannot escape"},
    {"struct T{int n;};struct V{const int& x;};constexpr V v{T{3}.n};static_assert(v.x==3);int main(){}",
     "read of non-constant global"},
    {"int bias=5;auto adjust=[](int x){return x+bias;};static_assert(adjust(2)==7);int main(){}",
     "read of non-constant global"},
    {"auto adjust=[k=5](int x){return x+k;};static_assert(adjust(2)==7);int main(){}",
     "read of non-constant global"},
    {"struct F{int n;constexpr int operator()()const{return n;}} f{12};static_assert(f()==12);int main(){}",
     "read of non-constant global"},
    {"constexpr int f(int x){return x+1;}int(*p)(int)=f;static_assert(p(5)==6);int main(){}",
     "read of non-constant global"},
    {"struct V{const int& x;};constexpr const int& alias=V{3}.x;int main(){}",
     "non-null pointer cannot escape"},
    {"struct B{int& x;};constexpr int& f(){int n=3;return B{n}.x;}static_assert(f()==3);int main(){}",
     "dangling constexpr reference return"},
    {"struct T{int a[2];constexpr const int* begin()const{return a;}"
     "constexpr const int* end()const{return a+2;}};"
     "constexpr const T& get(const T& t){return t;}"
     "constexpr int f(){const int* p=nullptr;for(const int& n:get(T{{1,2}})){p=&n;break;}return *p;}"
     "static_assert(f()==1);int main(){}",
     "dangling pointer in constant expression"},
    {"struct T{int a[2];constexpr const int* begin()const{return a;}"
     "constexpr const int* end()const{return a+2;}};"
     "constexpr const T& get(T t){return t;}"
     "constexpr int f(){for(int n:get(T{{1,2}}))return n;return 0;}"
     "static_assert(f()==1);int main(){}",
     "dangling constexpr reference return"},
    {"struct A{int n;int& r;};int f(A);int f(int*);int main(){return f({2});}", "no matching call"},
    {"struct A{int n;int* p;};int f(A);int f(int*);int main(){return f({1,2});}", "no matching call"},
    {"struct A{A(int);};int f(A);int f(int*);int main(){return f({1,2});}", "no matching call"},
    {"struct A{int n,k;};int f(A);int f(int*);int main(){return f({.k=2,.n=1});}", "no matching call"},
    {"int f(int){return 1;}int main(){return f({.x=1});}", "designators require"},
    {"struct A{int n,k;};struct B{int x,y;};int f(A);int f(B);int main(){return f({1,2});}",
     "ambiguous call"},
    {"constexpr auto p=+[](auto n){return n;};int main(){}", "generic lambda requires a target signature"},
    {"constexpr int f(){int x=3;auto p=+[x](int n){return x+n;};return p(2);}static_assert(f());int main(){}",
     "capturing lambda"},
    {"constexpr int(*p)(int)=[](double d){return 2;};int main(){}", "no matching function address"},
    {"int main(){auto p=+[=](int n){return n;};return p(2);}", "capturing lambda"},
    {"int main(){auto p=+[](auto x){return x;};return p(2);}", "generic lambda requires a target signature"},
    {"auto f()->decltype(auto)&{return 1;}int main(){}", "decltype(auto) must stand alone"},
    {"int main(){auto f=[]()->const decltype(auto){return 1;};}", "decltype(auto) must stand alone"},
    {"namespace a{}namespace b{int n=2;}namespace a{using b::n;int n=3;}int main(){return 0;}",
     "conflicting using declaration"},
    {"namespace app { inline namespace v1{int n=7;}inline namespace v2{int n=3;}}int main(){return app::n;}",
     "ambiguous namespace lookup"},
    {"namespace a{}namespace b{}namespace x=a;namespace x=b;int main(){return 0;}",
     "conflicting namespace alias"},
    {"namespace a{}namespace x=a; namespace x{}int main(){return 1;}", "conflicting namespace declaration"},
    {"namespace a{}using a;int main(){return 1;}", "using declaration requires a qualified name"},
    {"namespace a {struct T{};}namespace b{using a::T; struct T{};}int main(){return 1;}",
     "conflicting using declaration"},
    {"namespace a{int n=2;}int main(){using a::n;int n=3;return n;}", "conflicting using declaration"},
    {"namespace a{int n=2;}int main(){int n=3;using a::n;return n;}", "conflicting using declaration"},
    {"namespace a{int n=2;}struct Q{using namespace a;};int main(){return 1;}",
     "using directive requires namespace or block scope"},
    {"namespace a{} inline namespace a{} int main(){return 0;}", "namespace was not declared inline"},
    {"namespace a{} struct a{};int main(){return 0;}", "conflicting namespace declaration"},
    {"namespace a{int n;}namespace b{int n;}using namespace a;using namespace b;int main(){return n;}",
     "ambiguous namespace lookup"},
    {"namespace a{struct Tag{};}namespace b{struct Tag{};}using namespace a;using namespace b;int main(){Tag "
     "t;return 0;}",
     "ambiguous namespace lookup"},
    {"namespace a{int f(int){return 1;}}namespace b{int f(int){return 2;}}using a::f;using b::f;int "
     "main(){return f(1);}",
     "ambiguous call"},
    {"namespace a{int f(int){return 1;}}namespace b{int f(int){return 2;}}using a::f;using b::f;int "
     "main(){int (*p)(int)=f;return p(3);}",
     "ambiguous function address"},
    {"namespace app {struct Tag{};}namespace other{int score(app::Tag){return 2;}}namespace app{using "
     "namespace other;}int main(){return score(app::Tag{});}",
     "undeclared identifier"},
    {"int run(){return score(1);}int score(int){return 42;}int main(){return run();}",
     "undeclared identifier 'score'"},
    {"template<class T>int run(T t){return score(t);}int score(int){return 42;}int main(){return run(1);}",
     "undeclared identifier 'score'"},
    {"namespace lib{}template<class T>int run(T t){return lib::score(t);}namespace lib{int score(int)"
     "{return 42;}}int main(){return run(1);}",
     "undeclared identifier 'lib::score'"},
    {"namespace app{struct Hero{};}template<class T>int run(T t){return score(t);}"
     "template<class T>int score(T){return 42;}int main(){return run(app::Hero{});}",
     "undeclared identifier 'score'"},
    {"int run(){auto p=&score;return p(1);}int score(int){return 42;}int main(){return run();}",
     "no matching function address for 'score'"},
    {"struct X{friend int f(int n){return n;}};int main(){return f(42);}", "undeclared identifier 'f'"},
    {"namespace ext{struct X{friend int f(X){return 42;}};}int main(){return ext::f(ext::X{});}",
     "undeclared identifier 'ext::f'"},
    {"namespace a{int n=2;}using a::n;int n=3;int main(){return 0;}", "conflicting using declaration"},
    {"namespace a{int n=2;}int main(){using a::n;using n=int;return 0;}", "conflicting using declaration"},
    {"namespace a{int f(double){return 1;}}namespace b{using a::f;}namespace a{int f(int){return 2;}}int "
     "main(){int(*p)(int)=b::f;return p(1);}",
     "no matching function address"},
    {"using A=auto;int main(){}", "auto is not valid in this type-id"},
    {"int f()->decltype(auto){return 3;}int main(){}", "trailing return type requires auto"},
    {"double* bad(int* p){return static_cast<double*>(p);}int main(){}", "cannot convert"},
    {"int* bad(const int* p){return static_cast<int*>(p);}int main(){}", "incompatible const qualification"},
    {"int* bad(const void* p){return static_cast<int*>(p);}int main(){}", "incompatible const qualification"},
    {"int* bad(int n){return static_cast<int*>(n);}int main(){}", "cannot convert"},
    {"int bad(int* p){return static_cast<int>(p);}int main(){}", "cannot convert"},
    {"struct X{};struct Y:X{};Y* bad(const X*p){return static_cast<Y*>(p);}int main(){}",
     "incompatible const qualification"},
    {"struct X{};struct Y:private X{};Y& bad(X& x){return static_cast<Y&>(x);}int main(){}",
     "inaccessible base class"},
    {"struct X{};struct Y:X{};Y& bad(const X& x){return static_cast<Y&>(x);}int main(){}",
     "reference discards const"},
    {"struct A{int n;};struct D:A{int extra;};constexpr int f(){A a{1};return static_cast<D&>(a).extra;}"
     "static_assert(f());int main(){}",
     "invalid base subobject"},
    {"struct A{int n;};struct D:A{int extra;};constexpr int f(){A a[2]{{1},{2}};"
     "return static_cast<D*>(a+0)->extra;}static_assert(f());int main(){}",
     "invalid base subobject"},
    {"struct A{int n;};struct D:A{int extra;};constexpr int f(){D d{{1},2};A a=d;"
     "return static_cast<D&>(a).extra;}static_assert(f());int main(){}",
     "invalid base subobject"},
    {"struct A{int n;};struct X:A{};struct Y:A{};struct D:X,Y{};"
     "constexpr int f(){D d{};X& x=d;A& a=x;return static_cast<Y&>(a).n;}static_assert(f());int main(){}",
     "invalid base subobject"},
    {"struct A{int n;};struct D:A{constexpr int get()const{return n;}};"
     "using F=int(A::*)()const;constexpr F f=static_cast<F>(&D::get);constexpr A a{3};"
     "static_assert((a.*f)());int main(){}",
     "invalid base subobject"},
    {"int n=8;int main(){int n=3;struct View{int get()const{return n;}};return View{}.get();}",
     "local class cannot capture automatic variable"},
    {"int n=8;int main(){int n=3;struct View{int value=n;};return View{}.value;}",
     "local class cannot capture automatic variable"},
    {"int main(){struct S{static int n;};}", "static data member in local class"},
    {"int main(){struct S{template<class T> int run(T){return 0;}};}", "member template in local class"},
    {"int main(){struct S{};struct S{};}", "class redefinition"},
    {"typedef struct{int n;} *Ptr;", "unnamed class requires a direct typedef name"},
    {"constexpr int read(const int& n){return n;}int f(int n){constexpr int x=read(n);return x;}",
     "non-constant local variable"},
    {"constexpr int consume(int){return 42;}int f(int n){constexpr int x=consume(n);return x;}",
     "non-constant local variable"},
    {"struct S{int n;constexpr int get()const{return n;}};"
     "int f(int n){S s{n};constexpr int x=s.get();return x;}",
     "non-constant local variable"},
    {"int f(int n){constexpr int* p=&n;return *p;}", "address of non-constant object"},
    {"constexpr int mutate(int& n){return ++n;}int f(int n){constexpr int x=mutate(n);return x;}",
     "constant expression may only modify local variables"},
    {"int main(){return const_cast<int>(2);}", "const_cast requires"},
    {"int main(){auto p=const_cast<int*>(nullptr);}", "const_cast requires"},
    {"int main(){int n=3;auto p=const_cast<double*>(&n);}", "const_cast requires"},
    {"int main(){auto& p=const_cast<int&>(3);}", "requires a glvalue"},
    {"int main(){auto&& p=const_cast<const int&&>(3);}", "requires a glvalue"},
    {"struct T{};int main(){auto&& p=reinterpret_cast<T&&>(T{});}", "requires a glvalue"},
    {"using F=int(*)();F bad(F p){return const_cast<F>(p);}int main(){}", "const_cast requires"},
    {"const int** bad(int** p){return p;}int main(){}", "incompatible const qualification"},
    {"void* bad(int(*f)()){return f;}int main(){}", "cannot convert"},
    {"double bad(int x){return reinterpret_cast<double>(x);}int main(){}", "invalid reinterpret_cast"},
    {"int* bad(const double* p){return reinterpret_cast<int*>(p);}int main(){}",
     "reinterpret_cast discards const"},
    {"int main(){auto p=reinterpret_cast<int*>(nullptr);}", "invalid reinterpret_cast"},
    {"constexpr int f(){const int x=1;const_cast<int&>(x)=3;return x;}static_assert(f()==3);int main(){}",
     "modification of const variable"},
    {"constexpr int f(){const int x=1;*const_cast<int*>(&x)=3;return x;}static_assert(f()==3);int main(){}",
     "modification of const variable"},
    {"struct A{const int n;};constexpr int f(){A a{1};const_cast<int&>(a.n)++;return a.n;}"
     "static_assert(f()==2);int main(){}",
     "modification of const variable"},
    {"constexpr int n=reinterpret_cast<int>(3);int main(){}", "reinterpret_cast in constant expression"},

    {"template<class T,unsigned I>struct K{};template<class T,unsigned N>struct K<T[N],0>{};"
     "template<unsigned N,unsigned I>struct K<int[N],I>{};K<int[2],0> x;int main(){}",
     "ambiguous partial specialization"},
    {"template<class T>int f(){if constexpr(true)return 1;else return 2+;}int main(){return f<int>();}",
     "expected an expression"},
    {"template<class T>int f(){if constexpr(false)return 1;else{using U=typename T::bad;return 2;}}"
     "int main(){return f<int>();}",
     "unknown type"},
    {"template<class T>int f(){if constexpr(true)return 1;else{using U=typename Absent::type;return 2;}}"
     "int main(){return f<int>();}",
     "unknown type"},
    {"template<int N>int f(){if constexpr(!N){int a[N];}return 1;}int main(){return f<0>();}",
     "invalid array bound"},
    {"int main(){if constexpr(false){using T=typename Missing::Type;}return 2;}", "unknown type"},

    {"template<class T>struct Data{};Data<int[0]> d;int main(){}", "invalid array bound"},
    {"using F=int(*)();constexpr F f=nullptr;static_assert(f());int main(){}", "null function pointer"},
    {"constexpr int f(int n=1){return n;}constexpr auto p=f;static_assert(p());int main(){}",
     "wrong number of arguments"},
    {"int f(){return 1;}constexpr auto p=f;static_assert(p());int main(){}",
     "requires a constexpr definition"},
    {"constexpr int f(){return 3;}constexpr auto p=&f;constexpr auto b=p+1;int main(){}",
     "invalid function pointer operands"},
    {"constexpr int f(){return 3;}constexpr auto p=&f;constexpr auto b=p-p;int main(){}",
     "invalid function pointer operands"},
    {"constexpr int f(){return 3;}constexpr double(*p)()=&f;int main(){}", "no matching function address"},
    {"constexpr int f(){return 1;}constexpr int f(int n){return n;}constexpr auto p=f;int main(){}",
     "ambiguous function address"},
    {"constexpr int f()=delete;constexpr auto p=&f;int main(){}", "address of deleted function"},
    {"class A{static constexpr int f(){return 1;}};constexpr auto p=&A::f;int main(){}",
     "inaccessible static function"},
    {"consteval int f(){return 1;}constexpr auto p=&f;int main(){}", "address of an immediate function"},

    {"struct A{};constexpr int(A::*p)()=nullptr;static_assert((A{}.*p)());int main(){}",
     "null member function pointer"},
    {"struct A{constexpr int f(int n=3){return n;}};static_assert((A{}.*&A::f)());int main(){}",
     "wrong number of arguments"},
    {"struct A{constexpr int f(){return 1;}};constexpr A a{};static_assert((a.*&A::f)());int main(){}",
     "non-const member function"},
    {"class A{constexpr int f(){return 1;}};constexpr auto p=&A::f;int main(){}", "inaccessible function"},
    {"struct A{int f(){return 1;}};int main(){auto p=A::f;}", "expected '&Class::member'"},
    {"struct A{int f(){return 1;}};int main(){auto p=&(A::f);}", "expected '&Class::member'"},
    {"struct A{int f(){return 1;}};int main(){int(*p)(A*)=&A::f;}", "no matching function address"},
    {"struct A{int f(){return 1;}};int main(){A a;return a.*&A::f;}",
     "member function access requires a call"},
    {"struct A{int f(){return 1;}};int main(){const A a;return (a.*&A::f)();}", "non-const member function"},
    {"struct A{int f()const{return 1;}};int main(){int(A::*p)()=&A::f;}",
     "no matching member function address"},
    {"struct A{int f()&{return 1;}};int main(){return (A{}.*&A::f)();}", "requires an lvalue"},
    {"struct A{int f()&&{return 1;}};int main(){A a;return (a.*&A::f)();}", "requires an rvalue"},
    {"struct A{int f(int n=3){return n;}};int main(){A a;return (a.*&A::f)();}", "wrong number of arguments"},
    {"struct A{int f(int n){return n;}};int main(){A a;return (a.*&A::f)(1,2);}", "too many arguments"},
    {"struct A{int f()=delete;};int main(){auto p=&A::f;}", "use of deleted function"},
    {"class A{int f(){return 1;}};int main(){auto p=&A::f;}", "inaccessible function"},
    {"struct A{int f(){return 1;} int f(int x){return x;}};int main(){auto p=&A::f;}",
     "ambiguous member function address"},
    {"struct A{int f(){return 1;}};struct B{};int main(){int(B::*p)()=&A::f;}",
     "unrelated or invalid member function pointer"},
    {"struct A{int f(){return 1;}};int main(){auto p=&A::f;return p();}", "expression is not callable"},
    {"struct A{int f(){return 1;}};struct B{};int main(){B b;return (b.*&A::f)();}",
     "incompatible object for member function pointer"},
    {"struct A{int f(){return 1;}};class B:A{};int main(){auto p=&B::f;}", "inaccessible base class"},
    {"struct A{int f(){return 1;}};struct B:A{};struct C:A{};struct D:B,C{};int main(){auto p=&D::f;}",
     "ambiguous member function"},
    {"struct Outline{template<class U>int score(U x){return x+1;}"
     "static int read(){return Outline::score(3);}};int main(){return Outline::read();}",
     "non-static member function requires an object"},
    {"struct A{template<class T>static int score(T x){return x;}};"
     "struct B{template<class T>static int score(T x){return x+1;}};"
     "struct Outline:A,B{static int read(){return score(3);}};int main(){return Outline::read();}",
     "ambiguous member function"},
    {"struct A{template<class T>static int score(T x){return x;}};class Outline:A{};"
     "int main(){return Outline::score(4);}",
     "inaccessible base class"},
    {"class A{template<class T>static int score(T x){return x;}};"
     "struct Outline:A{static int read(){return score(3);}};int main(){return Outline::read();}",
     "inaccessible function"},
    {"struct Outline{template<class T>static constexpr int score(T x){return x+1;}"
     "static constexpr int cap=score(4);};int main(){return Outline::cap;}",
     "constant call before the class definition is complete"},
    {"namespace rules{struct Outline{operator int()const;};}"
     "namespace other{rules::Outline::operator int()const{return 3;}}int main(){}",
     "definition outside the enclosing namespace"},
    {"template<class T>struct Outline{operator int()const;};"
     "Outline<int>::operator int()const{return 4;}int main(){}",
     "member of a class template requires a separate template head"},
    {"struct Outline{using Result=int;operator Result() const;};"
     "Outline::operator Result(){return 4;}int main(){}",
     "no matching member declaration"},
    {"struct Outline{operator int() const;};Outline::operator Missing() const{return 4;}int main(){}",
     "expected a conversion target type"},
    {"struct Outline{operator int()const=delete;};int main(){auto p=&Outline::operator int;}",
     "use of deleted function"},
    {"class Outline{operator int()const{return 3;}};int main(){auto p=&Outline::operator int;}",
     "inaccessible function"},
    {"struct Outline{operator int(){return 3;}operator int()const{return 6;}};"
     "int main(){auto p=&Outline::operator int;}",
     "ambiguous member function address"},
    {"struct Outline{operator int()const{return 3;}};"
     "int main(){double(Outline::*p)()const=&Outline::operator int;}",
     "no matching member function address"},
    {"struct Outline{template<class T>operator T()&&{return T(3);}};"
     "int main(){int(Outline::*p)()const=&Outline::operator int;}",
     "no matching member function address"},
    {"struct Outline{template<class T>operator T()const=delete;};"
     "int main(){int(Outline::*p)()const=&Outline::operator int;}",
     "use of deleted function"},
    {"class Outline{template<class T>operator T()const{return T(3);}};"
     "int main(){int(Outline::*p)()const=&Outline::operator int;}",
     "inaccessible function"},
    {"struct A{template<class T>operator T()const{return T(3);}};class Outline:A{};"
     "int main(){int(Outline::*p)()const=&Outline::operator int;}",
     "inaccessible base class"},

    {"struct A{int x;};int main(){int A::*p=1;}", "invalid data member pointer conversion"},
    {"struct A{int x;};struct B{};int main(){int B::*p=&A::x;}", "unrelated or invalid"},
    {"struct A{int x;};struct B:A{};int main(){int B::*p=const_cast<int B::*>(&A::x);}",
     "const_cast cannot change"},
    {"struct A{int x;};struct B{};int main(){B b;return b.*&A::x;}", "incompatible object"},
    {"struct A{int x;};int main(){A a;int* p=&a.x;return a.*p;}", "expected a data member pointer"},
    {"struct A{int x;};int main(){A a;return a->*&A::x;}", "expected a pointer before"},
    {"struct A{int x;};int main(){const A a{3};a.*&A::x=1;}", "modifiable lvalue"},
    {"struct A{int x;};int main(){int A::*p=&A::x;return p+1;}", "invalid data member pointer operands"},
    {"struct A{int x;};int main(){int A::*p=&A::x;return p<nullptr;}",
     "invalid data member pointer operands"},
    {"struct A{int& x;};int main(){auto p=&A::x;}", "reference member"},
    {"class A{int x;};int main(){auto p=&A::x;}", "inaccessible member"},
    {"struct A{int x;};struct L:A{};struct R:A{};struct D:L,R{};int main(){auto p=&D::x;}",
     "ambiguous data member"},
    {"struct A{int x;};struct L:A{};struct R:A{};struct D:L,R{};int main(){int D::*p=&A::x;}",
     "ambiguous base class"},
    {"struct A{int x;};class D:A{};int main(){D d;return d.*&A::x;}", "inaccessible base class"},
    {"struct A{int x;};int main(){int A::*p=&(A::x);}", "undeclared identifier"},
    {"struct A{int x;};int main(){void A::*p;}", "pointer to void member"},
    {"struct A{int x;};int main(){const int A::*a=&A::x;int A::*b=a;}",
     "invalid data member pointer conversion"},
    {"struct A{int x;};constexpr A a{1};constexpr int A::*p=nullptr;static_assert(a.*p==1);int main(){}",
     "null data member pointer"},
    {"struct A{int x;};int main(){int A::*p=&A::x;bool b{p};}", "narrowing conversion"},
    {"struct A{int x;};int main(){int A::*p=&A::x;int* q=p;}", "cannot convert"},

    {"using I=__underlying_type(int);int main(){}", "underlying type requires an enumeration"},
    {"struct F;static_assert(__is_empty(F));int main(){}", "type trait requires a complete class"},
    {"struct B{};struct F;static_assert(__is_base_of(B,F));int main(){}",
     "type trait requires a complete class"},
    {"struct Base{virtual int f()=0;};struct Derived:Base{};Derived d;int main(){}",
     "cannot instantiate abstract class"},
    {"enum E{A};int main(){return E{1};}", "fixed enum underlying type"},
    {"enum E;", "fixed underlying type"},
    {"enum : int;", "opaque enumeration"},
    {"enum class E; using enum E;", "using enum requires a definition"},
    {"enum class E; enum E:int { x };", "conflicting enumeration"},
    {"enum E:int; enum E { x };", "conflicting enumeration"},
    {"enum E { x }; enum E:int;", "conflicting enumeration"},
    {"enum class E:unsigned; enum struct E { x };", "conflicting enumeration"},
    {"enum class E {}; enum class E; enum class E {};", "redefinition of enumeration"},
    {"struct C{enum class E; private:enum class E{x};};", "different access"},
    {"struct C{}; enum class C::E { x };", "prior declaration"},
    {"enum class E; using F=E; enum class F { x };", "conflicting enumeration"},
    {"void f(){enum class E; enum class E:unsigned{a};}", "conflicting enumeration"},
    {"enum class E;int f(){return int(E::v);}enum class E{v};", "before its declaration"},
    {"enum E:int;int f(){return v;}enum E:int{v};", "before its declaration"},
    {"enum class E;constexpr int f(){return int(E::v);}enum class E{v};static_assert(f()==0);",
     "before its declaration"},
    {"enum class E;template<class T>int f(){return int(E::v);}enum class E{v};int j=f<int>();",
     "before its declaration"},
    {"enum E:int;auto f(){return []{return v;};}enum E:int{v};", "before its declaration"},
    {"enum class E;using F=E;enum F v;", "expected an enumeration name"},
    {"struct X{};enum X v;", "expected an enumeration name"},
    {"enum class E;struct E v;", "conflicting enum and class tags"},
    {"consteval double f(int n){return {n};}int main(){return int(f(2));}", "narrowing conversion"},
    {"consteval int f(int x){unsigned n{x+1};return int(n);}int main(){return f(1);}",
     "narrowing conversion"},
    {"double value{0xffffffffffffffffULL};int main(){}", "narrowing conversion"},
    {"unsigned n{-9223372036854775807LL-1};int main(){}", "narrowing conversion"},
    {"int n{0x8000000000000000ULL};int main(){}", "narrowing conversion"},
    {"struct S{int n;};constexpr int get(S s){return s.n;}static_assert(get({2.0})==2);int main(){return 0;}",
     "narrowing conversion"},
    {"struct S{int n;};struct B{double n;};constexpr int get(S){return 1;}constexpr int get(B){return "
     "2;}static_assert(get({2})==1);int main(){return 0;}",
     "ambiguous call"},
    {"struct S{int n;};constexpr int get(S& s){return s.n;}static_assert(get({2})==2);int main(){return 0;}",
     "no matching call"},
    {"struct S{int* n;};constexpr int get(S){return 1;}static_assert(get({2})==1);int main(){return 0;}",
     "no matching call"},
    {"template<class T>struct S{T n;};template<class T>int get(S<T> s){return s.n;}int main(){return "
     "get({2});}",
     "no matching function"},
    {"struct Data{int n;};int main(){Data d{.n=1.5};}", "narrowing conversion"},
    {"struct X{operator int(){return -1;}};int main(){unsigned n{X{}};}", "narrowing conversion"},
    {"int f(){return 1;}int main(){const int n=f();double d{n};}", "narrowing conversion"},
    {"int main(){const int x=1; {int x=0;unsigned n{x};}}", "narrowing conversion"},
    {"const int n=1;int f(int n){unsigned value{n};return 0;}int main(){}", "narrowing conversion"},
    {"[[nodiscard(1)]] int f(){return 1;} int main(){}", "attribute message string"},
    {"struct A{unsigned a:0;}; int main(){}", "zero width requires an unnamed bit-field"},
    {"struct A{unsigned a:65;}; int main(){}", "bit-field width"},
    {"struct A{int a:-1;}; int main(){}", "bit-field width"},
    {"struct A{double a:2;}; int main(){}", "integral or enumeration type"},
    {"struct A{int* a:2;}; int main(){}", "integral or enumeration type"},
    {"struct A{static int a:2;}; int main(){}", "requires a non-static data member"},
    {"struct A{int :3=1;}; int main(){}", "unnamed bit-field cannot have an initializer"},
    {"struct A{[[no_unique_address]] int i:2;}; int main(){}", "cannot be applied to a bit-field"},
    {"struct A{int n:2;}; int main(){A a{};auto p=&a.n;}", "cannot take address of a bit-field"},
    {"struct A{int n:2;}; int main(){auto p=&A::n;}", "cannot form pointer to a bit-field"},
    {"struct A{int n:2;}; int main(){A a{};return sizeof(a.n);}", "sizeof applied to a bit-field"},
    {"struct A{int n:2;}; static_assert(sizeof(A::n)==1); int main(){}", "sizeof applied to a bit-field"},
    {"struct A{int n:2;}; int main(){A a{};int& r=a.n;}", "cannot bind non-const reference to a bit-field"},
    {"struct A{int n:2;}; constexpr int f(){A a{};int& r=a.n;return r;} static_assert(f()==0);"
     "int main(){}",
     "cannot bind non-const reference to a bit-field"},
    {"struct A{int n:3,m:3;}; constexpr int f(){A a;a.n=2;return a.m;} static_assert(f()==0);"
     "int main(){}",
     "uninitialized variable"},
    {"struct A{mutable int n:3; int m:3;}; constexpr A a{1,2}; static_assert(a.n==1); int main(){}",
     "mutable member"},
    {"[[no_unique_address]] int i; int main(){}", "requires a non-static data member"},
    {"struct A{[[no_unique_address]] static int n;}; int main(){}", "requires a non-static data member"},
    {"struct A{[[no_unique_address]] void f();}; int main(){}", "requires a non-static data member"},
    {"struct A{[[no_unique_address,no_unique_address]] int n;}; int main(){}", "duplicate attribute"},
    {"int measure(const int(&)[4]); int measure(const int*); int main(){const int a[4]{};return measure(a);}",
     "ambiguous call to 'measure'"},
    {"[[nodiscard,nodiscard]] int f(){return 1;} int main(){}", "duplicate attribute"},
    {"[[fallthrough]] int f(){return 1;} int main(){}", "fallthrough requires"},
    {"int main(){[[fallthrough]];return 1;}", "fallthrough must precede"},
    {"int main(){[[fallthrough]];case 0: return 1;}", "outside switch case"},
    {"[[vendor::unknown((3)", "unterminated attribute argument"},
    {"int f() &; int main(){}", "ref-qualifier requires"},
    {"struct S{static void f() &&;}; int main(){}", "ref-qualifier requires"},
    {"struct S{S() & {}}; int main(){}", "ref-qualifier requires"},
    {"struct S{~S() && {}}; int main(){}", "ref-qualifier requires"},
    {"struct S{int f() const & const;}; int main(){}", "invalid member function qualifiers"},
    {"struct S{int f() volatile &;}; int main(){}", "volatile member functions"},
    {"struct S{int f() &;}; int S::f() &&{return 1;} int main(){}", "no matching member declaration"},
    {"struct S{int f() &&; int f() const;}; int main(){}", "cannot mix ref-qualified"},
    {"struct S{int f() &&; int f() &&;}; int main(){}", "duplicate ref-qualified member declaration"},
    {"struct S{int f() &; int f() &&;}; int main(){const S s{};return s.f();}", "no matching call"},
    {"struct S{int f() &{return 1;}}; int main(){return S{}.f();}", "no matching call"},
    {"struct S{int f() const &&{return 1;}}; int main(){const S s{};return s.f();}", "no matching call"},
    {"struct S{int f() &&{return 1;} int g() &&{return f();}}; int main(){return S{}.g();}",
     "no matching call"},
    {"struct S{int f() const &{return 1;} int f() &&=delete;}; int main(){return S{}.f();}",
     "use of deleted function"},
    {"struct S{virtual int f() &{return 1;}}; struct D:S{int f() && override{return 2;}}; int main(){}",
     "does not override"},
    {"struct S{int f(int n=3) &{return n;} int f(int n) &&{return n;}}; int main(){return S{}.f();}",
     "no matching call"},
    {"struct S{int f(int) const &{return 1;} int f(double) &&{return 2;}}; int main(){return S{}.f(1);}",
     "ambiguous call"},
    {"struct S{operator int() &{return 1;}}; int main(){return S{};}", "no matching conversion"},
    {"struct S{int operator()() &{return 1;}}; int main(){return S{}();}", "no matching call"},
    {"struct S{constexpr int f() &&{return 1;}}; constexpr int g(){S s{};return s.f();} "
     "static_assert(g()); int main(){}",
     "no matching call"},
    {"struct S{template<class T> static int f(T) &&{return 1;}}; int main(){}", "ref-qualifier requires"},
    {"struct S{template<class T> int f(T) &&{return 1;}}; template<> int S::f<int>(int) &{return 2;} "
     "int main(){}",
     "no matching primary function template"},
    {"struct S{template<class T> int f(T n) &{return 1;} template<class U> int f(U val) const{return 2;}};"
     "int main(){}",
     "cannot mix ref-qualified"},
    {"int main(){int i; double d; return &i==&d;}", "incompatible pointer types"},
    {"struct A{};class B:A{};int main(){A a;B b;return &b==&a;}", "inaccessible base"},
    {"struct A{};struct B:A{};struct C:A{};struct D:B,C{};int main(){D d;A a;auto p=true?&d:&a;}",
     "ambiguous base"},
    {"struct A{};struct D:A{};int main(){const D d{};A a;A* p=false?&d:&a;}", "cannot convert"},
    {"class C{template<class T> using Secret=T;};int main(){C::Secret<int> v=0;return v;}",
     "inaccessible member type template"},
    {"class C{template<class T> struct Secret{T n;};};int main(){C::Secret<int> v{4};return v.n;}",
     "inaccessible member type template"},
    {"class C{template<class T> static inline int value=3;};int main(){return C::value<int>;}",
     "inaccessible static"},
    {"struct C{template<class T> int value{4};};", "member variable template requires static"},
    {"template<class T> int value(2);template<class U> int value{3};", "template redefinition"},
    {"template<class T>using Number=T;int main(){return Number<int>::value;}", "expected a class or enum"},
    {"struct C{template<class T> int value=3;};int main(){}", "member variable template requires static"},
    {"struct C{template<class T> using A=T;template<class U> using A=U;};int main(){}",
     "template redefinition"},
    {"struct A{int n=2;}; struct B:private A{};struct D:B{int read() const{return n;}}; int main(){return "
     "D{}.read();}",
     "inaccessible base"},
    {"struct A{int n=2;};struct B:private A{};struct D:B{int read() const{const A* p=this;return p->n;}}; "
     "int main(){D d;return d.read();}",
     "inaccessible base"},
    {"struct A{int f(){return 3;}}; struct B:private A{};struct D:B{using A::f;};int main(){}",
     "inaccessible base in using"},
    {"struct A{}; struct B:private A{}; B* cast(A* a){return static_cast<B*>(a);} int main(){}",
     "inaccessible base"},
    {"template<class F>struct W:F{using F::operator();};int main(){int x=5;auto f=[x]{return "
     "x;};W<decltype(f)> w{f};auto [n]=w;return n;}",
     "decompose lambda"},
    {"template<class T> typename T::score pick(T v){return 2;} int main(){return pick(2);}",
     "no matching function"},
    {"template<class T> int pick(T v){typename T::missing x; return x;} int pick(double){return 2;} int "
     "main(){return pick(2);}",
     "unknown type 'T::missing'"},
    {"template<class T> Missing pick(T value){return 2;} int pick(double){return 2;} int main(){return "
     "pick(2);}",
     "unknown type 'Missing'"},
    {"template<class T>struct W{using type=typename T::missing;};template<class T>typename W<T>::type pick(T "
     "v){return 2;} int pick(double){return 2;} int main(){return pick(2);}",
     "unknown type 'T::missing'"},
    {"template<class T> using X=typename T::bad;template<class T>X<T> f(T){return 1;} constexpr int "
     "f(double){return 2;} constexpr int y=f(1); X<int> x; int main(){return 1;}",
     "invalid dependent type"},
    {"template<class T> int only(T x){return x.n;} int only(double){return 1;} int main(){return only(2);}",
     "member access requires a record"},
    {"template<class T> typename T::x score(T x){return 1;} int main(){return score<int>(2);}",
     "no matching function"},
    {"struct A{explicit(false) void f();};int main(){}", "explicit requires a constructor"},
    {"struct A{explicit(false) explicit A();};int main(){}", "duplicate explicit specifier"},
    {"int n=1;struct A{explicit(n) A();};int main(){}", "read of non-constant global"},
    {"struct A{explicit(true) A(int){}};int f(A){return 1;}int main(){return f(1);}",
     "explicit constructor in copy initialization"},
    {"struct A{explicit(true) operator int() const{return 1;}};int main(){int n=A{};return n;}",
     "no matching conversion"},
    {"template<class T> static T pick(T); int main(){return pick(1);}", "no definition for function"},
    {"template<class T> auto pick(T); int main(){return pick(1);}", "return type deduction requires"},
    {"template<class T>T& source();struct Loop{decltype(source<Loop>().read()) read();};int main(){}",
     "recursive use before deduction of function signature"},
    {"template<class T> T pick(T); template<class U> constexpr U pick(U u){return u;} int main(){}",
     "inconsistent constexpr specifier"},
    {"template<class T> T pick(T); template<class U> U pick(U x=U(0)){return x;} int main(){}",
     "default argument on function template redeclaration"},
    {"template<class T=int> T f(T); template<class X=int> X f(X); int main(){}",
     "duplicate template parameter default"},
    {"template<class T> int f(T); template<class U> int f(U)=delete; int main(){}",
     "deleted definition must be the first declaration"},
    {"template<int I>struct Outline{template<int X>int score(int x=Missing);};"
     "template<int Missing>template<int Z>int Outline<Missing>::score(int y){return y;}"
     "int main(){return Outline<3>{}.score<4>();}",
     "undeclared identifier 'Missing'"},
    {"template<class T> T f(T x){return x;} template<class U> U f(U y){return y;} int main(){}",
     "duplicate function template definition"},
    {"template<> int missing(int x){ return x; } int main(){}", "unknown primary function template"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V>int OutlineBox<X>::missing(V v)const{return 1;}int main(){}",
     "missing member function template"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V>int OutlineBox<X>::read(V* v)const{return 1;}int "
     "main(){OutlineBox<int> b;}",
     "no matching member function template declaration"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<int N>template<class V>int OutlineBox<N>::read(V v)const{return 1;}int main(){}",
     "conflicting enclosing template parameters"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V>int OutlineBox<X*>::read(V v)const{return 1;}int main(){}",
     "expected the enclosing primary template"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class X>int OutlineBox<X>::read(X v)const{return 1;}int "
     "main(){OutlineBox<int> b;}",
     "template parameter shadows an enclosing parameter"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class OutlineBox>template<class V>int OutlineBox<OutlineBox>::read(V v)const{return 1;}int "
     "main(){}",
     "member qualifier is shadowed by a template parameter"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class OutlineBox>int OutlineBox<X>::read(OutlineBox v)const{return 1;}"
     "int main(){OutlineBox<int> b;}",
     "member qualifier is shadowed by a template parameter"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V>int OutlineBox<X>::read(V v)const;int main(){}",
     "member function template requires a definition"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V=int>int OutlineBox<X>::read(V v)const{return 1;}int main(){}",
     "default argument on member template definition"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V>int OutlineBox<X>::read(V v=7)const{return 1;}int "
     "main(){OutlineBox<int> b;}",
     "default argument on function template redeclaration"},
    {"template<class T>struct OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V>int OutlineBox<X>::read(V v)const{return 1;}"
     "template<class X>template<class V>int OutlineBox<X>::read(V v)const{return 2;}int "
     "main(){OutlineBox<int> b;}",
     "duplicate function template definition"},
    {"template<class T>class OutlineBox{template<class U>int read(U)const;};"
     "template<class X>template<class V>int OutlineBox<X>::read(V v)const{return 1;}int main(){return "
     "OutlineBox<int>{}.read(5);}",
     "inaccessible function"},
    {"template<class T>struct OutlineBox{using Key=T;template<class U>Key read(U);};"
     "template<class X>template<class V>typename OutlineBox<double>::Key OutlineBox<X>::read(V v){return 1;}"
     "int main(){OutlineBox<int> b;}",
     "no matching member function template declaration"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class U>int Outline::missing(U v)const{return 3;}int main(){}",
     "no matching member function template declaration"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class U>int Outline::read(U v){return 3;}int main(){}",
     "no matching member function template declaration"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class U>int Outline::read(U* v)const{return 3;}int main(){}",
     "no matching member function template declaration"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class U>double Outline::read(U v)const{return 3;}int main(){}",
     "no matching member function template declaration"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class U>int Outline::read(U v)const;int main(){}",
     "out-of-class declaration requires a definition"},
    {"struct Outline{template<class T>static int read(T);};"
     "template<class U>static int Outline::read(U v){return 3;}int main(){}",
     "invalid out-of-class specifier"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class U>int Outline::read(U v=7)const{return 3;}int main(){}",
     "default argument on function template redeclaration"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class U>int Outline::read(U v)const{return 3;}"
     "template<class V>int Outline::read(V v)const{return 4;}int main(){}",
     "duplicate function template definition"},
    {"struct Outline{template<class T>int read(T)const;};"
     "namespace wrong{template<class U>int Outline::read(U v)const{return 3;}}int main(){}",
     "definition outside the enclosing namespace"},
    {"class Outline{template<class T>int read(T)const;};"
     "template<class U>int Outline::read(U v)const{return 3;}int main(){return Outline{}.read(5);}",
     "inaccessible function"},
    {"struct Base{template<class T>int read(T)const;};struct Outline:Base{};"
     "template<class U>int Outline::read(U v)const{return 3;}int main(){}",
     "no matching member function template declaration"},
    {"struct Outline{template<class T>explicit Outline(T n);};"
     "template<class U>Outline::Outline(U n){}int main(){Outline a=4;}",
     "explicit constructor in copy initialization"},
    {"struct Outline{template<class T>int read(T)const;};"
     "template<class Outline>int Outline::read(Outline n)const{return int(n);}int main(){}",
     "member qualifier is shadowed by a template parameter"},
    {"struct Outline{template<class T>Outline(T n);};"
     "template<class U>int Outline::Outline(U n){}int main(){}",
     "constructor cannot have a return type"},
    {"template<class T>struct Rated{int read(T n)const{return n;}};"
     "template<>int Rated<int>::read(int n){return 2;}int main(){}",
     "no matching member declaration"},
    {"template<class T>struct Rated{int read(T n)const{return n;}};"
     "template<>double Rated<int>::read(int n)const{return 2;}int main(){}",
     "conflicting function return type"},
    {"template<class T>struct Rated{int read(T n)const{return n;}};"
     "template<>int Rated<int>::read(int n)const{return 2;}"
     "template<>int Rated<int>::read(int n)const{return 3;}int main(){}",
     "duplicate member specialization"},
    {"template<class T>struct Rated{int read(T n)const{return n;}};template struct Rated<int>;"
     "template<>int Rated<int>::read(int n)const{return 2;}int main(){}",
     "specialization after instantiation"},
    {"template<class T>struct Rated{constexpr int read(T n)const{return n;}};"
     "constexpr int n=Rated<int>{}.read(3);template<>constexpr int Rated<int>::read(int n)const{return 2;}"
     "int main(){return n;}",
     "specialization after instantiation"},
    {"template<class T>struct Rated{int read(T n)const{return n;}};"
     "template<>int Rated<int>::read(int n)const=delete;int main(){return Rated<int>{}.read(4);}",
     "use of deleted function"},
    {"template<class T>int force(T);template int force<int>(int);int main(){}",
     "explicit instantiation requires a function definition"},
    {"template<class T>struct Forced;template struct Forced<int>;int main(){}",
     "incomplete class template specialization"},
    {"template<class T>struct Forced{int read(T x){return x.missing;}};template struct Forced<int>;"
     "int main(){}",
     "member access requires a record type"},
    {"template<class T>struct Forced{int read(T x){return x;}};template double Forced<int>::read(int);"
     "int main(){}",
     "conflicting function return type"},
    {"template<class T>struct Forced{int read(T x);};template int Forced<int>::read(int);int main(){}",
     "explicit instantiation requires a function definition"},
    {"template<class T>struct Forced{int read(T x){return x;}};template struct Forced<int>;"
     "template int Forced<int>::read(int);int main(){}",
     "duplicate explicit instantiation"},
    {"template<class T>struct Forced{};template struct Forced<int>;template struct Forced<int>;int main(){}",
     "duplicate explicit instantiation"},
    {"template<class T>struct Forced{};template<class T>using Alias=Forced<T>;"
     "template struct Alias<int>;int main(){}",
     "expected a class template specialization"},
    {"template<class T>struct Forced{};namespace wrong{template struct Forced<int>;}int main(){}",
     "definition outside the enclosing namespace"},
    {"template<class T>struct Forced{static int read(){static_assert(sizeof(T)==0);return 0;}};"
     "template struct Forced<int>;int main(){}",
     "static assertion failed"},
    {"template<class T>int force(T n){return n.missing;}template int force<int>(int);int main(){}",
     "member access requires a record type"},
    {"template<class T>struct Forced{template<class U>int read(U n)const{return n.missing;}};"
     "template int Forced<int>::read<double>(double)const;int main(){}",
     "member access requires a record type"},
    {"template<class T>struct Forced{template<class U>int read(U n)const{return n;}};"
     "template int Forced<int>::read<double>(double);int main(){}",
     "no matching primary function template"},
    {"template<class T>int force(T n){return n;}template int force<int>(int);template int force(int);"
     "int main(){}",
     "duplicate explicit instantiation"},
    {"template<class T>int force(T n){return n;}template int force<int>(int);"
     "template<>int force<int>(int n){return n+1;}int main(){}",
     "specialization after instantiation"},
    {"template<class T>int force(T n){return n;}template inline int force<int>(int);int main(){}",
     "invalid specifier on an explicit instantiation"},
    {"template<class T>int force(T n){return n;}template constexpr int force<int>(int);int main(){}",
     "invalid specifier on an explicit instantiation"},
    {"template<class T>static int load(T n){return n;}extern template int load<int>(int);int main(){}",
     "extern template requires external linkage"},
    {"template<class T>struct Policy{template<class U>int score(U n) const{return n;}};"
     "template<>int Policy<int>::score<double>(double n) const{return 1;}int main(){}",
     "requires a separate template head"},
    {"template<class T>struct Policy{template<class U>int score(U n) const{return n;}};"
     "template<>template<>int Policy<int>::score<double>(double n){return 1;}int main(){}",
     "no matching primary function template"},
    {"template<class T>struct Policy{template<class U>int score(U n) const{return n;}};"
     "template<>template<>double Policy<int>::score<double>(double n) const{return 1;}int main(){}",
     "no matching primary function template"},
    {"template<class T>struct Policy{template<class U>int score(U n){return n;}};"
     "template<>template<>int Policy<int>::score<double>(double n){return 1;}"
     "template<>template<>int Policy<int>::score<>(double n){return 2;}int main(){}",
     "duplicate function specialization"},
    {"template<class T>struct Policy{template<class U>int score(U n){return n;}};"
     "namespace wrong{template<>template<>int Policy<int>::score<double>(double n){return 1;}}int main(){}",
     "definition outside the enclosing namespace"},
    {"template<class T>struct Policy{template<class U>int score(U n){return n;}};"
     "template<>template<>int Policy<int>::score<double>(double n)=delete;"
     "int main(){return Policy<int>{}.score(3.0);}",
     "use of deleted function"},
    {"template<class T>T f(T x){return x;} template<>double f<int>(int x){return x;} int main(){}",
     "no matching primary function template"},
    {"template<class T>T f(T x){return x;} template<>int f(int x){return x;} template<>int f<int>(int "
     "x){return x;} int main(){}",
     "duplicate function specialization"},
    {"template<class T>constexpr T f(T x){return x;} constexpr int n=f(3); template<>int f(int x){return x;} "
     "int main(){}",
     "specialization after instantiation"},
    {"template<class T>T f(T x){return x;} template<>int f(int x=1){return x;} int main(){}",
     "default argument on an explicit specialization"},
    {"template<class T>int f(T x){return 1;} template<>int f<int>(int x)=delete; int main(){return f(3);}",
     "use of deleted function"},
    {"template<class T>int f(T x){return 1;} template<>int f(int x); "
     "template<>constexpr int f(int x){return 2;} int main(){}",
     "inconsistent constexpr specifier"},
    {"struct B{int f();};struct D{using B::f;};int main(){}", "unambiguous base"},
    {"class B{int x;};struct D:B{using B::x;};int main(){}", "inaccessible member in using"},
    {"struct B{int x;};class D:public B{using B::x;};int main(){D d;return d.x;}", "inaccessible member"},
    {"struct B{int x;};class D:public B{using B::x;};int main(){return sizeof(D::x);}",
     "inaccessible member"},
    {"struct B{int x;};struct D:B{using B::x;using B::x;};int main(){}", "duplicate data member using"},
    {"struct A{int x;};struct B{int x;};struct D:A,B{using A::x;using B::x;};int main(){}",
     "duplicate data member using"},
    {"struct B{int x;};struct D:B{int x;using B::x;};int main(){}", "conflicting data member using"},
    {"struct B{int x;};struct D:B{using B::x;using x=int;};int main(){}", "conflicting data member using"},
    {"struct B{int x;};struct D:B{using B::x;int x();};int main(){}", "conflicting data member using"},
    {"struct B{int x;};struct D:B{using B::x;};int main(){return D::x;}", "undeclared identifier"},
    {"struct A{int x;};struct B:A{};struct C:A{};struct D:B,C{using B::x;};int main(){D d{};return d.x;}",
     "ambiguous data member"},
    {"struct B{};struct D:B{using B::f;};int main(){}", "unknown member in using"},
    {"class B{int f();};struct D:B{using B::f;};int main(){}", "inaccessible member in using"},
    {"struct B{int f(){return 4;}};class D:public B{using B::f;};int main(){D d;return d.f();}",
     "inaccessible function"},
    {"struct B{int f();};struct D:B{using B::f;using B::f;};int main(){}", "duplicate member using"},
    {"struct A{int f(int);};struct B{int f(int);};struct D:A,B{using A::f,B::f;};int main(){D d;return "
     "d.f(1);}",
     "ambiguous call"},
    {"struct A{int f(int)=delete;};struct B:A{using A::f;};int main(){B d;return d.f(1);}",
     "use of deleted function"},
    {"struct A{int f(int);};struct B:A{using A::f;};int main(){const B d{};return d.f(1);}",
     "no matching call"},
    {"template<class T> int ref(const T&&) = delete; template<class T> int ref(const T&){return 1;} int "
     "main(){return ref(3);}",
     "use of deleted function"},
    {"template<class T> int score(T) = delete; int main(){int (*f)(int)=score;}",
     "address of deleted function"},
    {"struct A{template<class T> int f(T)=delete;}; int main(){return A{}.f(3);}", "use of deleted function"},
    {"int main(){const int a[]={3,4}; auto [x,y]=a; ++x;}", "modifiable lvalue"},
    {"int a[2];auto [x,y]=a; int x;", "redefinition of 'x'"},
    {"int a[2];auto [x,x]=a;", "redefinition of 'x'"},
    {"int a[2];auto [x]=a;", "array binding count mismatch"},
    {"auto [x];", "structured binding requires an initializer"},
    {"struct A{int x;}; auto& [x]=A{2};", "expected modifiable lvalue"},
    {"int a[2]; const auto& [x,y]=a; int main(){return ++x;}", "modifiable lvalue"},
    {"class A{int x; public:A():x(3){}}; auto [x]=A();", "inaccessible member"},
    {"int a[2];inline auto [x,y]=a;", "invalid structured binding specifier"},
    {"int a[2];decltype(auto) [x,y]=a;", "invalid structured binding specifier"},
    {"struct A{int x;};auto [x]=A{2};static_assert(x==2);", "read of non-constant global"},
    {"int main(){const int a[]={3,4}; auto& [x,y]=a; y=0;}", "modifiable lvalue"},
    {"int main(){const int a[2][2]={}; auto&& [x,y]=a; x[0]=9;}", "modifiable lvalue"},
    {"struct A{}; template<class...T>struct B:T...{};int main(){B<A,A> b;}", "duplicate direct base"},
    {"struct A final{}; template<class...T>struct B:T...{};int main(){B<A> b;}", "derive from final"},
    {"template<class...T>struct B:T...{};int main(){B<int> b;}", "expected a class as base"},
    {"int main(){auto f=[...v=2]{};}", "requires a parameter pack"},
    {"template<class...T> int f(T...x){auto g=[...z]{};return 0;}int main(){return f(1);}",
     "expected a pack capture initializer"},
    {"template<class...T> int f(T...x){auto g=[...v=x, ...v=x]{};return 0;}int main(){return f(1);}",
     "duplicate lambda capture"},
    {"template<class...T> int f(T...x){auto g=[&...v=(x+1)]{};return 0;}int main(){return f(1);}",
     "reference capture requires an lvalue"},
    {"template<class...T> int f(T...x){auto g=[...v=x...]{};return 0;}int main(){return f(1);}",
     "unexpected trailing ellipsis"},
    {"template<class...T> int f(T...x){auto g=[...v=3]{};return 0;}int main(){return f(1);}",
     "expansion contains no parameter pack"},
    {"struct A{int a;}; struct B:A{int b;}; int main(){B obj{};auto& [x,y]=obj;}",
     "members must come from one subobject"},
    {"struct A{int a;}; struct B{int b;}; struct C:A,B{}; int main(){C obj{};auto& [x,y]=obj;}",
     "members must come from one subobject"},
    {"struct A{int a;}; struct B:private A{}; int main(){B obj{};auto& [x]=obj;}", "inaccessible base"},
    {"struct A{int a;}; int main(){A a{};auto& [x]=static_cast<A&&>(a);}", "reference to temporary"},
    {"template<class T> int f(T){return 1;} template<class T> int f(const T&){return 2;} int main(){int "
     "i=2;return f(i);}",
     "ambiguous call"},
    {"template<class T,class U> int f(T*,U){return 1;} template<class T,class U> int f(T,U*){return 2;} int "
     "main(){int i=2;return f(&i,&i);}",
     "ambiguous call"},
    {"template<class T,class U> struct A{}; template<class T,class U> struct A<T*,U>{}; template<class "
     "T,class U> struct A<T,U*>{}; int main(){A<int*,int*> v;}",
     "ambiguous partial specialization"},
    {"template<class T,class U> int f(T*,U){return 1;} template<class T,class U> int f(T,U*){return 2;} int "
     "main(){int (*p)(int*,int*)=f;}",
     "ambiguous function address"},
    {"int main(){using Missing=decltype(absent);}", "undeclared identifier 'absent'"},
    {"template<class T> struct A{}; int main(){auto x=1;using V=typename A<decltype(x)>::wrong;}",
     "unknown nested type 'wrong'"},
    {"template<class T> constexpr bool value=false; int main(){auto x=1;static_assert(value<decltype(x)>);}",
     "static assertion failed"},
    {"template<class T> constexpr bool value=true; int main(){auto x=1;constexpr int "
     "k=value<decltype(x)>?x:4;}",
     "constant expression"},
    {"int f(int x){return x;} int main(){ int (&g)(int) = &f; }", "expected matching function"},
    {"int f(int x){return x;} int main(){ int (&g)(double) = f; }", "no matching function address"},
    {"int f(int x){return x;} int main(){ auto& g = f; g = f; }", "expected a modifiable lvalue"},
    {"enum class A { x }; enum class B { x }; using enum A; using enum B;", "conflicting enumerator"},
    {"struct A {}; int main(){ using enum A; }", "requires an enumeration"},
    {"int main(){ enum { zero }; enum E{zero}; }", "duplicate enumerator"},
    {"int main(){ enum class E{a}; { using enum E; } return int(a); }", "undeclared identifier"},
    {"int main(){ int a[3]; return a[1,2]; }", "exactly one index"},
    {"int main(){ int a[3]; return a[]; }", "exactly one index"},
    {"constexpr int a[3]={}; static_assert(&a[1,2] == &a[1]); int main(){}", "exactly one index"},
    {"constexpr int a[3]={}; static_assert(&a[] == &a[0]); int main(){}", "exactly one index"},
    {"int main(){auto f=[=]() static { return 2; };}", "static lambda cannot capture"},
    {"int main(){int x=2; auto f=[x](auto n) static { return x+n; };}", "static lambda cannot capture"},
    {"int main(){auto f=[]() mutable static { return 0; };}", "cannot be mutable"},
    {"int main(){auto f=[]() constexpr static static { return 2; };}", "repeated static"},
    {"int main(){auto f=[]() mutable mutable {return 1;};}", "repeated mutable"},
    {"int main(){auto f=[](auto v) constexpr constexpr {return v;};}", "repeated constexpr"},
    {"#include <broken>\nint main(){}", "unterminated class", 2, "broken"},
    {"#include <cycle>", "include depth", 1, "cycle"},
    {"#define INC(x) ((x)+1)\r\nint main(){return INC(2;}", "unterminated", 2},
    {"#if 1\r\n#else\r\n#else\r\n#endif", "after #else", 3},
    {"int main(){\n return R\"tag(unclosed)\";}", "unterminated raw string", 2},
    {"int main(){int x[]={1,2,", "expression"},
    {"int main(){return sizeof(void);}", "incomplete"},
    {"int main(){int x=0; delete x;}", "delete requires a pointer"},
    {"int main(){int* p=new int[];}", "missing new array bound"},
    {"int main(){new void;}", "invalid allocated type"},
    {"struct F{int operator,(int)=delete;};int main(){return (F{},1);}", "use of deleted function"},
    {"struct F{int operator,(int)=delete;};constexpr int k=(F{},1);int main(){return k;}",
     "use of deleted function"},
    {"struct F{int operator,(int);int operator,(const int&);};int main(){return (F{},1);}", "ambiguous call"},
    {"struct F{int operator,(int);int operator,(const int&);};constexpr int k=(F{},1);int main(){return k;}",
     "ambiguous call"},
    {"static_assert(requires {});int main(){}", "empty requirement list"},
    {"static_assert(requires(int a=0){a;});int main(){}", "requirement parameter cannot have a default"},
    {"static_assert(requires(int a,int a){a;});int main(){}", "duplicate requirement parameter"},
    {"static_assert(requires { requires 1; });int main(){}", "constraint must be a boolean"},
    {"static_assert(requires(int a){a.foo();});int main(){}", "expected an object"},
    {"void f() noexcept;", "exceptions are disabled"},
    {"struct A { A() noexcept(false); };", "exceptions are disabled"},
    {"int main(){return noexcept(1+2);}", "exceptions are disabled"},
    {"int main(){auto f=[]() noexcept {};}", "exceptions are disabled"},
    {"static_assert(requires(int a){{a}noexcept;});int main(){}", "exceptions are disabled"},
    {"template<class T> void f(){throw T{};}", "exceptions are disabled"},
    {"int main(){try {} catch(...) {}}", "exceptions are disabled"},
    {"int catch;", "exceptions are disabled"},
    {"static_assert(requires(int a){a + ;});int main(){}", "expected an expression"},
    {"template<class T>concept Ok=true; template<Ok T>concept Nested=true;int main(){}",
     "a concept cannot be constrained"},
    {"template<class T>concept None=false; None auto x=2;int main(){}", "does not satisfy 'None'"},
    {"template<class T>concept None=false; constexpr None auto x=3;int main(){}", "does not satisfy"},
    {"template<class T>concept None=false; int main(){int x=1;None auto& bad=x;}", "does not satisfy"},
    {"template<class T>concept None=false; int main(){int x=1;None auto* bad=&x;}", "does not satisfy"},
    {"template<class T>concept None=false; int main(){int x=1;None decltype(auto) bad=(x);}",
     "does not satisfy"},
    {"template<class T>concept None=false; int main(){int x[]={1,2};for(None auto n:x){}}",
     "does not satisfy"},
    {"template<class T>concept None=false; constexpr int f(){None auto x=1;return x;}"
     "static_assert(f()==1);int main(){}",
     "does not satisfy"},
    {"template<class T>concept None=false; constexpr None auto f(){return 1;}"
     "static_assert(f()==1);int main(){}",
     "does not satisfy"},
    {"template<class T>concept None=false; int main(){auto f=[]()->None auto{return 3;};return f();}",
     "does not satisfy"},
    {"template<class T>concept None=false; int main(){auto f=[](auto x)->None auto{return x;};return f(2);}",
     "does not satisfy"},
    {"template<class T>concept None=false; None auto f(){}int main(){}", "does not satisfy"},
    {"template<class T>concept Any=true; Any auto f();auto f(){return 1;}int main(){}",
     "conflicting placeholder constraint"},
    {"template<class T>concept Any=true; int main(){int x[]={1};Any auto [a]=x;}",
     "invalid structured binding specifier"},
    {"template<class T>concept None=false; int step(None auto x){return 1;}int main(){return step(1);}",
     "no matching function"},
    {"template<class T>concept None=false; template<None...T>int step(T... v){return 1;}int main(){return "
     "step(2);}",
     "no matching function"},
    {"template<class T>concept None=false; template<None auto N>constexpr int v=1;int main(){return v<1>;}",
     "template constraints not satisfied"},
    {"template<class T>concept None=false; int main(){auto f=[](None auto x){return 2;};return f(2);}",
     "no matching call"},
    {"template<class T>concept None=false; template<None T>struct X{T t;};int main(){auto x=X{1};}",
     "cannot deduce class template"},
    {"template<class T>struct M {int f(){return 1;}int f()requires true{return 2;}};"
     "using A=M<int>;int main(){int(A::*p)()=&A::f;}",
     "ambiguous member function address"},
    {"template<class T>struct M {static int f(){return 1;}static int f()requires true{return 2;}};"
     "using A=M<int>;int main(){int(*p)()=&A::f;}",
     "ambiguous function address"},
    {"template<class T>struct M {int f()requires true{return 1;}int f()requires (sizeof(T)>0){return 2;}};"
     "int main(){return M<int>{}.f();}",
     "ambiguous call"},
    {"template<class T>struct M {M()requires false{}};int main(){M<int> x;}", "no matching constructor"},
    {"template<class T>struct M {virtual int f()requires true{return 0;}};int main(){M<int> x;}",
     "a virtual function cannot have"},
    {"template<class T>struct M {int f()requires true{return 1;}int f()requires true{return 2;}};"
     "int main(){M<int> x;}",
     "duplicate constrained member declaration"},
    {"template<class T> concept C = 1; static_assert(C<int>);int main(){}", "constraint must be a boolean"},
    {"template<class T> concept C = C<T>; static_assert(C<int>);int main(){}",
     "recursive concept definition"},
    {"struct A{template<class T> concept C = true;};int main(){}", "a concept requires namespace scope"},
    {"template<> concept C = true;int main(){}", "a concept cannot be specialized"},
    {"template<class>constexpr bool ok=true;static_assert(requires(int i){{i}->ok;});int main(){}",
     "return-type requirement expects a concept"},
    {"template<class T> concept C= true;static_assert(&C<int>);int main(){}", "address of a temporary"},
    {"template<class>concept C=false;template<class>concept C=true;int main(){}", "template redefinition"},
    {"template<class T>concept C=requires(T v){ {v}->bogus; };static_assert(C<int>);int main(){}",
     "return-type requirement expects a concept"},
    {"template<class T>int f(T){return 1;}template<class T>requires true int f(T&){return 2;}"
     "int main(){int x=1;return f(x);}",
     "ambiguous call"},
    {"template<class T>requires(sizeof(T)>0) int f(T){return 1;}"
     "template<class T>requires(sizeof(T)>0 && true) int f(T){return 2;}int main(){return f(1);}",
     "ambiguous call"},
    {"template<class T>concept A=true; template<class T>concept B=true;"
     "template<class T>requires A<T> int f(T){return 1;}template<class T>requires B<T> int f(T){return 2;}"
     "int main(){return f(1);}",
     "ambiguous call"},
    {"template<class T>requires false int f(T){return 1;}int main(){return f(2);}", "no matching function"},
    {"template<class T>requires true int f(T)=delete;template<class T>int f(T){return 1;}int main(){return "
     "f(2);}",
     "use of deleted function"},
    {"template<class T>requires false struct X {};X<int>* p;int main(){}",
     "class template constraints not satisfied"},
    {"template<class T>requires true struct X; template<class T>struct X{};int main(){}",
     "conflicting class template declaration"},
    {"template<class T>requires false constexpr bool v=true; int main(){return v<int>;}",
     "template constraints not satisfied"},
    {"template<class T>requires false using V = int;int main(){V<int> x;}",
     "template constraints not satisfied"},
    {"int f(int x) requires true {return x;}int main(){}", "requires-clause needs a function template"},
    {"template<class T> requires (T()+1) int f(T){return 1;} int main(){return f(1);}",
     "constraint must be a boolean"},
    {"template<class T>concept A=true||false;template<class T>concept B=A<T>&&A<T>;"
     "template<class T>concept C=B<T>&&B<T>;template<class T>concept D=C<T>&&C<T>;int main(){}",
     "constraint normalization limit exceeded"},
    {"enum Key{A};int main(){Key k=A;k=1;return int(k);}", "cannot convert"},
    {"int f(int,double); int f(double,int); int main(){return f(1,true);}", "ambiguous call"},
    {"int f(int); int f(const int&); int main(){return f(3);}", "ambiguous call"},
    {"int f(int*); int f(void*); int main(){return f(nullptr);}", "ambiguous call"},
    {"int f(int); int f(double); int main(){int (*p)(bool) = f;}", "no matching function address"},
    {"int f(int) = delete; int main(){int (*p)(int) = f;}", "deleted function"},
    {"int main(){const int n=3; new (&n) int(2);}", "writable data pointer"},
    {"struct A{}; int main(){A a; a.~B();}", "invalid explicit destructor"},
    {"constexpr int table[2]={1,2}; static_assert(table[2]==0); int main(){}", "out of bounds"},
    {"int main(){int a[65536][65536];}", "array size"},
    {"int main(){int a[1][]={{1,2}};}", "array size"},
    {"int main(){int a[2]={1,2,3};}", "array initializer"},
    {"int a[1][2]={1,2,3};int main(){}", "array initializer"},
    {"int main(){int a[][2]={1,2,{3,4,5}};}", "array initializer"},
    {"constexpr int a[2][2]={{1,2,3},4};int main(){}", "array initializer"},
    {"constexpr int a[][2]={1,2,3.5};int main(){}", "narrowing conversion"},
    {"constexpr char a[][2]={\"ab\"};int main(){}", "string does not fit"},
    {"using Row=int[2];int main(){auto p=new Row[1]{1,2,3};}", "too many initializers for new array"},
    {"int main(){int b[4];auto p=new (b) int[2][2]{{1,2,3}};}", "array initializer"},
    {"int main(){int a[1/0];}", "undefined arithmetic"},
    {"int main(){switch(1){case 1: int x=1;\ncase 2:return x;}}", "crosses", 2},
    {"int main(){switch(1){case 0: int x=1;\ndefault: break;}}", "crosses", 2},
    {"int main(){switch(1){case 1: break; case 1: break;}}", "duplicate case"},
    // Substitution cannot suppress a syntax error or a diagnostic from an instantiated definition.
    {"template<class T>auto read(T x)->decltype(x.get()){return x.bad();} int read(double){return 1;} struct "
     "S{int get();};int main(){return read(S{});}",
     "no member named 'bad'"},
    {"template<class T>auto read(T x)->decltype(x.get()){return value_error;} int read(double){return 1;} "
     "struct S{int get();};int main(){return read(S{});}",
     "undeclared identifier 'value_error'"},
    {"template<class T>auto read(T x)->decltype(x.get()){return 1+;} int read(double){return 1;} struct "
     "S{int get();};int main(){return read(S{});}",
     "expected an expression"},
    {"template<class T>auto read(T x)->decltype(x.get()){return 1;} int main(){return read(2);}",
     "no matching function for 'read'"},
    {"template<class T>auto read(T x)->decltype(x.get(,)){return 1;} int read(double){return 1;} int "
     "main(){return read(2);}",
     "expected an expression"},
    {"template<class T>auto inner(T x){return x.unknown();} template<class T>auto test(T "
     "x)->decltype(inner(x)){return inner(x);}int test(double){return 7;} int main(){return test(2);}",
     "expected an object for member access"},
    {"template<class T>struct X{using type=typename T::missing;};template<class T>auto hit(T x)->typename "
     "X<T>::type{return x;}int hit(double){return 7;} int main(){return hit(2);}",
     "unknown type 'T::missing'"},
    {"template<class T>struct X{using type=typename T::missing;};template<class T>auto hit(T "
     "x)->decltype(X<T>{}.bad()){return x;}int hit(double){return 7;} int main(){return hit(2);}",
     "unknown type 'T::missing'"},
    {"class P{using data=int;};int main(){P::data a=4;return a;}", "inaccessible member type"},
    {"class P{using type=int;};struct S:P{using typename P::type;};int main(){}",
     "inaccessible type in using-declaration"},
    {"template<class T>auto f(T x) -> decltype(no_such()) {return 1;}int f(double){return 2;}int "
     "main(){return f(3);}",
     "undeclared function 'no_such'"},
    {"template<class T>auto f(T x) -> decltype(no_such) {return 1;}int f(double){return 2;}int main(){return "
     "f(3);}",
     "undeclared identifier 'no_such'"},

    {"struct A; struct B : A {}; int main(){}", "incomplete base"},
    {"template<template<class>class C>struct W{}; W<int> w; int main(){}",
     "incompatible template template argument"},
    {"template<class T,class U>struct P{}; template<template<class>class C>struct W{}; W<P> x; int main(){}",
     "incompatible template template argument"},
    {"template<int>struct Id; template<template<class>class C>struct W{}; W<Id> x; int main(){}",
     "incompatible template template argument"},
    {"template<class>struct Id; template<template<int>class C>struct W{}; W<Id> x; int main(){}",
     "incompatible template template argument"},
    {"template<class>struct Id; template<class T>struct W{}; W<Id> x; int main(){}",
     "wrong template argument kind"},
    {"template<template<>class C>struct W{}; int main(){}", "empty template parameter list"},
    {"template<template<class> C>struct W{}; int main(){}", "expected class or typename"},
    {"template<template<class>class C>struct W; template<class U>struct W{}; int main(){}",
     "conflicting class template declaration"},
    {"template<template<class>class C>struct W; template<template<int>class D>struct W{}; int main(){}",
     "conflicting class template declaration"},
    {"template<class T>struct Id{}; template<template<class>class C>struct W{C<> item;}; W<Id> x; int "
     "main(){}",
     "invalid arguments to template parameter"},
    {"template<class T>struct Id{}; template<template<class>class C>struct W{C<int,int> item;}; W<Id> x; int "
     "main(){}",
     "invalid arguments to template parameter"},
    {"template<class T>struct Id{}; template<template<class>class C>struct W{C<4> item;}; W<Id> x; int "
     "main(){}",
     "invalid arguments to template parameter"},
    {"template<class T>struct A{}; template<class T>struct B{}; template<template<class>class C,class T>int "
     "f(C<T>,C<T>){return 1;} int g(){return f(A<int>{}, B<int>{});} int main(){}",
     "no matching function"},
    {"template<class T>struct A{}; template<int N>struct B{}; template<template<class>class... Cs>struct "
     "W{}; W<A,B> x; int main(){}",
     "incompatible template template argument"},
    {"template<class T>struct A{}; template<template<template<class>class>class C>struct W{}; W<A> x; int "
     "main(){}",
     "incompatible template template argument"},
    {"struct A{private:template<class T>using Slot=T;}; template<template<class>class C>struct W{}; "
     "W<A::Slot> x; int main(){}",
     "inaccessible member type template"},
    {"template<template<class,class...>class... Cs, class T>struct Bad{}; int main(){}",
     "template parameter pack must be last"},
    {"template<template<class=int,class>class C>struct Bad{}; int main(){}",
     "missing template parameter default"},
    {"template<class T> struct S; int read(S<int>* p){return p->n;} "
     "template<class T> struct S{T n;}; int main(){}",
     "incomplete class template"},
    {"template<class T> struct S; S<int>* p; static_assert(sizeof(*p)>0); "
     "template<class T> struct S{T n;}; int main(){}",
     "incomplete class template"},
    {"template<class T> struct S; int main(){auto p=new S<int>[2];delete[] p;} "
     "template<class T> struct S{T n;};",
     "incomplete class template"},
    {"template<class T> struct S; S<int> value; template<class T> struct S{}; int main(){}",
     "incomplete class template"},
    {"template<class T> struct S; using Alias=S<int>; Alias x{}; int main(){}", "incomplete class template"},
    {"template<class T> struct S; int test(S<int> value){return 0;} template<class T> struct S{}; int "
     "main(){}",
     "incomplete class template"},
    {"template<class T> struct S; static_assert(sizeof(S<int>)>0); int main(){}",
     "incomplete class template"},
    {"template<class T> struct S{}; template<> struct S<int>; S<int> obj; int main(){}",
     "incomplete class template"},
    {"template<class T> struct S{}; template<class T> struct S<T*>; S<int*> obj; int main(){}",
     "incomplete class template"},
    {"template<class T> struct S{}; S<int> item; template<> struct S<int>; int main(){}",
     "specialization after instantiation"},
    {"template<class T> struct S{}; static_assert(sizeof(S<int>)>0); template<> struct S<int>{}; int "
     "main(){}",
     "specialization after instantiation"},
    {"template<class T> struct S{}; S<char*> item; template<class T> struct S<T*>{}; int main(){}",
     "specialization after instantiation"},
    {"template<class T> struct S; template<int N> struct S{}; int main(){}",
     "conflicting class template declaration"},
    {"template<class T> struct S; template<class U,class V> struct S{}; int main(){}",
     "conflicting class template declaration"},
    {"template<class... Ts> struct S; template<class T> struct S{}; int main(){}",
     "conflicting class template declaration"},
    {"template<class T> struct S; struct S{}; int main(){}", "conflicting class template declaration"},
    {"template<class T=int> struct S; template<class U=int> struct S{}; int main(){}",
     "duplicate template parameter default"},
    {"template<class T=int,class U> struct S; int main(){}", "missing template parameter default"},
    {"template<class T> struct S; template<class U> struct S{}; template<class V> struct S{}; int main(){}",
     "redefinition of class template"},
    {"struct A{};template<class T>struct A::X{T n;};int main(){}", "missing primary class template"},
    {"struct A{template<class>struct X;};template<class T>struct A::X;int main(){}",
     "qualified class template requires a definition"},
    {"struct A{template<class T>using X=T;};template<class T>struct A::X{};int main(){}",
     "cannot define or specialize an alias template"},
    {"struct A{template<class T>struct X{};};template<class T>struct A::X{};int main(){}",
     "redefinition of class template"},
    {"struct A{template<class T>struct X;};template<>struct A::X<int>{};"
     "template<>struct A::X<int>{};int main(){}",
     "duplicate explicit specialization"},
    {"struct A{template<class T>struct X{T n;};};A::X<int> x;"
     "template<>struct A::X<int>{};int main(){}",
     "specialization after instantiation"},
    {"class A{template<class T>struct X;};template<class T>struct A::X{};A::X<int> x;int main(){}",
     "inaccessible member type template"},
    {"namespace O{struct A{template<class T>struct X;};}namespace R{template<class T>struct O::A::X{};}"
     "int main(){}",
     "definition outside the enclosing namespace"},
    {"struct A{template<class T>struct X;};A::X<int> x;template<class T>struct A::X{};int main(){}",
     "incomplete class template specialization"},
    {"struct A{template<class T>struct X;};template<class T>struct A::X<T*>{};"
     "template<class U>struct A::X<U*>{};int main(){}",
     "duplicate partial specialization"},
    {"struct A{template<class T>struct X;};template<>struct A::X<int>{Bad n;};int main(){}",
     "unknown type 'Bad'"},
    {"template<class T>struct A{};template<class V>template<class W>struct A<V>::X{};int main(){}",
     "missing nested class template"},
    {"template<class T>struct A{template<class>struct X;};"
     "template<int N>template<class U>struct A<N>::X{};int main(){}",
     "conflicting enclosing template parameters"},
    {"template<class T,class U>struct A{template<class>struct X;};"
     "template<class V,class W>template<class Z>struct A<W,V>::X{};int main(){}",
     "expected the enclosing primary template"},
    {"template<class T>struct A{template<class>struct X;};"
     "template<class V>template<class V>struct A<V>::X{};A<int> a;int main(){}",
     "shadows an enclosing parameter"},
    {"template<class T>struct A{template<class>struct X;};"
     "template<class V=int>template<class W>struct A<V>::X{};int main(){}",
     "default argument on enclosing template parameters"},
    {"template<class T>struct A{template<class>struct X;};"
     "template<class V>template<class W=int>struct A<V>::X{};int main(){}",
     "default argument on member template definition"},
    {"template<class T>struct A{template<class>struct X;};"
     "template<class V>template<>struct A<V>::X<int>{};int main(){}",
     "cannot specialize a member in an unspecialized class"},
    {"template<class T>struct A{template<class>struct X;};"
     "template<class V>template<class W>struct A<V>::X{};"
     "template<class P>template<class Q>struct A<P>::X{};int main(){}",
     "redefinition of class template"},
    {"template<class T>struct A{template<class>struct X{};};"
     "template<class V>template<class W>struct A<V>::X{};int main(){}",
     "redefinition of class template"},
    {"template<int N>struct A{template<class>struct X;};"
     "template<int M>template<class W>struct A<M>::X{};int main(){return A<4>::N;}",
     "undeclared identifier"},
    {"template<int N>struct A{template<int>struct X;};"
     "template<int N>template<int K>struct A<N>::X{typename A<N+1>::template X<K> v;};"
     "int main(){A<1>::X<2> a;}",
     "template recursion limit exceeded"},
    {"template<class>struct A{template<class>struct X;};"
     "template<>struct A<int>::X<char>{};int main(){}",
     "requires a separate template head"},
    {"template<class>struct A{template<class>struct X;};using B=A<int>;"
     "template<>struct B::X<char>{};int main(){}",
     "requires a separate template head"},
    {"template<class>struct A{};template<>template<>struct A<int>::X<char>{};int main(){}",
     "missing primary class template"},
    {"template<class>struct A{struct X{};};template<>template<>struct A<int>::X<char>{};int main(){}",
     "missing primary class template"},
    {"template<class>struct A{template<class>struct X{};};A<int>::X<char> x;"
     "template<>template<>struct A<int>::X<char>{};int main(){}",
     "specialization after instantiation"},
    {"template<class>struct A{template<class>struct X;};"
     "template<>template<>struct A<int>::X<char>{};template<>template<>struct A<int>::X<char>{};"
     "int main(){}",
     "duplicate explicit specialization"},
    {"template<>template<>struct Missing<int>::X<char>{};int main(){}", "missing enclosing class template"},
    {"class Team{template<class U>struct Slot{explicit Slot(U){}};};"
     "int main(){Team::Slot x(4);}",
     "inaccessible member type template"},
    {"template<class T>class Team{template<class U>struct Slot{explicit Slot(U){}};};"
     "int main(){Team<int>::Slot x(4);}",
     "inaccessible member type template"},
    {"template<class T>class Team{template<class U>struct Slot{explicit Slot(U){}};};"
     "int main(){Team<int>::Slot(5);}",
     "inaccessible member type template"},
    {"template<class T>struct Entry{int read(){typename T::Missing x;return x.sub;} T live;};"
     "int main(){Entry<int> e{5};return e.read();}",
     "unknown type 'T::Missing'"},
    {"template<class T>struct Entry;template<>struct Entry<int>{int read(){Bad x;return x.sub;}};"
     "int main(){}",
     "expected ';'"},
    {"template<int N>struct R{static constexpr int read(){constexpr int x=R<N+1>::read();return x;}};"
     "static_assert(R<1>::read()==1);int main(){}",
     "template recursion limit exceeded"},
    {"template<class T> struct S; template<> struct S<int>{}; template<> struct S<int>{}; int main(){}",
     "duplicate explicit specialization"},
    {"template<class T> struct S; template<class U> struct S<U*>{}; template<class V> struct S<V*>{}; int "
     "main(){}",
     "duplicate partial specialization"},
    {"template<class T> struct S; template<class U> struct S<U>{}; int main(){}",
     "partial specialization matches the primary"},
    {"template<class T> struct S; template<class U> struct S<int>{}; int main(){}",
     "unused partial specialization parameter"},
    {"template<class T> struct S; template<class U=int> struct S<U*>{}; int main(){}",
     "default argument in partial specialization"},
    {"template<class T> struct S; template<> struct S<int>{S<int> value;}; int main(){}", "incomplete type"},
    {"template<class T> struct S; template<class T> struct R{S<T> s;}; template<class T> struct S{R<T> r;}; "
     "R<char> result; int main(){}",
     "incomplete type"},
    {"template<class T> struct S; S item{4}; int main(){}", "cannot deduce an incomplete class template"},
    {"template<class T> struct Box{};struct D:Box<int>,Box<double>{};"
     "template<class T> int f(Box<T>&){return 1;}int main(){D d;return f(d);}",
     "no matching function"},
    {"template<class T> struct Box{};struct A:Box<int>{};struct B:Box<int>{};struct D:A,B{};"
     "template<class T> int f(Box<T>&){return 1;}int main(){D d;return f(d);}",
     "ambiguous base class"},
    {"template<class T> struct Box{};class D:Box<int>{};"
     "template<class T>int f(Box<T>&){return 1;}int main(){D d;return f(d);}",
     "inaccessible base class"},
    {"template<class T> struct Box{};struct D:Box<int>{};"
     "template<class T>int f(Box<T>&){return 1;}int main(){const D d{};return f(d);}",
     "no matching call"},
    {"template<class T> struct Box{};struct D:Box<int>{};"
     "template<class T>int f(Box<T>**){return 1;}int main(){D*p=nullptr;return f(&p);}",
     "no matching function"},
    {"template<class...Ts>struct Box{};struct D:Box<int>,Box<int,bool>{};"
     "template<class...Ts>int f(Box<Ts...>&){return 1;}int main(){D d;return f(d);}",
     "no matching function"},
    {"template<class T> struct Box{};struct D:Box<int>{};struct E:Box<double>{};"
     "template<class T> int f(Box<T>&,Box<T>&){return 1;}int main(){D d;E e;return f(d,e);}",
     "no matching function"},
    {"template<class T> struct Box{};struct D:Box<int>{};"
     "template<class T>int f(Box<Box<T>>&){return 1;}int main(){Box<D>d;return f(d);}",
     "no matching function"},
    {"struct A{}; struct B : A, A {}; int main(){}", "duplicate direct base"},
    {"struct A{A items[2];}; int main(){}", "incomplete"},
    {"struct A{int x; A():x(0),x(1){}}; int main(){}", "duplicate member initializer"},
    {"struct A{int x; A():y(1){}}; int main(){}", "unknown member initializer"},
    {"struct A{A():A(2){} A(int):A(){}}; int main(){}", "cyclic constructor"},
    {"struct A{int i; A():A(0),i(1){} A(int){}}; int main(){}", "only member initializer"},
    {"struct A{int& x;}; int main(){A a;}", "reference requires"},
    {"struct A{int x[2];}; int main(){A a{{1,2,3}};}", "array initializer"},
    {"struct A{int x,y;}; int main(){A a{.y=1,.x=2};}", "designator"},
    {"struct A{int x,y;}; int main(){A a{.x=1,.x=2};}", "designator"},

    {"struct A{}; int A::f(){return 2;} int main(){}", "no matching member"},
    {"struct A{int f() const;}; int A::f(){return 2;} int main(){}", "no matching member"},
    {"struct A{int f(int);}; int A::f(double){return 2;} int main(){}", "no matching member"},
    {"struct A{int f();}; double A::f(){return 2;} int main(){}", "conflicting function return"},
    {"struct A{void f(){}}; void A::f(){} int main(){}", "member function redefinition"},
    {"struct A{int n;}; int A::n=1; int main(){}", "no matching static member"},
    {"struct A{inline static int n;}; int A::n=1; int main(){}", "static data member redefinition"},
    {"class A{static int n;}; int A::n=1; int main(){return A::n;}", "inaccessible static"},
    {"class A{static int n;}; int A::n=1; int main(){A a; return a.n;}", "inaccessible static"},
    {"class A{static constexpr int n=1;}; static_assert(A::n==1); int main(){}", "inaccessible static"},
    {"class A{static int f();}; int A::f(){return 2;} int main(){return A::f();}", "inaccessible"},
    {"class A{int n; friend int f(A&);}; int f(const A& a){return a.n;} int main(){}", "inaccessible"},
    {"class A{int n; template<class> friend struct F;}; struct B{int f(A& a){return a.n;}}; int main(){}",
     "inaccessible"},
    {"template<class> struct F; class A{template<class, class> friend struct F;}; int main(){}",
     "conflicting class template declaration"},
    {"class A{template<class T = int> friend struct F;}; int main(){}", "cannot declare default arguments"},
    {"template<class T> struct Reader; class A{int n; friend Reader<int>;};"
     "template<class T> struct Reader{int read(A& a){return a.n;}};"
     "int main(){A a;return Reader<bool>{}.read(a);}",
     "inaccessible"},
    {"class A{int n; friend struct F;}; struct B{int f(A& a){return a.n;}}; int main(){}", "inaccessible"},

    {"int main(){auto f=[]<class T>(T a,T b){return a+b;};return f(1,2.5);}", "no matching call"},
    {"int main(){auto f=[]<int N>(){return N;};return f();}", "no matching call"},
    {"int main(){int y=3;auto f=[]<class T>(T a){return a+y;};return f(2);}", "was not captured"},
    {"int main(){int y=3;auto f=[y]<class T>(T y){return y;};return f(2);}", "parameter conflicts"},
    {"int main(){int y=3;auto f=[y...](){return y;};return f();}", "expected a parameter pack"},
    {"int main(){int n;int* p=&n;const int*&& view=p;}", "cannot bind rvalue reference to lvalue"},
    {"int main(){int n;int* p=&n;const int*& view=p;}", "expected modifiable lvalue"},
    {"constexpr int f(){int n=1;int* p=&n;const int*&& q=p;return *q;}static_assert(f()==1);",
     "cannot bind rvalue reference to lvalue"},
    {"struct Key{int n;constexpr explicit Key(int x):n(x){}};template<Key K>struct Pick{};Pick<3> bad;",
     "mismatched structural template argument"},
    {"template<class... A, class U=int> struct Incorrect{};", "template parameter pack must be last"},
    {"template<class... A, A N=0> int f(){return 0;}int main(){return f();}", "unexpanded pack"},
    {"template<class... A, class R> int f(A...){return 1;}int main(){}", "after a pack requires a default"},
    {"template<class... A, class R=int> int f();template<class... A, class R=int> int f(){return 1;}",
     "duplicate template parameter default"},
    {"template<class... A, class U=int> int f(U x, U y, A... a){return 1;}"
     "int main(){return f(1,2.0,3);}",
     "no matching function"},
    {"class X{int value;};template<X P>struct Tag{};int main(){}", "require public non-mutable fields"},
    {"struct X{mutable int value;};template<X P>struct Tag{};int main(){}",
     "require public non-mutable fields"},
    {"struct X{const int* p;};template<X P>struct Tag{};int main(){}", "cannot contain pointers"},
    {"struct X{int x;};struct Y:private X{};template<Y P>struct Tag{};int main(){}", "require public bases"},
    {"union X{int a,b;};template<X P>struct Tag{};int main(){}", "expected a structural literal class"},
    {"struct X{int a;};struct Y{int b;};template<X P>struct Tag{}; Tag<Y{1}> t;int main(){}",
     "mismatched structural template argument"},
    {"template<class... T, class U> struct A {};", "pack must be last"},
    {"template<class T>struct Box{T a,b;};int main(){Box x{1,2.0};}", "cannot deduce class template"},
    {"template<class T>struct Box{T value;};int main(){Box x;}", "cannot deduce class template"},
    {"template<class X,class Y>struct P{P(X,Y){}};template<class T>using Ptr=P<int*,T>;"
     "int main(){Ptr p(4,2);}",
     "no matching call to 'Ptr'"},
    {"template<class T,int N>struct Tagged{template<class U>Tagged(U){}};"
     "template<class T>Tagged(T)->Tagged<T,7>;template<class T>using Nine=Tagged<T,9>;"
     "int main(){Nine tag(4);}",
     "cannot deduce class template 'Nine'"},
    {"template<class T>struct Bucket{T value;};template<class T>requires false using Empty=Bucket<T>;"
     "int main(){Empty bucket{42};}",
     "cannot deduce class template 'Empty'"},
    {"template<class T>struct Box{Box(int){}};Box first{1};Box(int)->Box<int>;",
     "cannot deduce class template 'Box'"},
    {"template<class T>struct Box{T value;};Box(int)->Box<int>{}", "cannot have a body"},
    {"template<class T>struct Box{T value;};static Box(int)->Box<int>;", "invalid specifier"},
    {"namespace a{template<class T>struct Box{T value;};}a::Box(int)->a::Box<int>;",
     "deduction guide must be declared"},
    {"template<class T>struct Box{T value;};Box(int)->int;", "must return its own class template"},
    {"template<class T>struct Box{T value;};int main(){Box* p=nullptr;}",
     "invalid class deduction declarator"},
    {"template<class T, T n> struct A {}; A<double,3> a;",
     "dependent template parameter requires integral type"},
    {"template<int... I=1> struct A {};", "pack cannot have a default"},
    {"int main(){int n=1; return sizeof...(n);}", "expected a parameter pack"},
    {"template<class... T> int sum(T... x){return (x + ...);} int main(){return sum();}",
     "empty unary fold has no identity"},
    {"template<class... T> int sum(T... x){return (x + ... - 0);} int main(){return sum(1);}",
     "mismatched fold operators"},
    {"template<class... T> int sum(T... x){return (x + ... + x);} int main(){return sum(1);}",
     "exactly one pack operand"},
    {"template<class... T> int f(T... x){return f((3)...);} int main(){return f(1);}",
     "expansion contains no parameter pack"},
    {"template<class... T> int f(T... x, int n){return 0;}", "function parameter pack must be last"},
    {"template<class... T> struct K { template<class... U> static int run(U... u){return (0 + ... + "
     "(sizeof(T) + u));} }; int main(){return K<int>::run(1, 2);}",
     "mismatched parameter pack lengths"},
    {"struct A{template<class U>void f(U){}}; int main(){A x;x.f();}", "no matching function"},
    {"struct A{template<class T>A(T x){}};int main(){A a;}", "no matching function"},
    {"class A{template<class T> int f(T x){return x;}};int main(){A a;return a.f(1);}", "inaccessible"},
    {"struct A{template<class T>virtual int f(T){return 1;}};int main(){A a;return a.f(1);}", "virtual"},
    {"struct A{template<class T>explicit A(T){}};int main(){A a=2;}", "explicit constructor"},
    {"struct A{explicit A(int){}};int main(){A a={1};}", "explicit constructor"},

    {"struct A{explicit A(int){}};int f(A){return 1;}int main(){return f(2);}", "explicit constructor"},
    {"struct A{A(int){}};struct B{B(A){}};int f(B){return 1;}int main(){return f(2);}",
     "no converting constructor"},
    {"struct A{A(int){}};int f(A&){return 1;}int main(){return f(2);}", "non-const reference"},

    {"struct D{};struct S{private:operator D()const{return {};}};int main(){S s;D d=s;}",
     "inaccessible function"},
    {"struct D{};struct S{operator D()const=delete;};int main(){S s;D d=s;}", "use of deleted function"},
    {"struct S;struct D{D(const S&);};struct S{operator D()const;};int main(){S s;D d=s;}",
     "ambiguous conversion"},
    {"struct D{};struct S{explicit operator D()const{return {};}};int main(){S s;D d=s;}",
     "no converting constructor"},
    {"struct D{};struct S{operator D()const{return {};}};int main(){S s;D& d=s;}",
     "cannot bind non-const reference"},
    {"struct A;struct B{operator A()const;};struct A{operator B()const;};int main(){A a;B b;return "
     "(true?a:b,0);}",
     "ambiguous conditional conversion"},
    {"struct A{};struct B{operator A()const;};struct C{operator B()const;};int main(){C c;A a=c;}",
     "no converting constructor"},
    {"struct D{D()=default;D(const D&)=delete;};struct S{D d;operator D&(){return d;}};int main(){S s;D "
     "d=s;}",
     "use of deleted function"},
    {"struct D{};struct S{operator D()&&;};int main(){S s;D d=s;}", "no converting constructor"},
    {"struct D{};struct S{operator const D&()const;};int main(){S s;D& d=s;}",
     "cannot bind non-const reference"},
    {"struct A{};struct B:private A{};struct S{operator B()const{return B();}};int main(){S s;A d=s;}",
     "inaccessible base class"},
    {"struct D{};struct S{operator D&()const;};int main(){S s;D&& d=s;}", "no converting constructor"},
    {"struct S;struct D{D(S&)=delete;};struct S{operator D()const;};int main(){S s;D d=s;}",
     "use of deleted function"},
    {"struct S{S(int){}operator int()const{return 3;}};int main(){S s{2};return true?s:3;}",
     "ambiguous conditional conversion"},
    {"struct S{explicit operator int()const;};int main(){S s;return false?3:s;}",
     "incompatible conditional operands"},
    {"struct S{operator double()const{return 1.5;}};int main(){S s;int n;int& x=true?s:n;}",
     "expected modifiable lvalue"},
    {"struct S{operator int*()const;};int main(){S s;auto n=false?3:s;}",
     "incompatible conditional operands"},
    {"struct S{operator int()const;};int main(){S s;return true?s:nullptr;}",
     "incompatible conditional operands"},
    {"struct S{operator int&()const=delete;};int main(){S s;int n;return true?s:n;}",
     "use of deleted function"},
    {"struct A{explicit operator bool()const{return true;}};int main(){bool b=A{};return b;}",
     "no matching conversion"},
    {"struct A{explicit operator int()const{return 3;}};int main(){return A{}+2;}", "no matching conversion"},
    {"struct A{operator int(){return 3;}};int main(){const A a{};return a;}", "no matching conversion"},
    {"struct A{operator int()=delete;};int main(){return A{};}", "deleted function"},
    {"class A{operator int()const{return 3;}};int main(){return A{};}", "inaccessible function"},
    {"struct A{operator int()const{return 1;}operator double()const{return 2;}};"
     "int main(){bool b=A{};return b;}",
     "ambiguous conversion"},
    {"struct A{operator int()const{return 1;}};int main(){A a;int& b=a;return b;}", "no matching conversion"},
    {"struct A{static operator int(){return 1;}};int main(){}", "static special member"},

    {"struct A{A& operator->(){return *this;} int n;};int main(){A a;return a->n;}", "recursive operator"},
    {"using T=double;int main(){int n=1;n.~T();}", "invalid explicit destructor"},
    {"int main(){__adv_bit_cast(int{}, nullptr);}", "bit_cast requires"},
    {"int main(){int x; __adv_bit_cast(int{}, &x);}", "bit_cast requires"},
    {"int main(){__adv_bit_cast(bool{}, 1);}", "bit_cast requires"},
    {"int main(){__adv_bit_cast(int{}, 'x');}", "bit_cast requires"},
    {"enum class E {x}; int main(){__adv_bit_cast(int{}, E::x);}", "bit_cast requires"},
    {"int main(){__adv_bit_cast(1, 2);}", "expected __adv_bit_cast"},
    {"int main(){__adv_bit_cast(int{1}, 2);}", "expected __adv_bit_cast"},
    {"constexpr int n=__adv_bit_cast(int{}, false);int main(){}", "bit_cast requires"},
    {"int main(){__adv_addressof(4);}", "address of a temporary"},
    {"int main(){__adv_addressof();}", "address operand"},
    {"static_assert(__adv_addressof(3)); int main(){}", "address of a temporary"},
    {"int main(){__adv_trap(1.5);}", "trap code"},
    {"constexpr int f(int n){n?static_cast<void>(0):__adv_trap(41);return 1;}static_assert(f(0)==1);",
     "trap invoked in a constant expression"},
    {"int main(){__adv_trap();}", "trap code"},

    // Unresolved placeholders and non-object construction used to reach wordType or the VM.
    {"int f(auto x){return 1;} int main(){return f();}", "no matching function"},
    {"int f(auto& x){return x;} int main(){return f(1);}", "no matching call"},
    {"using T=auto; int f(T x){return 1;} int main(){}", "auto"},
    {"int main(){const auto *p=nullptr; return *p;}", "auto"},
    {"int main(){return auto{};}", "construction"},
    {"using Fn=int(int); int main(){return Fn{}(2);}", "construction"},

    {"struct C{constexpr explicit C(int){}};constexpr C c=1;int main(){}",
     "explicit constructor in copy initialization"},
    {"struct C{C(int){}};constexpr C c=1;int main(){}", "requires a constexpr definition"},
    {"class C{constexpr C(int){}};constexpr C c=1;int main(){}", "inaccessible member function"},
    {"struct C{constexpr C(int)=delete;};constexpr C c=1;int main(){}", "requires a constexpr definition"},
    {"struct A{constexpr A(int){}};struct B{constexpr B(A){}};constexpr B b=1;int main(){}",
     "no converting constructor"},
    // A required constant expression must diagnose invalid operations on evaluated paths.
    {"int g; constexpr int f(){return ++g;} constexpr int n=f(); int main(){}", "modify"},
    {"constexpr int f(){int n;return n;} constexpr int x=f(); int main(){}", "uninitialized"},
    {"constexpr int f(){return f();} constexpr int n=f(); int main(){}", "too deep"},
    {"constexpr int f(int x){int (*cb)(int)=f;return cb(x);}constexpr int n=f(0);int main(){}", "too deep"},
    {"constexpr int f(){int a[2]={1,2};for(int x:a)return f();return 0;}constexpr int n=f();int main(){}",
     "too deep"},
    {"constexpr int f(){int a[]={1};for(int x:a)for(int y:a)for(int z:a)return f();return 0;}"
     "constexpr int n=f();int main(){}",
     "too deep"},
    {"struct S{constexpr int operator+(int n)const{return *this+n;}};constexpr int n=S{}+1;int main(){}",
     "too deep"},
    {"struct R{int n;constexpr R(int x):n(R{x}.n){}};constexpr R r{0}; int main(){}", "too deep"},
    {"constexpr int f(){for(;;)continue;return 1;} constexpr int n=f(); int main(){}", "step limit"},
    {"int f(){return 1;} constexpr int x=f(); int main(){}", "constexpr"},
    {"constexpr int n=static_cast<int>(1.0/0.0); int main(){}", "undefined arithmetic"},
};

constexpr Invalid badJumps[] = {
    {"int main(){ goto absent; return 1; }", "undefined label"},
    {"int main(){start: ; {start:return 2;}}", "duplicate label"},
    {"int main(){goto L;int x=3;L:return x;}", "crosses an initialization"},
    {"struct T{T(){}}; int main(){goto L;T x;L:return 1;}", "crosses an initialization"},
    {"int main(){int a=3;goto L;int& x=a;L:return x;}", "crosses an initialization"},
    {"int main(){goto L;int a[2]{};L:return 1;}", "crosses an initialization"},
    {"struct T{int n;};int main(){goto L;auto [x]=T{3};L:return x;}", "crosses an initialization"},
    {"int main(){goto L;while(int x=2){L:return x;}}", "crosses an initialization"},
    {"int main(){goto L;for(int i=0;i<3;++i){L:return i;}}", "crosses an initialization"},
    {"int main(){int a[]{1,2};goto L;for(auto x:a){L:return x;}}", "crosses an initialization"},
    {"int main(){goto L;switch(int x=3;x){L:case 3:return x;}}", "crosses an initialization"},
    {"int main(){goto L;if(int x=3){L:return x;}}", "crosses an initialization"},
    {"int main(){if(true){int x=2;goto L;}else{int y=3;L:return y;}}", "crosses an initialization"},
    {"int main(){goto L;if constexpr(true){L:return 2;}}", "crosses an initialization"},
    {"int main(){if constexpr(true){goto L;}else{L:return 2;}}", "crosses an initialization"},
    {"int main(){switch(0){if constexpr(true){case 0:return 2;}}}", "case label cannot enter"},
    {"int main(){auto next=[] {goto L;return 2;}; L:return next();}", "undefined label"},
    {"int a(){L:return 3;}int main(){goto L;}", "undefined label"},
    {"int main(){goto second; first:int n=0; second:return n;}", "crosses an initialization"},
    {"int main(){goto ;return 3;}", "expected an identifier"},
    {"int main(){if(int x=3){L:int x=2;return x;}}", "redeclaration"},
    {"constexpr int f(int n){if(!n)return 0;goto L;L:return n;}constexpr int x=f(3);int main(){return x;}",
     "goto is not allowed"},
    {"int main(){goto L;if consteval {L:return 1;}else{return 0;}}", "crosses an initialization"},
    {"int main(){if(false){goto L;}else{if constexpr(true){L:return 2;}}}", "crosses an initialization"},
    // Nontriviality and static reference binding are conservatively checked.
    {"struct T{int n;}; int main(){goto L;T x;L:x.n=2;return x.n;}", "crosses an initialization"},
    {"int n=1;int main(){goto L;static int& alias=n;L:return alias;}", "crosses an initialization"},
    {"int main(){\n goto nowhere;\n}", "undefined label", 2},
};
} // namespace

void checkWarnings(CompileOptions options) {
    std::vector<Warning> warnings;
    options.onWarning = [&](const Warning& w) { warnings.push_back(w); };
    const Source sample{"uses.cpp", R"cpp(
        [[nodiscard("check cost")]] int cost();
        int cost(){return 2;}
        [[deprecated("use cost")]] int legacy(){return 1;}
        struct [[nodiscard]] Result { int v; };
        enum class [[nodiscard]] Flag { yes };
        Result make(){return {3};}
        Flag flag(){return Flag::yes;}
        int sample([[maybe_unused]] int hidden, int unused){
            [[maybe_unused]] int skip;
            int unreferenced = 1;
            (void)cost();
            auto copied = cost();
            switch (copied) {
            case 0: case 1: ++copied; [[fallthrough]];
            case 2: ++copied;
            default: break;
            }
            return copied;
        }
        int main(){
            make();
            flag();
            (cost(), sample(1, 2));
            #line 500 "policy.cpp"
            return legacy();
        }
    )cpp"};
    (void)compile(sample, options);
    if (warnings.size() != 4 || warnings[0].category != "unused-result" ||
        warnings[1].category != "unused-result" || !warnings[2].message.contains("check cost") ||
        warnings[3].category != "deprecated-declarations" || !warnings[3].message.contains("use cost") ||
        warnings[3].location.file != "policy.cpp" || warnings[3].location.line != 500)
        throw std::runtime_error("incorrect warning category, message or source location");
    warnings.clear();
    options.extraWarnings = true;
    (void)compile(sample, options);
    if (warnings.size() != 7 || warnings[0].category != "implicit-fallthrough" ||
        warnings[1].category != "unused-parameter" || warnings[2].category != "unused-variable")
        throw std::runtime_error("incorrect expanded warning set");
    warnings.clear();
    (void)compile({"silent.cpp", R"cpp(
        struct Result{int v;};
        Result copy(Result x){return x;}
        int helper(int x){
            decltype(x) result = 3;
            static int n = 2;
            auto read = [] {return n;};
            switch(result){
                case 2: if(result)return -1;else return -2;
                case 3: case 4: return read();
                default: return 3;
            }
        }
        int main(){return copy(Result{helper(1)}).v;}
    )cpp"},
                  options);
    if (!warnings.empty()) throw std::runtime_error("false positive in lexical or control-flow analysis");
    (void)compile({"extension.cpp", "[[vendor::hint((1),2)]] int main(){return 0;}"}, options);
    if (warnings.size() != 1 || warnings[0].category != "attributes")
        throw std::runtime_error("unknown attribute not reported");
}

void checkSourceNames(CompileOptions options) {
    // An include resolver can return a temporary. The deferred template
    // body must keep both that file name and the subsequent #line mapping.
    constexpr auto header = "temporary/headers/target-selection-helpers.hpp";
    constexpr auto mapped = "generated/strategy/selection-expression.cpp";
    options.include = [=](auto, auto, bool) -> std::optional<Source> {
        return Source{header, R"cpp([[nodiscard]] int lookup(){return 1;}
template<class T> T select(T item){
    lookup();
#line 65 "generated/strategy/selection-expression.cpp"
    lookup();
    return item;
})cpp"};
    };
    std::vector<Warning> warnings;
    options.onWarning = [&](const Warning& w) { warnings.push_back(w); };
    (void)compile({"main.cpp", "#include <helpers>\nint main(){return select(42);}"}, options);
    if (warnings.size() != 2 || warnings[0].location.file != header || warnings[0].location.line != 3 ||
        warnings[1].location.file != mapped || warnings[1].location.line != 65)
        throw std::runtime_error("deferred warning lost its file name");
    reject(options, {"#line 92 \"generated/strategy/selection-expression.cpp\"\n"
                     "int main(){return 5_invalid.suffix;}",
                     "invalid user-defined literal suffix", 92, mapped});
}

int main() {
    for (auto level : {0u, 1u, 2u}) {
        CompileOptions options;
        options.optimization = level;
        options.limits.maxIncludeDepth = 4;
        options.include = [](auto name, auto, bool) -> std::optional<Source> {
            if (name == "cycle") return Source{"cycle", "#include <cycle>\n"};
            if (name == "broken") return Source{"broken", "#pragma once\nstruct Broken {\n"};
            return std::nullopt;
        };
        checkWarnings(options);
        checkSourceNames(options);
        for (const auto& test : badJumps)
            reject(options, test);
        for (const auto& test : cases)
            reject(options, test);

        // Nearby valid cases must still lower, including a void expression with no IR value.
        auto program = compile({"ok.cpp", R"cpp(
            constexpr int depth(int n){return n ? 1+depth(n-1) : 0;}
            static_assert(depth(45)==45);
            void idle(){return void();}
            int main(){
                int value=3;
                auto& ref=value;
                switch(ref){
                case 0: { int x=1; return x; }
                default: ref ? idle() : void();
                }
                return value;
            }
        )cpp"},
                               options);
        (void)buildImage(program, level != 0);
    }
    std::cout << "advcc diagnostic checks passed\n";
}
