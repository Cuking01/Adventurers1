#include "generator.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

E Parser::lambda() {
    auto result = unit.make(Form::lambda, expect("["));
    auto& lambda = unit.lambdas.emplace_back();
    result->lambda = &lambda;
    if (at("=") || (at("&") && (peek(1).text == "," || peek(1).text == "]"))) {
        lambda.captureDefault = take().text.front();
        if (!at("]")) expect(",");
    }
    if (!eat("]")) {
        do {
            bool ref = eat("&");
            bool copySelf = !ref && eat("*");
            auto name = copySelf || at("this") ? expect("this") : identifier();
            if (std::ranges::any_of(lambda.captures, [&](auto& item) { return item.name.text == name.text; }))
                fail(name, "duplicate lambda capture");
            E init = name.text == "this" ? nullptr : initializer();
            if (ref && name.text == "this") fail(name, "invalid this capture");
            lambda.captures.push_back({name, init, ref, copySelf});
        } while (eat(","));
        expect("]");
    }
    Scope scope(*this);
    for (auto& capture : lambda.captures)
        names.back().locals.insert(capture.name.text);
    if (eat("(")) lambda.parameters = parameters(true);
    for (auto& param : lambda.parameters)
        names.back().locals.insert(param.name.text);
    lambda.mutable_ = eat("mutable");
    eat("constexpr");
    eat("noexcept");
    lambda.result = eat("->") ? typeId() : types.deduced;
    lambda.body = compound();
    return result;
}

namespace {
// Only capture odr-used locals. In particular, an unused object with a
// destructor must not gain an observable extra copy from an implicit capture.
struct Uses {
    std::map<std::string, Token> names;
    void expression(E e) {
        if (!e || e->form == Form::size || e->form == Form::align) return;
        if (e->form == Form::name) names.try_emplace(e->token.text, e->token);
        if (e->form == Form::lambda) {
            for (auto& capture : e->lambda->captures) {
                if (capture.init)
                    expression(capture.init);
                else
                    names.try_emplace(capture.name.text, capture.name);
            }
            if (e->lambda->captureDefault) statement(e->lambda->body);
        }
        for (auto a : e->args)
            expression(a);
    }
    void statement(S s) {
        if (!s) return;
        expression(s->expr);
        expression(s->update);
        for (auto& var : s->variables)
            expression(var.init);
        statement(s->init);
        for (auto child : s->body)
            statement(child);
    }
};

Ty parameterType(Types& types, Ty pattern, Ty actual, bool place, const Token& at) {
    if (!pattern->undeduced()) return pattern;
    if (pattern->reference()) {
        Ty target = pattern->sub->readOnly ? types.qualified(actual) : actual;
        return types.reference(target, pattern->tag == Tag::RReference && !place);
    }
    if (actual->tag == Tag::Array) actual = types.pointer(actual->sub);
    if (actual->tag == Tag::Function) actual = types.pointer(actual);
    if (pattern->pointer()) {
        if (!actual->pointer()) fail(at, "auto pointer parameter requires pointer argument");
        if (pattern->sub->readOnly) actual = types.pointer(types.qualified(actual->sub));
    }
    return types.qualified(actual, pattern->readOnly);
}
} // namespace

Value Generator::captureThis(const Token& at) {
    if (!self.type || !unit.record(self.type).lambda) return self;
    auto name = at;
    name.text = "$this";
    auto captured = field(self, name);
    if (!captured) return {};
    if (!captured->type->pointer()) return *captured;
    return {captured->type->sub, read(*captured, at).id, true};
}

