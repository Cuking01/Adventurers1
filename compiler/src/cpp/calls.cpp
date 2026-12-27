#include "generator.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
void addParameters(ir::Function& f, Ty type) {
    if (type->sub->object()) f.parameter(0, ir::Type::pointer); // hidden result object
    for (auto param : type->parameters)
        f.parameter(0, wordType(param));
}

bool matches(const ir::System& host, Ty fn) {
    if (fn->parameters.size() != host.arguments.size() || fn->sub->object() ||
        wordType(fn->sub) != host.result)
        return false;
    for (std::size_t i = 0; i < host.arguments.size(); ++i)
        if (wordType(fn->parameters[i]) != host.arguments[i]) return false;
    return true;
}
} // namespace

void Translation::declare(Function& f) {
    auto& m = result.module;
    auto& group = functions[f.name.text];
    Callable* symbol = nullptr;
    for (auto& c : group) {
        if (c.syntax->type->parameters != f.type->parameters) continue;
        if (c.syntax->type != f.type) fail(f.name, "conflicting function return type");
        if (f.body && c.syntax->body) fail(f.name, "function redefinition");
        for (std::size_t i = 0; i < f.parameters.size(); ++i) {
            auto& existing = c.syntax->parameters[i];
            auto& fresh = f.parameters[i];
            if (fresh.init && existing.init) fail(fresh.name, "repeated default argument");
            if (!fresh.init)
                fresh.init = existing.init;
            else
                existing.init = fresh.init;
        }
        if (!f.body) return;
        symbol = &c;
        break;
    }
    if (!symbol) symbol = &group.emplace_back(&f);
    if (f.type->sub->tag == Tag::Auto) fail(f.name, "a deduced return type requires a trailing type");
    symbol->syntax = &f;
    for (Id i = 0; i < m.systems.size(); ++i) {
        if (m.systems[i].name != f.name.text) continue;
        if (f.body || !matches(m.systems[i], f.type)) fail(f.name, "conflicting host function declaration");
        symbol->id = i;
        symbol->system = true;
        return;
    }
    if (!f.body) return;
    symbol->id = Id(m.functions.size());
    auto& fn =
        m.functions.emplace_back(f.name.text, f.type->sub->object() ? ir::Type::unit : wordType(f.type->sub));
    addParameters(fn, f.type);
}

Callable Generator::select(const Token& name, const std::vector<Value>& args) {
    auto& group = tx.functions.at(name.text);
    const Callable* best = nullptr;
    bool ambiguous = false;
    int bestCost = 0;
    for (auto& target : group) {
        const auto& params = target.syntax->parameters;
        if (params.size() < args.size()) continue;
        bool ok = true;
        for (auto i = args.size(); i < params.size(); ++i)
            if (!params[i].init) ok = false;
        int cost = 0;
        for (std::size_t i = 0; ok && i < args.size(); ++i) {
            auto from = args[i].type;
            auto to = params[i].type;
            if (to->reference()) {
                if (to->tag == Tag::Reference && !to->sub->readOnly && (!args[i].place || from->readOnly))
                    ok = false;
                to = to->sub;
                if (to->readOnly && !from->readOnly) ++cost;
            } else {
                if (from->tag == Tag::Array) from = t.pointer(from->sub);
                if (from->tag == Tag::Function) from = t.pointer(from);
            }
            if (t.plain(from) == t.plain(to)) continue;
            if (from->numeric() && to->numeric())
                cost += (from == t.boolean || from == t.character) && to == t.integer ? 2 : 3;
            else if (to->pointer() && (from->pointer() || from == t.null || from->integral()))
                cost += 3;
            else if (to == t.boolean && from->pointer())
                cost += 3;
            else
                ok = false;
        }
        if (!ok) continue;
        if (!best || cost < bestCost) {
            best = &target;
            bestCost = cost;
            ambiguous = false;
        } else if (cost == bestCost)
            ambiguous = true;
    }
    if (!best || ambiguous)
        fail(name, (ambiguous ? "ambiguous call to '" : "no matching call to '") + name.text + "'");
    if (best->id == none) fail(name, "no definition for function '" + name.text + "'");
    return *best;
}

Value Generator::invoke(const Token& at, Ty signature, ir::Kind kind, Id id, const std::vector<Value>& args) {
    if (signature->parameters.size() != args.size()) fail(at, "wrong number of arguments");
    auto type = signature->sub;
    std::vector<Id> inputs;
    if (kind == ir::Kind::callIndirect) inputs.push_back(id);
    Id object = none;
    if (type->object()) {
        object = temporary(type, at);
        inputs.push_back(object);
    }
    for (std::size_t i = 0; i < args.size(); ++i) {
        Ty param = signature->parameters[i];
        inputs.push_back(param->reference() ? bind(args[i], param, at) : convert(args[i], param, at).id);
    }
    auto result = f.emit(block, {kind, type->object() ? ir::Type::unit : wordType(type),
                                 kind == ir::Kind::callIndirect ? 0 : id, std::move(inputs)});
    if (type->object()) return {type, object};
    if (type->reference()) return {type->sub, result, true};
    return {t.plain(type), type == t.unit ? none : result};
}

Value Generator::call(E e) {
    E callee = e->args[0];
    const auto& at = callee->token;
    auto candidates = tx.functions.find(at.text);
    bool direct = callee->form == Form::name && candidates != tx.functions.end() &&
                  std::ranges::none_of(scopes, [&](const auto& scope) { return scope.contains(at.text); });
    Ty signature = nullptr;
    Id pointer = none;
    if (!direct) {
        auto fn = rvalue(callee);
        if (!fn.type->pointer() || fn.type->sub->tag != Tag::Function) fail(at, "expression is not callable");
        signature = fn.type->sub;
        pointer = fn.id;
    } else if (candidates->second.size() == 1)
        signature = candidates->second.front().syntax->type;
    std::vector<Value> args;
    for (std::size_t i = 1; i < e->args.size(); ++i) {
        auto x = eval(e->args[i]);
        // Capture by-value arguments before evaluating the next expression.
        if (signature && i <= signature->parameters.size() && !signature->parameters[i - 1]->reference())
            x = read(x, e->args[i]->token);
        args.push_back(x);
    }
    if (!direct) return invoke(at, signature, ir::Kind::callIndirect, pointer, args);
    auto target = select(at, args);
    const auto& fun = *target.syntax;
    for (auto i = args.size(); i < fun.parameters.size(); ++i)
        args.push_back(eval(fun.parameters[i].init));
    return invoke(at, fun.type, target.system ? ir::Kind::system : ir::Kind::call, target.id, args);
}

ir::Function Generator::body(const Function& fun) {
    addParameters(f, fun.type);
    const auto params = f.blocks[0].parameters;
    std::size_t index = 0;
    if (result->object()) returnAddress = params[index++];
    for (const auto& var : fun.parameters) {
        Id arg = params[index++];
        if (var.type->reference())
            define(var.name, {var.type->sub, arg, true});
        else {
            Id slot = temporary(var.type, var.name);
            store(slot, arg);
            define(var.name, {var.type, slot, true});
        }
    }
    for (auto statement : fun.body->body)
        emit(statement);
    if (open()) {
        if (result == t.unit)
            f.ret(block);
        else if (fun.name.text == "main" && result == t.integer)
            f.ret(block, constant(0, t.integer));
        else
            f.blocks[block].end = {ir::End::trap, constant(0, t.integer)};
    }
    return std::move(f);
}
} // namespace advcc::cpp
