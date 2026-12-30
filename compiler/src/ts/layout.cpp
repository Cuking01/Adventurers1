#include "emitter.hpp"

namespace advcc::ts {

const LayoutFacts::Summary& LayoutFacts::summary(Ty view) {
    auto [it, fresh] = summaries.try_emplace(view);
    auto& out = it->second;
    if (!fresh) return out;
    out.offsets.resize(view->fields.size(), none);
    out.methods.resize(view->methods.size());
    bool first = true;
    for (auto origin : origins) {
        if (!compatible(origin, view)) continue;
        if (view->tag == Tag::array) {
            auto stride = origin->element->width();
            if (first)
                out.stride = stride;
            else if (out.stride != stride)
                out.stride = 0;
        } else {
            out.exact = first ? origin : nullptr;
            for (Id i = 0; i < view->fields.size(); ++i) {
                auto delta = origin->find(view->fields[i].name)->offset;
                if (first)
                    out.offsets[i] = delta;
                else if (out.offsets[i] != delta)
                    out.offsets[i] = none;
            }
            for (Id i = 0; i < view->methods.size(); ++i) {
                auto method = origin->methods[origin->method(view->methods[i]->name.text)];
                if (first)
                    out.methods[i] = method;
                else if (out.methods[i] != method)
                    out.methods[i] = nullptr;
            }
        }
        first = false;
    }
    return out;
}

Function* LayoutFacts::method(Ty view, Id slot, Ty source) {
    auto target = summary(view).methods[slot];
    if (target || !source) return target;
    // A statically known class argument may still hold an overriding
    // subclass. Resolve the implementation across all reachable subclasses.
    auto index = source->method(view->methods[slot]->name.text);
    return index == none ? nullptr : summary(source).methods[index];
}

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
        // A structural view can also be backed by an anonymous object,
        // which has no class header to inspect.
        if (!classTests.empty()) words.push_back(src->declaration ? ~Word(0) : 0);
    }
    return it->second;
}

Id Layouts::vtable(Ty src) {
    bool methods =
        std::ranges::any_of(src->methods, [&](auto fn) { return dynamicMethods.contains(fn->name.text); });
    if (!methods && classTests.empty()) return 0;
    auto& words = object.module.globals;
    auto [it, fresh] = vtables.emplace(src, Id(words.size()) + 1 + classWords());
    if (fresh) {
        // Only referenced constructors get a bit. The runtime test is
        // independent of the depth and width of the hierarchy. Keep the
        // vtable pointer on slot zero, including method-free classes.
        auto start = words.size();
        words.resize(start + classWords());
        for (std::size_t i = 0; i < classTests.size(); ++i)
            if (instanceOf(src, classTests[i])) words[start + i / 64] |= Word(1) << (i % 64);
        if (!methods) {
            words.push_back(0);
            return it->second;
        }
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
