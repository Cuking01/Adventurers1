#include "numeric.hpp"
#include "opcodes.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
// Each call gets its own automatic storage. There is no address space here:
// reads of global constants are allowed, writes must target this call's locals.
struct Local {
    std::string_view name;
    Ty type;
    std::optional<Word> value;
};

struct Frame {
    std::vector<Local> locals;
    std::optional<Literal> result;

    Local* lookup(std::string_view name) {
        for (auto i = locals.rbegin(); i != locals.rend(); ++i)
            if (i->name == name) return &*i;
        return nullptr;
    }

    struct Scope {
        Frame& frame;
        std::size_t start = frame.locals.size();
        ~Scope() { frame.locals.resize(start); }
    };
};

enum class Flow { normal, stop, next, ret };

class Evaluator {
    Unit& unit;
    Types& t;
    unsigned remaining = 100'000;
    unsigned depth = 0;

    // Share the budget between recursive calls, default arguments and loops.
    // Empty loop bodies still visit at least one statement per iteration.
    struct Step {
        Evaluator& evaluator;
        Step(Evaluator& ev, const Token& at) : evaluator(ev) {
            if (!ev.remaining) fail(at, "constant expression exceeded evaluation step limit");
            --ev.remaining;
            if (++ev.depth > 512) fail(at, "constant expression is too deep");
        }
        ~Step() { --evaluator.depth; }
    };

    bool truth(const Token& at, Literal x) const { return castConstant(t, at, x, t.boolean).bits != 0; }

    Literal binary(const Token& at, Literal a, Literal b, bool execute) const;
    Literal modify(E e, Frame& frame);
    Literal call(E e, Frame& frame, bool execute);
    E defaultArg(const Function& fn, std::size_t i) const;
    const Function& select(const Token& name, const std::vector<Literal>& args) const;

    // In unevaluated operands (sizeof and the unchosen arm of ?:), only
    // determine the type. Do not call functions, touch locals or perform UB.
    Literal expr(E e, Frame& frame, bool execute = true);
    Flow statement(S s, Frame& frame);
    Flow switchBody(S body, Frame& frame, Literal key);

  public:
    explicit Evaluator(Unit& unit) : unit(unit), t(unit.types) {}

    Literal run(E e) {
        Frame frame;
        return expr(e, frame);
    }
};

Literal Evaluator::binary(const Token& at, Literal a, Literal b, bool execute) const {
    auto plan = arithmetic(t, at, a.type, b.type);
    if (!execute) return {plan.result, 0};
    auto x = castConstant(t, at, a, plan.lhs).bits;
    auto y = castConstant(t, at, b, plan.rhs).bits;
    if (plan.swap) std::swap(x, y);
    auto bits = adventure::vm::evaluate(plan.op, x, y);
    if (!bits) fail(at, "undefined arithmetic in constant expression");
    if (plan.result == t.boolean) *bits = (*bits != 0) != plan.invert;
    return {plan.result, *bits};
}

Literal Evaluator::modify(E e, Frame& frame) {
    const bool increment = e->form != Form::binary;
    auto rhs = increment ? Literal{t.integer, 1} : expr(e->args[1], frame);
    auto lhs = e->args[0];
    auto local = lhs->form == Form::name ? frame.lookup(lhs->token.text) : nullptr;
    if (!local) fail(lhs->token, "constant expression may only modify local variables");
    if (local->type->readOnly) fail(lhs->token, "modification of const variable");
    if (increment && local->type == t.boolean) fail(e->token, "cannot increment or decrement bool");
    Literal before{local->type, local->value.value_or(0)};
    if (e->token.text != "=") {
        if (!local->value) fail(lhs->token, "read of uninitialized variable in constant expression");
        auto op = e->token;
        op.text.pop_back();
        rhs = binary(op, before, rhs, true);
    }
    auto after = castConstant(t, e->token, rhs, local->type);
    local->value = after.bits;
    return e->form == Form::postfix ? before : after;
}

// Initializers can run while parsing, before Translation::declare has merged
// defaults from forward declarations into the definition.
E Evaluator::defaultArg(const Function& fn, std::size_t i) const {
    if (auto init = fn.parameters[i].init) return init;
    for (auto& decl : unit.functions)
        if (decl.type == fn.type && decl.name.text == fn.name.text && decl.parameters[i].init)
            return decl.parameters[i].init;
    return nullptr;
}

