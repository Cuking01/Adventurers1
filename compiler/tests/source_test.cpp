#include "advcc/source.hpp"

#include <iostream>
#include <map>

namespace {
using namespace advcc;

void check(bool pass, int line) {
    if (!pass) throw std::runtime_error("source test failed at line " + std::to_string(line));
}
#define CHECK(expr) check((expr), __LINE__)

std::string spells(const std::vector<Token>& tokens) {
    CHECK(!tokens.empty() && tokens.back().kind == TokenKind::end);
    std::string out;
    for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
        CHECK(tokens[i].kind != TokenKind::end);
        if (i) out += " ";
        out += tokens[i].text;
    }
    return out;
}

std::string run(std::string text, Include resolve = {}) {
    return spells(preprocess({"root", std::move(text)}, std::move(resolve)));
}

void fails(std::string text, std::string_view reason, unsigned line = 1, SourceLimits limits = {}, Include resolve = {}) {
    try {
        (void)preprocess({"root", std::move(text)}, std::move(resolve), limits);
    } catch (const Error& e) {
        if (std::string_view(e.what()).contains(reason) && e.location.line == line) return;
        std::cerr << "unexpected diagnostic at " << e.location.file << ":" << e.location.line << ": " << e.what() << '\n';
    }
    throw std::runtime_error("expected diagnostic containing '" + std::string(reason) + "'");
}

void lex() {
    auto tokens = preprocess({"a", "\xef\xbb\xbfint a\\\r\nbc;\r\n  策略 /* x\n  */ = 0b1'000;//x\\\n y\n"});
    CHECK(spells(tokens) == "int abc ; 策略 = 0b1'000 ;");
    CHECK(tokens[0].kind == TokenKind::identifier && tokens[0].location.column == 1);
    CHECK(tokens[1].location.line == 1 && tokens[1].location.column == 5);
    CHECK(tokens[2].location.line == 2 && tokens[2].location.column == 3);
    CHECK(tokens[3].location.line == 3 && tokens[3].location.column == 3);
    CHECK(tokens[4].kind == TokenKind::symbol && tokens[4].location.line == 4);
    CHECK(tokens[5].kind == TokenKind::number && tokens.back().location.line == 6);
    CHECK(run("a+++b->*c.*d:::e>>=f<<g>=h<=>i...") == "a ++ + b ->* c .* d :: : e >>= f << g >= h <=> i ...");
    CHECK(run(".5 . 2. 2e+9 1'2.e-5 0x1.fp-2 0xDEAD'BEEFULL") == ".5 . 2. 2e+9 1'2.e-5 0x1.fp-2 0xDEAD'BEEFULL");
    CHECK(run("x/\\\n*ignored*/+\\\n+y") == "x ++ y");
    auto literals = preprocess({"a", R"cpp("x\"z" '!' u8"x" R"xx(a\
"/*y*/)xx" L'\n')cpp"});
    CHECK(literals.size() == 6 && literals[0].kind == TokenKind::string);
    CHECK(literals[1].kind == TokenKind::character && literals[1].text == "'!'");
    CHECK(literals[2].kind == TokenKind::string && literals[2].text == "u8\"x\"");
    CHECK(literals[3].text == "R\"xx(a\\\n\"/*y*/)xx\"");
    CHECK(literals[4].kind == TokenKind::character && literals[4].location.line == 2);
    CHECK(run("").empty());
    fails("/*", "unterminated");
    fails("\n\"x\\", "unterminated", 2);
    fails("R\"bad delim(x)bad delim\"", "delimiter");
    fails("R\"(a)", "unterminated");
}

using Cells = std::vector<std::uint64_t>;

Cells literal(std::string text) {
    auto tokens = preprocess({"literal", std::move(text)});
    CHECK(tokens.size() == 2);
    return decodeLiteral(tokens[0]);
}

void rejectLiteral(std::string text, std::string_view reason) {
    try {
        (void)literal(std::move(text));
    } catch (const Error& e) {
        CHECK(e.location.file == "literal" && e.location.line == 1 && e.location.column == 1);
        CHECK(std::string_view(e.what()).contains(reason));
        return;
    }
    throw std::runtime_error("expected a literal diagnostic");
}

