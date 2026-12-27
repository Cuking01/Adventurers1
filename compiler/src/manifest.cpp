#include "manifest.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace advcc::cli {
namespace {
struct ModuleSpec {
    std::string name, file;
    std::vector<std::string> exports;
    std::map<std::string, LinkTarget> bindings;
};

LinkTarget target(const Location& at, const std::string& value) {
    auto split = value.find('.');
    if (split == std::string::npos || !split || split + 1 == value.size() ||
        value.find('.', split + 1) != std::string::npos)
        throw Error(at, "expected instance.symbol");
    return {value.substr(0, split), value.substr(split + 1)};
}
} // namespace

Compilation compileManifest(const Source& plan, const CompileOptions& options,
                            const std::function<Source(std::string_view)>& load) {
    std::vector<ModuleSpec> modules;
    std::map<std::string, std::size_t> names;
    LinkTarget entry;
    Location at{plan.name, 0, 1};
    std::istringstream lines(plan.text);
    std::string line;
    while (std::getline(lines, line)) {
        ++at.line;
        if (at.line == 1 && line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        std::istringstream input(line);
        std::string kind, a, b;
        if (!(input >> kind) || kind.starts_with('#')) continue;
        if (kind == "module") {
            if (!(input >> a >> std::quoted(b)) || a.contains('.') || b.empty())
                throw Error(at, "expected module NAME FILE [EXPORT ...]");
            if (!names.emplace(a, modules.size()).second) throw Error(at, "duplicate instance '" + a + "'");
            auto& spec = modules.emplace_back();
            spec.name = a;
            spec.file = b;
            while (input >> a)
                spec.exports.push_back(a);
            continue;
        }
        if (kind == "bind") {
            if (!(input >> a >> b)) throw Error(at, "expected bind INSTANCE.IMPORT PROVIDER.EXPORT");
            auto local = target(at, a);
            auto it = names.find(local.instance);
            if (it == names.end()) throw Error(at, "declare the importing instance before binding it");
            if (!modules[it->second].bindings.emplace(local.symbol, target(at, b)).second)
                throw Error(at, "duplicate binding '" + a + "'");
        } else if (kind == "entry") {
            if (!entry.instance.empty()) throw Error(at, "duplicate entry");
            input >> a;
            entry = target(at, a);
        } else {
            throw Error(at, "unknown link directive '" + kind + "'");
        }
        if (input >> a) throw Error(at, "unexpected text after " + kind);
    }
    if (entry.instance.empty()) throw Error({plan.name}, "missing entry directive");

    // Reuse a compiled object only for identical paths and export sets.
    // The linker is still given one independent instance per declaration.
    using Key = std::pair<std::string, std::vector<std::string>>;
    std::map<Key, Object> objects;
    std::vector<LinkInstance> instances;
    for (auto& spec : modules) {
        std::ranges::sort(spec.exports);
        auto [it, inserted] = objects.try_emplace(Key{spec.file, spec.exports});
        if (inserted) it->second = compileObject(load(spec.file), spec.exports, options);
        instances.push_back({spec.name, &it->second, std::move(spec.bindings)});
    }
    return advcc::link(instances, entry, options.optimization);
}
} // namespace advcc::cli