// Mirror Generator::select for by-value scalar arguments, including
// non-constexpr overloads. Purity is checked after choosing the best match.
const Function& Evaluator::select(const Token& name, const std::vector<Literal>& args) const {
    const Function* best = nullptr;
    unsigned bestCost = 0;
    bool ambiguous = false;
    for (auto& fn : unit.functions) {
        if (fn.name.text != name.text || fn.method() || fn.parameters.size() < args.size()) continue;
        unsigned cost = 0;
        bool ok = true;
        for (std::size_t i = 0; ok && i < fn.parameters.size(); ++i) {
            const auto& param = fn.parameters[i];
            if (i >= args.size()) {
                ok = defaultArg(fn, i) != nullptr;
                continue;
            }
            auto from = t.plain(args[i].type);
            auto to = t.plain(param.type);
            if (from == to) continue;
            if (from->numeric() && to->numeric())
                cost += (from == t.boolean || from == t.character) && to == t.integer ? 2 : 3;
            else
                ok = false;
        }
        if (!ok) continue;
        if (!best || cost < bestCost) {
            best = &fn;
            bestCost = cost;
            ambiguous = false;
        } else if (cost == bestCost) {
            if (best->type != fn.type)
                ambiguous = true;
            else if (fn.body)
                best = &fn;
        }
    }
    if (!best || ambiguous)
        fail(name, (ambiguous ? "ambiguous call to '" : "no matching call to '") + name.text + "'");
    return *best;
}

Literal Evaluator::call(E e, Frame& frame, bool execute) {
    auto callee = e->args[0];
    const auto& name = callee->token;
    if (callee->form != Form::name || frame.lookup(name.text))
        fail(name, "expected a direct function call in constant expression");
    std::vector<Literal> args;
    for (std::size_t i = 1; i < e->args.size(); ++i)
        args.push_back(expr(e->args[i], frame, execute));
    if (args.empty())
        if (auto result = intrinsicConstant(t, name.text)) return *result;
    auto& fn = select(name, args);
    Ty result = t.plain(fn.type->sub);
    if (!execute) return {result, 0};
    if (!fn.flags.constant || !fn.body || fn.flags.deleted)
        fail(name, "call to '" + name.text + "' requires a constexpr definition");
    if (!result->numeric() && result != t.unit && result != t.deduced)
        fail(name, "unsupported constexpr return type");

    Frame child;
    for (std::size_t i = 0; i < fn.parameters.size(); ++i) {
        auto& p = fn.parameters[i];
        if (!p.type->numeric()) fail(p.name, "unsupported constexpr parameter type");
        auto x = i < args.size() ? args[i] : run(defaultArg(fn, i));
        auto value = castConstant(t, p.name, x, p.type);
        if (!p.name.text.empty()) child.locals.push_back({p.name.text, p.type, value.bits});
    }
    auto flow = statement(fn.body, child);
    if (flow == Flow::stop || flow == Flow::next) fail(name, "invalid control flow in constexpr call");
    if (result == t.unit && !child.result) return {t.unit, 0};
    if (!child.result) fail(name, "missing return value in constexpr call");
    if (result == t.deduced) return *child.result;
    return castConstant(t, name, *child.result, result);
}

Literal Evaluator::expr(E e, Frame& frame, bool execute) {
    const auto& at = e->token;
    Step step(*this, at);
    auto arg = [&](int i) { return expr(e->args[i], frame, execute); };
    const auto& op = at.text;
    switch (e->form) {
    case Form::lambda:
        fail(at, "lambda in scalar constant expression");
    case Form::literal:
        return literal(t, at);
    case Form::name:
        if (auto local = frame.lookup(op)) {
            if (execute && !local->value) fail(at, "read of uninitialized variable in constant expression");
            return {t.plain(local->type), local->value.value_or(0)};
        }
        if (auto it = unit.constants.find(op); it != unit.constants.end()) return it->second;
        for (const auto& global : unit.globals)
            if (global.name.text == op) {
                if (!execute) return {t.plain(global.type), 0};
                if (global.type->readOnly && global.type->integral() && global.init)
                    return castConstant(t, at, run(global.init), global.type);
                fail(at, "read of non-constant global '" + op + "' in constant expression");
            }
        break;
    case Form::list:
        if (e->args.empty()) return {t.integer, 0};
        if (e->args.size() == 1) return arg(0);
        break;
    case Form::construct:
    case Form::convert:
        if (e->args.size() <= 1 && (e->type->numeric() || e->type->tag == Tag::Enum)) {
            if (!execute) return {t.plain(e->type), 0};
            return castConstant(t, at, e->args.empty() ? Literal{t.integer, 0} : arg(0), e->type);
        }
        break;
    case Form::size:
    case Form::align: {
        auto type = e->type ? e->type : expr(e->args[0], frame, false).type;
        const auto cells = unit.cells(type->reference() ? type->sub : type, at.location);
        return {t.natural, e->form == Form::size ? cells : 1};
    }
    case Form::postfix:
    case Form::unary: {
        if (op == "++" || op == "--") return execute ? modify(e, frame) : arg(0);
        auto x = arg(0);
        if (op == "!") return {t.boolean, !truth(at, x)};
        if (!x.type->numeric()) break;
        auto promoted = common(t, x.type, t.integer);
        if (op == "+") return {promoted, x.bits};
        if (op == "-")
            return {promoted, *adventure::vm::evaluate(promoted == t.real ? Op::FNEG : Op::NEG, x.bits)};
        if (op == "~" && promoted != t.real) return {promoted, ~x.bits};
        break;
    }
    case Form::binary: {
        if (op.ends_with('=') && op != "!=" && op != "==" && op != "<=" && op != ">=")
            return execute ? modify(e, frame) : arg(0);
        auto a = arg(0);
        if (op == "&&") return {t.boolean, truth(at, a) && truth(at, arg(1))};
        if (op == "||") return {t.boolean, truth(at, a) || truth(at, arg(1))};
        auto b = arg(1);
        if (op == ",") return b;
        return binary(at, a, b, execute);
    }
    case Form::conditional: {
        bool yes = execute && truth(at, arg(0));
        auto a = expr(e->args[1], frame, yes);
        auto b = expr(e->args[2], frame, execute && !yes);
        auto chosen = yes ? a : b;
        if (a.type == b.type) return chosen;
        if (!a.type->numeric() || !b.type->numeric()) break;
        auto result = common(t, a.type, b.type);
        return execute ? castConstant(t, at, chosen, result) : Literal{result, 0};
    }
    case Form::call:
        return call(e, frame, execute);
    default:
        break;
    }
    fail(at, "not a constant expression");
}

