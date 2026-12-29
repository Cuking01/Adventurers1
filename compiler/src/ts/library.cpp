#include "advts-collections.hpp"
#include "program.hpp"

namespace advcc::ts {
void Program::loadCollections() {
    if (!collectionsRequested) return;
    auto& module = modules.emplace_back();
    collectionModule = &module;
    module.name = "<advts/collections.ts>";
    module.library = true;
    parse(module, Source{module.name, collectionLibrary}, SourceLimits{});
    for (auto* target : order) {
        for (auto& [name, record] : module.types)
            if (record->exported && !target->aliases.contains(name)) target->types.try_emplace(name, record);
    }
    order.insert(order.begin(), &module);
}
} // namespace advcc::ts
