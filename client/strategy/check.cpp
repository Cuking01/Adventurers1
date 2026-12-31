#include "model.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>

namespace strategy {
namespace {
void require(bool ok, const char* msg = "表达式类型不匹配") {
    if (!ok)
        throw std::invalid_argument(msg);
}
int param(const string& s) {
    int i = -1;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), i);
    require(ec == std::errc{} && ptr == s.data() + s.size() && i >= 0, "参数引用无效");
    return i;
}
void shape(const Plan& p, const Expr& e, int params, int depth = 0) {
    require(depth <= 40, "表达式嵌套过深");
    auto& k = e.op;
    size_t arity = 0;
    if (k == "number") {
        double v;
        auto [end, ec] = std::from_chars(e.value.data(), e.value.data() + e.value.size(), v);
        require(ec == std::errc{} && end == e.value.data() + e.value.size() && std::isfinite(v),
                "请输入有效数字");
    } else if (k == "query")
        require(query(e.value, p.profile), "未知查询");
    else if (k == "param")
        require(param(e.value) < params, "参数引用无效");
    else if (k == "call") {
        auto* d = definition(p, e.value);
        require(d, "未找到宏");
        arity = d->params.size();
    } else if (k != "current") {
        auto* op = operation(k);
        require(op && (k != "chill" || p.profile == 0), "未知运算");
        arity = op->inputs.size();
    }
    require(e.args.size() == arity, "参数数量不匹配");
    for (auto& child : e.args)
        shape(p, child, params, depth + 1);
}
void ordinary(const Plan& p, const Expr& e, bool root = false) {
    if (e.op == "all" || e.op == "either") {
        require(root || !e.args.empty(), "子条件组不能为空");
        for (auto& a : e.args)
            ordinary(p, a);
        return;
    }
    require(!root && e.args.size() == 2 && e.args[0].op == "query");
    shape(p, e, 0);
    auto* op = operation(e.op);
    require(op && op->result == boolean && op->inputs == std::vector<Type>{number, number});
    const auto& rhs = e.args[1];
    require(rhs.op == "number" || (rhs.op == "query" && query(rhs.value, p.profile)->unit ==
                                                            query(e.args[0].value, p.profile)->unit));
}
// Keep the environment of the actual argument. Expanding it under the callee's
// current element would capture references from the caller's collection.
struct Context {
    Type current = any;
    int binding = 0;
    const Expr* call = nullptr;
    const Context* caller = nullptr;
};
struct Resolver {
    const Plan& plan;
    int next = 1, remaining = 8192;
    Type visit(const Expr& src, Expr& out, Context ctx, int depth = 0) {
        require(--remaining >= 0 && depth < 128, "宏展开超出限制");
        auto& k = src.op;
        if (k == "param") {
            require(ctx.call && ctx.caller);
            return visit(ctx.call->args.at(param(src.value)), out, *ctx.caller, depth + 1);
        }
        if (k == "call") {
            auto* d = definition(plan, src.value);
            return visit(d->body, out, {any, 0, &src, &ctx}, depth + 1);
        }
        out.op = k;
        out.value = src.value;
        if (k == "current") {
            require(ctx.current != any, "当前对象缺少集合");
            out.binding = ctx.binding;
            return ctx.current;
        }
        if (k == "number" || k == "query")
            return number;
        auto& op = *operation(k);
        Type result = op.result, collection = any;
        for (size_t i = 0; i < src.args.size(); i++) {
            auto sub = ctx;
            if (i == 1 && collection != any && k != "take") {
                out.binding = ++next;
                sub.current = collection == heroes ? hero : tile;
                sub.binding = out.binding;
            }
            auto actual = visit(src.args[i], out.args.emplace_back(), sub, depth + 1);
            auto expect = op.inputs[i];
            if (expect == heroes) {
                require(actual == heroes || actual == tiles);
                collection = actual;
                if (result == heroes)
                    result = collection;
                if (result == hero && collection == tiles)
                    result = tile;
            } else if (expect == any) {
                if (result == any)
                    result = actual;
                else if (k != "missing")
                    require(result == actual);
            } else
                require(actual == expect);
        }
        return result;
    }
};
} // namespace
Expr expand(const Plan& p, const Expr& e, Type current, Type result) {
    shape(p, e, 0);
    Expr out;
    auto t = Resolver{p}.visit(e, out, {current, 1});
    require(result == any || result == t);
    return out;
}
void validate(const Plan& p) {
    require(p.profile >= 0 && p.profile < int(roster.size()), "未知英雄");
    const auto& profile = roster[p.profile];
    std::set<string> names, ids;
    for (size_t i = 0; i < p.defs.size(); i++) {
        auto& d = p.defs[i];
        require(!d.id.empty() && ids.insert(d.id).second, "定义编号重复");
        require(!d.name.empty() && names.insert(d.name).second, "定义名称重复");
        require(!d.constant || (d.params.empty() && d.body.op == "number"), "常量必须是数字");
        std::set<string> params;
        for (auto& name : d.params)
            require(!name.empty() && params.insert(name).second, "参数名称重复");
        shape(p, d.body, int(d.params.size()));
        auto check = [&](auto& self, const Expr& e) -> void {
            if (e.op == "call")
                require(definition(p, e.value) < &d, "宏只能引用前面的定义");
            for (auto& a : e.args)
                self(self, a);
        };
        check(check, d.body);
    }
    for (auto& r : p.rules) {
        require(r.skill >= 0 && r.skill < 5 && r.urgency >= 0 && r.urgency < 5, "技能或紧急程度无效");
        require(!r.order.empty() && r.order.size() <= profile.sorting.size(), "目标排序无效");
        for (int t : r.order)
            require(t >= 0 && t < int(profile.sorting.size()), "目标排序无效");
        ordinary(p, r.when, true);
        const auto candidate = profile.aim[r.skill];
        require(candidate != any || (r.filter.op.empty() && r.sort.op.empty() && r.target.op.empty()),
                "此技能不需要目标");
        require(r.skill != 4 || r.score.op.empty(), "等待不参与评分");
        if (!r.target.op.empty()) {
            require(r.filter.op.empty() && r.sort.op.empty(), "直接指定目标时不可另设筛选和排序");
            expand(p, r.target, any, candidate);
        }
        if (!r.score.op.empty())
            expand(p, r.score, any, number);
        if (!r.condition.op.empty())
            expand(p, r.condition, any, boolean);
        if (!r.filter.op.empty())
            expand(p, r.filter, candidate, boolean);
        if (!r.sort.op.empty())
            expand(p, r.sort, candidate, number);
    }
}
} // namespace strategy