Flow Evaluator::statement(S s, Frame& frame) {
    Step step(*this, s->token);
    auto branch = [&](S body) {
        Frame::Scope scope{frame};
        return statement(body, frame);
    };
    auto test = [&] { return !s->expr || truth(s->token, expr(s->expr, frame)); };
    switch (s->kind) {
    case Stmt::block: {
        Frame::Scope scope{frame};
        for (auto child : s->body)
            if (auto flow = statement(child, frame); flow != Flow::normal) return flow;
        break;
    }
    case Stmt::declarations:
        for (auto& v : s->variables) {
            if (v.flags.internal || v.flags.external || (!v.type->numeric() && v.type->tag != Tag::Auto))
                fail(v.name, "expected an automatic scalar in constant expression");
            frame.locals.push_back({v.name.text, v.type, std::nullopt});
            auto& local = frame.locals.back();
            if (v.init) {
                auto x = expr(v.init, frame);
                if (v.type->tag == Tag::Auto) local.type = t.qualified(x.type, v.type->readOnly);
                local.value = castConstant(t, v.name, x, local.type).bits;
            } else if (v.type->tag == Tag::Auto || v.type->readOnly)
                fail(v.name, "missing initializer");
        }
        break;
    case Stmt::expression:
        if (s->expr) expr(s->expr, frame);
        break;
    case Stmt::ret:
        if (s->expr) frame.result = expr(s->expr, frame);
        return Flow::ret;
    case Stmt::next:
        return Flow::next;
    case Stmt::stop:
        return Flow::stop;
    case Stmt::test:
    case Stmt::switch_: {
        Frame::Scope scope{frame};
        if (s->init) statement(s->init, frame);
        if (s->kind == Stmt::switch_) return switchBody(s->body.front(), frame, expr(s->expr, frame));
        if (s->ifConsteval || test()) return branch(s->body[0]);
        if (s->body.size() == 2) return branch(s->body[1]);
        break;
    }
    case Stmt::loop:
    case Stmt::doWhile: {
        Frame::Scope scope{frame};
        if (s->init) statement(s->init, frame);
        const bool post = s->kind == Stmt::doWhile;
        while (post || test()) {
            auto flow = branch(s->body.front());
            if (flow == Flow::ret) return flow;
            if (flow == Flow::stop) break;
            if (s->update) expr(s->update, frame);
            if (post && !test()) break;
        }
        break;
    }
    case Stmt::assertion:
        if (!test()) fail(s->token, "static assertion failed");
        break;
    case Stmt::range:
        fail(s->token, "range loop in scalar constant expression");
    case Stmt::case_:
        fail(s->token, "unsupported nested case label in constant expression");
    }
    return Flow::normal;
}

Flow Evaluator::switchBody(S body, Frame& frame, Literal key) {
    if (body->kind != Stmt::block || !key.type->integral())
        fail(body->token, "expected an integral switch with a block in constant expression");
    const auto& items = body->body;
    auto start = items.size(), fallback = items.size();
    for (auto i = std::size_t{}; i < items.size(); ++i) {
        for (auto s = items[i]; s->kind == Stmt::case_; s = s->body.front()) {
            if (!s->expr)
                fallback = i;
            else if (run(s->expr).bits == key.bits)
                start = i;
        }
    }
    for (auto i = start == items.size() ? fallback : start; i < items.size(); ++i) {
        auto s = items[i];
        while (s->kind == Stmt::case_)
            s = s->body.front();
        auto flow = statement(s, frame);
        if (flow == Flow::stop) break;
        if (flow != Flow::normal) return flow;
    }
    return Flow::normal;
}
} // namespace

Literal evaluateConstant(Unit& unit, E expr) {
    return Evaluator(unit).run(expr);
}
} // namespace advcc::cpp
