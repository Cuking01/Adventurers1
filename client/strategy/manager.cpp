#include "style.hpp"
#include <numeric>
#include <utility>

namespace strategy {
namespace fs = std::filesystem;
void Editor::back() {
    message.clear();
    drag = -1;
    if (screen == manager)
        exit = true;
    else if (page != rules) {
        page = page == macro ? definitions : rules;
        subScroll = 0;
    } else
        screen = manager;
}
void Editor::openPolicy(int h, int i) {
    active = h;
    selectedPolicy[active] = i;
    page = rules;
    screen = policyEditor;
    message.clear();
    if (slot().script())
        readSource();
}
void Editor::drawHero(int h, int x, int y, int w, int height) {
    auto t = portraits[h];
    if (!t.id)
        return;
    float factor = std::min(float(w) / t.width, float(height) / t.height);
    float width = t.width * factor, high = t.height * factor;
    DrawTexturePro(t, {0, 0, float(t.width), float(t.height)},
                   {x + (w - width) / 2, y + (height - high) / 2, width, high}, {}, 0, WHITE);
}
string Editor::reference(int h, int i) const {
    const auto& s = library[h][i];
    return s.builtin() ? "preset-" + to_string(i) : s.path.filename().string();
}
string Editor::policyName(int h, const string& id) const {
    if (h == arbiter && id.empty())
        return "默认仲裁";
    for (int i = 0; i < int(library[h].size()); ++i)
        if (reference(h, i) == id) {
            auto& s = library[h][i];
            return s.name + (s.script() ? " · " + s.language() : "");
        }
    return "策略缺失，请重新选择";
}
string Editor::usedBy(const string& id) const {
    for (const auto& file : teams) {
        if (file.data.arbiter == id)
            return file.data.name;
        for (const auto& m : file.data.members)
            if (m.policy == id)
                return file.data.name;
    }
    return {};
}
void Editor::createTeam(Lineup team) {
    try {
        int n = 1;
        fs::path path;
        do
            path = dir / ("team-" + to_string(n++) + ".json");
        while (fs::exists(path));
        if (team.name.empty()) {
            n = 1;
            do
                team.name = "新队伍 " + to_string(n++);
            while (std::ranges::any_of(teams, [&](auto& file) { return file.data.name == team.name; }));
        }
        saveTeam(team, path);
        teams.push_back({path, std::move(team)});
        teamIndex = int(teams.size()) - 1;
        memberIndex = 0;
        screen = lineupEditor;
        message.clear();
    } catch (const std::exception&) {
        message = "创建失败，请检查存档目录";
    }
}
void Editor::updateTeam(Lineup next, int selected) {
    auto& file = teams[teamIndex];
    try {
        saveTeam(next, file.path);
        file.data = std::move(next);
        memberIndex = selected;
        message.clear();
    } catch (const std::exception&) {
        message = "保存失败，已保留原配置";
    }
}
void Editor::addHero(bool creating) {
    Lineup next = creating ? Lineup{} : teams[teamIndex].data;
    Strings names;
    std::vector<int> ids;
    for (int h = 0; h < arbiter; ++h) {
        if (std::ranges::any_of(next.members, [h](auto& m) { return m.profile == h; }))
            continue;
        names.push_back(roster[h].name);
        ids.push_back(h);
    }
    if (names.empty()) {
        message = "所有可选英雄均已上阵";
        return;
    }
    select(
        "选择上阵英雄", names,
        [this, next, ids, creating](int i) mutable {
            int h = ids[i], pos = int(next.members.size());
            next.members.push_back({h, reference(h, 0)});
            if (creating)
                createTeam(std::move(next));
            else
                updateTeam(std::move(next), pos);
        },
        1);
}
void Editor::drawManager() {
    label(133, 20, "策略管理", 29, cream);
    static const Strings tabs{"英雄策略", "仲裁策略", "团队策略"};
    for (int i = 0; i < 3; ++i) {
        int x = 380 + i * 176;
        if (button(x, 15, 166, tabs[i], tab == i ? gold : blue, tab == i ? ink : cream, 46, 19)) {
            tab = i;
            listScroll = 0;
            message.clear();
        }
    }
    if (tab == 0) {
        for (int h = 0; h < arbiter; ++h) {
            int x = 74 + h * 384;
            bool hover = over(x, 129, 364, 514) && !modal();
            int y = hover ? 122 : 129;
            frame(x, y, 364, 514, navy, hover ? gold : blue, 16);
            frame(x + 5, y + 5, 354, 504, hover ? paper : cream, gold, 12);
            box(x + 13, y + 13, 338, 383, pale, 10);
            DrawCircle(x + 182, y + 201, 143, Fade(paper, .75f));
            DrawCircleLines(x + 182, y + 201, 151, Fade(blue, .29f));
            drawHero(h, x + 10, y + 6, 344, 390);
            label(x + 25, y + 416, roster[h].name, 28, ink);
            label(x + 25, y + 461, to_string(library[h].size()) + " 个策略", 16, muted);
            box(x + 235, y + 429, 102, 46, hover ? gold : blue);
            label(x + 235, y + 441, "编排", 18, hover ? ink : cream, 102, true);
            if (hover && pressed)
                openPolicy(h, selectedPolicy[h]);
        }
        label(60, 669, message, 16, cream, 1160, true);
        return;
    }
    bool team = tab == 2;
    int count = team ? int(teams.size()) : int(library[arbiter].size());
    frame(62, 111, 1156, 570, cream, gold, 15);
    label(98, 143, team ? "我的队伍" : "自定义仲裁器", 25, ink);
    label(291, 150, to_string(count) + " 项", 16, muted);
    if (button(1005, 134, 174, team ? "+  新建队伍" : "+  新建仲裁器", blue, cream, 45, 17)) {
        if (team)
            addHero(true);
        else {
            active = arbiter;
            chooseLanguage();
        }
    }
    DrawRectangle(98, 199, 1080, 1, border);
    if (!count) {
        DrawCircle(640, 355, 54, pale);
        label(581, 327, "+", 46, blue, 118, true);
        label(180, 438, team ? "还没有队伍" : "还没有自定义仲裁器", 22, muted, 920, true);
        if (pressed && over(582, 297, 116, 116)) {
            if (team)
                addHero(true);
            else {
                active = arbiter;
                chooseLanguage();
            }
        }
    }
    if (!modal())
        listScroll = std::clamp(listScroll - int(GetMouseWheelMove()), 0, std::max(0, (count + 1) / 2 - 4));
    clip(210, 625);
    for (int i = listScroll * 2; i < std::min(count, listScroll * 2 + 8); ++i) {
        int x = 98 + 548 * (i % 2), y = 216 + (i / 2 - listScroll) * 103;
        bool hover = over(x, y, 532, 91);
        frame(x, y, 532, 91, hover ? pale : paper, hover ? blue : border, 10);
        string name, details;
        if (team) {
            const auto& t = teams[i].data;
            name = t.name;
            for (auto& m : t.members)
                details += (details.empty() ? "" : "   ") + roster[m.profile].name;
            drawHero(t.members[0].profile, x + 6, y + 4, 79, 82);
        } else {
            auto& s = library[arbiter][i];
            name = s.name;
            details = s.language();
            box(x + 15, y + 15, 60, 60, blue);
            label(x + 15, y + 32, "</>", 21, cream, 60, true);
        }
        label(x + 96, y + 15, name, 21, ink, 355);
        label(x + 96, y + 53, details, 15, muted, 382);
        label(x + 480, y + 30, ">", 24, blue);
        if (pressed && hover) {
            if (team) {
                teamIndex = i;
                memberIndex = 0;
                screen = lineupEditor;
                message.clear();
            } else
                openPolicy(arbiter, i);
        }
    }
    unclip();
    label(99, 640, message, 16, rust, 865);
    if (count > 8)
        label(990, 640,
              to_string(listScroll * 2 + 1) + " - " + to_string(std::min(count, listScroll * 2 + 8)) + " / " +
                  to_string(count),
              15, blue, 180, true);
}

void Editor::drawLineup() {
    auto team = teams[teamIndex].data;
    int n = int(team.members.size());
    label(131, 21, team.name, 26, cream, 470);
    if (button(839, 18, 120, "删除队伍", warm, rust, 39))
        select("删除「" + team.name + "」？", {"取消", "确认删除"}, [this](int yes) {
            if (!yes)
                return;
            try {
                archive(teams[teamIndex].path);
                teams.erase(teams.begin() + teamIndex);
                screen = manager;
                message = "已删除，备份保留在 strategies/deleted";
            } catch (const std::exception&) {
                message = "删除失败，请检查存档目录";
            }
        });
    if (button(976, 18, 120, "队伍改名", blue, cream, 39))
        edit("队伍改名", team.name, [this, team](string name) mutable {
            team.name = name;
            updateTeam(team, memberIndex);
        });
    if (button(1113, 18, 120, "复制队伍", blue, cream, 39)) {
        team.name += " · 副本";
        createTeam(team);
        return;
    }
    frame(48, 98, 1184, 256, cream, gold, 14);
    label(79, 122, "队伍站位", 24, ink);
    label(221, 128, to_string(n) + " / 5", 16, muted);
    label(724, 126, "仲裁策略", 17, blue);
    if (button(817, 114, 381, policyName(arbiter, team.arbiter) + "    v", paper, ink, 39, 17)) {
        Strings names{"默认仲裁"};
        for (int i = 0; i < int(library[arbiter].size()); ++i)
            names.push_back(policyName(arbiter, reference(arbiter, i)));
        select(
            "选择仲裁策略", names,
            [this, team](int i) mutable {
                team.arbiter = i ? reference(arbiter, i - 1) : "";
                updateTeam(team, memberIndex);
            },
            1);
    }
    for (int i = 0; i < 5; ++i) {
        int x = 78 + 227 * i;
        bool chosen = i == memberIndex;
        bool available = i < n || (i == n && n < arbiter);
        bool hover = available && over(x, 169, 214, 162);
        frame(x, 169, 214, 162,
              chosen  ? blue
              : hover ? paper
                      : pale,
              chosen  ? gold
              : hover ? blue
                      : border,
              9);
        if (i < n) {
            drawHero(team.members[i].profile, x + 27, 171, 160, 126);
            label(x, 300, roster[team.members[i].profile].name, 18, chosen ? cream : ink, 214, true);
            if (pressed && hover) {
                memberIndex = i;
                message.clear();
            }
        } else if (available) {
            label(x, 209, "+", 38, blue, 214, true);
            label(x, 262, "添加英雄", 17, blue, 214, true);
            if (pressed && hover)
                addHero(false);
        } else
            label(x, 237, "空位", 17, muted, 214, true);
        box(x + 9, 179, 30, 27, chosen ? gold : paper);
        label(x + 9, 183, to_string(i + 1), 16, ink, 30, true);
    }
    auto& m = team.members[memberIndex];
    int h = m.profile;
    auto& info = roster[h];
    frame(48, 370, 1184, 316, cream, gold, 14);
    label(81, 400, info.name, 26, ink);
    if (memberIndex > 0 && button(270, 394, 82, "左移", paper, blue, 36)) {
        std::swap(m, team.members[memberIndex - 1]);
        updateTeam(team, memberIndex - 1);
        return;
    }
    if (memberIndex + 1 < n && button(361, 394, 82, "右移", paper, blue, 36)) {
        std::swap(m, team.members[memberIndex + 1]);
        updateTeam(team, memberIndex + 1);
        return;
    }
    if (n > 1 && button(452, 394, 82, "下阵", warm, rust, 36)) {
        team.members.erase(team.members.begin() + memberIndex);
        updateTeam(team, std::min(n - 2, memberIndex));
        return;
    }
    DrawRectangle(569, 396, 1, 264, border);
    label(82, 463, "英雄策略", 17, blue);
    if (button(184, 452, 350, policyName(h, m.policy) + "    v", paper, ink, 42, 16)) {
        Strings names;
        for (int i = 0; i < int(library[h].size()); ++i)
            names.push_back(policyName(h, reference(h, i)));
        select(
            "选择英雄策略", names,
            [this, h, team](int i) mutable {
                team.members[memberIndex].policy = reference(h, i);
                updateTeam(team, memberIndex);
            },
            1);
    }
    label(82, 528, "优先级", 17, blue);
    static const Strings orders{"1 · 最高", "2", "3", "4", "5 · 最低"};
    if (button(184, 517, 350, orders[m.priority - 1] + "    v", paper, ink, 42, 16))
        select(
            "英雄优先级", orders,
            [this, team](int i) mutable {
                team.members[memberIndex].priority = i + 1;
                updateTeam(team, memberIndex);
            },
            1);
    Kind language = Kind::simple;
    string warning;
    auto checkLanguage = [&](int group, const string& ref) {
        for (int k = 0; k < int(library[group].size()); ++k) {
            if (reference(group, k) != ref)
                continue;
            auto kind = library[group][k].kind;
            if (kind != Kind::simple) {
                if (language != Kind::simple && kind != language)
                    warning = "队伍脚本需统一使用 C++ 或 TS-like";
                language = kind;
            }
            return;
        }
        warning = "有策略缺失，请重新选择";
    };
    if (!team.arbiter.empty())
        checkLanguage(arbiter, team.arbiter);
    for (auto& member : team.members)
        checkLanguage(member.profile, member.policy);
    if (!message.empty())
        warning = message;
    label(82, 627, warning.empty() ? "更改已自动保存" : warning, 15, warning.empty() ? muted : rust, 462);
    int remaining = 3 - std::accumulate(m.points.begin(), m.points.end(), 0);
    label(607, 400, "技能加点", 23, ink);
    label(782, 405, "剩余  " + to_string(remaining) + " / 3", 17, remaining ? rust : teal);
    if (button(1100, 392, 89, "重置", paper, blue, 35)) {
        m.points = {};
        updateTeam(team, memberIndex);
        return;
    }
    const Strings names{info.passive, info.actions[3], info.actions[1], info.actions[2], info.actions[0]};
    static const Strings ranks{"基础", "强化", "专精"};
    for (int i = 0; i < 5; ++i) {
        int y = 441 + i * 44;
        int& pts = m.points[i];
        label(609, y + 7, names[i], 17, ink, 245);
        for (int j = 0; j < 2; ++j)
            box(873 + j * 32, y + 12, 28, 10, j < pts ? gold : border, 4);
        label(956, y + 7, ranks[pts], 16, pts == 2 ? rust : blue);
        if (button(1080, y, 47, "-", pts ? paper : pale, pts ? blue : muted, 34, 21) && pts) {
            --pts;
            updateTeam(team, memberIndex);
        }
        bool canAdd = remaining > 0 && pts < 2;
        if (button(1141, y, 47, "+", canAdd ? blue : pale, canAdd ? paper : muted, 34, 20) && canAdd) {
            ++pts;
            updateTeam(team, memberIndex);
        }
    }
}
} // namespace strategy
