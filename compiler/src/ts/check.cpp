#include "program.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <limits>
#include <numbers>
#include <set>

namespace advcc::ts {
namespace {

class Loader {
    Program& program;
    const CompileOptions& options;
    std::map<std::string, Module*> loaded;
    std::set<std::string> loading;
    std::size_t bytes{};

  public:
    Loader(Program& p, const CompileOptions& opts) : program(p), options(opts) {}
    Module& load(const Source& source) {
        if (auto it = loaded.find(source.name); it != loaded.end()) return *it->second;
        if (!loading.insert(source.name).second) throw Error({source.name}, "cyclic module import");
        if (loading.size() > options.limits.maxIncludeDepth)
            throw Error({source.name}, "module nesting limit exceeded");
        if (source.text.size() > options.limits.maxBytes - bytes)
            throw Error({source.name}, "module byte limit exceeded");
        bytes += source.text.size();
        auto& module = program.modules.emplace_back();
        module.name = source.name;
        parse(module, source, options.limits);
        std::map<std::string, Module*> resolved;
        for (const auto& imp : module.imports) {
            auto& dependency = resolved[imp.path.text];
            if (!dependency) {
                auto path = imp.path.text;
                if (!path.ends_with(".ts")) path += ".ts";
                if (!options.include) fail(imp.path, "no module resolver");
                auto dep = options.include(path, module.name, false);
                if (!dep) fail(imp.path, "cannot find module '" + path + "'");
                dependency = &load(*dep);
            }
            auto type = dependency->types.find(imp.name.text);
            if (type != dependency->types.end() && type->second->exported &&
                type->second->module == dependency) {
                if (!module.types.emplace(imp.local.text, type->second).second)
                    fail(imp.local, "duplicate imported type");
                continue;
            }
            auto fn = dependency->names.find(imp.name.text);
            if (fn == dependency->names.end() || !fn->second->exported || fn->second->module != dependency)
                fail(imp.name, "no export named '" + imp.name.text + "'");
            if (!module.names.emplace(imp.local.text, fn->second).second)
                fail(imp.local, "duplicate import binding");
        }
        loading.erase(module.name);
        loaded.emplace(module.name, &module);
        program.order.push_back(&module);
        return module;
    }
};

Ty common(Ty a, Ty b, const Token& at) {
    if (compatible(a, b)) return b;
    if (compatible(b, a)) return a;
    if (numeric(a) && numeric(b)) {
        if (a == &number || b == &number) return &number;
        fail(at, "mixed signed and unsigned operands require an explicit conversion");
    }
    fail(at, "incompatible operands '" + a->name + "' and '" + b->name + "'");
}

bool literal(const E& expr) {
    return expr->form == Form::number ||
           (expr->form == Form::unary && expr->token.text == "-" && expr->args[0]->form == Form::number);
}

Ty parseNumber(Expression& expr, Ty hint, bool negative = false) {
    std::string text = expr.token.text;
    const auto prefix = std::string_view(text).substr(0, 2);
    int base = prefix == "0x" || prefix == "0X"   ? 16
               : prefix == "0b" || prefix == "0B" ? 2
               : prefix == "0o" || prefix == "0O" ? 8
                                                  : 10;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '_') continue;
        auto digit = [base](char c) {
            return (c >= '0' && c <= '9') ||
                   (base == 16 && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')));
        };
        if (!i || i + 1 == text.size() || !digit(text[i - 1]) || !digit(text[i + 1]))
            fail(expr.token, "invalid numeric separator");
    }
    std::erase(text, '_');
    const char* begin = text.data() + (base == 10 ? 0 : 2);
    const char* end = text.data() + text.size();
    if (base == 10 && (!integer(hint) || text.find_first_of(".eE") != std::string::npos)) {
        double value;
        auto [pos, error] = std::from_chars(begin, end, value);
        if (error != std::errc{} || pos != end) fail(expr.token, "invalid number literal");
        expr.bits = std::bit_cast<Word>(value);
        return &number;
    }
    auto [pos, error] = std::from_chars(begin, end, expr.bits, base);
    if (error != std::errc{} || pos != end || (hint == &i64 && expr.bits > (Word(1) << 63) - !negative))
        fail(expr.token, "invalid or out-of-range integer literal");
    if (integer(hint)) return hint;
    expr.bits = std::bit_cast<Word>(static_cast<double>(expr.bits));
    return &number;
}

class Checker {
    Program& program;
    Module& module;
    Function* fn;
    std::vector<std::map<std::string, Binding*>> scopes;
    unsigned loops{};
    bool callingBase{};
    std::size_t depth;

