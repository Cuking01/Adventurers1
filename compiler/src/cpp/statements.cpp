#include "generator.hpp"
#include "parser.hpp"
#include <algorithm>

namespace advcc::cpp {

void Generator::deduceResult(Ty type, const Token& at) {
    if (!result->undeduced()) {
        if (type != result) fail(at, "inconsistent deduced return types");
        return;
    }
    if (deducing->flags.placeholder) typeContext().checkPlaceholder(deducing->flags, deductionPattern, type);
    result = type;
    deducing->type = t.function(result, deducing->type->parameters);
    if (result->object()) {
        // The return slot precedes all explicit arguments, including this.
        returnAddress = f.parameter(0, ir::Type::pointer);
        auto& params = f.blocks.front().parameters;
        std::rotate(params.begin(), params.end() - 1, params.end());
        for (std::size_t i = 0; i < params.size(); ++i)
            f.nodes[params[i]].data = i;
    } else
        f.result = wordType(result);
}

void Generator::exit(E expr, const Token& at) {
    if (deducing) deduceResult(expr ? deduce(deductionPattern, expr, inspect(expr), at) : t.unit, at);
    if (result == t.unit) {
        if (expr && eval(expr).type != t.unit) fail(at, "void function cannot return a value");
        epilogue();
        f.ret(block);
        return;
    }
    if (!expr) fail(at, "expected a return value");
    if (result->object()) {
        // A named automatic object or by-value parameter is eligible for
        // implicit move. Ordinary references, subobjects and statics are not.
        bool transferred = false;
        if (expr->form == Form::name) {
            for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
                auto local = it->find(expr->token.text);
                if (local == it->end()) continue;
                auto source = local->second;
                if (unit.base(source.type, result) && f.nodes[source.id].kind != ir::Kind::global &&
                    (!source.declared || source.declared->tag != Tag::Reference)) {
                    useLocal(source, expr->token);
                    source.expiring = true;
                    copy(returnAddress, result, source, at);
                    transferred = true;
                }
                break;
            }
        }
        if (!transferred) initialize(returnAddress, result, expr, at);
        epilogue();
        f.ret(block);
        return;
    }
    auto x = contextual(expr, result);
    auto value = result->reference() ? bind(x, result, at) : convert(x, result, at).id;
    epilogue();
    f.ret(block, value);
}

void Generator::scoped(S s) {
    scopes.emplace_back();
    emit(s);
    endScope();
}

void Generator::loop(S s) {
    scopes.emplace_back();
    if (s->init) emit(s->init);
    // A condition variable is constructed on every test, including the last
    // failed one. It remains alive during the update expression on continue.
    const bool declared = !s->variables.empty();
    if (declared) scopes.emplace_back();
    auto test = f.addBlock(), body = f.addBlock(), next = s->update || declared ? f.addBlock() : test,
         after = f.addBlock();
    go(s->kind == Stmt::doWhile ? body : test);
    block = test;
    if (declared) {
        local(s->variables.front());
        // The initializer is a full-expression, separate from testing the new variable.
        endExpression();
    }
    if (s->expr) {
        auto c = asBool(eval(s->expr), s->token);
        endExpression();
        f.branch(block, c.id, {body}, {after});
    } else
        go(body);
    block = body;
    breaks.push_back({after, scopes.size()});
    continues.push_back({next, scopes.size()});
    scoped(s->body.front());
    continues.pop_back();
    breaks.pop_back();
    go(next);
    if (next != test) {
        block = next;
        if (s->update) {
            discard(s->update);
            endExpression();
        }
        if (declared) unwind(scopes.size() - 1);
        go(test);
    }
    block = after;
    if (declared) endScope(); // false condition or break
    endScope();
}

void Generator::switchStatement(S s) {
    scopes.emplace_back();
    if (s->init) emit(s->init);
    if (!s->variables.empty()) {
        local(s->variables.front());
        endExpression();
    }
    auto input = rvalue(s->expr);
    if (input.type->tag == Tag::Record) input = read(scalarConversion(input, nullptr, s->token), s->token);
    endExpression();
    if (!input.type->integral() && input.type->tag != Tag::Enum)
        fail(s->token, "expected integral switch condition");
    const auto test = block, after = f.addBlock();
    // Lower the body first to discover labels. The dispatch will enter at
    // a label, but the preceding body can still fall through into it.
    block = f.addBlock();
    switches.emplace_back(scopes.size());
    breaks.push_back({after, scopes.size()});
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
    endScope();
}

Id Generator::label(const Token& name) {
    auto [it, inserted] = namedLabels.try_emplace(name.text, none);
    if (inserted) it->second = f.addBlock();
    return it->second;
}

