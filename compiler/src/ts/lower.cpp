#include "program.hpp"

#include <algorithm>
#include <bit>

namespace advcc::ts {
namespace {
using ir::Kind;
using ir::Op;
using Cell = ir::Type;

struct Value {
    Ty type;
    Id id;
};

class Emitter {
    Object& object;
    ir::Function& f;
    Id block = 0;
    Id leave = none, next = none;
    Ty result;

    Id constant(Word word, Cell type = Cell::u64) { return f.constant(block, word, type); }
    Id compute(Op op, Cell type, std::initializer_list<Id> args) { return f.compute(block, op, type, args); }
    Id address(const Binding& b) {
        return f.emit(block, {b.global ? Kind::global : Kind::local, Cell::pointer, b.slot});
    }
    Id read(Id address, Cell type) { return f.emit(block, {Kind::load, type, 0, {address}}); }
    void write(Id address, Id value) { f.emit(block, {Kind::store, Cell::unit, 0, {address, value}}); }
    void bind(Binding& b, Id value) {
        if (!b.global) {
            b.slot = f.locals++;
            f.scalars.push_back(b.slot);
        }
        write(address(b), value);
    }
    void jump(Id to) {
        if (block != none) f.jump(block, to);
    }
    Id truth(Value value) {
        if (value.type == &boolean) return value.id;
        // Both signs of zero and all NaNs are false in numeric conditions.
        if (value.type == &number) {
            auto isZero = compute(Op::FEQ, Cell::mask, {value.id, constant(0, Cell::f64)});
            auto ordered = compute(Op::FEQ, Cell::mask, {value.id, value.id});
            return compute(Op::AND, Cell::mask, {compute(Op::NOT, Cell::mask, {isZero}), ordered});
        }
        return compute(Op::NE, Cell::mask, {value.id, constant(0)});
    }
    Id convert(Value value, Ty to);
    Value binary(std::string_view op, Value lhs, Value rhs, Ty type);
    Value select(const Expression& e);
    Value expr(const E& expression);
    void statement(const S& s);

