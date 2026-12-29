#include "emitter.hpp"

#include <bit>

namespace advcc::ts {
void Emitter::emit(Function& fn) {
    owner = &fn;
    auto params = f.blocks[0].parameters;
    Id i = 0;
    if (fn.result->pair()) secondResult = params[i++];
    if (fn.lambda) environment = params[i++];
    if (fn.owner) bind(*fn.receiver.binding, {fn.owner->type, params[i++]});
    for (auto& parameter : fn.params) {
        auto& b = *parameter.binding;
        auto value = params[i++];
        bind(b, {b.type, value, b.type->pair() ? params[i++] : none});
    }
    statement(fn.body);
    if (block != none) f.ret(block);
    frame();
}

void Emitter::initialize(const Program& program) {
    for (auto* module : program.order)
        for (auto& s : module->statements)
            statement(s);
    f.ret(block);
    frame(layouts.globalRoots);
}

Id Emitter::truth(Value value) {
    if (value.type == &boolean) return value.id;
    if (value.type == &stringType) value = {&u64, read(value.id, Cell::u64)};
    // Both signs of zero and all NaNs are false in numeric conditions.
    if (value.type == &number) {
        auto isZero = compute(Op::FEQ, Cell::mask, {value.id, constant(0, Cell::f64)});
        auto ordered = compute(Op::FEQ, Cell::mask, {value.id, value.id});
        return compute(Op::AND, Cell::mask, {compute(Op::NOT, Cell::mask, {isZero}), ordered});
    }
    return compute(Op::NE, Cell::mask, {value.id, constant(0)});
}

Id Emitter::convert(Value value, Ty to) {
    if (value.type == to || (value.type->managed() && to->managed())) return value.id;
    if (to == &boolean) return truth(value);
    if (value.type == &boolean) value = {&i64, compute(Op::NEG, Cell::i64, {value.id})};
    if (value.type == to) return value.id;
    Op op = Op::MOV;
    if (to == &number)
        op = value.type == &i64 ? Op::I2F : Op::U2F;
    else if (value.type == &number)
        op = to == &i64 ? Op::F2I : Op::F2U;
    return compute(op, to->abi, {value.id});
}

Value Emitter::binary(std::string_view op, Value lhs, Value rhs, Ty type) {
    Id a = convert(lhs, type);
    Id b = convert(rhs, type);
    bool fp = type == &number, sign = type == &i64;
    if (fp && op == "%") return {&number, invoke(Service::remainder, {a, b})};
    if (type == &stringType) {
        if (op == "+") return {&stringType, invoke(Service::concat, {a, b})};
        a = invoke(Service::compare, {a, b});
        b = constant(1);
    }
    Op code;
    if (compare(op)) {
        if (op == ">" || op == ">=") std::swap(a, b);
        if (op == "<" || op == ">")
            code = fp ? Op::FLT : sign ? Op::SLT : Op::ULT;
        else if (op == "<=" || op == ">=")
            code = fp ? Op::FLE : sign ? Op::SLE : Op::ULE;
        else
            code = fp ? Op::FEQ : Op::EQ;
        auto test = compute(code, Cell::mask, {a, b});
        if (op == "!=" || op == "!==") test = compute(Op::NOT, Cell::mask, {test});
        return {&boolean, test};
    }
    if (op == "+")
        code = fp ? Op::FADD : Op::ADD;
    else if (op == "-")
        code = fp ? Op::FSUB : Op::SUB;
    else if (op == "*")
        code = fp ? Op::FMUL : Op::MUL;
    else if (op == "/")
        code = fp ? Op::FDIV : sign ? Op::SDIV : Op::UDIV;
    else if (op == "%")
        code = sign ? Op::SREM : Op::UREM;
    else if (op == "&")
        code = Op::AND;
    else if (op == "|")
        code = Op::OR;
    else if (op == "^")
        code = Op::XOR;
    else if (op == "<<")
        code = Op::SHL;
    else if (op == ">>")
        code = sign ? Op::SAR : Op::SHR;
    else if (op == ">>>")
        code = Op::SHR;
    else
        throw std::logic_error("unhandled binary operator");
    return {type, compute(code, type->abi, {a, b})};
}

// The unselected arm can have side effects or fail. Let the common optimizer
// decide whether a branch can safely become a single SEL instruction.
Value Emitter::select(const Expression& e) {
    auto condition = expr(e.args[0]);
    auto yes = f.addBlock(), no = f.addBlock(), join = f.addBlock();
    f.branch(block, truth(condition), {yes}, {no});
    auto arm = [&](Id start, const E& operand) {
        block = start;
        auto mark = roots;
        auto value = adapt(operand ? expr(operand) : condition, e.type);
        release(mark);
        std::vector<Id> values{value.id};
        if (e.type->pair()) values.push_back(value.extra);
        f.jump(block, join, std::move(values));
    };
    if (e.form == Form::conditional) {
        arm(yes, e.args[1]);
        arm(no, e.args[2]);
    } else {
        arm(yes, e.token.text == "&&" ? e.args[1] : nullptr);
        arm(no, e.token.text == "||" ? e.args[1] : nullptr);
    }
    block = join;
    return {e.type, f.parameter(join, e.type->abi), e.type->pair() ? f.parameter(join, Cell::pointer) : none};
}

Value Emitter::expr(const E& expression) {
    Id mark = roots;
    auto value = evaluate(*expression);
    // Nested expressions are roots until the parent has consumed them.
    // Never keep a raw pointer to an array buffer across a call.
    if (value.type->managed()) {
        Id old = roots;
        roots = mark;
        protect(value.id);
        if (old > roots) {
            roots = old;
            release(mark + 1);
        }
    } else
        release(mark);
    return value;
}

Value Emitter::completed(const E& expression) {
    Id mark = roots;
    auto value = expr(expression);
    release(mark);
    return value;
}

Value Emitter::evaluate(const Expression& e) {
    const auto& args = e.args;
    const auto& op = e.token.text;
    Ty type = e.type;
    switch (e.form) {
    case Form::closure:
        return makeClosure(e);
    case Form::object:
        return makeObject(e);
    case Form::construct:
        if (e.callee) return construct(e);
        [[fallthrough]];
    case Form::array:
        return makeArray(e);
    case Form::member:
        if (e.builtin == Builtin::arrayLength) {
            auto receiver = expr(args[0]);
            return {type, compute(Op::U2F, Cell::f64, {read(receiver.id, Cell::u64)})};
        }
        [[fallthrough]];
    case Form::name:
    case Form::index:
        if (e.form == Form::index && args[0]->type->tag == Tag::array && args[0]->type->pair()) {
            auto array = expr(args[0]);
            auto at = index(expr(args[1]));
            return arrayRead(array, at);
        }
        if (e.form == Form::index && args[0]->type == &stringType) {
            auto text = expr(args[0]);
            auto i = index(expr(args[1]));
            guard(compute(Op::ULT, Cell::mask, {i, read(text.id, Cell::u64)}), 17);
            auto at = compute(Op::U2F, Cell::f64, {i});
            return {type, invoke(Service::slice, {text.id, at, at, constant(2)})};
        }
        return load(place(e));
    case Form::string:
        return {type, slot(true, layouts.string(e.characters))};
    case Form::number:
    case Form::boolean:
        return {type, constant(e.bits, type->abi)};
    case Form::unary:
    case Form::postfix: {
        if (op == "++" || op == "--") {
            auto target = place(*args[0]);
            auto operand = load(target);
            Value one{type, constant(type == &number ? std::bit_cast<Word>(1.0) : 1, type->abi)};
            auto updated = binary(op.substr(0, 1), operand, one, type);
            store(target, updated);
            return e.form == Form::postfix ? operand : updated;
        }
        auto operand = expr(args[0]);
        if (op == "!") return {type, compute(Op::NOT, Cell::mask, {truth(operand)})};
        if (op == "+") return operand;
        Op code = op == "~" ? Op::NOT : type == &number ? Op::FNEG : Op::NEG;
        return {type, compute(code, type->abi, {convert(operand, type)})};
    }
    case Form::assign: {
        auto target = place(*args[0]);
        if (op == "=") {
            auto value = adapt(expr(args[1]), type);
            store(target, value);
            return value;
        }
        auto old = load(target);
        if (old.type->managed()) protect(old.id);
        auto rhs = expr(args[1]);
        auto value = adapt(binary(op.substr(0, op.size() - 1), old, rhs, e.operands), type);
        store(target, value);
        return value;
    }
    case Form::binary: {
        if (op == "||" || op == "&&") return select(e);
        auto lhs = expr(args[0]);
        auto rhs = expr(args[1]);
        return binary(op, lhs, rhs, e.operands);
    }
    case Form::conditional:
        return select(e);
    case Form::cast:
        return adapt(expr(args[0]), type);
    case Form::call:
        return call(e);
    default:
        fail(e.token, "unhandled TS expression");
    }
}

void Emitter::scoped(const S& s) {
    Id mark = roots;
    statement(s);
    release(mark);
}

void Emitter::statement(const S& s) {
    if (!s || block == none) return;
    switch (s->form) {
    case Stmt::empty:
        break;
    case Stmt::block: {
        Id mark = roots;
        for (auto& item : s->list)
            statement(item);
        release(mark);
        break;
    }
    case Stmt::declaration:
        bind(*s->var.binding, completed(s->var.value));
        break;
    case Stmt::expression:
        completed(s->expr);
        break;
    case Stmt::return_: {
        Id value = none;
        if (s->expr) {
            auto arg = expr(s->expr);
            if (result != &unit) {
                auto converted = adapt(arg, result);
                if (result->pair()) write(secondResult, converted.extra);
                value = converted.id;
            }
        }
        f.ret(block, value);
        block = none;
        break;
    }
    case Stmt::break_:
    case Stmt::continue_:
        release(loopRoots);
        jump(s->form == Stmt::break_ ? leave : next);
        block = none;
        break;
    case Stmt::if_: {
        auto condition = truth(completed(s->expr));
        auto yes = f.addBlock(), no = f.addBlock();
        f.branch(block, condition, {yes}, {no});
        block = yes;
        scoped(s->body);
        auto tail = block;
        block = no;
        scoped(s->alternate);
        if (block == none)
            block = tail;
        else if (tail != none) {
            auto end = f.addBlock();
            jump(end);
            f.jump(tail, end);
            block = end;
        }
        break;
    }
    case Stmt::while_:
    case Stmt::do_:
    case Stmt::for_: {
        Id mark = roots;
        statement(s->init);
        Id oldLoopRoots = std::exchange(loopRoots, roots);
        auto head = f.addBlock(), body = f.addBlock(), exit = f.addBlock();
        auto counter = s->init && s->init->form == Stmt::declaration ? s->init->var.binding : nullptr;
        bool copyCounter = counter && counter->captured && !counter->immutable;
        auto step = s->step || copyCounter ? f.addBlock() : head;
        auto [outerLeave, outerNext] = std::pair{leave, next};
        leave = exit;
        next = step;
        jump(s->form == Stmt::do_ ? body : head);
        block = head;
        if (s->expr) {
            auto test = truth(completed(s->expr));
            f.branch(block, test, {body}, {exit});
        } else
            jump(body);
        block = body;
        scoped(s->body);
        jump(step);
        if (step != head) {
            block = step;
            // Each iteration of a captured let gets its own lexical binding,
            // including the increment expression of the next iteration.
            if (copyCounter) replaceBox(*counter, load(binding(*counter)));
            if (s->step) completed(s->step);
            jump(head);
        }
        block = exit;
        leave = outerLeave;
        next = outerNext;
        loopRoots = oldLoopRoots;
        release(mark);
        break;
    }
    }
}

Object lower(Program& program) {
    Object out;
    auto& m = out.module;
    out.name = program.modules.front().name;
    Id globalRoots = 0;
    for (auto& b : program.bindings)
        if (b.global && b.type->managed()) b.slot = 3 + globalRoots++;
    if (globalRoots) m.globals.resize(2 + globalRoots);
    auto cell = [&] {
        m.globals.push_back(0);
        return Id(m.globals.size());
    };
    for (auto& b : program.bindings) {
        if (!b.global) continue;
        if (!b.type->managed()) b.slot = cell();
        if (b.type->pair()) b.extra = cell();
    }
    bool initialized = false;
    for (auto* module : program.order) {
        initialized |= !module->statements.empty();
        for (auto& fn : module->functions) {
            if (!fn.body) continue;
            fn.id = Id(m.functions.size());
            auto label = fn.owner ? fn.owner->name.text + "." + fn.name.text : fn.name.text;
            auto& f = m.functions.emplace_back(label, fn.result->abi);
            bool scalar = !fn.owner && !fn.lambda && !fn.result->managed();
            if (fn.result->pair()) f.parameter(0, Cell::pointer);
            if (fn.owner || fn.lambda) f.parameter(0, Cell::pointer);
            for (auto& param : fn.params) {
                auto type = param.binding->type;
                f.parameter(0, type->abi);
                if (type->pair()) f.parameter(0, Cell::pointer);
                scalar &= !type->managed();
            }
            // Managed values never enter through the host's untyped argument list.
            if (scalar && module == &program.modules.front())
                out.symbols.push_back({fn.name.text, SymbolKind::function, fn.id, 0, "$advts.v1"});
        }
    }
    for (auto* module : program.order)
        for (auto& fn : module->functions)
            if (fn.escapes) namedClosure(out, fn);
    if (initialized) {
        out.initializers.push_back({Id(m.functions.size())});
        m.functions.emplace_back("$ts.init");
    }
    Layouts layouts(out);
    layouts.globalRoots = globalRoots;
    if (initialized) Emitter(layouts, out.initializers.front().function, &unit).initialize(program);
    for (auto* module : program.order)
        for (auto& fn : module->functions)
            if (fn.body) Emitter(layouts, fn.id, fn.result).emit(fn);
    layouts.finish();
    return out;
}
} // namespace advcc::ts
