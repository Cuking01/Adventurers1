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
} // namespace

int main() {
    lex();
    macros();
    conditions();
    headers();
    std::cout << "advcc source checks passed\n";
}
