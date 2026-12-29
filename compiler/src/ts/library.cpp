#include "advts-collections.hpp"
#include "checker.hpp"

namespace advcc::ts {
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
        visible(length->restricted, input->token);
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
