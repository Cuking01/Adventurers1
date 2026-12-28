#include "manifest.hpp"
#include "link_error.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace advcc::cli {
namespace {
struct ModuleSpec {
    std::string name, file;
    unsigned line{};
    std::vector<std::string> exports;
    std::map<std::string, LinkTarget> bindings;
};

// std::quoted treats every backslash as an escape, silently changing
// "dir\policy one.cpp" into a different filename. Only quotes and
// backslashes need escaping here. Accept the UNC prefix both literally
// and escaped, so either two or four leading backslashes give two.
bool modulePath(std::istream& input, std::string& path) {
    input >> std::ws;
    if (input.peek() != '"') return bool(input >> path);
    input.get();
    char ch;
    while (input.get(ch)) {
        if (ch == '"') {
            const auto next = input.peek();
            return next == std::char_traits<char>::eof() || std::isspace(static_cast<unsigned char>(next));
        }
        if (ch == '\\') {
            if (input.peek() == '"') {
                input.get(ch);
            } else if (input.peek() == '\\') {
                input.get();
                if (path.empty() && input.peek() != '\\') path += '\\';
            }
        }
        path += ch;
    }
    return false;
}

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
    struct BindingSite {
        std::string name;
        unsigned line;
    };
    std::vector<BindingSite> sites;
    LinkTarget entry;
    unsigned entryLine{};
    Location at{plan.name, 0, 1};
    std::istringstream lines(plan.text);
    std::string line;
    while (std::getline(lines, line)) {
        ++at.line;
        if (at.line == 1 && line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        if (line.contains('\0')) throw Error(at, "unexpected null character in manifest");
        std::istringstream input(line);
        std::string kind, a, b;
        if (!(input >> kind) || kind.starts_with('#')) continue;
        if (kind == "module") {
            if (!(input >> a) || a.contains('.') || !modulePath(input, b) || b.empty())
                throw Error(at, "expected module NAME FILE [EXPORT ...]");
            if (!names.emplace(a, modules.size()).second) throw Error(at, "duplicate instance '" + a + "'");
            auto& spec = modules.emplace_back();
            spec.line = at.line;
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
            sites.push_back({std::move(a), at.line});
        } else if (kind == "entry") {
            if (!entry.instance.empty()) throw Error(at, "duplicate entry");
            input >> a;
            entry = target(at, a);
            entryLine = at.line;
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
        if (inserted) {
            auto error = [&](const char* why) {
                return Error({plan.name, spec.line}, "module '" + spec.name + "': " + why);
            };
            try {
                it->second = compileObject(load(spec.file), spec.exports, options);
            } catch (const Error& e) {
                if (e.location.file != "<export>") throw;
                throw error(e.what());
            } catch (const std::runtime_error& e) {
                throw error(e.what());
            }
        }
        instances.push_back({spec.name, &it->second, std::move(spec.bindings)});
    }
    try {
        return advcc::link(instances, entry, options.optimization);
    } catch (const detail::LinkError& e) {
        unsigned where = entryLine;
        if (!e.instance.empty()) where = modules[names.at(e.instance)].line;
        if (!e.binding.empty()) {
            auto site = std::ranges::find(sites, e.instance + "." + e.binding, &BindingSite::name);
            if (site != sites.end()) where = site->line;
        }
        throw Error({plan.name, where}, e.what());
    }
}
} // namespace advcc::cli