void literals() {
    CHECK(literal("\"\"").empty());
    CHECK(literal("\"Aé冰😀\"") == Cells({65, 0xe9, 0x51b0, 0x1f600}));
    CHECK(literal("u8'冰'") == Cells({0x51b0}));
    CHECK(literal(R"cpp(u8"\u51B0\U0001F600")cpp") == Cells({0x51b0, 0x1f600}));
    CHECK(literal(R"cpp("\'\"\\\?\a\b\f\n\r\t\v")cpp") == Cells({39, 34, 92, 63, 7, 8, 12, 10, 13, 9, 11}));
    CHECK(literal(R"cpp("\0007\101\777\x10ffff")cpp") == Cells({0, '7', 'A', 511, 0x10ffff}));
    CHECK(literal(R"cpp(u8R"tag(冰\n"\\)tag")cpp") == Cells({0x51b0, '\\', 'n', '"', '\\', '\\'}));
    CHECK(literal("\"a\\\r\nb\"") == Cells({'a', 'b'}));
    CHECK(literal("R\"(a\\\r\nb)\"") == Cells({'a', '\\', '\n', 'b'}));
    CHECK(run("#if '冰' == 0x51b0 && '\\U0001F600' == u8'😀'\nok\n#endif") == "ok");
    fails("#if 'ab'\n#endif", "exactly one");
    rejectLiteral("''", "exactly one");
    rejectLiteral("'ab'", "exactly one");
    rejectLiteral("'e\xcc\x81'", "exactly one"); // base letter and combining mark
    rejectLiteral("U'x'", "wide");
    rejectLiteral("u\"x\"", "wide");
    rejectLiteral("LR\"(x)\"", "wide");
    rejectLiteral("\"\\q\"", "unsupported");
    rejectLiteral("\"\\x\"", "digit count");
    rejectLiteral("\"\\u123\"", "digit count");
    rejectLiteral("'\\uD800'", "scalar");
    rejectLiteral("\"\\U00110000\"", "range");
    rejectLiteral("\"\\xFFFFFFFFFFFFFFFFFFFFFFFF\"", "range");
    rejectLiteral("\"\x80\"", "leading");
    rejectLiteral("\"\xe0\x80\x80\"", "overlong");
    rejectLiteral("\"\xed\xa0\x80\"", "scalar");
    rejectLiteral("\"\xf4\x90\x80\x80\"", "scalar");
    rejectLiteral("\"\xf0\x9f\"", "truncated");
    rejectLiteral("\"\xc2!\"", "continuation");
}

void adjacentStrings() {
    Include resolve = [](auto name, auto from, bool angled) -> std::optional<Source> {
        CHECK(name == "dir\\part" && from == "root" && !angled);
        return Source{"part", R"cpp("f" u8"冰" R"(\n)")cpp"};
    };
    auto tokens = preprocess({"root", R"cpp(#define HEAD "\x41"
#define U8(s) u8 ## s
#define SPELL(s) #s
HEAD
#include "dir\part"
"\0" /* split escape */ "7";
U8("😀") SPELL("中") "";
'x' "y" 'z'
)cpp"}, resolve);
    CHECK(tokens.front().text == "\"\\x41\"" && tokens[1].location.file == "part");
    concatenateStrings(tokens);
    CHECK(tokens.size() == 8);
    CHECK(tokens[0].location.file == "root" && tokens[0].location.line == 4);
    CHECK(decodeLiteral(tokens[0]) == Cells({'A', 'f', 0x51b0, '\\', 'n', 0, '7'}));
    CHECK(decodeLiteral(tokens[2]) == Cells({0x1f600, '"', 0x4e2d, '"'}));
    CHECK(tokens[4].text == "'x'" && tokens[5].text == "\"y\"" && tokens[6].text == "'z'");
    CHECK(tokens.back().kind == TokenKind::end);
    concatenateStrings(tokens);
    CHECK(tokens.size() == 8 && literal(tokens[0].text) == decodeLiteral(tokens[0]));
    for (const auto& code : {"\"ok\"\n#line 80 \"generated\"\n\"\\uD800\"",
                             "#line 80 \"generated\"\nstatic_assert(true, U\"wide\");",
                             "#line 80 \"generated\"\n'\\q'"}) {
        auto bad = preprocess({"root", code});
        try {
            concatenateStrings(bad);
        } catch (const Error& e) {
            CHECK(e.location.file == "generated" && e.location.line == 80);
            continue;
        }
        throw std::runtime_error("expected a literal error after preprocessing");
    }
}

void literalSuffixes() {
    auto words = preprocess({"units", R"cpp(#define _tag unused
#define JOIN(a, b) a ## b
#define SPELL(a) #a
#define TEXT "ab"
operator""_tag 0x1.fp-2_tag 'x'_tag u8"😀"_tag JOIN(R"(\n)", _tag)
SPELL("ab"_tag) TEXT _tag "a"/**/_tag "b"\
_tag
)cpp"});
    CHECK(
        spells(words) ==
        R"cpp(operator ""_tag 0x1.fp-2_tag 'x'_tag u8"😀"_tag R"(\n)"_tag "\"ab\"_tag" "ab" unused "a" unused "b"_tag)cpp");
    for (auto i : {1, 2, 3, 4, 5, 11})
        CHECK(literalSuffix(words[i]) == "_tag");
    CHECK(literalSuffix(words[6]).empty() && literalSuffix(words[8]).empty());
    CHECK(decodeLiteral(words[3]) == Cells({'x'}));
    CHECK(decodeLiteral(words[4]) == Cells({0x1f600}));
    CHECK(decodeLiteral(words[5]) == Cells({'\\', 'n'}));

    auto joined = preprocess({"units", R"cpp("a"_tag "b" R"(\n)"_tag; "c" "d"_tag)cpp"});
    concatenateStrings(joined);
    CHECK(spells(joined) == R"cpp("ab\\n"_tag ; "cd"_tag)cpp");
    CHECK(literalSuffix(joined[0]) == "_tag" && joined[0].location.column == 1);
    CHECK(decodeLiteral(joined[0]) == Cells({'a', 'b', '\\', 'n'}));
    auto conflict = preprocess({"units", "\"a\"_one\n#line 7 \"other\"\n  \"b\"_two"});
    try {
        concatenateStrings(conflict);
        throw std::runtime_error("accepted conflicting string literal suffixes");
    } catch (const Error& e) {
        CHECK(std::string_view(e.what()).contains("conflicting string literal suffixes"));
        CHECK(e.location.file == "other" && e.location.line == 7 && e.location.column == 3);
    }
    fails("#if 'x'_flag\n#endif", "user-defined literal");
    fails("#if 1_flag\n#endif", "user-defined literal");
    fails("#line 2 \"file\"_tag", "ordinary string literal");
    fails("#include \"file\"_tag", "header name");
    fails("#if __has_include(\"file\"_tag)\n#endif", "header name");
}

void preprocessingTokens() {
    CHECK(run(R"cpp(
#define TEXT(x) #x
#define UNUSED(x) 7
#define ADDRESS user@host.com
#define SHOW(x) TEXT(x)
#if 0
    hidden @ignored $other
#endif
TEXT(name@example.org) SHOW(ADDRESS) TEXT(\t) UNUSED(@action)
)cpp") == R"out("name@example.org" "user@host.com" "\t" 7)out");
    CHECK(run("#define DISCARD(x)\nDISCARD(@unused)\n") == "");
    fails("#define BAD @\nBAD", "invalid source character", 2);
    fails("#define PASS(x) x\nPASS(\n  @)", "invalid source character", 3);
    fails("x $ y", "invalid source character");
    fails("x \\ y", "invalid source character");
    fails("#error signal@slot.hpp: failed", "signal@slot.hpp: failed");
    fails("#define CAT(x,y) x##y\nCAT(@,name)", "invalid token paste", 2);

    // Non-newline whitespace can occur between a continuation and its
    // newline. Token positions still count physical source lines.
    auto tokens = preprocess({"src", "#define V(x) x + \\ \t\r\n1\nV(ta\\  \nrget) __LINE__\n"});
    CHECK(spells(tokens) == "target + 1 4");
    CHECK(tokens[0].location.line == 3 && tokens[0].location.column == 3);
    CHECK(tokens[3].location.line == 4 && tokens[3].location.column == 7);
    CHECK(run("#line 40\n\\ \n__LINE__ // trailing \\ \t\nhidden\n__LINE__") == "41 43");
    CHECK(run("a /\\ \n* x *\\ \r/ +\\\t\n+ b") == "a ++ b");
    CHECK(run("\"a\\  \nb\" R\"(a\\  \nb)\"") == "\"ab\" R\"(a\\  \nb)\"");
    CHECK(run("#define H <unit@slot.hpp>\n#include H", [](auto name, auto from, bool angle) {
        CHECK(name == "unit@slot.hpp" && from == "root" && angle);
        return Source{"unit", "included"};
    }) == "included");
}

void alternativeTokens() {
    CHECK(run("int a<:1:> = <%2%>;") == "int a [ 1 ] = { 2 } ;");
    CHECK(run("Cell<::Slot> a<::> b<:::n:> c<::") == "Cell < :: Slot > a [ ] b [ :: n ] c < ::");
    CHECK(run("Cell<:\\\n:Slot> a<:\\\n:>") == "Cell < :: Slot > a [ ]");
    CHECK(run(R"cpp(
%:define STR(x) %:x
#define SHOW(x) STR(x)
#define JOIN(a,b) a %:%: b
%:define DECL(name, ...) int name %:%: __VA_OPT__(__VA_ARGS__)<:2:>
%:if defined(JOIN) and not false
STR(<: :> <% %> %: %:%:) SHOW(JOIN(<,:)) SHOW(JOIN(%:,%:))
JOIN(<,%) JOIN(%,>) JOIN(%,:) DECL(team) DECL(team,Id)
%:endif
)cpp") == R"out("<: :> <% %> %: %:%:" "<:" "%:%:" { } # int team [ 2 ] int teamId [ 2 ])out");
    CHECK(run("%:define KEY expanded\n%:include <KEY>", [](auto name, auto, bool angle) {
        CHECK(name == "KEY" && angle);
        return Source{"KEY", "literal"};
    }) == "literal");

    fails("%:define BAD(x) x %:%:", "missing token");
    fails("%:define BAD(x) %: bad", "expected macro parameter");
    fails("#define and 1", "macro name");
    fails("#define F(or_eq) 5", "macro parameter");
    fails("#if defined(bitand)\n#endif", "macro name after defined");
    fails("#ifdef not_eq\n#endif", "single macro name");
    fails("#undef xor", "single macro name");
}

void macros() {
    CHECK(run(R"cpp(
#define M 3
#define N M
#define X (M + \
   N)
X
#undef M
X
#define M 4
X
)cpp") == "( 3 + 3 ) ( M + M ) ( 4 + 4 )");
    CHECK(run("#define A B\n#define B A\nA B\n") == "A B");
    CHECK(run("#define N N + 1\nN\n") == "N + 1");
    CHECK(run("#define F/**/(x) 7\nF(1)\n") == "( x ) 7 ( 1 )");
    CHECK(run("#define F(x) x + x\nF(F(1))") == "1 + 1 + 1 + 1");
    CHECK(run("#define ADD(a,b) a + b\n#define CALL ADD\nCALL\n((1,2), 3)") == "( 1 , 2 ) + 3");
    CHECK(run("#define V(x,...) x __VA_ARGS__\nV(1,2,3) V(4)") == "1 2 , 3 4");
    CHECK(run("#define P(a,b) a ## b\nP(,x) P(y,) P(,) P(12,3) P(>>,=)") == "x y 123 >>=");
    CHECK(run("#define C(a,b,c) a##b##c\n#define abc 7\nC(a,b,c)") == "7");
    CHECK(run(R"(#define S(a) #a
S(   a  b/**/ c "d" )
)") == "\"a b c \\\"d\\\"\"");
    CHECK(run("#define CONCAT(a,b) a##b\n#define N 7\nCONCAT(x,N)") == "xN");
    CHECK(run("#define F(x) x\n#define F(x) x\nF(1)") == "1");
    CHECK(run("#ifdef __cpp_range_based_for\n__cpp_range_based_for\n#endif") == "202211L");
    CHECK(run("#if defined(__cpp_fold_expressions) && __cpp_fold_expressions == 201603L\n"
              "__cpp_fold_expressions\n#endif") == "201603L");
    CHECK(run("#define L __LINE__\nL __FILE__ __ADVCC__") == "2 \"root\" 1");
    fails("#define X 1\n#define X 2", "redefinition", 2);
    fails("#define F(a,a) a", "duplicate");
    fails("#define F(x) #bad", "parameter");
    fails("#define F(x) x##", "missing");
    fails("#define F(x) x##+\nF(a)", "paste", 2);
    fails("#define X() 1\nX(", "unterminated", 2);
    fails("#define X(a,b) a\nX(1)", "wrong number", 2);
    fails("#define F(x) x\nF(1,2)", "too many", 2);
}

void rescanning() {
    CHECK(run(R"cpp(
#define RAW(...) #__VA_ARGS__
#define SPELL(...) RAW(__VA_ARGS__)
#define X 42
#define ID(x) x
#define NIL
#define NOTHING()
#define EXPR(x) a x+b
#define TAIL(x) a x
#define CAT(x,y) a+x ## y+b
SPELL((X+X)*ID( X ))
SPELL(left NIL+right) SPELL(left NOTHING()+right)
SPELL(EXPR()) SPELL(EXPR(NIL)) SPELL(1+TAIL()+2)
SPELL(CAT(,X)) SPELL(CAT(X,)) SPELL(CAT(,))
)cpp") == R"out("(42+42)*42" "left +right" "left +right" "a +b" "a +b" "1+a +2" "a+42+b" "a+42+b" "a++b")out");

    CHECK(run(R"cpp(
#define M(x) x
#define PATH M
#define ID(x) x
#define A(x) B(x)
#define B(x) A(x)
M(M)(4) M(M(4)) ID(PATH)(14) A(B(8))
)cpp") == "M ( 4 ) 4 14 A ( B ( 8 ) )");

    // An invocation can start in a nested replacement, take its second
    // argument from a later input line and end just before a directive.
    CHECK(run(R"cpp(
#define PAIR(a,b) a + b
#define OPEN(x) PAIR(x,
#define BEGIN OPEN
#define PREFIX BEGIN(7)
left PREFIX
    5)
#if 0
    PREFIX discarded
#endif
BEGIN(2) 6) right
)cpp") == "left 7 + 5 2 + 6 right");

    // Recognition of a literal header starts at the current line even
    // when there are ordinary tokens waiting to be rescanned.
    CHECK(run("before\n#include <x(y>\nafter", [](auto name, auto, bool angled) -> std::optional<Source> {
        if (angled && name == "x(y") return Source{"included", "middle"};
        return std::nullopt;
    }) == "before middle after");

    CHECK(run("#define F(x) x + x\n#define F(x)x/**/+   x\nF(7)") == "7 + 7");
    fails("#define F(x) x+x\n#define F(x) x +x", "redefinition", 2);
    // Even empty parameters consume work while creating placemarkers.
    fails("#define DROP(x) x x x x x x x x x\nDROP() DROP() DROP() DROP() DROP()",
          "macro expansion token", 2, {.maxTokens = 30});
}

void conditionalBranches() {
    CHECK(run(R"cpp(
#define SET 0
#if 0
#error skipped
#elifdef UNKNOWN
#error skipped
#elifdef SET
one
#elif 1/0
#error skipped
#endif
#ifndef SET
#error skipped
#elifndef SET
#error skipped
#elifndef UNKNOWN
two
#else
#error skipped
#endif
#if 0
#if 0
#elifdef SET
#error parent is inactive
#endif
#endif
#if 0xF'Fu == 255 && 1'234 == 1234 && 0b1'01 == 5
three
#endif
)cpp") == "one two three");
    fails("#elifdef X", "unmatched #elifdef");
    fails("#if 0\n#elifndef A B\n#endif", "single macro name", 2);
    fails("#if 0\n#else\n#elifdef SET\n#endif", "after #else", 3);
    fails("#if 0x'FF\n#endif", "digit separator");
    fails("#if 0b'11\n#endif", "digit separator");
    fails("#if 12'ULL\n#endif", "digit separator");
    fails("#if 12u'LL\n#endif", "digit separator");
}

void literalHeaders() {
    std::vector<std::string> names;
    Include lookup = [&](auto name, auto from, bool angle) -> std::optional<Source> {
        CHECK(angle && from == "root");
        names.emplace_back(name);
        return Source{std::string(name), "hit"};
    };
    CHECK(run(R"cpp(
#define folder hidden
#if __has_include(<folder/a)@1.hpp>)
#include <folder/a)@1.hpp>
#endif
#include <folder/spell  key.hpp>
#include <folder/pre\
fix.hpp>
#define COMPUTE(a) <folder/a.hpp>
#include COMPUTE(item)
)cpp", lookup) == "hit hit hit hit");
    CHECK(names == (std::vector<std::string>{"folder/a)@1.hpp", "folder/a)@1.hpp", "folder/spell  key.hpp",
                                              "folder/prefix.hpp", "hidden/item.hpp"}));
    fails("#include <>", "header name");
    fails("#include <\\\n>", "header name");
    fails("#include <a> extra", "unexpected token after header");
    fails("#include <incomplete", "header name");
    fails("#if __has_include(<>)\n#endif", "header name");
}

void conditions() {
    CHECK(run(R"cpp(
#define M 2
#if defined M && !defined(NO) && M * 4 + 1 == 9
#if 0
  #include "missing"
  #define BAD
  #if 1 / 0
  #endif
#elif (0x10 >> 1) == 010 && ~0 + 1 == 0 && ('\n' == 10)
  good
#elif 1 / 0
  never
#else
  bad
#endif
#ifndef BAD
  end
#endif
#endif
)cpp") == "good end");
    CHECK(run("#if 1 || (1 / 0)\nA\n#endif\n#if 0 && (1 % 0)\nB\n#endif") == "A");
    CHECK(run("#if true and not false and (1 bitor 2) not_eq 4\nOK\n#endif") == "OK");
    CHECK(run("#if true ? 1 : (1 / 0)\nOK\n#endif") == "OK");
    CHECK(run("#if -1 < 1U || (1 ? -1 : 0U) < 0\nBAD\n#else\nOK\n#endif") == "OK");
    CHECK(run("#if (1 << 63) / -1 == (1 << 63) && (-9 % 2) == -1\nOK\n#endif") == "OK");
    CHECK(run("#if false || UNSET || 1 != (0b1'0 >> 1)\nBAD\n#endif").empty());
    fails("#if 1 / 0\n#endif", "division by zero");
    fails("#if 1 || (1 + )\n#endif", "expression");
    fails("#if defined()\n#endif", "macro name");
    fails("#if 1.5\n#endif", "integer literal");
    fails("#if 1 2\n#endif", "unexpected token");
    fails("#if 1\n", "missing #endif");
    fails("#endif", "unmatched");
    fails("#if 0\n#else\n#else\n#endif", "after #else", 3);
    fails("#error stop", "stop");
    fails("#unknown", "unsupported");
}

void headers() {
    const std::map<std::string, std::string> files = {
        {"lib/foo", "#pragma once\n#include \"nested\"\n__FILE__"},
        {"nested", "#ifndef N_H\n#define N_H\n#include <lib/foo>\n#include \"nested\"\n#define ANSWER 42\n__LINE__\n#endif"},
    };
    Include load = [&](std::string_view name, std::string_view from, bool angled) -> std::optional<Source> {
        CHECK(angled == (name == "lib/foo"));
        CHECK(from == "root" || files.contains(std::string(from)));
        auto it = files.find(std::string(name));
        if (it == files.end()) return std::nullopt;
        return Source{it->first, it->second};
    };
    auto ts = preprocess({"root", "#define H <lib/foo>\n#include H\n#include H\nANSWER\n"}, load);
    CHECK(spells(ts) == "6 \"lib/foo\" 42");
    CHECK(ts[0].location.file == "nested" && ts[0].location.line == 6);
    CHECK(ts[1].location.file == "lib/foo");
    CHECK(ts[2].location.file == "root" && ts[2].location.line == 4);
    CHECK(ts.back().location.file == "root" && ts.back().location.line == 5);
    fails("#include \"missing\"", "cannot resolve");
    fails("#include \"a\" \"b\"", "header name");
    fails("#include <lib/foo>", "include depth", 2, {.maxIncludeDepth = 1}, load);
    fails("123", "source byte limit", 1, {.maxBytes = 2});
    fails("a b c", "source token limit", 1, {.maxTokens = 2});
    fails("#define A B\n#define B C\nA", "depth", 3, {.maxExpansionDepth = 1});
    fails("#define A 1 1 1 1 1\n#define B A A A A A\nB", "token limit", 3, {.maxTokens = 18});
}

void variadics() {
    CHECK(run(R"cpp(
#define EMPTY()
#define LOG(id, ...) write(id __VA_OPT__(, wrap(__VA_ARGS__)))
LOG(1)
LOG(2,)
LOG(3, EMPTY())
LOG(4, pair(x,y), (z))
LOG(5, ())
)cpp") == "write ( 1 ) write ( 2 ) write ( 3 ) write ( 4 , wrap ( pair ( x , y ) , ( z ) ) ) "
          "write ( 5 , wrap ( ( ) ) )");
    CHECK(run(R"cpp(
#define JOIN(...) head ## __VA_OPT__(pre ## __VA_ARGS__) ## tail
#define ITEMS(...) __VA_OPT__(left) middle __VA_OPT__(right)
JOIN(A) JOIN() ITEMS() ITEMS(,)
)cpp") == "headpreAtail headtail middle left middle right");
    CHECK(run(R"cpp(
#define X 1
#define TAG(...) tag ## __VA_OPT__(__VA_ARGS__)
#define SPELL(...) #__VA_OPT__(x __VA_ARGS__) __VA_OPT__(#__VA_ARGS__)
TAG(X) TAG() SPELL(X) SPELL()
)cpp") == R"(tag1 tag "x 1" "X" "")");
    CHECK(run(R"cpp(
#define RAW(...) #__VA_ARGS__
#define SPELL(...) RAW(__VA_ARGS__)
#define PAIR(x,y,...) left ## __VA_OPT__(x middle y) ## right
#define MSG(x,...) #__VA_OPT__(v x + __VA_ARGS__)
#define NUMBER 2
SPELL(PAIR(,,yes)) SPELL(PAIR(X,Y,yes)) SPELL(PAIR(X,Y,))
MSG(,NUMBER) MSG(NUMBER,NUMBER)
)cpp") == R"("left middle right" "leftX middle Yright" "leftright" "v + 2" "v 2 + 2")");
    fails("#define F(x) __VA_OPT__(x)", "variadic macro");
    fails("#define F(...) __VA_OPT__ x", "expected '('");
    fails("#define F(...) __VA_OPT__(x", "unterminated");
    fails("#define F(...) __VA_OPT__(__VA_OPT__(x))", "nested");
    fails("#define F(...) __VA_OPT__(## x)", "missing token");
    fails("#define F(...) __VA_OPT__(x ##)", "missing token");
    fails("#define F(...) __VA_OPT__(# x)", "expected macro parameter");
    fails("#define A B\n#define B C\n#define F(...) __VA_OPT__(ok)\nF(A)", "depth", 4,
          {.maxExpansionDepth = 1});
}

void probes() {
    int hits = 0;
    Include resolve = [&](auto name, auto from, bool angled) -> std::optional<Source> {
        CHECK(from == "root");
        ++hits;
        if (name == "lib/foo.hpp" && angled) return Source{"foo", "#error must not process the header"};
        if (name == "config" && !angled) return Source{"config", ""};
        return std::nullopt;
    };
    CHECK(run(R"cpp(
#define PROBE(x) __has_include(x)
#define CONFIG() "config"
#define foo hidden
#if defined(__has_include) && __has_include(<lib/foo.hpp>)
library
#endif
#if __has_include(<config>)
wrong
#elif PROBE(CONFIG())
local
#elif __has_include("ignored")
wrong
#endif
#if 0
#if __has_include(<ignored>)
#endif
#endif
)cpp", resolve) == "library local");
    CHECK(hits == 3);
    CHECK(run("#ifdef __has_include\n#if !__has_include(<absent>)\nnone\n#endif\n#endif") == "none");
    CHECK(run("#if !__has_include(<defined>)\nnone\n#endif") == "none");
    fails("#if __has_include <x>\n#endif", "expected '('");
    fails("#if __has_include(<x>\n#endif", "unterminated");
    fails("#if __has_include()\n#endif", "header name");
    fails("#if __has_include(\"a\", \"b\")\n#endif", "header name");
    fails("#define __has_include(x) 1", "reserved");
    fails("__has_include(\"x\")", "requires #if");
}

void computedProbes() {
    std::vector<std::string> names;
    Include lookup = [&](auto name, auto from, bool angle) -> std::optional<Source> {
        CHECK(angle && from == "root");
        names.emplace_back(name);
        return Source{std::string(name), "#error probes must not process the header"};
    };
    CHECK(run(R"cpp(
#define FILE_KEY unit
#define EXT hpp
#define CHECK_FILE __has_include(<FILE_KEY.EXT>)
#define WITH_EXTENSION(ext) __has_include(<FILE_KEY.ext>)
#define WRAP(x) x
#define ALIAS __has_include
#define SKIP(x) true
#define PATH <defined.hpp>
#if __has_include(<FILE_KEY.EXT>) && ALIAS(<FILE_KEY.EXT>)
literal
#endif
#if CHECK_FILE && WITH_EXTENSION(EXT)
body
#endif
#if WRAP(__has_include(<FILE_KEY.EXT>)) && WRAP(ALIAS(<FILE_KEY.EXT>))
argument
#endif
#if __has_include(PATH) && SKIP(__has_include(<unwanted>))
keyword
#endif
#line 73 "logical.cpp"
#if WRAP(__has_include(<__LINE__.txt>)) && WRAP(__has_include(<\
__LINE__.txt>))
line
#endif
)cpp", lookup) == "literal body argument keyword line");
    CHECK(names == (std::vector<std::string>{"FILE_KEY.EXT", "FILE_KEY.EXT", "unit.hpp", "unit.hpp",
                                              "unit.hpp", "unit.hpp", "defined.hpp", "73.txt", "74.txt"}));
    fails("#define WRAP(x) x\n#if WRAP(__has_include(<x(y.hpp>))\n#endif", "unterminated macro invocation", 2);
    fails("#define WRAP(x) x\n#if WRAP(__has_include(<dir/a/b/c>))\n#endif", "source token limit", 2,
          {.maxTokens = 20});
}

void preamble() {
    Include resolve = [](auto name, auto from, bool angled) -> std::optional<Source> {
        CHECK(!angled && name == "local" && from == "root");
        return Source{"header", "PLACE"};
    };
    Source input{"root", "\xef\xbb\xbf#include \"local\"\n PLACE VALUE\n"};
    auto ts = preprocess(input, resolve, {.maxIncludeDepth = 1},
                         "#define VALUE 15\n#define PLACE __FILE__ __LINE__\n");
    CHECK(spells(ts) == R"("header" 1 "root" 2 15)");
    CHECK(ts[2].location.file == "root" && ts[2].location.line == 2 && ts[2].location.column == 2);
    CHECK(ts.back().location.file == "root" && ts.back().location.line == 3);
    try {
        (void)preprocess({"root", "#endif"}, {}, {}, "#if 1\n");
        throw std::runtime_error("conditional escaped preamble");
    } catch (const Error& e) {
        CHECK(e.location.file == "<command line>" && e.location.line == 1);
    }
    try {
        (void)preprocess({"root", "A"}, {}, {.maxBytes = 11}, "#define A 1");
        throw std::runtime_error("missing cumulative preamble byte limit");
    } catch (const Error& e) {
        CHECK(e.location.file == "root" && std::string_view(e.what()).contains("byte limit"));
    }
}

void lineControl() {
    auto tokens = preprocess({"root", R"cpp(#define NEXT 40
#define FILE "gen\\file.cpp"
#line NEXT FILE
__FILE__ __LINE__
#line 010
\
  __LINE__
#if 0
#line 1 "inactive"
#endif
__FILE__ __LINE__
)cpp"});
    CHECK(spells(tokens) == R"("gen\\file.cpp" 40 11 "gen\\file.cpp" 15)");
    CHECK(tokens[0].location.file == "gen\\file.cpp" && tokens[0].location.line == 40);
    CHECK(tokens[2].location.line == 11 && tokens[2].location.column == 3);
    CHECK(tokens.back().location.line == 16);
    CHECK(run("#line 1 \"x\\101\\x42-quote\\\".cpp\"\n__FILE__") == R"("xAB-quote\".cpp")");
    Include resolve = [](auto name, auto from, bool angled) -> std::optional<Source> {
        CHECK(!angled);
        if (name == "header") {
            CHECK(from == "root");
            return Source{"real", "#line 7 \"virtual\"\n#pragma once\n#include \"nested\"\n__LINE__"};
        }
        CHECK(name == "nested" && from == "real");
        return Source{"nested", "__FILE__"};
    };
    CHECK(run(R"cpp(#line 20 "app"
#if __has_include("header")
#include "header"
#include "header"
#endif
__FILE__ __LINE__
)cpp", resolve) == R"("nested" 9 "app" 24)");
    fails("#line", "decimal");
    fails("#line 0", "invalid");
    fails("#line 2147483648", "invalid");
    fails("#line 0x10", "invalid");
    fails("#line 2 3", "string literal");
    fails("#line 10 \"bad\\q\"", "escape");
    fails("#line 3 \"file\" junk", "unexpected");
    fails("#line 50\n\n#error generated", "generated", 51);
    try {
        (void)run("#line 42 \"generated\"\n  /*");
    } catch (const Error& e) {
        CHECK(e.location.file == "generated" && e.location.line == 42 && e.location.column == 3);
        return;
    }
    throw std::runtime_error("missing remapped lexer diagnostic");
}
} // namespace

int main() {
    lex();
    literals();
    adjacentStrings();
    literalSuffixes();
    preprocessingTokens();
    alternativeTokens();
    macros();
    rescanning();
    conditionalBranches();
    literalHeaders();
    conditions();
    headers();
    variadics();
    probes();
    computedProbes();
    preamble();
    lineControl();
    std::cout << "advcc source checks passed\n";
}
