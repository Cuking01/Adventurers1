#include "parser.hpp"

namespace advcc::cpp {
namespace {
int precedence(std::string_view op) {
    if (op == ",") return 1;
    if (op == "=" || op == "+=" || op == "-=" || op == "*=" || op == "/=" || op == "%=" || op == "&=" ||
        op == "|=" || op == "^=" || op == "<<=" || op == ">>=")
        return 2;
    if (op == "?") return 3;
    if (op == "||") return 4;
    if (op == "&&") return 5;
    if (op == "|") return 6;
    if (op == "^") return 7;
    if (op == "&") return 8;
    if (op == "==" || op == "!=") return 9;
    if (op == "<" || op == "<=" || op == ">" || op == ">=") return 10;
    if (op == "<<" || op == ">>") return 11;
    if (op == "+" || op == "-") return 12;
    if (op == "*" || op == "/" || op == "%") return 13;
    return 0;
}
} // namespace

E Parser::expr(int minimum) {
    Depth guard(*this);
    auto lhs = prefix();
    for (;;) {
        if (angle && (at(">") || at(">>"))) return lhs;
        int level = precedence(peek().text);
        if (level < minimum) return lhs;
        auto op = take();
        if (op.text == "?") {
            auto yes = expr();
            expect(":");
            auto no = expr(2);
            lhs = unit.make(Form::conditional, op, {lhs, yes, no});
        } else {
            auto rhs = expr(level == 2 ? level : level + 1);
            lhs = unit.make(Form::binary, op, {lhs, rhs});
        }
    }
}

std::vector<E> Parser::arguments(std::string_view close) {
    std::vector<E> args;
    if (eat(close)) return args;
    do {
        std::string field;
        if (close == "}" && eat(".")) {
            field = identifier().text;
            expect("=");
        }
        auto arg = expr(2);
        if (!field.empty()) {
            arg = unit.make(Form::list, arg->token, {arg});
            arg->member = std::move(field);
        }
        args.push_back(arg);
        if (!eat(",")) break;
        if (close == "}" && at("}")) break;
    } while (true);
    expect(close);
    return args;
}

E Parser::prefix() {
    Depth guard(*this);
    if (at("::") && (peek(1).text == "new" || peek(1).text == "delete")) take();
    if (at("new")) return allocation();
    if (at("delete")) {
        auto op = take();
        bool array = eat("[");
        if (array) expect("]");
        return unit.make(array ? Form::deleteArray : Form::deleteObject, op, {prefix()});
    }
    if (at("!") || at("~") || at("-") || at("+") || at("++") || at("--") || at("*") || at("&")) {
        auto op = take();
        return unit.make(Form::unary, op, {prefix()});
    }
    if (at("sizeof") || at("alignof")) {
        auto op = take();
        auto form = op.text == "sizeof" ? Form::size : Form::align;
        if (at("(") && startsType(1)) {
            take();
            auto type = typeId();
            expect(")");
            return unit.make(form, op, {}, type);
        }
        if (form == Form::align) fail(op, "alignof expects a type");
        return unit.make(form, op, {prefix()});
    }
    if (at("(") && startsType(1)) {
        auto op = take();
        auto type = typeId();
        expect(")");
        return unit.make(Form::convert, op, {prefix()}, type);
    }
    return postfix(primary());
}

E Parser::primary() {
    if (at("[")) return lambda();
    if (eat("(")) {
        bool previous = std::exchange(angle, false);
        auto value = expr();
        angle = previous;
        expect(")");
        value->parenthesized = true;
        return value;
    }
    auto token = peek();
    if (at("static_cast") || at("reinterpret_cast") || at("const_cast")) {
        take();
        expect("<");
        Ty type = typeId();
        expect(">");
        expect("(");
        auto value = expr();
        expect(")");
        return unit.make(Form::convert, token, {value}, type);
    }
    if (at("{")) {
        take();
        return unit.make(Form::list, token, arguments("}"));
    }
    if (startsType(0, true)) {
        auto type = specifier();
        if (type->tag == Tag::Record && eat("::")) {
            auto member = qualifiedName();
            member.text = type->name + "::" + member.text;
            return unit.make(Form::name, member);
        }
        if (type->undeduced() || type->tag == Tag::Function || type->reference())
            fail(token, "invalid construction type");
        auto open = take();
        if (open.text != "(" && open.text != "{") fail(open, "expected initializer after type");
        return unit.make(Form::construct, open, arguments(open.text == "(" ? ")" : "}"), type);
    }
    if (token.kind == TokenKind::number || token.kind == TokenKind::character ||
        token.kind == TokenKind::string || at("true") || at("false") || at("nullptr"))
        return unit.make(Form::literal, take());
    if (at("this")) return unit.make(Form::name, take());
    if (token.kind == TokenKind::identifier || at("::")) {
        auto value = unit.make(Form::name, referenceName());
        if (at("<") && unit.functionTemplates.contains(value->token.text))
            value->arguments = templateArguments();
        return value;
    }
    fail(token, "expected an expression, got '" + token.text + "'");
}

E Parser::postfix(E value) {
    for (;;) {
        if (at("(")) {
            auto op = take();
            auto args = arguments(")");
            args.insert(args.begin(), value);
            value = unit.make(Form::call, op, std::move(args));
        } else if (at("[")) {
            auto op = take();
            auto index = expr();
            expect("]");
            value = unit.make(Form::index, op, {value, index});
        } else if (at(".") || at("->")) {
            auto op = take();
            value = unit.make(Form::member, op, {value});
            if (eat("~"))
                value->member = "~" + identifier().text;
            else
                value->member = qualifiedName().text;
        } else if (at("++") || at("--")) {
            value = unit.make(Form::postfix, take(), {value});
        } else
            return value;
    }
}

S Parser::simple() {
    if (startsDeclaration()) return declarations(false);
    auto s = unit.make(Stmt::expression, peek());
    if (!at(";")) s->expr = expr();
    expect(";");
    return s;
}

S Parser::compound() {
    Scope scope(*this);
    auto s = unit.make(Stmt::block, expect("{"));
    while (!eat("}")) {
        if (end()) fail(s->token, "unterminated block");
        s->body.push_back(statement());
    }
    return s;
}

S Parser::assertion() {
    auto s = unit.make(Stmt::assertion, expect("static_assert"));
    expect("(");
    s->expr = expr(2);
    if (eat(",")) {
        if (peek().kind != TokenKind::string) fail(peek(), "static_assert expects a string message");
        s->update = unit.make(Form::literal, take());
    }
    expect(")");
    expect(";");
    return s;
}

S Parser::statement() {
    Depth guard(*this);
    auto token = peek();
    if (at("{")) return compound();
    if (at("static_assert")) return assertion();
    if (at("using") || at("typedef")) {
        alias(true);
        return unit.make(Stmt::expression, token);
    }
    if (eat("return")) {
        auto s = unit.make(Stmt::ret, token);
        if (!at(";")) s->expr = expr();
        expect(";");
        return s;
    }
    if (eat("continue") || eat("break")) {
        expect(";");
        return unit.make(token.text == "break" ? Stmt::stop : Stmt::next, token);
    }
    if (eat("case") || eat("default")) {
        auto s = unit.make(Stmt::case_, token);
        if (token.text == "case") s->expr = expr(2);
        expect(":");
        s->body.push_back(statement());
        return s;
    }
    if (eat("if") || eat("switch")) {
        Scope scope(*this);
        auto s = unit.make(token.text == "if" ? Stmt::test : Stmt::switch_, token);
        if (s->kind == Stmt::test && (at("consteval") || (at("!") && peek(1).text == "consteval"))) {
            bool inverted = eat("!");
            expect("consteval");
            s->ifConsteval = true;
            s->body.push_back(compound());
            if (eat("else"))
                s->body.push_back(statement());
            else
                s->body.push_back(unit.make(Stmt::block, token));
            if (inverted) std::swap(s->body[0], s->body[1]);
            return s;
        }
        if (s->kind == Stmt::test) s->compileTime = eat("constexpr");
        expect("(");
        if (startsDeclaration()) s->init = declarations(false);
        s->expr = expr();
        if (!s->init && eat(";")) {
            s->init = unit.make(Stmt::expression, token);
            s->init->expr = s->expr;
            s->expr = expr();
        }
        expect(")");
        s->body.push_back(statement());
        if (s->kind == Stmt::test && eat("else")) s->body.push_back(statement());
        return s;
    }
    if (eat("while") || eat("for")) {
        Scope scope(*this);
        auto s = unit.make(Stmt::loop, token);
        expect("(");
        if (token.text == "for") {
            s->init = startsDeclaration() ? declarations(false, true) : simple();
            if (eat(":")) {
                if (s->init->variables.size() != 1 || s->init->variables.front().init)
                    fail(token, "expected a range declaration");
                s->kind = Stmt::range;
                s->expr = expr();
            } else {
                if (!at(";")) s->expr = expr();
                expect(";");
                if (!at(")")) s->update = expr();
            }
        } else
            s->expr = expr();
        expect(")");
        s->body.push_back(statement());
        return s;
    }
    if (eat("do")) {
        auto s = unit.make(Stmt::doWhile, token);
        s->body.push_back(statement());
        expect("while");
        expect("(");
        s->expr = expr();
        expect(")");
        expect(";");
        return s;
    }
    return simple();
}
} // namespace advcc::cpp