void Generator::emit(S s) {
    const bool wasOpen = open();
    if (!wasOpen) block = f.addBlock(); // still type check unreachable statements
    if (s->entryRegion != none) jumpCleanup[s->entryRegion] = automatic.size();
    if (active && s->classContext && (s->kind == Stmt::expression || s->kind == Stmt::declarations)) {
        // A local class has no capture object. Only static locals visible
        // at its definition supply usable runtime addresses.
        auto& bindings = tx.closureBindings[s->classContext];
        std::set<std::string> hidden;
        for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope)
            for (const auto& [name, value] : *scope) {
                if (!hidden.insert(name).second || value.staticStorage == none) continue;
                if (unit.memberPath(s->classContext, name, false, active, staticContext)) continue;
                bindings.try_emplace(name, value.type, value.declared ? value.declared : value.type,
                                     value.staticStorage);
            }
    }
    switch (s->kind) {
    case Stmt::block:
        scopes.emplace_back();
        for (auto child : s->body)
            emit(child);
        endScope();
        break;
    case Stmt::declarations:
        for (const auto& var : s->variables) {
            local(var);
            track(var);
            endExpression();
        }
        if (s->jumpRegion != none) jumpCleanup[s->jumpRegion] = automatic.size();
        break;
    case Stmt::expression:
        // Inspect dependent aliases in their declaration scope, before
        // another block can shadow a name used in decltype.
        if (s->aliasType) {
            auto saved = staticContext;
            if (!active && s->classContext) staticContext = s->classContext;
            (void)resolveType(s->aliasType, s->token);
            staticContext = saved;
        }
        if (s->fallthrough) {
            if (switches.empty() || switches.back().current == none)
                fail(s->token, "fallthrough outside switch case");
            switches.back().annotated = true;
        }
        if (s->expr) discard(s->expr);
        endExpression();
        break;
    case Stmt::ret:
        exit(s->expr, s->token);
        break;
    case Stmt::test: {
        scopes.emplace_back();
        if (s->init) emit(s->init);
        if (!s->variables.empty()) {
            local(s->variables.front());
            endExpression();
        }
        if (s->ifConsteval) {
            scoped(s->body.back());
            endScope();
            break;
        }
        if (s->compileTime) {
            if (!s->selectedBranch) prepareConstant(s->expr);
            auto decision = [&] {
                if (!s->variables.empty()) {
                    const auto& var = s->variables.front();
                    const auto type = scopes.back().at(var.name.text).type;
                    if (type->readOnly && type->integral() && !var.type->reference())
                        return castConstant(t, var.name,
                                            evaluateConstant(unit, var.init, s->classContext, active, type),
                                            type);
                }
                return evaluateConstant(unit, s->expr, s->classContext, active, t.boolean, true);
            };
            bool yes = s->selectedBranch ? *s->selectedBranch
                                         : castConstant(t, s->token, decision(), t.boolean).bits;
            if (yes)
                scoped(s->body.front());
            else if (s->body.size() > 1)
                scoped(s->body.back());
            endScope();
            break;
        }
        auto c = asBool(eval(s->expr), s->token);
        endExpression();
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
        endScope();
        break;
    }
    case Stmt::range:
        range(s);
        break;
    case Stmt::loop:
    case Stmt::doWhile:
        loop(s);
        break;
    case Stmt::switch_:
        switchStatement(s);
        break;
    case Stmt::label: {
        auto target = label(s->token);
        go(target);
        block = target;
        emit(s->body.front());
        break;
    }
    case Stmt::goto_: {
        // The destination's region is already active, including on a
        // forward jump. Unwind exactly the suffix, not just whole blocks:
        // a backward edge may leave objects declared in this same scope.
        auto keep = jumpCleanup.at(s->jumpRegion);
        for (auto i = automatic.size(); i > keep; --i)
            cleanup(automatic[i - 1]);
        go(label(s->token));
        break;
    }
    case Stmt::case_: {
        if (switches.empty()) fail(s->token, "case or default outside switch");
        auto& labels = switches.back();
        for (auto i = labels.level; i < scopes.size(); ++i)
            if (!scopes[i].empty()) fail(s->token, "jump to case crosses a declaration");
        if (unit.extraWarnings() && wasOpen && labels.current != none && !labels.annotated &&
            fallsThrough(labels.current))
            unit.warn(s->token, "implicit-fallthrough", "control falls through to the next switch label");
        auto target = f.addBlock();
        labels.current = target;
        labels.annotated = false;
        if (s->expr) {
            prepareConstant(s->expr);
            auto value = evaluateConstant(unit, s->expr, s->classContext, active);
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
        unwind(breaks.back().depth);
        go(breaks.back().block);
        break;
    case Stmt::next:
        if (continues.empty()) fail(s->token, "continue outside loop");
        unwind(continues.back().depth);
        go(continues.back().block);
        break;
    case Stmt::assertion:
        prepareConstant(s->expr);
        if (!castConstant(t, s->token,
                          evaluateConstant(unit, s->expr, s->classContext, active, t.boolean, true),
                          t.boolean)
                 .bits)
            fail(s->token,
                 "static assertion failed" + (s->update ? ": " + s->update->token.text : std::string{}));
        break;
    }
}
} // namespace advcc::cpp
