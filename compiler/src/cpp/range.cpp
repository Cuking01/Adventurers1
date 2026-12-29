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

    bool lvalue = ref && (var.type->tag == Tag::Reference || source.lvalue());
    auto paths = bindingPaths(var, type, lvalue);
    object.expiring = !lvalue;
    for (std::size_t i = 0; i < paths.size(); ++i) {
        const auto& name = var.bindings[i];
        auto& path = paths[i];
        define(name,
               path.get.function ? getBinding(path.get, object, name, false) : projectBinding(path, object));
    }
}

// Resolve storage separately from access. A namespace-scope alias cannot
// keep an SSA address from the initializer and is projected again in each
// function. get<I>() is different: preserve the result of the original call.
std::vector<BindingPath> Generator::bindingPaths(const Variable& var, Ty type, bool lvalue) {
    if (!type->object()) fail(var.name, "expected an array or record for structured binding");
    std::vector<BindingPath> paths;
    paths.reserve(var.bindings.size());
    Index delta = 0;
    auto descend = [&](const char* name, Tag kind) {
        auto field = unit.record(type).localField(name);
        if (!field || field->field->var.type->tag != kind) fail(var.name, "invalid tuple storage");
        delta += field->offset;
        auto sub = field->field->var.type;
        type = type->readOnly ? t.qualified(sub) : sub;
    };

    if (type->tag == Tag::Record && unit.record(type).primary == "std::array") descend("storage", Tag::Array);
    if (type->tag == Tag::Array) {
        if (type->count != var.bindings.size()) fail(var.name, "array binding count mismatch");
        auto stride = unit.cells(type->sub, var.name.location);
        for (Index i = 0; i < type->count; ++i)
            paths.push_back({type->sub, delta + i * stride});
        return paths;
    }
    if (unit.record(type).union_) fail(var.name, "cannot decompose a union");
    if (unit.record(type).primary == "std::tuple") {
        // The script header stores a head and a tail. Walk that chain
        // once, also at O0, rather than compiling N recursive get<I> calls.
        if (unit.record(type).arguments.size() != var.bindings.size())
            fail(var.name, "tuple binding count mismatch");
        for (const auto& name : var.bindings) {
            auto head = unit.record(type).localField("head");
            if (!head) fail(name, "invalid std::tuple storage");
            paths.push_back({type, delta, head->field});
            descend("tail", Tag::Record);
            if (unit.record(type).primary != "std::tuple") fail(name, "invalid std::tuple storage");
        }
        return paths;
    }

    auto accessors =
        tupleAccessors(unit, type, lvalue, var, active, inDefaultMember ? self.type : staticContext);
    tx.synchronize();
    if (!accessors.empty()) {
        for (const auto& get : accessors)
            paths.push_back({type, 0, nullptr, get});
        return paths;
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
    if (owner != type) {
        const auto base = *unit.base(type, owner);
        if (base.offset == none) fail(var.name, "ambiguous base class");
        if (!unit.accessibleBase(type, base, active, inDefaultMember ? self.type : staticContext))
            fail(var.name, "inaccessible base class");
        delta = base.offset;
        if (type->readOnly) owner = t.qualified(owner);
    }
    for (auto& member : unit.record(owner).fields)
        paths.push_back({owner, delta, &member});
    return paths;
}

Value Generator::projectBinding(const BindingPath& path, Value object) {
    Value result{path.parent, offset(object.id, path.offset), true};
    if (path.member) result = *field(result, path.member->var.name);
    // A named binding is always an lvalue. Unparenthesized decltype
    // preserves the declared type of a reference element.
    result.expiring = false;
    if (!result.declared || !result.declared->reference()) result.declared = result.type;
    return result;
}

Value Generator::getBinding(const BindingAccessor& accessor, Value object, const Token& name,
                            bool permanent) {
    auto [element, fn, delta, member] = accessor;
    auto get = name;
    get.text = fn->name.text;
    auto target = requireSelected(get, tx.functions.at(get.text).front(), nullptr, Access::public_);
    std::vector<Value> args;
    if (!member)
        args.push_back(object);
    else if (fn->method())
        args.push_back({t.pointer(t.qualified(fn->owner, readOnly(object.type))), offset(object.id, delta)});
    const auto first = f.nodes.size();
    auto value = invokeSelected(target, get, std::move(args), {}, false);
    auto ref = t.reference(element, !value.lvalue());
    auto result = convert(value, ref, name);
    if (permanent)
        keepReference(result.id, value, ref, name, none, true, first);
    else
        extend(result, name);
    result.expiring = false;
    result.declared = element;
    return result;
}

void Generator::initializeBindings(const Variable& var) {
    if (tx.globalBindings.at(var.bindings.front().text).saved == none) return;
    auto object = *lookupGlobal(var.name);
    object.expiring = var.type->tag != Tag::Reference;
    for (const auto& name : var.bindings) {
        const auto& binding = tx.globalBindings.at(name.text);
        auto value = getBinding(binding.path.get, object, name, true);
        store(address(binding.saved, true), value.id);
        endExpression();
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
