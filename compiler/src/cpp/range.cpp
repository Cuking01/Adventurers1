#include "generator.hpp"

namespace advcc::cpp {

void Generator::decompose(const Variable& var) {
    if (!var.init) fail(var.name, "structured binding requires an initializer");
    auto source = eval(var.init);
    if (!source.type->object()) fail(var.name, "expected an array or record for structured binding");
    bool ref = var.type->reference();
    bool immutable = ref ? var.type->sub->readOnly : var.type->readOnly;
    if (ref && var.type->tag == Tag::Reference && !source.place && !immutable)
        fail(var.name, "cannot bind non-const reference to temporary");
    auto type = t.qualified(source.type, immutable || (ref && source.type->readOnly));
    Value object{type, source.id, true};
    if (!ref && source.place) {
        object.id = temporary(type, var.name);
        copy(object.id, type, source, var.name);
        remember(object, var.name);
    } else
        extend(source, var.name);

    // std::array has a single storage member and uses tuple-like binding.
    if (type->tag == Tag::Record && unit.record(type).primary == "std::array") {
        auto member = var.name;
        member.text = "storage";
        auto storage = field(object, member);
        if (!storage || storage->type->tag != Tag::Array) fail(member, "invalid std::array storage");
        object = *storage;
        type = object.type;
    }
    if (type->tag == Tag::Array) {
        if (type->count != var.bindings.size()) fail(var.name, "array binding count mismatch");
        auto stride = unit.cells(type->sub, var.name.location);
        for (Index i = 0; i < type->count; ++i)
            define(var.bindings[i], {type->sub, offset(object.id, i * stride), true});
        return;
    }
    auto& rec = unit.record(type);
    if (!rec.bases.empty()) fail(var.name, "structured binding of base subobjects is not supported");
    if (rec.fields.size() != var.bindings.size()) fail(var.name, "member binding count mismatch");
    for (std::size_t i = 0; i < var.bindings.size(); ++i) {
        const auto& member = rec.fields[i].var.name;
        define(var.bindings[i], *field(object, member));
    }
}

void Generator::range(S statement) {
    scopes.emplace_back();
    if (statement->init) emit(statement->init);
    auto token = [&](const std::string& name) {
        return Token{TokenKind::identifier, name, statement->token.location};
    };
    auto expr = [&](Form form, const std::string& name, std::vector<E> args = {}) {
        return unit.make(form, token(name), std::move(args));
    };
    E init = statement->expr;
    Value source;
    if (init->form == Form::list) {
        if (init->args.empty()) fail(init->token, "cannot infer empty range type");
        auto element = t.plain(typeOf(init->args.front()));
        for (auto a : init->args)
            if (t.plain(typeOf(a)) != element) fail(a->token, "inconsistent range element types");
        source = materialize(t.array(t.qualified(element), Index(init->args.size())), init, init->token);
    } else
        source = eval(init);
    extend(source, statement->token);
    endExpression();

    // Evaluate the source, begin and end once. Reuse ordinary loop lowering
    // for update, break/continue targets and the iteration variable lifetime.
    auto iterator = [&](bool first) {
        const auto name = token(first ? "$begin" : "$end");
        Value value;
        if (source.type->tag == Tag::Array) {
            value = {t.pointer(source.type->sub),
                     first ? source.id : offset(source.id, unit.cells(source.type, name.location))};
        } else if (source.type->tag == Tag::Record) {
            auto operation = token(first ? "begin" : "end");
            if (hasMethod(source.type, operation.text))
                value = method(source, operation, {});
            else if (tx.functions.contains(operation.text))
                value = direct(operation, {source});
            else
                fail(name, "range requires a begin/end pair");
        } else
            fail(name, "expected an array or iterable class");
        value = read(value, name);
        auto type = t.plain(value.type);
        if (type->object() && !value.place) {
            extend(value, name);
            define(name, {type, value.id, true});
        } else {
            auto slot = temporary(type, name);
            if (type->object())
                copy(slot, type, value, name);
            else
                store(slot, value.id);
            remember({type, slot}, name);
            define(name, {type, slot, true});
        }
        endExpression();
        return unit.make(Form::name, name);
    };
    auto first = iterator(true);
    auto last = iterator(false);
    auto s = unit.make(Stmt::loop, statement->token);
    s->expr = expr(Form::binary, "!=", {first, last});
    s->update = expr(Form::unary, "++", {first});
    auto binding = unit.make(Stmt::declarations, statement->token);
    binding->variables = statement->variables;
    binding->variables.front().init = expr(Form::unary, "*", {first});
    auto body = unit.make(Stmt::block, statement->token);
    body->body = {binding, statement->body.front()};
    s->body.push_back(body);
    loop(s);
    endScope();
}
} // namespace advcc::cpp
