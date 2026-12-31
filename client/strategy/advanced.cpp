#include "style.hpp"
#include <stdexcept>
namespace strategy {
namespace {
Expr initial(Type type) {
    if (type == boolean)
        return comparison();
    if (type == hero)
        return {"self"};
    if (type == heroes)
        return {"living"};
    if (type == tiles)
        return {"positions"};
    if (type == tile)
        return {"first", "", {{"positions"}}};
    return {"number", "0"};
}
string signature(const Definition& d) {
    string s = d.name;
    if (!d.constant) {
        s += "(";
        for (size_t i = 0; i < d.params.size(); i++)
            s += (i ? ", " : "") + d.params[i];
        s += ")";
    }
    return s;
}
} // namespace
static Type fieldType(Expr Rule::* field, Type aim) {
    if (field == &Rule::target)
        return aim;
    if (field == &Rule::filter || field == &Rule::condition)
        return boolean;
    return number;
}
void Editor::startExpression(Expr Rule::* f) {
    field = f;
    page = expression;
    subScroll = 0;
    message.clear();
    expr = plan().rules[slot().open].*field;
    if (expr.op.empty())
        expr = initial(fieldType(field, roster[plan().profile].aim[plan().rules[slot().open].skill]));
}
void Editor::apply() {
    Plan next = plan();
    if (page == macro) {
        if (defIndex == int(next.defs.size()))
            next.defs.push_back(draft);
        else
            next.defs[defIndex] = draft;
    } else {
        if (field == &Rule::score && expr.op == "number" && expr.value == "0")
            expr = {};
        next.rules[slot().open].*field = expr;
    }
    try {
        validate(next);
    } catch (const std::invalid_argument& e) {
        message = e.what();
        return;
    }
    message.clear();
    plan() = std::move(next);
    page = page == macro ? definitions : rules;
    subScroll = 0;
}
void Editor::chooseNode(Expr& node, Type expected, Type current) {
    Strings names;
    std::vector<Expr> options;
    auto offer = [&](string name, Expr value) {
        names.push_back(name);
        options.push_back(std::move(value));
    };
    if (page == macro)
        for (int i = 0; i < int(draft.params.size()); i++)
            offer("参数 · " + draft.params[i], {"param", to_string(i)});
    if (expected == number || expected == any)
        offer("固定值", initial(number));
    if (current != any)
        offer("当前对象", {"current"});
    for (int i = 0; i < int(plan().defs.size()) && (page != macro || i < defIndex); i++) {
        auto& d = plan().defs[i];
        offer(signature(d), {"call", d.id, std::vector<Expr>(d.params.size(), initial(any))});
    }
    for (auto& op : ops()) {
        if (plan().profile != 0 && op.id == "chill")
            continue;
        if (expected != any && op.result != any && expected != op.result &&
            !(expected == heroes && op.result == tiles) && !(expected == tile && op.result == hero))
            continue;
        Expr candidate{op.id};
        for (Type t : op.inputs)
            candidate.args.push_back(initial(t));
        offer(op.label, candidate);
    }
    if (expected == number || expected == any)
        for (auto& q : queries(plan().profile))
            offer(q.label, {"query", q.id});
    select("选择表达式", names, [&node, options](int i) {
        Expr next = options[i];
        auto* before = operation(node.op);
        auto* after = operation(next.op);
        if (before && after && before->inputs == after->inputs)
            next.args = node.args;
        node = std::move(next);
    });
}
void Editor::node(Expr& e, int depth, int& y, string path, Type expected, Type current, string name) {
    int x = 397 + std::min(depth, 8) * 30;
    auto* op = operation(e.op);
    auto* def = e.op == "call" ? definition(plan(), e.value) : nullptr;
    string desc = summary(plan(), e, page == macro ? &draft : nullptr);
    bool closed = slot().folded.contains(path);
    if (!e.args.empty() && button(x, y, 32, closed ? ">" : "-", paper, blue)) {
        if (closed)
            slot().folded.erase(path);
        else
            slot().folded.insert(path);
    }
    label(x + 40, y + 7, name, 15, blue, 125);
    if (!(page == macro && draft.constant) && button(x + 166, y, 190,
                                                     op                 ? op->label
                                                     : def              ? def->name
                                                     : e.op == "number" ? "固定值"
                                                                        : desc,
                                                     pale, ink))
        chooseNode(e, expected, current);
    if (e.op == "number") {
        if (button(x + 364, y, 167, e.value, paper, ink))
            edit("数值", e.value, [this, &e](string v) {
                try {
                    Expr n{"number", v};
                    expand(plan(), n);
                    e = n;
                } catch (const std::exception&) {
                    message = "请输入有效数字";
                }
            });
    } else if (!e.args.empty())
        label(x + 368, y + 7, desc, 15, muted, 830 - x);
    y += 40;
    if (closed)
        return;
    int start = y;
    for (int i = 0; i < int(e.args.size()); ++i) {
        string arg = def ? def->params[i] : "第 " + to_string(i + 1) + " 项";
        Type bound = current;
        if (op && op->inputs[0] == heroes) {
            arg = i == 0 ? "集合" : e.op == "filter" ? "保留条件" : e.op == "take" ? "数量" : "逐项计算";
            if (i == 1 && e.op != "take")
                bound = hero;
        } else if (e.op == "if")
            arg = Strings{"条件", "成立", "不成立"}[i];
        node(e.args[i], depth + 1, y, path + "/" + to_string(i), op ? op->inputs[i] : any, bound, arg);
    }
    if (start < y)
        DrawRectangle(x + 13, start - 6, 2, y - start, pale);
}
void Editor::drawAdvanced() {
    auto& defs = plan().defs;
    if (!modal())
        subScroll = std::max(0, subScroll - int(GetMouseWheelMove() * 60));
    int y = 192 - subScroll;
    if (page == definitions) {
        label(380, 122, "常量与宏", 24, ink);
        auto create = [&](bool constant) {
            int i = 1;
            while (definition(plan(), "d" + to_string(i)))
                ++i;
            defIndex = int(defs.size());
            draft = {"d" + to_string(i), (constant ? "常量" : "宏") + to_string(i), constant};
            if (!constant)
                draft.params = {"候选"};
            page = macro;
            subScroll = 0;
            message.clear();
        };
        if (button(914, 118, 140, "+ 常量", paper, blue, 38))
            create(true);
        if (button(1065, 118, 140, "+ 宏", paper, blue, 38))
            create(false);
        clip(176, 640);
        if (defs.empty())
            label(415, 245, "添加常量或宏，在不同的规则中重复使用。", 18, muted);
        for (int i = 0; i < int(defs.size()); i++) {
            auto& d = defs[i];
            if (button(386, y, 692, signature(d) + " = " + summary(plan(), d.body, &d), paper, blue, 48)) {
                draft = d;
                defIndex = i;
                page = macro;
                subScroll = 0;
                message.clear();
            }
            if (button(1091, y, 101, "删除", warm, rust, 48)) {
                if (references(plan(), d.id))
                    message = "仍被引用，请先移除引用";
                else
                    change([this, i] { plan().defs.erase(plan().defs.begin() + i); });
            }
            y += 60;
        }
    } else {
        bool defining = page == macro;
        string heading = defining                    ? (draft.constant ? "编辑常量" : "编辑宏")
                         : field == &Rule::condition ? "附加条件"
                         : field == &Rule::score     ? "附加评分"
                         : field == &Rule::target    ? "直接指定目标"
                         : field == &Rule::sort      ? "排序分值"
                                                     : "候选筛选";
        label(380, 122, heading, 23, ink);
        if (button(1080, 117, 123, "应用", blue, WHITE, 39)) {
            apply();
            return;
        }
        if (!defining && button(918, 117, 145, "恢复默认", paper, rust, 39)) {
            expr = {};
            apply();
            return;
        }
        clip(176, 640);
        if (defining) {
            label(401, y + 8, "名称", 16, ink);
            if (button(483, y, 262, draft.name, paper, blue, 36))
                edit("名称", draft.name, [this](string v) { draft.name = v; });
            bool inUse = references(plan(), draft.id);
            if (!draft.constant && button(763, y, 169, "+ 添加参数", pale, blue, 36)) {
                if (inUse)
                    message = "已被引用，只能修改参数名";
                else
                    edit("参数名称", "", [this](string v) { draft.params.push_back(v); });
            }
            y += 51;
            for (int i = 0; i < int(draft.params.size()); i++) {
                label(401, y + 7, "参数 " + to_string(i + 1), 15, ink);
                if (button(483, y, 262, draft.params[i], paper, ink))
                    edit("参数名称", draft.params[i], [this, i](string v) { draft.params[i] = v; });
                if (i == int(draft.params.size()) - 1 && button(763, y, 112, "移除末项", warm, rust)) {
                    auto uses = [&](auto& self, const Expr& e) -> bool {
                        if (e.op == "param" && e.value == to_string(i))
                            return true;
                        for (auto& a : e.args)
                            if (self(self, a))
                                return true;
                        return false;
                    };
                    if (inUse || uses(uses, draft.body))
                        message = "参数仍被引用";
                    else
                        draft.params.pop_back();
                }
                y += 40;
            }
            y += 14;
        } else {
            label(401, y,
                  field == &Rule::score    ? "紧急程度与英雄优先级相同时，分值高者优先。"
                  : field == &Rule::target ? "直接使用表达式结果。目标不合法时跳过这条规则。"
                  : field == &Rule::filter ? "保留条件成立的合法候选，当前对象指向正在判断的候选。"
                  : field == &Rule::sort   ? "分值高者优先，平局时再按原目标排序。"
                                           : "同时满足本表达式和普通条件组时才尝试行动。",
                  15, muted);
            y += 42;
        }
        Type current = any;
        if (!defining && (field == &Rule::filter || field == &Rule::sort))
            current = roster[plan().profile].aim[plan().rules[slot().open].skill];
        node(defining ? draft.body : expr, 0, y, "expr",
             defining ? any : fieldType(field, roster[plan().profile].aim[plan().rules[slot().open].skill]),
             current, "表达式");
    }
    unclip();
    subScroll = std::clamp(subScroll, 0, std::max(0, y + subScroll - 630));
}
} // namespace strategy
