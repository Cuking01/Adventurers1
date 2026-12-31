#include "model.hpp"
#include <fstream>
#include <stdexcept>
using namespace strategy;
void check(bool b) {
    if (!b)
        throw std::runtime_error("strategy test failed");
}
template <class F> void reject(F f) {
    try {
        f();
    } catch (const std::invalid_argument&) {
        return;
    }
    check(false);
}
int main() {
    auto file = std::filesystem::path("strategy-test.json");
    for (int i = 0; i < 4; i++) {
        auto p = preset(i);
        save(p, file);
        check(load(file) == p);
    }
    string title = "旧存档";
    load(file, &title);
    check(title == "旧存档");
    save(preset(0), file, "冰棍 / 控场");
    check(load(file, &title) == preset(0) && title == "冰棍 / 控场");
    auto p = preset(0);
    Expr current{"current"};
    Expr adjacent{"adjacent", "", {current, {"param", "0"}}};
    Expr filtered{"filter", "", {{"enemies"}, adjacent}};
    p.defs.push_back({"m1", "相邻人数", false, {"候选"}, {"count", "", {filtered}}});
    Expr call{"call", "m1", {current}};
    Expr best{"argmax", "", {{"enemies"}, call}};
    p.rules[0].score = {"health", "", {best}};
    p.rules[2].target = best;
    p.defs.push_back({"m2", "集合原样返回", false, {"范围"}, {"param", "0"}});
    p.rules[3].target = {"first", "", {{"call", "m2", {{"living"}}}}};
    validate(p);
    p.rules[2].target = {"first", "", {{"positions"}}};
    reject([&] { validate(p); });
    p.rules[2].target = best;
    auto out = expand(p, best, any, hero);
    auto& inner = out.args[1].args[0];
    check(inner.binding != out.binding && inner.args[1].args[0].binding == inner.binding &&
          inner.args[1].args[1].binding == out.binding);
    p.rules[1].filter = {"ge", "", {{"coverage", "", {current}}, {"number", "2"}}};
    save(p, file);
    check(load(file) == p);
    p.defs[0].body = call;
    reject([&] { save(p, file); });
    p = load(file);
    p.rules[0].score = call;
    reject([&] { validate(p); });
    p = load(file);
    p.rules[1].skill = 1;
    reject([&] { validate(p); });
    std::ofstream(file) << "{}";
    reject([&] { load(file); });
    for (int h = 1; h < 3; ++h) {
        Plan custom;
        custom.profile = h;
        Rule action;
        action.skill = 0;
        action.target = h == 1 ? Expr{"first", "", {{"positions"}}} : Expr{"first", "", {{"enemies"}}};
        action.when.args.push_back(comparison(roster[h].keys[1] + ".cd", "le", "0"));
        custom.rules.push_back(action);
        save(custom, file);
        check(load(file) == custom);
        custom.rules[0].skill = 2;
        reject([&] { validate(custom); });
        custom.rules[0].target = {};
        custom.rules[0].when.args[0] = comparison("bolt.cd");
        reject([&] { validate(custom); });
    }
    Lineup team{"试验队",
                "arbiter-plan-1",
                {{1, "copper-plan-1.json", {0, 0, 2, 1, 0}, 4}, {0, "preset-0"}, {2, "sunshine-plan-2"}}};
    saveTeam(team, file);
    check(loadTeam(file) == team);
    for (int i = 0; i < 6; ++i) {
        auto bad = team;
        if (i == 0)
            bad.members.clear();
        if (i == 1)
            bad.members[1].profile = 1;
        if (i == 2)
            bad.members[0].points[0] = 1;
        if (i == 3)
            bad.members[1].points[0] = 3;
        if (i == 4)
            bad.members[2].priority = 0;
        if (i == 5)
            bad.members[0].policy.clear();
        reject([&] { saveTeam(bad, file); });
        check(loadTeam(file) == team);
    }
    std::swap(team.members[1], team.members[0]);
    team.arbiter.clear();
    saveTeam(team, file);
    check(loadTeam(file) == team);
    std::filesystem::remove(file);
}