    Binding* lookup(const Token& at) {
        for (auto i = scopes.rbegin(); i != scopes.rend(); ++i)
            if (auto found = i->find(at.text); found != i->end()) return found->second;
        auto found = module.globals.find(at.text);
        return found == module.globals.end() ? nullptr : found->second;
    }
    void declare(Variable& var, Ty type) {
        if (type == &unit) fail(var.name, "variable cannot have type void");
        bool global = !fn && scopes.empty();
        auto& scope = global ? module.globals : scopes.back();
        auto* binding = &program.bindings.emplace_back(Binding{type, var.immutable, global});
        if (!scope.emplace(var.name.text, binding).second || (global && module.names.contains(var.name.text)))
            fail(var.name, "duplicate binding '" + var.name.text + "'");
        var.binding = binding;
    }
    void writable(const E& lhs) {
        if (lhs->field) {
            if (fn && fn->constructor && lhs->args[0]->binding == fn->receiver.binding &&
                lhs->field->offset >= (fn->owner->type->base ? fn->owner->type->base->cells : 1))
                return;
            if (lhs->field->immutable) fail(lhs->token, "cannot assign to readonly field");
            return;
        }
        if (lhs->form == Form::index) {
            if (lhs->args[0]->type == &stringType) fail(lhs->token, "strings are immutable");
            return;
        }
        if (!lhs->binding) fail(lhs->token, "expected assignable expression");
        if (lhs->binding->immutable) fail(lhs->token, "cannot assign to const binding");
    }

    Ty expr(const E& e, Ty hint = nullptr) {
        if (!e->type) e->type = infer(*e, hint);
        if (hint && hint->tag == Tag::shape) {
            for (auto method : hint->methods) {
                auto slot = e->type->method(method->name.text);
                if (slot == none) continue;
                auto* actual = e->type->methods[slot];
                if (!actual->result) Checker(program, *actual->module, actual, depth + 1).function();
            }
        }
        return e->type;
    }
    Ty infer(Expression& e, Ty hint);
    Ty arithmetic(Expression& e, std::string_view op, Ty lhs, Ty rhs);
    Ty invoke(Expression& e);
    Ty library(Expression& e, std::string_view space);
    Ty arguments(Expression& e, Function& target, std::size_t first);
    bool block(const S& s);
    bool statement(const S& s);
    bool nested(const S& s) {
        scopes.emplace_back();
        bool result = statement(s);
        scopes.pop_back();
        return result;
    }