Value Generator::lambda(E e) {
    auto& lambda = *e->lambda;
    auto captured = lambda.captures;
    if (lambda.captureDefault) {
        Uses uses;
        uses.statement(lambda.body);
        for (auto& capture : lambda.captures)
            uses.names.erase(capture.name.text);
        for (auto& param : lambda.parameters)
            uses.names.erase(param.name.text);
        auto parent = captureThis(e->token);
        bool needsThis = false;
        for (auto& [name, token] : uses.names) {
            if (std::ranges::any_of(scopes, [&](auto& scope) { return scope.contains(name); }) ||
                (self.type && unit.record(self.type).lambda && memberOwner(self.type, name, false))) {
                captured.push_back({token, nullptr, lambda.captureDefault == '&'});
            } else if (parent.type && (name == "this" || hasMethod(parent.type, name) ||
                                       memberOwner(parent.type, name, false)))
                needsThis = true;
        }
        if (needsThis &&
            std::ranges::none_of(captured, [](auto& item) { return item.name.text == "this"; })) {
            auto token = e->token;
            token.text = "this";
            captured.push_back({token});
        }
    }
    std::vector<Variable> fields;
    std::vector<Value> values;
    for (auto& item : captured) {
        auto name = item.name;
        Value v;
        if (name.text == "this") {
            v = captureThis(name);
            if (!v.type) fail(name, "this capture outside a member function");
            if (!item.copySelf) v = {t.pointer(v.type), v.id};
            name.text = "$this";
        } else
            v = item.init ? eval(item.init) : lookup(name);
        if (item.byRef && !v.place) fail(name, "reference capture requires an lvalue");
        Ty type = v.type;
        if (item.byRef)
            type = t.reference(type);
        else if (item.init) {
            v = read(v, name);
            type = t.plain(v.type);
        }
        fields.push_back({name, type});
        values.push_back(v);
    }
    Ty type;
    auto& localClosures = active ? closures : tx.globalClosures;
    if (auto it = localClosures.find(e); it != localClosures.end())
        type = it->second;
    else {
        Token name = e->token;
        name.text = "$lambda" + std::to_string(unit.records.size());
        type = t.get({Tag::Record, nullptr, false, 0, name.text});
        localClosures.emplace(e, type);
        auto& rec = unit.records.try_emplace(type->name, name, type).first->second;
        rec.lambda = &lambda;
        rec.lexicalFunction = active;
        for (auto& field : fields)
            rec.fields.push_back({field, 0});
        unit.layout(rec);
    }
    auto& rec = unit.record(type);
    Id dest = temporary(type, e->token);
    for (std::size_t i = 0; i < fields.size(); ++i) {
        auto& member = rec.fields[i];
        auto addr = offset(dest, member.offset);
        auto& var = member.var;
        if (var.type->object())
            copy(addr, var.type, values[i], var.name);
        else if (var.type->reference())
            store(addr, values[i].id);
        else
            store(addr, convert(values[i], var.type, var.name).id);
    }
    schedule({type, dest}, e->token);
    return {type, dest};
}

Callable Generator::closureFunction(Record& rec, const std::vector<Value>& args, const Token& at) {
    auto& lambda = *rec.lambda;
    if (args.size() != lambda.parameters.size()) fail(at, "wrong number of lambda arguments");
    std::vector<Variable> params;
    std::vector<Ty> signature;
    if (!rec.fields.empty()) {
        Token name = at;
        name.text = "this";
        auto receiver = t.pointer(t.qualified(rec.type, !lambda.mutable_));
        params.push_back({name, receiver});
        signature.push_back(receiver);
    }
    for (std::size_t i = 0; i < args.size(); ++i) {
        auto param = lambda.parameters[i];
        param.type = parameterType(t, param.type, args[i].type, args[i].lvalue(), at);
        signature.push_back(t.plain(param.type));
        params.push_back(param);
    }
    for (auto fn : rec.callOperators)
        if (fn->type->parameters == signature) return tx.functions.at(fn->name.text).front();
    auto token = at;
    token.text = rec.type->name + "::operator()$" + std::to_string(rec.callOperators.size());
    Flags flags;
    flags.internal = rec.fields.empty();
    auto& fn = unit.functions.emplace_back(token, t.function(lambda.result, signature), std::move(params),
                                           lambda.body, flags, rec.type);
    rec.callOperators.push_back(&fn);
    tx.synchronize();
    return tx.functions.at(token.text).front();
}

Value Generator::callClosure(Value closure, E call, Value destination) {
    auto& rec = unit.record(closure.type);
    if (closure.type->readOnly && rec.lambda->mutable_)
        fail(call->token, "mutable lambda requires a non-const closure");
    std::vector<Value> args;
    for (std::size_t i = 1; i < call->args.size(); ++i)
        args.push_back(inspect(call->args[i]));
    auto target = closureFunction(rec, args, call->token);
    args.clear();
    if (target.syntax->method()) args.push_back({t.pointer(closure.type), closure.id});
    arguments(args, std::span(call->args).subspan(1), target.syntax->type);
    return invokeSelected(target, call->token, std::move(args), destination, false);
}

Value Generator::closurePointer(Value closure, Ty target, const Token& at) {
    auto& rec = unit.record(closure.type);
    if (!rec.fields.empty() || rec.lambda->captureDefault)
        fail(at, "cannot convert a capturing lambda to a function pointer");
    std::vector<Value> args;
    for (auto param : target->sub->parameters)
        args.push_back(param->reference() ? Value{param->sub, none, true} : Value{param, none});
    auto fn = closureFunction(rec, args, at);
    if (fn.syntax->type->sub->undeduced()) tx.define(fn);
    if (fn.syntax->type != target->sub) fail(at, "lambda signature does not match function pointer");
    return {target, f.emit(block, {ir::Kind::function, ir::Type::pointer, fn.id})};
}

} // namespace advcc::cpp
