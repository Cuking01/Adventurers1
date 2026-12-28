#include "bindings.hpp"
#include "generator.hpp"

namespace advcc::cpp {

void Generator::decompose(const Variable& var) {
    if (!var.init) fail(var.name, "structured binding requires an initializer");
    auto source = eval(var.init);
    if (!source.type->object()) fail(var.name, "expected an array or record for structured binding");
    bool ref = var.type->reference();
    bool immutable = ref ? var.type->sub->readOnly : var.type->readOnly;
    if (ref && var.type->tag == Tag::Reference && !source.lvalue() && !immutable)
        fail(var.name, "cannot bind non-const reference to temporary");
    if (var.type->tag == Tag::RReference && immutable && source.lvalue())
        fail(var.name, "cannot bind const rvalue reference to lvalue");
    // A built-in array binding keeps the element type even for a
    // by-value copy. Only an ordinary copied record loses top-level cv.
    auto type = source.type;
    if (immutable)
        type = t.qualified(type);
    else if (!ref && type->tag == Tag::Record)
        type = t.plain(type);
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
    if (unit.record(type).union_) fail(var.name, "cannot decompose a union");
    auto bindMember = [&](const Token& name, Value member) {
        // A binding is a named lvalue. Its unparenthesized decltype keeps
        // the element type, including an actual reference element.
        member.expiring = false;
        if (!member.declared || !member.declared->reference()) member.declared = member.type;
        define(name, member);
    };
    if (unit.record(type).primary == "std::tuple") {
        // The script header stores a head and a tail. Walk that chain
        // once, also at O0, rather than compiling N recursive get<I> calls.
        if (unit.record(type).arguments.size() != var.bindings.size())
            fail(var.name, "tuple binding count mismatch");
        for (auto& name : var.bindings) {
            auto member = name;
            member.text = "head";
            auto head = field(object, member);
            member.text = "tail";
            auto tail = field(object, member);
            if (!head || !tail || tail->type->tag != Tag::Record ||
                unit.record(tail->type).primary != "std::tuple")
                fail(name, "invalid std::tuple storage");
            bindMember(name, *head);
            object = *tail;
        }
        return;
    }

    // A named hidden reference is an lvalue only when its declared type
    // collapses to T&. Otherwise select get<I>() on an xvalue.
    bool lvalue = ref && (var.type->tag == Tag::Reference || source.lvalue());
    auto accessors =
        tupleAccessors(unit, type, lvalue, var, active, inDefaultMember ? self.type : staticContext);
    tx.synchronize();
    if (!accessors.empty()) {
        object.expiring = !lvalue;
        for (std::size_t i = 0; i < accessors.size(); ++i) {
            auto& name = var.bindings[i];
            auto [element, fn, delta, member] = accessors[i];
            auto get = name;
            get.text = fn->name.text;
            auto target = requireSelected(get, tx.functions.at(get.text).front(), nullptr, Access::public_);
            std::vector<Value> args;
            if (!member)
                args.push_back(object);
            else if (fn->method())
                args.push_back({t.pointer(t.qualified(fn->owner, readOnly(type))), offset(object.id, delta)});
            auto value = invokeSelected(target, get, std::move(args), {}, false);
            auto result = convert(value, t.reference(element, !value.lvalue()), name);
            extend(result, name);
            result.declared = element;
            bindMember(name, result);
        }
        return;
    }

    // Empty bases do not contribute bindings. All data members must be
    // declared in the same subobject, reachable by one accessible path.
    Ty owner = nullptr;
    std::vector<Ty> pending{type};
    while (!pending.empty()) {
        auto current = pending.back();
        pending.pop_back();
        const auto& rec = unit.record(current);
        if (!rec.fields.empty()) {
            if (rec.lambda) fail(var.name, "cannot decompose lambda captures");
            if (owner) fail(var.name, "structured binding members must come from one subobject");
            owner = current;
        }
        for (auto base : rec.bases)
            pending.push_back(base.type);
    }
    if (!owner || unit.record(owner).fields.size() != var.bindings.size())
        fail(var.name, "member binding count mismatch");
    if (owner != type) object = adjust(object, *unit.base(type, owner), var.name);
    for (std::size_t i = 0; i < var.bindings.size(); ++i) {
        const auto& member = unit.record(owner).fields[i].var.name;
        bindMember(var.bindings[i], *field(object, member));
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
    auto mark = temporaries.size();
    auto firstNode = Id(f.nodes.size());
    Value source;
    if (init->form == Form::list) {
        if (init->args.empty()) fail(init->token, "cannot infer empty range type");
        auto element = t.plain(typeOf(init->args.front()));
        for (auto a : init->args)
            if (t.plain(typeOf(a)) != element) fail(a->token, "inconsistent range element types");
        source = materialize(t.array(t.qualified(element), Index(init->args.size())), init, init->token);
    } else
        source = eval(init);
    // C++23 retains the temporaries of the whole range initializer,
    // including intermediate reference arguments and discarded values.
    // By-value parameters already belong to the callee. Preserve the
    // construction order and the guards for unexecuted conditional arms.
    for (auto i = mark; i < temporaries.size(); ++i)
        automatic.push_back(std::move(temporaries[i]));
    temporaries.resize(mark);
    ownedTemporaries.erase(ownedTemporaries.lower_bound(firstNode), ownedTemporaries.end());
    // The hidden auto&& range variable is a named lvalue, including when
    // its initializer was a temporary or an xvalue.
    source.place = true;
    source.expiring = false;

    // Evaluate the source, begin and end once. Reuse ordinary loop lowering
    // for update, break/continue targets and the iteration variable lifetime.
    auto access =
        rangeAccess(unit, source.type, statement->token, active, inDefaultMember ? self.type : staticContext);
    if (access.members) define(token("$range"), source);
    auto iterator = [&](bool first) {
        const auto name = token(first ? "$begin" : "$end");
        Value value;
        if (source.type->tag == Tag::Array) {
            value = {t.pointer(source.type->sub),
                     first ? source.id : offset(source.id, unit.cells(source.type, name.location))};
        } else {
            auto operation = token(first ? "begin" : "end");
            if (access.members) {
                // Callable fields and methods both use ordinary member calls.
                auto member = expr(Form::member, ".", {expr(Form::name, "$range")});
                member->member = operation.text;
                value = eval(expr(Form::call, "(", {member}));
            } else {
                Expr call{Form::name, operation};
                call.lookup = first ? &access.begin : &access.end;
                std::vector<Value> args{source};
                auto candidates = associated(operation, args, &call);
                auto target = select(operation, args, candidates);
                value = invokeSelected(target, operation, std::move(args), {}, false);
            }
        }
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
