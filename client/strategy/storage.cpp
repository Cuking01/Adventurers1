#include "model.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <picojson.h>
#include <stdexcept>

namespace strategy {
namespace {
using J = picojson::value;
using A = picojson::array;
using O = picojson::object;
[[noreturn]] void bad() { throw std::invalid_argument("策略文件格式错误"); }
template <class T> const T& get(const J& v) {
    if (!v.is<T>())
        bad();
    return v.get<T>();
}
const J& field(const J& v, const char* key) {
    const auto& obj = get<O>(v);
    auto i = obj.find(key);
    if (i == obj.end())
        bad();
    return i->second;
}
int integer(const J& v) {
    double n = get<double>(v);
    if (!(n >= 0 && n <= 65535 && std::floor(n) == n))
        bad();
    return int(n);
}
J encode(const Expr& e) {
    O o{{"op", J(e.op)}};
    if (!e.value.empty())
        o["value"] = J(e.value);
    if (!e.args.empty()) {
        A args;
        for (auto& a : e.args)
            args.push_back(encode(a));
        o["args"] = J(args);
    }
    return J(o);
}
Expr decode(const J& v) {
    Expr result{get<string>(field(v, "op"))};
    auto& o = get<O>(v);
    if (o.contains("value"))
        result.value = get<string>(o.at("value"));
    if (o.contains("args"))
        for (auto& a : get<A>(o.at("args")))
            result.args.push_back(decode(a));
    return result;
}
J readJson(const string& bytes) {
    J root;
    auto pos = bytes.begin();
    if (!picojson::parse(root, pos, bytes.end()).empty() ||
        std::any_of(pos, bytes.end(), [](char c) { return c != ' ' && c != '\n' && c != '\r' && c != '\t'; }))
        bad();
    return root;
}
int profileIndex(const J& value) {
    int id = integer(field(value, "hero"));
    for (size_t i = 0; i < roster.size(); ++i)
        if (roster[i].id == id)
            return int(i);
    bad();
}
Plan parse(const string& bytes, string* name) {
    auto root = readJson(bytes);
    if (integer(field(root, "version")) != 1)
        bad();
    Plan p;
    p.profile = profileIndex(root);
    for (auto& j : get<A>(field(root, "definitions"))) {
        auto& d = p.defs.emplace_back();
        d.id = get<string>(field(j, "id"));
        d.name = get<string>(field(j, "name"));
        d.constant = get<bool>(field(j, "constant"));
        for (auto& a : get<A>(field(j, "parameters")))
            d.params.push_back(get<string>(a));
        d.body = decode(field(j, "body"));
    }
    for (auto& j : get<A>(field(root, "rules"))) {
        auto& r = p.rules.emplace_back();
        r.enabled = get<bool>(field(j, "enabled"));
        r.skill = integer(field(j, "skill"));
        r.urgency = integer(field(j, "urgency"));
        r.when = decode(field(j, "when"));
        r.order.clear();
        for (auto& a : get<A>(field(j, "order")))
            r.order.push_back(integer(a));
        r.score = decode(field(j, "score"));
        r.condition = decode(field(j, "condition"));
        r.filter = decode(field(j, "filter"));
        r.sort = decode(field(j, "sort"));
        if (get<O>(j).contains("target"))
            r.target = decode(field(j, "target"));
    }
    validate(p);
    if (name && get<O>(root).contains("name")) {
        const auto& stored = get<string>(field(root, "name"));
        if (!stored.empty())
            *name = stored;
    }
    return p;
}
constexpr size_t limit = 4 * 1024 * 1024;
string readBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() < 0 || size_t(file.tellg()) > limit)
        bad();
    string bytes(size_t(file.tellg()), ' ');
    file.seekg(0);
    if (!file.read(bytes.data(), bytes.size()))
        bad();
    return bytes;
}
void writeBytes(const std::filesystem::path& path, const string& bytes) {
    if (path.has_parent_path())
        std::filesystem::create_directories(path.parent_path());
    auto temp = path;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary);
    out << bytes;
    out.close();
    if (!out)
        throw std::runtime_error("写入失败");
    std::filesystem::rename(temp, path);
}
} // namespace
Plan load(const std::filesystem::path& path, string* name) { return parse(readBytes(path), name); }
void save(const Plan& p, const std::filesystem::path& path, const string& name) {
    validate(p);
    A defs, rules;
    for (auto& d : p.defs) {
        A params;
        for (auto& s : d.params)
            params.emplace_back(s);
        defs.emplace_back(O{{"id", J(d.id)},
                            {"name", J(d.name)},
                            {"constant", J(d.constant)},
                            {"parameters", J(params)},
                            {"body", encode(d.body)}});
    }
    for (auto& r : p.rules) {
        A order;
        for (int t : r.order)
            order.emplace_back(double(t));
        rules.emplace_back(O{{"enabled", J(r.enabled)},
                             {"skill", J(double(r.skill))},
                             {"urgency", J(double(r.urgency))},
                             {"when", encode(r.when)},
                             {"order", J(order)},
                             {"condition", encode(r.condition)},
                             {"score", encode(r.score)},
                             {"filter", encode(r.filter)},
                             {"sort", encode(r.sort)},
                             {"target", encode(r.target)}});
    }
    O root{{"version", J(1.)},
           {"hero", J(double(roster[p.profile].id))},
           {"definitions", J(defs)},
           {"rules", J(rules)}};
    if (!name.empty())
        root["name"] = J(name);
    auto bytes = J(root).serialize(true);
    string checked;
    if (bytes.size() > limit || parse(bytes, &checked) != p || checked != name)
        bad();
    writeBytes(path, bytes);
}
static Lineup parseTeam(const string& bytes) {
    auto root = readJson(bytes);
    if (integer(field(root, "version")) != 1)
        bad();
    Lineup team{get<string>(field(root, "name")), get<string>(field(root, "arbiter"))};
    if (team.name.empty())
        bad();
    for (auto& j : get<A>(field(root, "members"))) {
        Member m;
        m.profile = profileIndex(j);
        m.policy = get<string>(field(j, "policy"));
        m.priority = integer(field(j, "priority"));
        if (m.policy.empty() || m.priority < 1 || m.priority > 5 ||
            std::ranges::any_of(team.members, [&](auto& other) { return other.profile == m.profile; }))
            bad();
        auto& levels = get<A>(field(j, "points"));
        if (levels.size() != 5)
            bad();
        int total = 0;
        for (int k = 0; k < 5; ++k) {
            m.points[k] = integer(levels[k]);
            total += m.points[k];
            if (m.points[k] > 2 || total > 3)
                bad();
        }
        team.members.push_back(m);
    }
    if (team.members.empty() || team.members.size() > 5)
        bad();
    return team;
}
Lineup loadTeam(const std::filesystem::path& path) { return parseTeam(readBytes(path)); }
void saveTeam(const Lineup& team, const std::filesystem::path& path) {
    A members;
    for (auto& m : team.members) {
        A levels;
        for (int n : m.points)
            levels.emplace_back(double(n));
        members.emplace_back(O{{"hero", J(double(roster.at(m.profile).id))},
                               {"points", J(levels)},
                               {"priority", J(double(m.priority))},
                               {"policy", J(m.policy)}});
    }
    auto bytes = J(O{{"version", J(1.)},
                     {"name", J(team.name)},
                     {"arbiter", J(team.arbiter)},
                     {"members", J(members)}})
                     .serialize(true);
    if (bytes.size() > limit || parseTeam(bytes) != team)
        bad();
    writeBytes(path, bytes);
}
} // namespace strategy
