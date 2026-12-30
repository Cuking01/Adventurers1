#include "runtime.hpp"

namespace advcc::ts {

Runtime::Import Runtime::signature(Service s) {
    using T = ir::Type;
    switch (s) {
    case Service::push:
        return {"__ts_push", T::unit, {T::pointer, T::u64}};
    case Service::pop:
        return {"__ts_pop", T::unit, {}};
    case Service::allocate:
        return {"__ts_allocate", T::pointer, {T::u64, T::pointer}};
    case Service::array:
        return {"__ts_array", T::pointer, {T::u64, T::u64, T::pointer}};
    case Service::append:
        return {"__ts_append", T::pointer, {T::pointer, T::u64, T::pointer}};
    case Service::collect:
        return {"__ts_collect", T::u64, {}};
    case Service::remainder:
        return {"__ts_mod", T::f64, {T::f64, T::f64}};
    case Service::concat:
        return {"__ts_concat", T::pointer, {T::pointer, T::pointer}};
    case Service::compare:
        return {"__ts_compare", T::u64, {T::pointer, T::pointer}};
    case Service::slice:
        return {"__ts_slice", T::pointer, {T::pointer, T::f64, T::f64, T::u64}};
    case Service::code:
        return {"__ts_code", T::f64, {T::pointer, T::f64}};
    case Service::scalar:
        return {"__ts_scalar", T::pointer, {T::f64}};
    case Service::search:
        return {"__ts_search", T::f64, {T::pointer, T::pointer, T::f64, T::u64}};
    case Service::join:
        return {"__ts_join", T::pointer, {T::pointer, T::pointer}};
    case Service::trim:
        return {"__ts_trim", T::pointer, {T::pointer, T::u64}};
    case Service::repeat:
        return {"__ts_repeat", T::pointer, {T::pointer, T::f64}};
    case Service::pad:
        return {"__ts_pad", T::pointer, {T::pointer, T::f64, T::pointer, T::u64}};
    case Service::split:
        return {"__ts_split", T::pointer, {T::pointer, T::pointer, T::u64, T::pointer}};
    case Service::replace:
        return {"__ts_replace", T::pointer, {T::pointer, T::pointer, T::pointer, T::u64}};
    }
    throw std::logic_error("unknown TS runtime function");
}

Id Runtime::invoke(ir::Function& f, Id block, Service service, std::vector<Id> args) {
    auto [it, fresh] = imports.emplace(service, base + Id(declarations.size()));
    if (fresh) declarations.push_back(signature(service));
    Id id = it->second;
    return f.emit(block, {ir::Kind::call, declarations[id - base].result, id, std::move(args)});
}

void Runtime::finish(Object& object) {
    if (object.module.functions.size() != base) throw std::logic_error("unexpected function during lowering");
    // Keep the internal C++ linkage surface narrow. The normal ADVO linker
    // checks both the serialized ABI string and the actual signature.
    auto cpp = [](ir::Type t) -> std::string {
        switch (t) {
        case ir::Type::unit:
            return "(void)";
        case ir::Type::pointer:
            return "(*(unsigned))";
        case ir::Type::u64:
            return "(unsigned)";
        case ir::Type::f64:
            return "(double)";
        default:
            throw std::logic_error("invalid runtime ABI type");
        }
    };
    for (const auto& decl : declarations) {
        Id id = Id(object.module.functions.size());
        auto& f = object.module.functions.emplace_back(decl.name, decl.result);
        std::string args;
        for (auto type : decl.arguments) {
            f.parameter(0, type);
            args += cpp(type);
        }
        f.blocks[0].end = {ir::End::trap, f.constant(0, 1)};
        object.symbols.push_back({decl.name, SymbolKind::function, id, 0,
                                  "cpp2:(fn" + cpp(decl.result) + args + ")", true, false, "(" + args + ")"});
    }
}

} // namespace advcc::ts
