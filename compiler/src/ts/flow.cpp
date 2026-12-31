#include "checker.hpp"
#include <array>

namespace advcc::ts {
void Checker::narrow(const Access& binding, const Token& at, const std::function<bool(Ty)>& keep) {
    if (!binding) return;
    auto type = current(binding);
    auto actual = definite(type);
    Ty result = nullptr;
    auto inspect = [&](Ty part) {
        if (keep(part)) result = result ? program.combine(result, part, at) : part;
    };
    if (actual->tag == Tag::sum)
        for (auto part : actual->arms)
            inspect(part);
    else if (actual->tag != Tag::missing)
        inspect(actual);
    if (type->missing & hasNull) inspect(&nullType);
    if (type->missing & hasUndefined) inspect(&undefinedType);
    if (result) flow[binding] = result;
}

Checker::Chain Checker::completed(const Expression& e) {
    Chain chain{&e};
    while (chain.leaf->form == Form::optional) {
        chain.receiver = access(*chain.leaf->args[0], &chain.receiver);
        present(chain.receiver);
        chain.leaf = chain.leaf->args[2].get();
    }
    return chain;
}

void Checker::match(const E& value, const E& literal, bool yes) {
    auto isType = value->form == Form::typeOf;
    auto& tested = isType ? *value->args[0] : *value;
    if (tested.form == Form::optional) {
        bool absent = isType && std::ranges::equal(typeName(&undefinedType), literal->characters);
        if (absent == yes) return;
    }
    auto chain = completed(tested);
    auto field = !isType && chain.leaf->builtin == Builtin::discriminant;
    auto binding = field ? access(*chain.leaf->args[0], &chain.receiver) : chain.key();
    if (!binding) return;
    auto type = current(binding);
    if (definite(type)->tag != Tag::sum && !isType) return;
    narrow(binding, value->token, [&](Ty part) {
        bool matches = false;
        if (isType)
            matches = std::ranges::equal(typeName(part), literal->characters);
        else {
            Ty candidate = part;
            if (field) {
                auto member = part->find(chain.leaf->token.text);
                candidate = member ? member->type : nullptr;
            }
            if (candidate && candidate->tag == Tag::literal)
                matches = candidate->text == literal->characters;
            else if (candidate == &stringType)
                matches = yes;
        }
        return matches == yes;
    });
}

Function* Checker::guardCall(const E& e) {
    if (e->form != Form::call || e->args.size() < 2) return nullptr;
    auto& args = e->args;
    auto guard = e->builtin == Builtin::indirect ? guardFunction(args[0]) : e->callee;
    if (!guard || !(guard->accepted || guard->rejected) || guard->guardIndex >= args.size() - 1)
        return nullptr;
    // Later arguments are evaluated after the observed value was copied.
    // Do not narrow a possibly overwritten binding (or field) from a stale
    // observation. Forwarding an index and an array by name is safe.
    for (std::size_t i = guard->guardIndex + 2; i < args.size(); ++i) {
        auto form = args[i]->form;
        if (form != Form::name && form != Form::number && form != Form::boolean &&
            form != Form::string && form != Form::missing)
            return nullptr;
    }
    return guard;
}

// Facts belong to bindings, not source spellings. A shadowing declaration
// cannot accidentally inherit a fact about its outer namesake.
void Checker::assume(const E& e, bool yes) {
    auto& op = e->token.text;
    auto& args = e->args;
    if (auto guard = guardCall(e)) {
        auto i = guard->guardIndex;
        auto key = access(*args[i + 1]);
        auto part = yes ? guard->accepted : guard->rejected;
        if (!key || !part) return;
        auto source = current(key);
        if (!guardAccepts(*guard, source)) return;
        // A common guard for T | null | undefined may be called on a
        // T | undefined query. Its false branch cannot introduce null.
        auto missing = source->missing & part->missing;
        if (part->tag != Tag::missing)
            flow[key] = program.optional(definite(part), missing);
        else if (missing)
            flow[key] = missingOnly(missing);
        return;
    }
    if (e->builtin == Builtin::instance) {
        auto key = yes ? completed(*args[0]).key() : access(*args[0]);
        if (!key) return;
        auto target = e->classTest;
        auto actual = definite(current(key));
        auto downcast = [&](Ty part) {
            if (!target || instanceOf(part, target)) return false;
            if (part->tag == Tag::shape) return true;
            if (part->tag != Tag::record || !part->declaration) return false;
            return !target->type || instanceOf(target->type, part->declaration);
        };
        if (yes && target && target->type &&
            (downcast(actual) || (actual->tag == Tag::sum && std::ranges::any_of(actual->arms, downcast)))) {
            flow[key] = target->type;
        } else {
            narrow(key, e->token, [&](Ty part) {
                auto known = instanceOf(part, target);
                return yes ? known || downcast(part) : !known;
            });
        }
        return;
    }
    if (e->builtin == Builtin::isArray) {
        auto key = yes ? completed(*args[1]).key() : access(*args[1]);
        narrow(key, e->token, [&](Ty part) { return arrayLike(part) == yes; });
        return;
    }
    if (e->form == Form::unary && op == "!") {
        assume(args[0], !yes);
        return;
    }
    if (e->form == Form::binary && ((op == "&&" && yes) || (op == "||" && !yes))) {
        assume(args[0], yes);
        assume(args[1], yes);
        return;
    }
    auto binding = yes ? completed(*e).key() : access(*e);
    unsigned mask = both;
    bool retain = !yes;
    if (e->form == Form::binary && (op == "==" || op == "!=" || op == "===" || op == "!==")) {
        // Equality with a definitely present value excludes both null and
        // undefined. This also applies to the surviving path after an early
        // return guarded by e.g. items.shift()'s result !== 8.
        if (yes == (op.front() == '=')) {
            for (unsigned i = 0; i < 2; ++i) {
                if (!args[1 - i]->type->missing) present(completed(*args[i]).key());
            }
        }
        if (args[0]->form == Form::string || args[1]->form == Form::string) {
            auto i = args[0]->form == Form::string ? 0 : 1;
            match(args[1 - i], args[i], yes == (op[0] == '='));
            return;
        }
        auto i = args[0]->type->tag == Tag::missing ? 0 : 1;
        if (args[i]->type->tag != Tag::missing) return;
        if (op.size() == 3) mask = args[i]->type->missing;
        retain = yes == (op[0] == '=');
        if (op.size() == 3 && mask == both && !retain) return;
        // A missing receiver yields undefined. For example, testing
        // x?.field !== null does not prove that x was present.
        auto& value = *args[1 - i];
        if (value.form == Form::optional && bool(mask & hasUndefined) == retain) return;
        binding = completed(value).key();
    } else if (binding && retain) {
        auto type = definite(binding.declared());
        if (!type->managed() || stringLike(type) || type->tag == Tag::sum) return;
    }
    if (!binding || !binding.declared()->missing) return;
    auto type = current(binding);
    if (!type->missing) return;
    if (retain) {
        if (auto bits = type->missing & mask) flow[binding] = missingOnly(bits);
    } else if (type->tag == Tag::optional) {
        flow[binding] = program.optional(type->element, type->missing & ~mask);
    }
}

namespace {
// A transfer to an outer label bypasses intermediate loops and switches.
// Consume it only at its actual destination. Normal paths fall through
// to the next statement, while returns and diverging paths never do.
struct Completion {
    bool normal = true;
    std::set<const Statement*> breaks, continues;
    void merge(const Completion& other) {
        normal |= other.normal;
        breaks.insert(other.breaks.begin(), other.breaks.end());
        continues.insert(other.continues.begin(), other.continues.end());
    }
    void then(const Completion& other) {
        if (!normal) return;
        normal = false;
        merge(other);
    }
};
Completion exits(const S& s) {
    Completion result;
    if (!s) return result;
    switch (s->form) {
    case Stmt::return_:
        result.normal = false;
        break;
    case Stmt::break_:
    case Stmt::continue_:
        result.normal = false;
        (s->form == Stmt::break_ ? result.breaks : result.continues).insert(s->target);
        break;
    case Stmt::if_:
        result = exits(s->body);
        result.merge(exits(s->alternate));
        break;
    case Stmt::block: {
        for (auto& item : s->list) {
            if (!result.normal) break;
            result.then(exits(item));
        }
        break;
    }
    case Stmt::switch_: {
        result.normal = false;
        Completion tail;
        bool otherwise = false;
        for (auto it = s->list.rbegin(); it != s->list.rend(); ++it) {
            otherwise |= !(*it)->expr;
            auto arm = exits(*it);
            arm.then(tail);
            tail = std::move(arm);
            result.merge(tail);
        }
        if (!otherwise) result.normal = true;
        break;
    }
    case Stmt::for_:
    case Stmt::while_:
    case Stmt::do_: {
        result = exits(s->body);
        auto resumed = result.continues.erase(s.get());
        bool test = s->form != Stmt::do_ || result.normal || resumed;
        result.normal = test && s->expr && !(s->expr->form == Form::boolean && s->expr->bits);
        break;
    }
    default:
        break;
    }
    if (result.breaks.erase(s.get())) result.normal = true;
    return result;
}

} // namespace
bool Checker::block(const S& s) {
    if (s->forOfWrapper && collectionLoop(s)) return statement(s->list.back());
    bool returns = false;
    for (auto& item : s->list)
        reserve(item);
    for (auto& item : s->list)
        returns |= statement(item);
    return returns;
}

bool Checker::switchStatement(const S& s) {
    auto subject = inspect(s->expr);
    if (subject == &unit) fail(s->token, "switch requires a value");
    auto incoming = flow, remaining = flow;
    bool fallThrough = false;
    // One lexical namespace covers all unbraced case declarations. Keep
    // each arm's initialized bindings local, since another entry edge may
    // bypass them, but reserve their names across the whole switch.
    scopes.emplace_back();
    for (auto& arm : s->list)
        for (auto& item : arm->list)
            reserve(item);
    for (auto& arm : s->list) {
        auto previous = flow;
        flow = remaining;
        if (arm->expr) {
            auto at = arm->token;
            at.text = "===";
            auto test = std::make_shared<Expression>(Form::binary, at, std::vector<E>{s->expr, arm->expr});
            auto value = inspect(arm->expr, subject);
            test->type = arithmetic(*test, "===", subject, value);
            arm->expr = test;
            auto before = flow;
            assume(test, false);
            remaining = std::exchange(flow, before);
            assume(test, true);
        } else {
            if (arm != s->list.back()) flow = incoming;
        }
        if (fallThrough) merge(previous, arm->token);
        statement(arm);
        fallThrough = exits(arm).normal;
    }
    scopes.pop_back();
    flow.clear();
    return !exits(s).normal;
}

const Statement* Checker::destination(const Statement& transfer) const {
    auto& label = transfer.destination;
    for (auto it = controls.rbegin(); it != controls.rend(); ++it) {
        auto target = *it;
        if (!label.text.empty()) {
            if (std::ranges::find(target->labels, label.text, &Token::text) == target->labels.end()) continue;
            if (transfer.form == Stmt::continue_ && !target->loop())
                fail(label, "continue requires a loop label");
            return target;
        }
        if (target->loop() || (target->form == Stmt::switch_ && transfer.form == Stmt::break_)) return target;
    }
    if (!label.text.empty()) fail(label, "unknown label '" + label.text + "'");
    fail(transfer.token, "loop control outside loop");
}

bool Checker::statement(const S& s) {
    if (!s) return false;
    if (!s->control()) return checkStatement(s);
    for (auto& label : s->labels)
        for (auto outer : controls)
            if (std::ranges::find(outer->labels, label.text, &Token::text) != outer->labels.end())
                fail(label, "duplicate label");
    controls.push_back(s.get());
    bool abrupt = checkStatement(s);
    controls.pop_back();
    if (s->labels.empty()) return abrupt;
    flow.clear();
    return !exits(s).normal;
}

bool Checker::checkStatement(const S& s) {
    switch (s->form) {
    case Stmt::block: {
        scopes.emplace_back();
        auto returns = block(s);
        scopes.pop_back();
        return returns;
    }
    case Stmt::declarationList:
        for (auto& item : s->list)
            statement(item);
        break;
    case Stmt::declaration: {
        auto& var = s->var;
        Ty t = var.annotation ? program.resolve(module, var.annotation) : nullptr;
        // A temporary from a?.b needs room for undefined even when a was
        // present at an earlier test. Its nonempty uses remain checked.
        bool optionalCopy = false;
        if (fn && var.immutable && !t && var.value->form == Form::optional) {
            auto& receiver = var.value->args[0];
            auto before = expr(receiver);
            if (!before->missing) optionalCopy = inspect(receiver, nullptr, Test::receiver)->missing;
        }
        auto value = transfer(var.value, t);
        if (optionalCopy) {
            t = value;
            value = var.value->args[2]->type;
        }
        if (t) assignable(value, t, var.name);
        declare(var, t ? t : value);
        if (value != var.value->type)
            snapshots.emplace(var.binding, optionalCopy ? value : var.binding->type);
        if (var.immutable && !t && value->tag == Tag::callable) var.binding->guard = guardFunction(var.value);
        for (auto& item : s->list)
            statement(item);
        if (t && !var.binding->global) assigned(var.binding, value);
        break;
    }
    case Stmt::return_: {
        if (!fn) fail(s->token, "return outside function");
        auto result = s->expr ? transfer(s->expr, fn->result) : &unit;
        if (fn->discardResult) return true;
        if (!fn->result) fn->result = result;
        assignable(result, fn->result, s->token);
        return true;
    }
    case Stmt::expression:
        initializingField = s->fieldInitializer;
        expr(s->expr);
        initializingField = false;
        break;
    case Stmt::if_: {
        condition(s->expr);
        auto incoming = flow;
        assume(s->expr, true);
        bool yes = nested(s->body);
        auto afterYes = std::exchange(flow, incoming);
        assume(s->expr, false);
        bool no = s->alternate && nested(s->alternate);
        if (!yes && no)
            flow = std::move(afterYes);
        else if (!yes)
            merge(afterYes, s->token);
        return yes && no;
    }
    case Stmt::switch_:
        return switchStatement(s);
    case Stmt::break_:
    case Stmt::continue_:
        s->target = destination(*s);
        return true;
    case Stmt::for_:
    case Stmt::while_:
    case Stmt::do_:
        scopes.emplace_back();
        reserve(s->init);
        statement(s->init);
        // Only a closure created by the initializer can observe the
        // distinction between that scope and the first loop iteration.
        if (s->init)
            s->init->forEachBinding([&](const Variable& value) {
                if (!value.immutable && value.binding->captured) s->capturedInInitializer = true;
            });
        // A loop header has a second predecessor through its back edge.
        // Facts about mutable bindings from before the loop do not hold there.
        std::erase_if(flow, [](const auto& item) { return !item.first.immutable(); });
        if (s->expr && s->form != Stmt::do_) {
            condition(s->expr);
            assume(s->expr, true);
        }
        nested(s->body);
        // Neither a for-update nor a do-while condition has run on first
        // entry. A continue can also skip assignments late in the body.
        if (!s->steps.empty() || s->form == Stmt::do_) {
            std::erase_if(flow, [](const auto& item) { return !item.first.immutable(); });
            for (auto& step : s->steps)
                expr(step);
            if (s->form == Stmt::do_) condition(s->expr);
        }
        scopes.pop_back();
        flow.clear();
        break;
    case Stmt::empty:
        break;
    }
    return false;
}

void Checker::inferGuard() {
    const auto& statements = fn->body->list;
    if ((fn->owner && !fn->predicateType) || fn->result != &boolean || fn->annotation || fn->params.empty() ||
        statements.empty() || statements.size() > 2 || statements.back()->form != Stmt::return_)
        return;
    auto test = statements.back()->expr;
    if (statements.size() == 2) {
        auto& binding = statements.front()->var;
        if (statements.front()->form != Stmt::declaration || !binding.immutable || !test ||
            test->form != Form::name || test->binding != binding.binding)
            return;
        test = binding.value;
    }
    // Only transfer facts from an exact test of the same binding. Extra
    // conditions such as score > 0 do not define a type's complement.
    Id index = fn->guardIndex;
    auto input = [&](const E& arg) {
        if (arg->form != Form::name || !arg->binding) return false;
        if (index == none) {
            auto found = std::ranges::find(fn->params, arg->binding, &Variable::binding);
            if (found == fn->params.end()) return false;
            index = Id(found - fn->params.begin());
        }
        auto& parameter = fn->params[index];
        return arg->binding == parameter.binding && !parameter.setup && !parameter.binding->written &&
               !parameter.rest && !parameter.optional;
    };
    auto exact = [&](auto&& self, const E& term) -> bool {
        auto& args = term->args;
        auto& op = term->token.text;
        if (input(term)) return objectCondition(fn->params[index].declared);
        if (auto guard = guardCall(term)) return input(args[guard->guardIndex + 1]);
        if (term->builtin == Builtin::instance) return input(args[0]);
        if (term->builtin == Builtin::isArray) return input(args[1]);
        if (term->form == Form::unary && op == "!") return self(self, args[0]);
        if (term->form != Form::binary) return false;
        if (op == "&&" || op == "||") return self(self, args[0]) && self(self, args[1]);
        if (op != "==" && op != "===" && op != "!=" && op != "!==") return false;
        for (unsigned i = 0; i < 2; ++i) {
            auto& literal = args[i];
            auto& value = args[1 - i];
            if (literal->form == Form::missing && input(value)) return true;
            if (literal->form == Form::string &&
                (value->form == Form::typeOf || value->builtin == Builtin::discriminant) &&
                input(value->args[0]))
                return true;
            // Closed literal unions partition exactly. Testing an open
            // string against one spelling cannot prove its complement.
            if (literal->form == Form::string && op.size() == 3 && input(value)) {
                auto type = definite(fn->params[index].declared);
                return type->tag == Tag::sum && std::ranges::find(type->arms, &stringType) == type->arms.end();
            }
        }
        return false;
    };
    if (!test || !exact(exact, test)) return;
    fn->guardIndex = index;
    auto& parameter = fn->params[index];
    // Exact tests contain no assignments or observable short-circuit
    // effects. Follow both outcomes in one traversal, including the two
    // alternatives that reach a true || or a false &&.
    using Outcomes = std::array<Flow, 2>;
    auto split = [&](auto&& self, const E& term) -> Outcomes {
        auto& op = term->token.text;
        if (term->form == Form::unary && op == "!") {
            auto result = self(self, term->args[0]);
            std::swap(result[true], result[false]);
            return result;
        }
        if (term->form == Form::binary && (op == "&&" || op == "||")) {
            bool shortcut = op == "||";
            auto left = self(self, term->args[0]);
            flow = std::move(left[!shortcut]);
            auto right = self(self, term->args[1]);
            flow = std::move(left[shortcut]);
            merge(right[shortcut], term->token);
            right[shortcut] = std::move(flow);
            return right;
        }
        auto incoming = flow;
        assume(term, false);
        auto no = std::exchange(flow, std::move(incoming));
        assume(term, true);
        return {std::move(no), std::move(flow)};
    };
    flow.clear();
    auto outcomes = split(split, test);
    auto outcome = [&](bool yes) -> Ty {
        flow = std::move(outcomes[yes]);
        auto fact = current(parameter.binding);
        return fact == parameter.declared ? nullptr : fact;
    };
    fn->accepted = outcome(true);
    fn->rejected = outcome(false);
}

void Checker::function() {
    if (fn->state == Function::done) return;
    if (fn->state == Function::active) fail(fn->name, "recursive function requires a return type");
    if (depth > 96) fail(fn->name, "return type inference limit exceeded");
    fn->state = Function::active;
    if (!fn->self.name.text.empty()) {
        // Named function expressions introduce an immutable, inner-only
        // binding. Parameters may shadow it just like any enclosing name.
        scopes.emplace_back();
        fn->self.immutable = true;
        if (fn->self.declared)
            declare(fn->self, fn->self.declared);
        else
            scopes.back().emplace(fn->self.name.text, nullptr);
    }
    scopes.emplace_back();
    if (fn->owner) {
        fn->receiver.name = fn->name;
        fn->receiver.name.text = "this";
        fn->receiver.immutable = true;
        declare(fn->receiver, fn->owner->type);
    }
    for (auto& param : fn->params) {
        if (param.setup) {
            reserve(param.setup);
            continue;
        }
        const auto& id = param.name;
        if (!scopes.back().emplace(id.text, nullptr).second) fail(id, "duplicate binding '" + id.text + "'");
    }
    for (auto& param : fn->params) {
        declare(param, param.declared);
        if (param.setup) {
            callingBase = fn->constructor && fn->owner->type->base;
            statement(param.setup);
            callingBase = false;
        }
    }
    block(fn->body);
    if (fn->result && fn->result != &unit && exits(fn->body).normal)
        fail(fn->name, "function may fall through without returning a value");
    if (!fn->result) fn->result = &unit;
    if (fn->getter && fn->result == &unit) fail(fn->name, "getter must return a value");
    // Never use a declared predicate as evidence for its own body.
    auto declaredRejection = std::exchange(fn->rejected, nullptr);
    fn->accepted = nullptr;
    inferGuard();
    if (fn->predicateType) {
        auto expected = program.resolve(module, fn->predicateType);
        if (fn->accepted != expected || (fn->owner && fn->rejected != declaredRejection))
            fail(fn->predicateType.name, "type predicate does not match a proven test of its parameter");
    }
    fn->state = Function::done;
}
} // namespace advcc::ts
