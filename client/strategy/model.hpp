#pragma once
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace strategy {
using std::string;
using Strings = std::vector<string>;
struct Expr {
    string op, value;
    std::vector<Expr> args;
    int binding = 0; // Resolved only in the expanded copy.
    bool operator==(const Expr&) const = default;
};
struct Definition {
    string id, name;
    bool constant = false;
    Strings params;
    Expr body{"number", "0"};
    bool operator==(const Definition&) const = default;
};
struct Rule {
    int skill = 1, urgency = 2;
    bool enabled = true;
    Expr when{"all"};
    std::vector<int> order{0};
    Expr condition, score, filter, sort, target;
    bool operator==(const Rule&) const = default;
};
struct Plan {
    std::vector<Rule> rules;
    std::vector<Definition> defs;
    int profile = 0;
    bool operator==(const Plan&) const = default;
};
inline const Strings skills{"真是冰天下之大棍！", "寒冰箭", "冰雨术", "普通攻击", "等待"};
inline const Strings levels{"最低", "低", "普通", "高", "紧急"};
inline const Strings targets{"生命值最低", "冰寒层数最高", "生命值最高", "阵位最靠前"};
inline const Strings presets{"纯冰棍 · 经典", "霜寒集火", "群体压制", "节省法力"};
struct Query {
    string id, label, unit;
};
const std::vector<Query>& queries(int profile = 0);
const Query* query(const string&, int profile = 0);
enum Type { any, number, boolean, hero, heroes, tile, tiles };
struct Profile {
    int id;
    string key, name, image, passive;
    Strings actions, keys, sorting;
    std::array<Type, 5> aim;
};
inline const std::array<Profile, 3> roster{{{0x102,
                                             "ice",
                                             "冰棍",
                                             "ice-stick",
                                             "彻骨之寒",
                                             skills,
                                             {"ultimate", "bolt", "rain", "basic"},
                                             targets,
                                             {any, hero, tile, hero, any}},
                                            {0x101,
                                             "copper",
                                             "王者铜",
                                             "copper-king",
                                             "坚韧不屈",
                                             {"战气罡风", "冲锋斩", "陷阵", "普通攻击", "等待"},
                                             {"gale", "charge", "taunt", "basic"},
                                             {"生命值最低", "生命值最高", "阵位最靠前"},
                                             {tile, hero, any, hero, any}},
                                            {0x103,
                                             "sunshine",
                                             "阳光加冰",
                                             "sunshine-ice",
                                             "蛰伏",
                                             {"最终追猎", "刺杀", "隐匿", "普通攻击", "等待"},
                                             {"hunt", "assassinate", "conceal", "basic"},
                                             {"生命值最低", "生命值最高", "阵位最靠前"},
                                             {hero, hero, any, hero, any}}}};
struct Member {
    int profile = 0;
    string policy;
    std::array<int, 5> points{};
    int priority = 1;
    bool operator==(const Member&) const = default;
};
struct Lineup {
    string name, arbiter;
    std::vector<Member> members;
    bool operator==(const Lineup&) const = default;
};
Lineup loadTeam(const std::filesystem::path&);
void saveTeam(const Lineup&, const std::filesystem::path&);
struct Op {
    string id, label;
    Type result;
    std::vector<Type> inputs;
};
const std::vector<Op>& ops();
const Op* operation(const string&);
const Definition* definition(const Plan&, const string&);
bool references(const Plan&, const string&);
string summary(const Plan&, const Expr&, const Definition* scope = nullptr);
Plan preset(int index);
Expr comparison(string left = "alive", string op = "ge", string value = "2");
string advancedReason(const Plan&);
Expr expand(const Plan&, const Expr&, Type current = any, Type result = any);
void validate(const Plan&);
Plan load(const std::filesystem::path&, string* name = nullptr);
void save(const Plan&, const std::filesystem::path&, const string& name = {});
} // namespace strategy