  public:
    Checker(Program& p, Module& m, Function* f = nullptr, std::size_t level = 0)
        : program(p), module(m), fn(f), depth(level) {}
    void globals() {
        for (auto& s : module.statements)
            statement(s);
    }
    void function();
};

Ty Checker::arithmetic(Expression& e, std::string_view op, Ty lhs, Ty rhs) {
    if (lhs == &stringType || rhs == &stringType) {
        if (lhs != rhs || (!compare(op) && op != "+")) fail(e.token, "expected string operands");
        e.operands = lhs;
        return compare(op) ? &boolean : lhs;
    }
    if (lhs->managed() && rhs->managed() && (op == "==" || op == "!=" || op == "===" || op == "!==")) {
        e.operands = lhs;
        return &boolean;
    }
    Ty type = common(lhs, rhs, e.token);
    if (compare(op)) {
        if (!numeric(type) &&
            !(type == &boolean && op.find('=') != op.npos && op.front() != '<' && op.front() != '>'))
            fail(e.token, "unsupported comparison");
        e.operands = type;
        return &boolean;
    }
    if (!numeric(type)) fail(e.token, "expected numeric operands");
    if (bitwise(op) && type == &number) type = &i64;
    e.operands = type;
    return type;
}

Ty Checker::library(Expression& e, std::string_view space) {
    struct Method {
        std::string_view receiver, key;
        Builtin op;
        Ty result;
        std::size_t lo = 1, hi = 1;
        Ty first = &number;
    };
    static constexpr Method methods[] = {
        {"Math", "abs", Builtin::abs, &number},
        {"Math", "sqrt", Builtin::sqrt, &number},
        {"Math", "trunc", Builtin::trunc, &number},
        {"Math", "ceil", Builtin::ceil, &number},
        {"Math", "floor", Builtin::floor, &number},
        {"Math", "round", Builtin::round, &number},
        {"Math", "min", Builtin::min, &number, 0, none},
        {"Math", "max", Builtin::max, &number, 0, none},
        {"Number", "isNaN", Builtin::nan, &boolean},
        {"Number", "isInteger", Builtin::integer, &boolean},
        {"Number", "isFinite", Builtin::finite, &boolean},
        {"String", "fromCodePoint", Builtin::fromCodePoint, &stringType},
        {"string", "slice", Builtin::slice, &stringType, 0, 2},
        {"string", "substring", Builtin::substring, &stringType, 1, 2},
        {"string", "charAt", Builtin::charAt, &stringType, 0, 1},
        {"string", "charCodeAt", Builtin::charCodeAt, &number, 0, 1},
        {"string", "indexOf", Builtin::indexOf, &number, 1, 2, &stringType},
        {"string", "includes", Builtin::includes, &boolean, 1, 2, &stringType},
        {"string", "startsWith", Builtin::startsWith, &boolean, 1, 2, &stringType},
        {"string", "endsWith", Builtin::endsWith, &boolean, 1, 2, &stringType},
    };
    auto& key = e.args[0]->token;
    for (auto& method : methods) {
        if (space != method.receiver || key.text != method.key) continue;
        auto count = e.args.size() - 1;
        if (count < method.lo || count > method.hi) fail(key, "wrong number of arguments");
        for (std::size_t i = 1; i <= count; ++i) {
            auto expected = i == 1 ? method.first : &number;
            assignable(expr(e.args[i], expected), expected, e.args[i]->token);
        }
        e.builtin = method.op;
        return method.result;
    }
    fail(key, "unknown method '" + key.text + "'");
}

Ty Checker::invoke(Expression& e) {
    const auto& callee = e.args[0];
    if (callee->form == Form::member) {
        const auto& receiver = callee->args.front();
        if (receiver->form == Form::name && !lookup(receiver->token)) {
            auto& name = receiver->token.text;
            if (name == "Math" || name == "String" || name == "Number") return library(e, name);
        }
        if (receiver->form == Form::name && receiver->token.text == "gc" && !lookup(receiver->token) &&
            callee->token.text == "collect") {
            if (e.args.size() != 1) fail(callee->token, "collect takes no arguments");
            e.builtin = Builtin::collect;
            return &u64;
        }
        Ty type;
        if (receiver->form == Form::name && receiver->token.text == "super") {
            if (!fn || !fn->owner || !fn->owner->type->base || callingBase)
                fail(receiver->token, "super requires a derived class");
            type = receiver->type = fn->owner->type->base;
            receiver->binding = fn->receiver.binding;
            e.direct = true;
        } else
            type = expr(receiver);
        if (type == &stringType) return library(e, "string");
        auto index = type->method(callee->token.text);
        if (index != none) {
            e.method = index;
            return arguments(e, *type->methods[index], 1);
        }
        if (type->tag == Tag::array && callee->token.text == "push") {
            for (std::size_t i = 1; i < e.args.size(); ++i) {
                auto& arg = e.args[i];
                assignable(expr(arg, type->element), type->element, arg->token);
            }
            e.builtin = Builtin::arrayPush;
            return &number;
        }
        fail(callee->token, "unknown method '" + callee->token.text + "'");
    }
    if (callee->form != Form::name) fail(callee->token, "expected function name");
    auto& token = callee->token;
    if (token.text == "super") {
        if (!fn || !fn->constructor || !fn->owner->type->base || fn->body->list.front()->expr.get() != &e)
            fail(token, "super() must be the first constructor statement");
        callee->binding = fn->receiver.binding;
        callee->type = fn->owner->type->base;
        e.direct = true;
        callingBase = true;
        auto result = arguments(e, *callee->type->declaration->constructor, 1);
        callingBase = false;
        return result;
    }
    if (lookup(token)) fail(token, "value is not callable");
    if (Ty target = primitive(token.text); target && target != &unit) {
        if (e.args.size() != 2) fail(token, "expected one conversion argument");
        auto from = expr(e.args[1]);
        if (from == &unit || target->managed() || (from->managed() && target != &boolean))
            fail(token, "unsupported conversion");
        return target;
    }
    auto found = module.names.find(token.text);
    if (found == module.names.end()) fail(token, "unknown function '" + token.text + "'");
    return arguments(e, *found->second, 1);
}

Ty Checker::arguments(Expression& e, Function& target, std::size_t first) {
    if (target.params.size() + first != e.args.size()) fail(e.token, "wrong number of arguments");
    for (std::size_t i = 0; i < target.params.size(); ++i) {
        auto type = target.params[i].declared;
        auto arg = e.args[i + first];
        assignable(expr(arg, type), type, arg->token);
    }
    e.callee = &target;
    if (!target.annotation && !target.constructor && target.state != Function::done)
        Checker(program, *target.module, &target, depth + 1).function();
    return target.result;
}

Ty Checker::infer(Expression& e, Ty hint) {
    const auto& op = e.token.text;
    auto& args = e.args;
    switch (e.form) {
    case Form::array: {
        Ty element = hint && hint->tag == Tag::array ? hint->element : nullptr;
        for (auto& arg : args) {
            auto item = expr(arg, element);
            if (!element) element = item;
            assignable(item, element, arg->token);
        }
        if (!element || element == &unit) fail(e.token, "array requires an element type");
        return program.arrayOf(element);
    }
    case Form::object: {
        std::vector<Field> fields;
        std::set<std::string> seen;
        for (std::size_t i = 0; i < e.keys.size(); ++i) {
            const auto& key = e.keys[i];
            if (!seen.insert(key.text).second) fail(key, "duplicate field");
            auto expected = hint ? hint->find(key.text) : nullptr;
            Ty field = expr(args[i], expected ? expected->type : nullptr);
            if (field == &unit) fail(key, "field cannot have type void");
            if (expected) {
                assignable(field, expected->type, key);
                field = expected->type;
            }
            fields.push_back({key.text, field, false, 0});
        }
        return program.literal(std::move(fields));
    }
    case Form::member: {
        if (args[0]->form == Form::name && args[0]->token.text == "Math" && !lookup(args[0]->token)) {
            double constant;
            if (op == "PI")
                constant = std::numbers::pi;
            else if (op == "E")
                constant = std::numbers::e;
            else if (op == "SQRT2")
                constant = std::numbers::sqrt2;
            else
                fail(e.token, "unknown Math property");
            e.form = Form::number;
            e.bits = std::bit_cast<Word>(constant);
            return &number;
        }
        auto type = expr(args[0]);
        if ((type->tag == Tag::array || type == &stringType) && op == "length") {
            e.builtin = Builtin::arrayLength;
            return &number;
        }
        e.field = type->find(op);
        if (!e.field) fail(e.token, "no property '" + op + "' on '" + type->name + "'");
        return e.field->type;
    }
    case Form::index: {
        auto type = expr(args[0]);
        if (type->tag != Tag::array && type != &stringType) fail(e.token, "expected array or string");
        if (!numeric(expr(args[1]))) fail(e.token, "expected numeric array index");
        return type == &stringType ? type : type->element;
    }
    case Form::construct: {
        auto t = program.resolve(module, e.annotation);
        if (t->tag == Tag::record && t->declaration) {
            arguments(e, *t->declaration->constructor, 0);
            return t;
        }
        if (t->tag != Tag::array || args.size() > 1) fail(e.token, "expected new Array<T>(length)");
        if (!args.empty()) {
            if (!numeric(expr(args[0]))) fail(e.token, "expected array length");
            if (t->element->managed()) fail(e.token, "cannot fabricate non-null elements");
        }
        return t;
    }
    case Form::number:
        return parseNumber(e, hint);
    case Form::string:
        e.characters = decodeString(e.token);
        return &stringType;
    case Form::boolean:
        e.bits = op == "true" ? ~Word(0) : 0;
        return &boolean;
    case Form::name:
        if (callingBase && op == "this") fail(e.token, "cannot use this before calling super()");
        e.binding = lookup(e.token);
        if (!e.binding && (op == "Infinity" || op == "NaN")) {
            e.form = Form::number;
            e.bits = std::bit_cast<Word>(op == "Infinity" ? std::numeric_limits<double>::infinity()
                                                          : std::numeric_limits<double>::quiet_NaN());
            return &number;
        }
        if (!e.binding) fail(e.token, "unknown binding '" + op + "'");
        return e.binding->type;
    case Form::postfix:
    case Form::unary: {
        Ty t;
        if (op == "-" && args[0]->form == Form::number)
            t = args[0]->type = parseNumber(*args[0], hint, true);
        else
            t = expr(args[0], hint);
        if (op == "!" && t != &unit) return &boolean;
        if (!numeric(t)) fail(e.token, "expected a number");
        if (op == "++" || op == "--") writable(args[0]);
        if (op == "~" && t == &number) return &i64;
        return t;
    }
    case Form::assign: {
        auto lhs = expr(args[0]);
        writable(args[0]);
        auto rhs = expr(args[1], lhs);
        if (op != "=") rhs = arithmetic(e, std::string_view(op).substr(0, op.size() - 1), lhs, rhs);
        assignable(rhs, lhs, e.token);
        return lhs;
    }
    case Form::binary: {
        if (op == "&&" || op == "||") {
            auto left = expr(args[0], hint);
            auto right = expr(args[1], left);
            if (left == &unit || left != right)
                fail(e.token, "logical operands must have the same non-void type");
            return left;
        }
        if (op == "??") fail(e.token, "expected nullable operand");
        Ty first = literal(args[0]) && !literal(args[1]) ? expr(args[1], hint) : hint;
        auto left = expr(args[0], first);
        auto right = expr(args[1], left);
        return arithmetic(e, op, left, right);
    }
    case Form::conditional: {
        if (expr(args[0]) == &unit) fail(e.token, "expected condition");
        auto yes = expr(args[1], hint);
        auto no = expr(args[2], hint ? hint : yes);
        if (yes == &unit || no == &unit) fail(e.token, "conditional expression requires values");
        if (hint && compatible(yes, hint) && compatible(no, hint)) return hint;
        return common(yes, no, e.token);
    }
    case Form::call:
        return invoke(e);
    case Form::cast: {
        auto t = program.resolve(module, e.annotation);
        assignable(expr(args[0], t), t, e.token);
        return t;
    }
    default:
        fail(e.token, "unsupported TS expression");
    }
}

bool Checker::block(const S& s) {
    bool returns = false;
    for (auto& item : s->list)
        returns |= statement(item);
    return returns;
}

bool Checker::statement(const S& s) {
    if (!s) return false;
    switch (s->form) {
    case Stmt::block: {
        scopes.emplace_back();
        auto returns = block(s);
        scopes.pop_back();
        return returns;
    }
    case Stmt::declaration: {
        auto& var = s->var;
        Ty t = var.annotation ? program.resolve(module, var.annotation) : nullptr;
        auto value = expr(var.value, t);
        if (t) assignable(value, t, var.name);
        declare(var, t ? t : value);
        break;
    }
    case Stmt::return_: {
        if (!fn) fail(s->token, "return outside function");
        auto result = s->expr ? expr(s->expr, fn->result) : &unit;
        if (!fn->result) fn->result = result;
        assignable(result, fn->result, s->token);
        return true;
    }
    case Stmt::expression:
        expr(s->expr);
        break;
    case Stmt::if_: {
        if (expr(s->expr) == &unit) fail(s->token, "expected condition");
        bool yes = nested(s->body);
        bool no = s->alternate && nested(s->alternate);
        return yes && no;
    }
    case Stmt::break_:
    case Stmt::continue_:
        if (!loops) fail(s->token, "loop control outside loop");
        break;
    case Stmt::for_:
    case Stmt::while_:
    case Stmt::do_:
        scopes.emplace_back();
        statement(s->init);
        if (s->expr && expr(s->expr) == &unit) fail(s->token, "expected condition");
        if (s->step) expr(s->step);
        ++loops;
        nested(s->body);
        --loops;
        scopes.pop_back();
        break;
    case Stmt::empty:
        break;
    }
    return false;
}

void Checker::function() {
    if (fn->state == Function::done) return;
    if (fn->state == Function::active) fail(fn->name, "recursive function requires a return type");
    if (depth > 96) fail(fn->name, "return type inference limit exceeded");
    fn->state = Function::active;
    scopes.emplace_back();
    if (fn->owner) {
        fn->receiver.name = fn->name;
        fn->receiver.name.text = "this";
        fn->receiver.immutable = true;
        declare(fn->receiver, fn->owner->type);
    }
    for (auto& param : fn->params)
        declare(param, param.declared);
    if (!block(fn->body) && fn->result && fn->result != &unit)
        fail(fn->name, "function may fall through without returning a value");
    if (!fn->result) fn->result = &unit;
    fn->state = Function::done;
}
} // namespace

void check(Program& program) {
    for (auto* module : program.order) {
        for (auto& record : module->records) {
            Tag tag = record.isInterface ? Tag::shape : Tag::record;
            record.type = &program.types.emplace_back(Type{tag, ir::Type::pointer, record.name.text});
            record.type->declaration = &record;
        }
    }
    for (auto* module : program.order) {
        for (auto& fn : module->functions) {
            if (fn.annotation) fn.result = program.resolve(*module, fn.annotation);
            if (fn.constructor) fn.result = &unit;
            for (auto& param : fn.params) {
                param.declared = program.resolve(*module, param.annotation);
                if (param.declared == &unit) fail(param.name, "parameter cannot have type void");
            }
        }
    }
    for (auto* module : program.order)
        for (auto& record : module->records)
            program.declare(record);
    for (auto* module : program.order) {
        Checker(program, *module).globals();
        for (auto& fn : module->functions)
            if (fn.body) Checker(program, *module, &fn).function();
        for (auto& record : module->records)
            program.checkContracts(record);
    }
}

Object compileObject(Source source, const CompileOptions& options) {
    Program program;
    Loader(program, options).load(source);
    check(program);
    return lower(program);
}
} // namespace advcc::ts
