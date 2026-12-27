#include "generator.hpp"

namespace advcc::cpp {

void Generator::exit(E expr, const Token& at) {
    if (result == t.unit) {
        if (expr && eval(expr).type != t.unit) fail(at, "void function cannot return a value");
        f.ret(block);
        return;
    }
    if (!expr) fail(at, "expected a return value");
    if (result->object()) {
        initialize(returnAddress, result, expr, at);
        f.ret(block);
        return;
    }
    auto x = eval(expr);
    auto value = result->reference() ? bind(x, result, at) : convert(x, result, at).id;
    f.ret(block, value);
}

void Generator::scoped(S s) {
    scopes.emplace_back();
    emit(s);
    scopes.pop_back();
}

void Generator::loop(S s) {
    scopes.emplace_back();
    if (s->init) emit(s->init);
    auto test = f.addBlock(), body = f.addBlock(), next = s->update ? f.addBlock() : test,
         after = f.addBlock();
    go(s->kind == Stmt::doWhile ? body : test);
    block = test;
    if (s->expr) {
        auto c = asBool(eval(s->expr), s->token);
        f.branch(block, c.id, {body}, {after});
    } else
        go(body);
    block = body;
    breaks.push_back(after);
    continues.push_back(next);
    scoped(s->body.front());
    continues.pop_back();
    breaks.pop_back();
    go(next);
    if (s->update) {
        block = next;
        eval(s->update);
        go(test);
    }
    block = after;
    scopes.pop_back();
}

void Generator::switchStatement(S s) {
    scopes.emplace_back();
    if (s->init) emit(s->init);
    auto input = rvalue(s->expr);
    if (!input.type->integral() && input.type->tag != Tag::Enum)
        fail(s->token, "expected integral switch condition");
    const auto test = block, after = f.addBlock();
    // Lower the body first to discover labels. The dispatch will enter at
    // a label, but the preceding body can still fall through into it.
    block = f.addBlock();
    switches.emplace_back();
    breaks.push_back(after);
    scoped(s->body.front());
    breaks.pop_back();
    go(after);
    block = test;
    for (auto [number, label] : switches.back().cases) {
        auto next = f.addBlock();
        auto matches = op(Op::EQ, ir::Type::mask, {input.id, constant(number, input.type)});
        f.branch(block, matches, {label}, {next});
        block = next;
    }
    auto fallback = switches.back().fallback;
    go(fallback == none ? after : fallback);
    switches.pop_back();
    block = after;
    scopes.pop_back();
}

void Generator::emit(S s) {
    if (!open()) block = f.addBlock(); // still type check unreachable statements
    switch (s->kind) {
    case Stmt::block:
        scopes.emplace_back();
        for (auto child : s->body)
            emit(child);
        scopes.pop_back();
        break;
    case Stmt::declarations:
        for (const auto& var : s->variables)
            local(var);
        break;
    case Stmt::expression:
        if (s->expr) eval(s->expr);
        break;
    case Stmt::ret:
        exit(s->expr, s->token);
        break;
    case Stmt::test: {
        scopes.emplace_back();
        if (s->init) emit(s->init);
        auto c = asBool(eval(s->expr), s->token);
        auto yes = f.addBlock(), after = f.addBlock(), no = s->body.size() == 2 ? f.addBlock() : after;
        f.branch(block, c.id, {yes}, {no});
        block = yes;
        scoped(s->body.front());
        go(after);
        if (no != after) {
            block = no;
            scoped(s->body.back());
            go(after);
        }
        block = after;
        scopes.pop_back();
        break;
    }
    case Stmt::loop:
    case Stmt::doWhile:
        loop(s);
        break;
    case Stmt::switch_:
        switchStatement(s);
        break;
    case Stmt::case_: {
        if (switches.empty()) fail(s->token, "case or default outside switch");
        auto& labels = switches.back();
        auto target = f.addBlock();
        if (s->expr) {
            auto value = evaluateConstant(unit, s->expr);
            if (!value.type->integral() && value.type->tag != Tag::Enum)
                fail(s->token, "case requires integer");
            if (!labels.cases.emplace(value.bits, target).second) fail(s->token, "duplicate case");
        } else if (std::exchange(labels.fallback, target) != none)
            fail(s->token, "duplicate default");
        go(target);
        block = target;
        emit(s->body.front());
        break;
    }
    case Stmt::stop:
        if (breaks.empty()) fail(s->token, "break outside loop or switch");
        go(breaks.back());
        break;
    case Stmt::next:
        if (continues.empty()) fail(s->token, "continue outside loop");
        go(continues.back());
        break;
    case Stmt::assertion:
        if (!castConstant(t, s->token, evaluateConstant(unit, s->expr), t.boolean).bits)
            fail(s->token,
                 "static assertion failed" + (s->update ? ": " + s->update->token.text : std::string{}));
        break;
    }
}
} // namespace advcc::cpp