  public:
    Emitter(Object& object, Id id, Ty result)
        : object(object), f(object.module.functions[id]), result(result) {}
    void emit(Function& fn) {
        auto params = f.blocks[0].parameters;
        for (std::size_t i = 0; i < params.size(); ++i)
            bind(*fn.params[i].binding, params[i]);
        statement(fn.body);
        if (block != none) f.ret(block);
    }
    void initialize(const Program& program) {
        for (auto* module : program.order)
            for (auto& s : module->statements)
                statement(s);
        f.ret(block);
    }
};

Id Emitter::convert(Value value, Ty to) {
    if (value.type == to) return value.id;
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
        auto value = convert(operand ? expr(operand) : condition, e.type);
        f.jump(block, join, {value});
    };
    if (e.form == Form::conditional) {
        arm(yes, e.args[1]);
        arm(no, e.args[2]);
    } else {
        arm(yes, e.token.text == "&&" ? e.args[1] : nullptr);
        arm(no, e.token.text == "||" ? e.args[1] : nullptr);
    }
    block = join;
    return {e.type, f.parameter(join, e.type->abi)};
}

Value Emitter::expr(const E& expression) {
    const auto& e = *expression;
    const auto& args = e.args;
    const auto& op = e.token.text;
    Ty type = e.type;
    switch (e.form) {
    case Form::name:
        return {type, read(address(*e.binding), type->abi)};
    case Form::number:
    case Form::boolean:
        return {type, constant(e.bits, type->abi)};
    case Form::unary:
    case Form::postfix: {
        auto operand = expr(args[0]);
        if (op == "++" || op == "--") {
            Value one{type, constant(type == &number ? std::bit_cast<Word>(1.0) : 1, type->abi)};
            auto updated = binary(op.substr(0, 1), operand, one, type);
            write(address(*args[0]->binding), updated.id);
            return e.form == Form::postfix ? operand : updated;
        }
        if (op == "!") return {type, compute(Op::NOT, Cell::mask, {truth(operand)})};
        if (op == "+") return operand;
        Op code = op == "~" ? Op::NOT : type == &number ? Op::FNEG : Op::NEG;
        return {type, compute(code, type->abi, {convert(operand, type)})};
    }
    case Form::assign: {
        auto target = address(*args[0]->binding);
        Id value;
        if (op == "=")
            value = convert(expr(args[1]), type);
        else {
            Value old{type, read(target, type->abi)};
            auto rhs = expr(args[1]);
            value = convert(binary(op.substr(0, op.size() - 1), old, rhs, e.operands), type);
        }
        write(target, value);
        return {type, value};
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
        return {type, convert(expr(args[0]), type)};
    case Form::call: {
        if (!e.callee) return {type, convert(expr(args[1]), type)};
        std::vector<Id> inputs;
        for (std::size_t i = 0; i < e.callee->params.size(); ++i)
            inputs.push_back(convert(expr(args[i + 1]), e.callee->params[i].binding->type));
        return {type, f.emit(block, {Kind::call, type->abi, e.callee->id, std::move(inputs)})};
    }
    default:
        fail(e.token, "unhandled TS expression");
    }
}

void Emitter::statement(const S& s) {
    if (!s || block == none) return;
    switch (s->form) {
    case Stmt::empty:
        break;
    case Stmt::block:
        for (auto& item : s->list)
            statement(item);
        break;
    case Stmt::declaration:
        bind(*s->var.binding, convert(expr(s->var.value), s->var.binding->type));
        break;
    case Stmt::expression:
        expr(s->expr);
        break;
    case Stmt::return_: {
        Id value = none;
        if (s->expr) {
            auto arg = expr(s->expr);
            if (result != &unit) value = convert(arg, result);
        }
        f.ret(block, value);
        block = none;
        break;
    }
    case Stmt::break_:
    case Stmt::continue_:
        jump(s->form == Stmt::break_ ? leave : next);
        block = none;
        break;
    case Stmt::if_: {
        auto condition = truth(expr(s->expr));
        auto yes = f.addBlock(), no = f.addBlock();
        f.branch(block, condition, {yes}, {no});
        block = yes;
        statement(s->body);
        auto tail = block;
        block = no;
        statement(s->alternate);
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
        statement(s->init);
        auto head = f.addBlock(), body = f.addBlock(), exit = f.addBlock();
        auto step = s->step ? f.addBlock() : head;
        auto [outerLeave, outerNext] = std::pair{leave, next};
        leave = exit;
        next = step;
        jump(s->form == Stmt::do_ ? body : head);
        block = head;
        if (s->expr) {
            auto test = truth(expr(s->expr));
            f.branch(block, test, {body}, {exit});
        } else
            jump(body);
        block = body;
        statement(s->body);
        jump(step);
        if (s->step) {
            block = step;
            expr(s->step);
            jump(head);
        }
        block = exit;
        leave = outerLeave;
        next = outerNext;
        break;
    }
    }
}
} // namespace

Object lower(Program& program) {
    Object out;
    auto& m = out.module;
    out.name = program.modules.front().name;
    for (auto& b : program.bindings) {
        if (!b.global) continue;
        b.slot = Id(m.globals.size()) + 1;
        m.globals.push_back(0);
    }
    bool initialized = false;
    for (auto* module : program.order) {
        initialized |= !module->statements.empty();
        for (auto& fn : module->functions) {
            fn.id = Id(m.functions.size());
            auto& f = m.functions.emplace_back(fn.name.text, fn.result->abi);
            for (auto& param : fn.params)
                f.parameter(0, param.binding->type->abi);
            if (module == &program.modules.front())
                out.symbols.push_back({fn.name.text, SymbolKind::function, fn.id, 0, "$advts.v1"});
        }
    }
    if (initialized) {
        auto id = Id(m.functions.size());
        m.functions.emplace_back("$ts.init");
        out.initializers.push_back({id});
        Emitter(out, id, &unit).initialize(program);
    }
    for (auto* module : program.order)
        for (auto& fn : module->functions)
            Emitter(out, fn.id, fn.result).emit(fn);
    return out;
}
} // namespace advcc::ts
