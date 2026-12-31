#include "style.hpp"
namespace strategy {
namespace {
void skillIcon(int x, int y, int skill, int profile) {
    constexpr Color colors[] = {{94, 81, 172, 255}, {40, 136, 194, 255}, {68, 96, 167, 255}, rust, muted};
    frame(x, y, 42, 42, colors[skill], gold);
    auto stroke = [&](float a, float b, float c, float d) {
        DrawLineEx({x + a, y + b}, {x + c, y + d}, 2.3f, WHITE);
    };
    if (profile != 0 && skill < 3) {
        if (skill == 0 && profile == 1) {
            for (int d : {0, 7, 14}) {
                stroke(7, 11 + d, 29 - d / 2, 11 + d);
                stroke(29 - d / 2, 11 + d, 34 - d / 2, 7 + d);
            }
        } else if (skill == 0) {
            DrawCircleLines(x + 21, y + 21, 10, WHITE);
            stroke(21, 5, 21, 15);
            stroke(21, 27, 21, 37);
            stroke(5, 21, 15, 21);
            stroke(27, 21, 37, 21);
        } else if (skill == 1) {
            for (int d : {0, 8, 16}) {
                stroke(8 + d, 11, 17 + d, 21);
                stroke(17 + d, 21, 8 + d, 31);
            }
        } else if (profile == 1) {
            stroke(9, 11, 21, 7);
            stroke(21, 7, 33, 11);
            stroke(9, 11, 11, 25);
            stroke(33, 11, 31, 25);
            stroke(11, 25, 21, 35);
            stroke(31, 25, 21, 35);
            stroke(21, 8, 21, 34);
        } else {
            stroke(6, 21, 21, 12);
            stroke(21, 12, 36, 21);
            stroke(6, 21, 21, 30);
            stroke(21, 30, 36, 21);
            DrawCircle(x + 21, y + 21, 4, WHITE);
            stroke(8, 34, 34, 8);
        }
        return;
    }
    switch (skill) {
    case 0:
        stroke(21, 6, 21, 36);
        stroke(8, 13, 34, 29);
        stroke(8, 29, 34, 13);
        for (int d : {-1, 1}) {
            stroke(16, 21 + 12 * d, 21, 21 + 7 * d);
            stroke(26, 21 + 12 * d, 21, 21 + 7 * d);
        }
        break;
    case 1:
        stroke(8, 34, 31, 10);
        stroke(31, 10, 15, 15);
        stroke(31, 10, 26, 26);
        stroke(15, 15, 23, 18);
        stroke(23, 18, 26, 26);
        stroke(10, 24, 18, 32);
        break;
    case 2:
        for (int i : {0, 10, 20}) {
            int t = i == 10 ? 4 : 0;
            stroke(i + 14, 10 - t, i + 8, 28 + t);
            stroke(i + 8, 28 + t, i + 14, 22 + t);
        }
        break;
    case 3:
        stroke(9, 33, 16, 26);
        stroke(10, 21, 21, 32);
        stroke(13, 24, 28, 9);
        stroke(18, 29, 33, 14);
        stroke(27, 9, 33, 9);
        stroke(33, 9, 33, 15);
        break;
    default:
        stroke(16, 10, 16, 32);
        stroke(26, 10, 26, 32);
    }
}
void prune(Expr& e) {
    for (auto& a : e.args)
        if (a.op == "all" || a.op == "either")
            prune(a);
    std::erase_if(e.args, [](auto& a) { return (a.op == "all" || a.op == "either") && a.args.empty(); });
}
} // namespace
void Editor::group(Expr& e, int depth, int& y, string path) {
    int x = 401 + std::min(depth, 5) * 26;
    bool all = e.op == "all";
    auto& s = slot();
    auto color = all ? blue : rust;
    bool fold = s.folded.contains(path);
    if (button(x, y, 30, fold ? ">" : "-", paper, color)) {
        if (fold)
            s.folded.erase(path);
        else
            s.folded.insert(path);
    }
    if (s.builtin()) {
        box(x + 35, y, 106, 32, all ? pale : warm);
        label(x + 35, y + 7, all ? "全部满足" : "任一满足", 15, color, 106, true);
    } else if (button(x + 35, y, 106, all ? "全部满足" : "任一满足", all ? pale : warm, color))
        change([&e, all] { e.op = all ? "either" : "all"; });
    if (fold)
        label(x + 152, y + 7, summary(plan(), e), 15, ink, 1140 - x - 152);
    else {
        if (!s.builtin() && button(x + 149, y, 88, "+ 条件", paper, color))
            change([&e] { e.args.push_back(comparison()); });
        if (!s.builtin() && button(x + 245, y, 100, "+ 条件组", paper, color))
            change([&e, all] { e.args.push_back({all ? "either" : "all", "", {comparison()}}); });
        if (e.args.empty())
            label(x + 360, y + 7, "无条件", 15, muted);
    }
    y += 39;
    if (fold)
        return;
    int begin = y;
    for (int i = 0; i < int(e.args.size()); ++i) {
        auto& a = e.args[i];
        if (!s.builtin() && button(1156, y, 36, "×", paper, rust)) {
            change([this, &e, i] {
                e.args.erase(e.args.begin() + i);
                prune(plan().rules[slot().open].when);
                slot().folded.clear();
            });
        }
        DrawRectangle(x + 12, y + 15, 11, 2, Fade(color, .5f));
        if (a.op == "all" || a.op == "either") {
            group(a, depth + 1, y, path + "/" + to_string(i));
            continue;
        }
        auto& left = a.args[0];
        auto& right = a.args[1];
        int u = x + 26;
        auto* q = query(left.value, plan().profile);
        if (s.builtin()) {
            label(u + 10, y + 7, summary(plan(), a) + (right.op == "number" ? " " + q->unit : ""), 16, ink,
                  1130 - u);
            y += 39;
            continue;
        }
        if (button(u, y, 185, q->label, paper, ink)) {
            Strings values;
            for (auto& entry : queries(plan().profile))
                values.push_back(entry.label + " (" + entry.unit + ")");
            select("比较项", values, [this, &left, &right](int j) {
                message.clear();
                left.value = queries(plan().profile)[j].id;
                if (right.op == "query" &&
                    query(right.value, plan().profile)->unit != queries(plan().profile)[j].unit)
                    right = {"number", "0"};
            });
        }
        if (button(u + 193, y, 52, operation(a.op)->label, paper, blue, 32, 18)) {
            Strings labels;
            for (int k = 0; k < 6; k++)
                labels.push_back(ops()[k].label);
            select("比较方式", labels, [this, &a](int n) {
                message.clear();
                a.op = ops()[n].id;
            });
        }
        bool fixed = right.op == "number";
        if (button(u + 253, y, 182, fixed ? "固定值" : query(right.value, plan().profile)->label, paper,
                   ink)) {
            Strings names{"固定值"}, ids{""};
            for (auto& entry : queries(plan().profile))
                if (entry.unit == q->unit) {
                    names.push_back(entry.label);
                    ids.push_back(entry.id);
                }
            select("比较值", names, [this, &right, ids](int j) {
                message.clear();
                if (j)
                    right = {"query", ids[j]};
                else if (right.op != "number")
                    right = {"number", "0"};
            });
        }
        if (fixed && button(u + 443, y, 123, right.value + " " + q->unit, paper, ink))
            edit(q->label + " (" + q->unit + ")", right.value, [this, &right](string v) {
                Expr n{"number", v};
                try {
                    expand(plan(), n);
                    message.clear();
                    right = n;
                } catch (const std::exception&) {
                    message = "请输入有效数字";
                }
            });
        y += 39;
    }
    DrawRectangle(x + 12, begin - 4, 2, y - begin + 1, Fade(color, .45f));
}
void Editor::drawRules() {
    auto& s = slot();
    const auto& profile = roster[plan().profile];
    const auto& skills = profile.actions;
    const auto& targets = profile.sorting;
    auto unit = [&](int i) { return profile.aim[i] == hero; };
    auto& ruleset = plan().rules;
    auto reason = advancedReason(plan());
    if (!reason.empty())
        s.advanced = true;
    bool readonly = s.builtin();
    if (button(1118, 18, 120, "新建策略", blue, cream, 39))
        chooseKind();
    if (button(988, 18, 120, "复制策略", blue, cream, 39))
        pending = [this] { createPlan(slot().kind, &slot()); };
    if (!readonly) {
        if (button(858, 18, 120, "策略改名", blue, cream, 39))
            renamePlan();
        if (button(580, 18, 120, "删除策略", warm, rust, 39))
            deletePlan();
        if (s.script()) {
            if (button(710, 18, 138, "重新读取", gold, ink, 39, 16)) {
                message = "已重新读取脚本";
                readSource();
            }
            drawScript();
            return;
        }
        if (button(710, 18, 138, "保存策略", gold, ink, 39, 16) ||
            (!modal() && IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_S)))
            write();
    }
    label(380, 122, "行动规则", 24, ink);
    int count = int(std::count_if(ruleset.begin(), ruleset.end(), [](auto& r) { return r.enabled; }));
    label(505, 129, to_string(count) + " / " + to_string(ruleset.size()) + " 已启用", 15, muted);
    if (!readonly) {
        if (s.advanced && button(730, 119, 133, "常量与宏", paper, blue, 38)) {
            page = definitions;
            subScroll = 0;
            message.clear();
            pressed = false;
        }
        if (button(874, 119, 168,
                   !reason.empty() ? "高级编辑  已锁定"
                   : s.advanced    ? "高级编辑  开"
                                   : "高级编辑  关",
                   s.advanced ? blue : paper, s.advanced ? cream : ink, 38)) {
            if (reason.empty())
                s.advanced = !s.advanced;
            message = reason;
        }
        if (button(1054, 119, 160, "+  添加规则", paper, blue, 38)) {
            change([this] {
                auto& s = slot();
                s.open = int(plan().rules.size());
                plan().rules.emplace_back();
                s.scroll = 100000;
                s.folded.clear();
            });
        }
    }
    if (!modal())
        s.scroll = std::max(0, s.scroll - int(GetMouseWheelMove() * 55));
    int y = 188 - s.scroll;
    const int previousScroll = s.scroll;
    auto move = [this](int i, int j) {
        change([this, i, j] {
            auto& r = plan().rules;
            Rule item = std::move(r[i]);
            r.erase(r.begin() + i);
            r.insert(r.begin() + j, std::move(item));
            auto& o = slot().open;
            if (o == i)
                o = j;
            else if (i < o && j >= o)
                --o;
            else if (i > o && j <= o)
                ++o;
        });
    };
    clip(176, 640);
    if (ruleset.empty()) {
        label(380, 347, "还没有行动规则", 21, ink, 828, true);
        label(380, 388, "点击右上角的“添加规则”开始编排", 16, muted, 828, true);
    }
    for (int i = 0; i < int(ruleset.size()); ++i) {
        auto& r = ruleset[i];
        bool open = i == s.open;
        Color fg = open ? cream : ink;
        frame(380, y, 828, 60, open ? blue : paper, open ? blue : border);
        if (!readonly && over(381, y, 43, 60) && pressed)
            drag = i;
        if (!readonly && drag != -1 && over(380, y, 828, 60) && i != drag) {
            DrawRectangle(380, y, 826, 3, teal);
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
                move(drag, i);
        }
        if (!readonly)
            for (int a = 0; a < 2; a++)
                for (int b = 0; b < 3; b++)
                    DrawCircle(398 + a * 6, y + 24 + b * 6, 1.6f, open ? cream : muted);
        label(419, y + 18, (i < 9 ? "0" : "") + to_string(i + 1), 19, open ? gold : muted);
        skillIcon(455, y + 9, r.skill, plan().profile);
        label(510, y + 17, skills[r.skill], 19, r.enabled ? fg : Color{169, 164, 155, 255});
        if (!open) {
            int x = r.skill == 0 ? 725 : 610;
            string info = summary(plan(), r.when);
            if (!r.condition.op.empty())
                info += " 且 " + summary(plan(), r.condition);
            if (!r.target.op.empty())
                info += " · " + summary(plan(), r.target);
            else if (unit(r.skill))
                info += " · " + targets[r.order.front()];
            else if (profile.aim[r.skill] == tile)
                info += " · 覆盖人数最多";
            label(x, y + 20, info, 15, muted, 1040 - x);
        }
        if (r.skill != 4) {
            box(1052, y + 16, 62, 28, r.urgency >= 3 ? warm : pale);
            label(1052, y + 20, levels[r.urgency], 15, r.urgency >= 3 ? rust : blue, 62, true);
        }
        if (readonly) {
            label(1120, y + 21, r.enabled ? "启用" : "停用", 14, open ? cream : muted, 54, true);
        } else {
            box(1127, y + 19, 41, 22, r.enabled ? teal : GRAY, 11);
            DrawCircle(r.enabled ? 1157 : 1138, y + 30, 8, WHITE);
        }
        float dy = float(y + 30), delta = open ? -4.f : 4.f;
        DrawLineEx({1180, dy - delta}, {1187, dy + delta}, 2, fg);
        DrawLineEx({1187, dy + delta}, {1194, dy - delta}, 2, fg);
        if (pressed && over(424, y, 784, 60)) {
            if (!readonly && over(1119, y, 55, 60))
                change([&r] { r.enabled = !r.enabled; });
            else {
                s.open = open ? -1 : i;
                s.folded.clear();
                if (!open && y > 285)
                    s.scroll += y - 188;
            }
        }
        y += 60;
        if (!open) {
            y += 11;
            continue;
        }
        int first = y;
        if (y < 640)
            DrawRectangle(380, y, 828, 640 - y, WHITE);
        y += 10;
        if (!readonly && i && button(1025, y, 45, "↑", pale, blue))
            move(i, i - 1);
        if (!readonly && i + 1 < int(ruleset.size()) && button(1076, y, 45, "↓", pale, blue))
            move(i, i + 1);
        if (!readonly && button(1127, y, 65, "删除", warm, rust))
            change([this, i] {
                auto& v = plan().rules;
                v.erase(v.begin() + i);
                slot().open = -1;
            });
        group(r.when, 0, y, "");
        DrawRectangle(403, y, 781, 1, pale);
        y += 10;
        label(417, y + 6, "执行", 16, blue);
        if (readonly) {
            label(497, y + 6, skills[r.skill], 16, ink);
            if (r.skill != 4)
                label(750, y + 6, "紧急程度   " + levels[r.urgency], 16, ink);
            y += 43;
            if (unit(r.skill) || profile.aim[r.skill] == tile) {
                label(417, y + 6, "目标", 16, blue);
                label(497, y + 6,
                      profile.aim[r.skill] == tile ? "连续三格 · 覆盖人数最多" : targets[r.order.front()], 16,
                      ink);
                y += 43;
            }
        } else {
            if (button(497, y, 225, skills[r.skill], paper, ink))
                select("选择行动", skills, [this, &r](int j) {
                    if (j == r.skill)
                        return;
                    if ((roster[plan().profile].aim[r.skill] != roster[plan().profile].aim[j] &&
                         (!r.filter.op.empty() || !r.sort.op.empty() || !r.target.op.empty())) ||
                        (j == 4 && !r.score.op.empty())) {
                        message = "请先清除不兼容的目标或评分设置";
                        return;
                    }
                    message.clear();
                    r.skill = j;
                });
            if (r.skill != 4) {
                label(750, y + 6, "紧急程度", 16, ink);
                if (button(847, y, 118, levels[r.urgency], paper, blue))
                    select(
                        "紧急程度", levels,
                        [this, &r](int j) {
                            message.clear();
                            r.urgency = j;
                        },
                        1);
            }
            y += 43;
            if (unit(r.skill) || profile.aim[r.skill] == tile) {
                label(417, y + 6, "目标", 16, blue);
                if (s.advanced && r.filter.op.empty() && r.sort.op.empty() &&
                    button(955, y, 230, "直接指定目标", pale, blue))
                    startExpression(&Rule::target);
                if (!r.target.op.empty()) {
                    label(497, y + 6, summary(plan(), r.target), 16, blue, 448);
                    y += 43;
                } else if (profile.aim[r.skill] == tile) {
                    label(497, y + 6, "连续三格 · 覆盖人数最多", 16, ink);
                    y += 43;
                } else
                    for (int t = 0; t < int(r.order.size()); t++) {
                        if (t)
                            label(417, y + 6, "平局时", 16, blue);
                        if (button(497, y, 210, targets[r.order[t]], paper, ink))
                            select("目标排序", targets, [this, &r, t](int j) {
                                message.clear();
                                r.order[t] = j;
                            });
                        if (t && button(719, y, 45, "×", paper, rust))
                            change([&r, t] { r.order.erase(r.order.begin() + t); });
                        if (t + 1 == int(r.order.size()) && r.order.size() < targets.size() &&
                            button(777, y, 145, "+ 次要排序", pale, blue))
                            change([&r] {
                                int j = 0;
                                while (std::find(r.order.begin(), r.order.end(), j) != r.order.end())
                                    ++j;
                                r.order.push_back(j);
                            });
                        y += 43;
                    }
            }
            if (s.advanced) {
                int x = 406;
                auto extra = [&](string name, Expr Rule::* field) {
                    bool used = !(r.*field).op.empty();
                    if (button(x, y, 184, name + (used ? " · 已设" : " +"), used ? warm : pale, blue))
                        startExpression(field);
                    x += 194;
                };
                extra("附加条件", &Rule::condition);
                if (r.skill != 4)
                    extra("附加评分", &Rule::score);
                if (r.target.op.empty() && (unit(r.skill) || profile.aim[r.skill] == tile)) {
                    extra("候选筛选", &Rule::filter);
                    extra("排序分值", &Rule::sort);
                }
                y += 41;
            }
        }
        DrawRectangle(380, first, 2, y - first, blue);
        DrawRectangle(1206, first, 2, y - first, blue);
        DrawRectangle(380, y, 828, 2, blue);
        DrawRectangle(380, y + 2, 828, 11, cream);
        y += 13;
    }
    unclip();
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        drag = -1;
    if (drag >= 0)
        s.scroll = std::max(0, s.scroll + (mouse.y > 605 ? 7 : mouse.y < 210 ? -7 : 0));
    int height = y + previousScroll - 176;
    s.scroll = std::clamp(s.scroll, 0, std::max(0, height - 464));
    if (height > 464)
        box(1217, 176 + 464 * s.scroll / height, 5, 464 * 464 / height, border);
}
} // namespace strategy
