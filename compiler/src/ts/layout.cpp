#include "emitter.hpp"

namespace advcc::ts {
Id Layouts::string(const std::vector<Word>& text) {
    auto& words = object.module.globals;
    auto [it, fresh] = strings.emplace(text, Id(words.size()) + 1);
    if (fresh) {
        words.push_back(text.size());
        words.insert(words.end(), text.begin(), text.end());
    }
    return it->second;
}

// A VM global address in the object file is one-based. Relocations rebase
// pointers at link time. Data offsets and descriptor strides remain literal.
Id Layouts::descriptor(Ty type, bool array) {
    std::vector<Word> data{array ? type->width() : type->cells, 0};
    if (array) {
        if (type->managed()) data.push_back(0);
    } else {
        for (auto& field : type->fields)
            if (field.type->managed()) data.push_back(field.offset);
    }
    if (data.size() == 2) return 0;
    data[1] = data.size() - 2;
    auto& words = object.module.globals;
    auto [it, fresh] = descriptors.emplace(data, Id(words.size()) + 1);
    if (fresh) words.insert(words.end(), data.begin(), data.end());
    return it->second;
}

Id Layouts::adapter(Ty src, Ty dest) {
    auto& words = object.module.globals;
    auto [it, fresh] = adapters.emplace(std::pair{src, dest}, Id(words.size()) + 1);
    if (fresh) {
        if (std::ranges::find(concrete, src) == concrete.end()) concrete.push_back(src);
        words.push_back(0); // optional row for interface-to-interface conversions
        for (auto& field : dest->fields)
            words.push_back(src->find(field.name)->offset);
        for (auto* method : dest->methods)
            words.push_back(src->method(method->name.text));
    }
    return it->second;
}

Id Layouts::vtable(Ty src) {
    if (std::ranges::none_of(src->methods, [&](auto fn) { return dynamicMethods.contains(fn->name.text); }))
        return 0;
    auto& words = object.module.globals;
    auto [it, fresh] = vtables.emplace(src, Id(words.size()) + 1);
    if (fresh) {
        for (auto fn : src->methods) {
            if (!dynamicMethods.contains(fn->name.text)) {
                words.push_back(0);
                continue;
            }
            if (fn->id == none) throw std::logic_error("unresolved virtual method");
            object.functionCells.push_back(Id(words.size()));
            words.push_back(fn->id + 1);
        }
    }
    return it->second;
}

Id Layouts::conversion(Ty dest) {
    auto it = std::ranges::find(conversions, dest);
    Id index = Id(it - conversions.begin());
    if (it == conversions.end()) conversions.push_back(dest);
    return index;
}

void Layouts::finish() {
    runtime.finish(object);
    if (conversions.empty()) return;
    auto& words = object.module.globals;
    // Instantiate only the conversions used dynamically in the program.
    // Existing concrete types are already registered in deterministic order.
    for (auto src : concrete) {
        Id base = Id(words.size()) + 1;
        words.resize(words.size() + conversions.size());
        for (std::size_t i = 0; i < conversions.size(); ++i) {
            auto dest = conversions[i];
            if (!compatible(src, dest)) continue;
            auto address = adapter(src, dest);
            words[base - 1 + i] = address;
            object.globalCells.push_back(base - 1 + Id(i));
        }
        for (auto& [pair, address] : adapters) {
            if (pair.first != src) continue;
            words[address - 1] = base;
            object.globalCells.push_back(address - 1);
        }
    }
    std::ranges::sort(object.globalCells);
}
} // namespace advcc::ts
