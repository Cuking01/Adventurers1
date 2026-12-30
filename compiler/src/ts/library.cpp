#include "advts-collections.hpp"
#include "checker.hpp"

namespace advcc::ts {
namespace {
E node(Form form, Token t, std::vector<E> args = {}) {
    return std::make_shared<Expression>(form, std::move(t), std::move(args));
}

E member(const E& receiver, std::string name) {
    auto t = receiver->token;
    t.text = std::move(name);
    return node(Form::member, t, {receiver});
}

Record* collection(Ty type) {
    auto record = type->declaration;
    if (!record || !record->module->library || !record->origin) return nullptr;
    auto& name = record->origin->name.text;
    return name == "Map" || name == "Set" ? record : nullptr;
}

// Only simple positional bindings can read the live row directly.
// A default initializer or nested pattern can run user code between
// fields. In that case the pair has to be a snapshot of both values.
bool simplePair(const Statement& pattern) {
    if (pattern.temporary != Statement::pattern || pattern.var.annotation) return false;
    return std::ranges::all_of(pattern.list, [&](const S& part) {
        auto& access = part->var.value;
        if (part->temporary != Statement::ordinary || access->form != Form::index ||
            access->args[0]->token.text != pattern.var.name.text)
            return false;
        auto& key = access->args[1]->token.text;
        return key == "0" || key == "1";
    });
}
} // namespace

void Program::loadCollections() {
    if (std::ranges::none_of(order, [](auto m) { return m->needsCollections; })) return;
    auto& module = modules.emplace_back();
    collectionModule = &module;
    module.name = "<advts/collections.ts>";
    module.library = true;
    module.runtime = true;
    parse(module, Source{module.name, collectionLibrary}, SourceLimits{});
    for (auto* target : order) {
        for (auto& [name, record] : module.types)
            if (record->exported && !target->aliases.contains(name)) target->types.try_emplace(name, record);
    }
    order.insert(order.begin(), &module);
    initialization.insert(initialization.begin(), &module);
}

Ty Checker::iterable(E& input, Ty hint) {
    auto type = expr(input, hint);
    auto record = collection(type);
    if (!record) return type;
    // Spreading a collection and copying it without a mapper cannot
    // interleave iteration with user code. Take an ordered snapshot.
    auto receiver = member(input, record->origin->name.text == "Set" ? "values" : "entries");
    auto call = node(Form::call, input->token, {receiver});
    call->spread = input->spread;
    input = std::move(call);
    return expr(input);
}

E Checker::collectionCall(Record& record, std::string name, const E& receiver) {
    auto& target = *record.module->names.at(name + record.origin->name.text);
    auto& instance = program.instantiate(target, record.arguments, receiver->token);
    auto call = node(Form::call, receiver->token, {node(Form::name, target.name), receiver});
    call->type = arguments(*call, instance, 1);
    return call;
}

bool Checker::collectionLoop(const S& wrapper) {
    auto source = wrapper->list.front();
    auto record = collection(expr(source->var.value));
    if (!record) return false;
    auto loop = wrapper->list.back();
    auto at = loop->token;
    auto token = [&](std::string name) {
        auto t = at;
        t.text = std::move(name);
        return t;
    };
    // Evaluate the original collection once. Reuse the parser's indexed
    // loop for its backing rows, rereading the length at each iteration.
    auto sequence = source->var.name;
    source->var.name = token("$for#collection");
    reserve(source);
    statement(source);
    auto& kind = record->origin->name.text;
    auto receiver = node(Form::name, source->var.name);
    auto rows = std::make_shared<Statement>(Stmt::declaration, at);
    rows->var = {sequence, {}, collectionCall(*record, "__tsOpen", receiver), true};
    reserve(rows);
    statement(rows);
    wrapper->list.insert(wrapper->list.begin() + 1, rows);
    loop->cleanup = collectionCall(*record, "__tsClose", receiver);

    // Deleted entries are holes in the row table. A live key or value
    // can itself be undefined, so test the row before projecting either.
    auto& body = loop->body->list;
    auto binding = body.front();
    auto& item = binding->var;
    auto row = std::make_shared<Statement>(Stmt::declaration, at);
    row->var = {token("$for#row"), {}, item.value, true};
    auto entry = [&] { return node(Form::name, row->var.name); };
    auto skip = std::make_shared<Statement>(Stmt::if_, at);
    skip->expr = node(Form::unary, token("!"), {entry()});
    skip->body = std::make_shared<Statement>(Stmt::continue_, at);
    auto field = [&](const char* name) { return member(entry(), name); };
    if (kind == "Set")
        item.value = field("key");
    else if (simplePair(*binding)) {
        for (auto& part : binding->list) {
            auto& access = part->var.value;
            access = field(access->args[1]->token.text == "0" ? "key" : "value");
        }
        body.erase(body.begin());
        body.insert(body.begin(), binding->list.begin(), binding->list.end());
    } else {
        item.value = node(Form::array, at, {field("key"), field("value")});
        if (!item.annotation)
            item.annotation = {token("$pair"), {}, program.tupleOf(record->arguments, false, at)};
    }
    body.insert(body.begin(), {row, skip});
    return true;
}

Ty Checker::callbackType(const E& callback, const Types& available, Ty requested, const Token& at) {
    if (callback->form == Form::closure) {
        if (!callback->callee->result && requested) callback->callee->result = requested;
        auto& params = callback->callee->params;
        for (std::size_t i = 0; i < std::min(params.size(), available.size()); ++i)
            if (!params[i].declared) params[i].declared = available[i];
    }
    auto type = expr(callback);
    if (type->tag != Tag::callable || type->variadic || type->parameters.size() > available.size())
        fail(at, "invalid array callback");
    for (std::size_t i = 0; i < type->parameters.size(); ++i)
        assignable(available[i], type->parameters[i], at);
    return type;
}

Ty Checker::arrayFrom(Expression& e) {
    if (e.args.size() != 2 && e.args.size() != 3)
        fail(e.token, "Array.from expects a sequence and optional mapper");
    e.args.erase(e.args.begin());
    bool map = e.args.size() == 2;
    for (auto& arg : e.args)
        if (arg->spread) fail(arg->token, "spread requires a rest parameter");
    Ty item = nullptr, result = nullptr;
    if (!e.typeArguments.empty()) {
        if (e.typeArguments.size() != e.args.size())
            fail(e.token, "wrong number of type arguments to Array.from");
        item = program.resolve(module, e.typeArguments[0]);
        if (map) result = program.resolve(module, e.typeArguments[1]);
        if (item == &unit || result == &unit) fail(e.token, "Array.from requires value types");
    }
    auto& input = e.args[0];
    auto hint = item ? program.arrayOf(item) : nullptr;
    if (map) {
        if (auto record = collection(expr(input, hint))) {
            auto& kind = record->origin->name.text;
            auto args = record->arguments;
            auto actual = kind == "Set" ? args.front() : program.tupleOf(args, false, e.token);
            if (item) assignable(actual, item, input->token);
            auto mapper = callbackType(e.args[1], {item ? item : actual, &number}, result, e.token);
            if (mapper->element == &unit) fail(e.token, "Array.from mapper must return a value");
            if (result) assignable(mapper->element, result, e.token);
            // Keep the checked operations as ordinary expression children,
            // including their call targets for reachability and inlining.
            // The receiver and the current occupied row are evaluated once.
            auto receiver = node(Form::placeholder, e.token);
            receiver->type = input->type;
            auto size = member(receiver, "size");
            expr(size);
            auto open = collectionCall(*record, "__tsOpen", receiver);
            auto close = collectionCall(*record, "__tsClose", receiver);
            auto row = node(Form::placeholder, e.token);
            row->type = definite(open->type->element);
            auto project = member(row, "key");
            if (kind == "Map") project = node(Form::array, e.token, {project, member(row, "value")});
            expr(project, actual);
            e.args.insert(e.args.end(), {size, open, project, close});
            e.builtin = Builtin::arrayFrom;
            return program.arrayOf(result ? result : mapper->element);
        }
    }
    auto source = iterable(input, hint);
    auto length = source->find("length");
    bool sized = (source->tag == Tag::shape || source->tag == Tag::record) && length && numeric(length->type);
    if (!sized && !map) {
        input->spread = true;
        e.form = Form::array;
        return infer(e, hint);
    }
    e.builtin = Builtin::arrayFrom;
    auto include = [&](Ty type) {
        if (hint)
            assignable(type, item, input->token);
        else
            item = item ? program.combine(item, type, e.token) : type;
    };
    if (sized) {
        visible(length->visibility, length->owner, source, input->token);
        // Array-like objects have no computed numeric properties in this
        // language. Array.from({length:n}, (_, i) => ...) gets undefined.
        include(&undefinedType);
    } else if (source->tag == Tag::array)
        include(source->element);
    else if (stringLike(source))
        include(&stringType);
    else if (source->tag == Tag::tuple) {
        for (auto& field : source->fields)
            include(field.type);
        if (!item) item = &undefinedType;
    } else
        fail(e.token, "Array.from requires a sequence or an object with numeric length");
    if (!map) return program.arrayOf(item);
    auto callback = callbackType(e.args[1], {item, &number}, result, e.token);
    if (callback->element == &unit) fail(e.token, "Array.from mapper must return a value");
    if (result) assignable(callback->element, result, e.token);
    return program.arrayOf(result ? result : callback->element);
}
} // namespace advcc::ts
