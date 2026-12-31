#include "model.hpp"

namespace strategy {
using std::to_string;
const std::vector<Query>& queries(int profile) {
    static const auto all = [] {
        std::array<std::vector<Query>, roster.size()> result;
        for (size_t h = 0; h < roster.size(); ++h) {
            auto& info = roster[h];
            auto& list = result[h];
            list = {{"alive", "敌方存活人数", "人"}, {"mp", "自身法力值", "MP"},
                    {"ap", "自身行动力", "AP"},      {"hp", "自身生命值", "HP"},
                    {"maxMp", "自身法力上限", "MP"}, {"maxAp", "自身行动力上限", "AP"},
                    {"maxHp", "自身生命上限", "HP"}, {"hpRatio", "自身生命比例", "%"},
                    {"mpRatio", "自身法力比例", "%"}};
            if (h != 2)
                list.push_back({"hits", h == 0 ? "冰雨术最大覆盖人数" : "战气罡风最大覆盖人数", "人"});
            const auto& ids = info.keys;
            for (int i = 0; i < 4; i++) {
                string s = i == 0 ? "大招" : info.actions[i];
                list.push_back({ids[i] + ".cd", s + "剩余冷却", "秒"});
                list.push_back({ids[i] + ".mp", s + "法力消耗", "MP"});
                list.push_back({ids[i] + ".ap", s + "行动力消耗", "AP"});
                list.push_back({ids[i] + ".duration", s + "冷却时长", "秒"});
            }
        }
        return result;
    }();
    return all.at(profile);
}
const std::vector<Op>& ops() {
    static const std::vector<Op> list{{"ge", "≥", boolean, {number, number}},
                                      {"le", "≤", boolean, {number, number}},
                                      {"eq", "=", boolean, {number, number}},
                                      {"gt", ">", boolean, {number, number}},
                                      {"lt", "<", boolean, {number, number}},
                                      {"ne", "≠", boolean, {number, number}},
                                      {"add", "+", number, {number, number}},
                                      {"sub", "-", number, {number, number}},
                                      {"mul", "×", number, {number, number}},
                                      {"div", "÷", number, {number, number}},
                                      {"min", "最小值", number, {number, number}},
                                      {"max", "最大值", number, {number, number}},
                                      {"and", "且", boolean, {boolean, boolean}},
                                      {"or", "或", boolean, {boolean, boolean}},
                                      {"not", "非", boolean, {boolean}},
                                      {"if", "条件选择", any, {boolean, any, any}},
                                      {"missing", "为空", boolean, {any}},
                                      {"fallback", "缺省值", any, {any, any}},
                                      {"self", "自身", hero, {}},
                                      {"enemies", "敌方英雄", heroes, {}},
                                      {"allies", "己方英雄", heroes, {}},
                                      {"living", "敌方存活英雄", heroes, {}},
                                      {"positions", "敌方阵位", tiles, {}},
                                      {"health", "生命值", number, {hero}},
                                      {"ratio", "生命比例", number, {hero}},
                                      {"chill", "自身施加的冰寒层数", number, {hero}},
                                      {"stunned", "眩晕", boolean, {hero}},
                                      {"adjacent", "相邻", boolean, {hero, hero}},
                                      {"slot", "英雄阵位", number, {hero}},
                                      {"coverage", "连续三格覆盖人数", number, {tile}},
                                      {"start", "起始阵位", number, {tile}},
                                      {"filter", "筛选", heroes, {heroes, boolean}},
                                      {"sort", "升序排列", heroes, {heroes, number}},
                                      {"take", "截取前几项", heroes, {heroes, number}},
                                      {"count", "数量", number, {heroes}},
                                      {"sum", "求和", number, {heroes, number}},
                                      {"first", "首项", hero, {heroes}},
                                      {"argmax", "最大值对应元素", hero, {heroes, number}},
                                      {"argmin", "最小值对应元素", hero, {heroes, number}},
                                      {"maximum", "最大值聚合", number, {heroes, number}},
                                      {"minimum", "最小值聚合", number, {heroes, number}}};
    return list;
}
const Op* operation(const string& id) {
    for (auto& op : ops())
        if (op.id == id)
            return &op;
    return nullptr;
}
const Query* query(const string& id, int profile) {
    for (auto& q : queries(profile))
        if (q.id == id)
            return &q;
    return nullptr;
}
const Definition* definition(const Plan& p, const string& id) {
    for (auto& d : p.defs)
        if (d.id == id)
            return &d;
    return nullptr;
}
static bool has(const Expr& e, const string& id) {
    if (e.op == "call" && e.value == id)
        return true;
    for (auto& a : e.args)
        if (has(a, id))
            return true;
    return false;
}
bool references(const Plan& p, const string& id) {
    for (auto& d : p.defs)
        if (has(d.body, id))
            return true;
    for (auto& r : p.rules)
        if (has(r.condition, id) || has(r.filter, id) || has(r.score, id) || has(r.sort, id) ||
            has(r.target, id))
            return true;
    return false;
}
Expr comparison(string left, string op, string value) {
    return {op, "", {{"query", left}, {"number", value}}};
}
Plan preset(int index) {
    Plan p;
    auto add = [&](int skill, int level, std::vector<Expr> tests = {}) {
        p.rules.push_back({skill, level, true, {"all", "", tests}});
    };
    auto reserve = [](string ap) {
        return Expr{"either", "", {comparison("ultimate.cd", "gt", "0"), comparison("ap", "ge", ap)}};
    };
    if (index == 0) {
        add(0, 4, {comparison("alive", "ge", "3")});
        add(2, 3, {comparison("hits"), reserve("135")});
        add(1, 2, {reserve("130")});
        add(3, 1, {comparison("ap", "gt", "140")});
    } else if (index == 1) {
        add(0, 4, {comparison("alive", "ge", "3")});
        add(1, 2,
            {{"ge", "", {{"query", "mp"}, {"query", "bolt.mp"}}},
             {"either", "", {comparison("alive", "le", "2"), comparison("ap", "ge", "100")}}});
        add(2, 2, {comparison("hits")});
        add(3, 1, {comparison("ap", "ge", "120")});
    } else if (index == 2) {
        add(2, 4, {comparison("hits")});
        add(0, 2, {comparison()});
        add(1, 2);
        add(3, 1);
    } else {
        add(1, 2, {comparison("mp", "ge", "1100")});
        add(3, 2);
        add(4, 2);
    }
    return p;
}
string advancedReason(const Plan& p) {
    if (!p.defs.empty())
        return "已定义常量或宏";
    int i = 0;
    for (auto& r : p.rules) {
        ++i;
        if (!r.condition.op.empty() || !r.score.op.empty() || !r.filter.op.empty() || !r.sort.op.empty() ||
            !r.target.op.empty())
            return "规则 " + to_string(i) + " 使用高级表达式";
    }
    return {};
}
string summary(const Plan& p, const Expr& e, const Definition* scope) {
    auto& k = e.op;
    if (k.empty())
        return "默认";
    if (k == "number")
        return e.value;
    if (k == "query")
        return query(e.value, p.profile)->label;
    if (k == "current")
        return "当前对象";
    if (k == "param")
        return scope->params.at(std::stoul(e.value));
    auto* op = operation(k);
    auto* def = k == "call" ? definition(p, e.value) : nullptr;
    bool group = k == "all" || k == "either";
    string label = op ? op->label : def ? def->name : "";
    if (e.args.empty())
        return group ? "无条件" : label;
    string sep = group ? (k == "all" ? " 且 " : " 或 ") : ", ";
    if (op && op->result == boolean && op->inputs == std::vector<Type>{number, number}) {
        sep = " " + label + " ";
        label = "";
    }
    string s;
    for (auto& a : e.args) {
        if (!s.empty())
            s += sep;
        string part = summary(p, a, scope);
        s += (group && a.args.size() > 1 && (a.op == "all" || a.op == "either")) ? "(" + part + ")" : part;
    }
    return label.empty() ? s : label + "(" + s + ")";
}
} // namespace strategy
