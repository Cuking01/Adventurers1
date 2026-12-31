#include "style.hpp"
#include <charconv>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>
namespace strategy {
namespace fs = std::filesystem;
namespace {
// Names for files predating the optional display name field.
string defaultName(const string& id) {
    auto suffix = [&](const string& prefix) -> string {
        if (!id.starts_with(prefix))
            return {};
        int n = 0;
        auto [end, err] = std::from_chars(id.data() + prefix.size(), id.data() + id.size(), n);
        if (err != std::errc{} || end != id.data() + id.size() || n < 1 || id != prefix + to_string(n))
            return {};
        return to_string(n);
    };
    if (auto n = suffix("ice-plan-"); !n.empty())
        return "新策略 " + n;
    // Legacy file names use one of the four original preset numbers.
    for (int i = 1; i <= 4; ++i) {
        auto base = "ice-" + to_string(i);
        if (id == base)
            return "旧存档 " + to_string(i);
        if (auto n = suffix(base + "-copy-"); !n.empty())
            return "旧存档 " + to_string(i) + " · 副本 " + n;
    }
    return {};
}
} // namespace
void Editor::renamePlan() {
    if (slot().builtin())
        return;
    edit("策略改名", slot().name, [this](string name) {
        auto& s = slot();
        name.erase(0, name.find_first_not_of(" "));
        name.erase(name.find_last_not_of(" ") + 1);
        if (name.empty() || name == s.name)
            return;
        try {
            // A rename must not commit any unsaved rule edits.
            if (s.script())
                writeScriptName(s, name);
            else
                save(s.saved, s.path, name);
            s.name = name;
            message = {};
        } catch (const std::exception&) {
            message = "改名失败，请检查存档目录";
        }
    });
}
void Editor::createPlan(Kind kind, const Slot* original) {
    Slot next;
    next.kind = kind;
    if (active != arbiter)
        next.plan.profile = next.saved.profile = active;
    const bool copying = original != nullptr;
    if (original) {
        next.plan = next.saved = original->plan;
        next.open = original->open;
        next.scroll = original->scroll;
        next.folded = original->folded;
        next.advanced = original->advanced;
    } else
        next.open = -1;
    try {
        for (int n = 1;; ++n) {
            auto base = key() + "-plan-" + to_string(n);
            auto folder = dir / base, json = dir / (base + ".json");
            if (usedBy(base).empty() && usedBy(base + ".json").empty() && !fs::exists(folder) &&
                !fs::exists(json) && std::none_of(slots().begin(), slots().end(), [&](const Slot& s) {
                    return s.path == folder || s.path == json;
                })) {
                next.path = next.script() ? folder : json;
                break;
            }
        }
        for (int n = 1;; ++n) {
            next.name = (copying ? "策略副本 " : next.script() ? "新脚本 " : "新策略 ") + to_string(n);
            if (std::none_of(slots().begin(), slots().end(),
                             [&](const Slot& s) { return s.name == next.name; }))
                break;
        }
        if (next.script())
            createSource(next, original);
        else
            save(next.plan, next.path, next.name);
    } catch (const std::exception&) {
        message = "创建失败，请检查模板、源文件和存档目录";
        return;
    }
    screen = policyEditor;
    slots().push_back(std::move(next));
    selectedPolicy[active] = int(slots().size()) - 1;
    drag = -1;
    message = copying ? "已创建可编辑副本" : slot().script() ? "已创建脚本策略" : "已创建空白策略";
    if (slot().script())
        readSource();
}
Editor::Editor() : dir(fs::path(reinterpret_cast<const char8_t*>(GetApplicationDirectory())) / "strategies") {
    for (int i = 0; i < int(presets.size()); ++i) {
        auto& s = slots().emplace_back();
        s.name = presets[i];
        s.plan = s.saved = preset(i);
        s.open = i < 2 ? 1 : 0;
    }
    for (int h = 1; h < arbiter; ++h) {
        auto& s = library[h].emplace_back();
        s.name = h == 1 ? "陷阵先锋" : "潜行追猎";
        s.plan.profile = h;
        for (int action : {2, 0, 1, 3})
            s.plan.rules.push_back({action, action == 0 ? 4 : 2});
        s.saved = s.plan;
        s.open = 0;
    }
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto& path = it->path();
        bool script = path.extension().empty();
        if (!script && path.extension() != ".json")
            continue;
        const auto name = path.stem().u8string();
        string id(name.begin(), name.end());
        try {
            if (fs::is_symlink(path))
                continue;
            if (!script && id.starts_with("team-") && !id.substr(5).empty() &&
                id.find_first_not_of("0123456789", 5) == string::npos) {
                teams.push_back({path, loadTeam(path)});
                continue;
            }
            int h = 0;
            for (; h <= arbiter; ++h) {
                string prefix = (h == arbiter ? "arbiter" : roster[h].key) + "-plan-";
                if (id.starts_with(prefix) && id.size() > prefix.size() &&
                    id.find_first_not_of("0123456789", prefix.size()) == string::npos)
                    break;
            }
            Slot item;
            item.path = path;
            item.name = defaultName(id);
            if (h > arbiter) {
                if (script || item.name.empty())
                    continue;
                h = 0;
            }
            if (script) {
                if (!fs::is_directory(path))
                    continue;
                std::ifstream meta(path / "name.txt");
                if (!std::getline(meta, item.name) || item.name.empty())
                    continue;
                bool cpp = fs::is_regular_file(path / "strategy.cpp"),
                     ts = fs::is_regular_file(path / "strategy.ts");
                if (cpp == ts)
                    throw std::runtime_error("invalid script folder");
                item.kind = cpp ? Kind::cpp : Kind::ts;
            } else {
                item.plan = item.saved = load(path, &item.name);
                if (item.plan.profile != h || item.name.empty())
                    throw std::runtime_error("invalid hero");
                item.open = item.plan.rules.empty() ? -1 : 0;
            }
            library[h].push_back(std::move(item));
        } catch (const std::exception&) {
            message = "有策略读取失败，已保留原文件";
        }
    }
    if (ec && ec != std::errc::no_such_file_or_directory)
        message = "无法读取存档目录";
    for (auto& group : library)
        std::stable_sort(group.begin(), group.end(),
                         [](const Slot& a, const Slot& b) { return a.path < b.path; });
    std::ranges::sort(teams, {}, &TeamFile::path);
    auto assets = string(GetApplicationDirectory()) + "assets/";
    mono = LoadFontEx((assets + "fonts/DejaVuSansMono.ttf").c_str(), 36, nullptr, 0);
    SetTextureFilter(mono.texture, TEXTURE_FILTER_BILINEAR);
    Image im = LoadImage((assets + "maps/old-bridge.png").c_str());
    if (IsImageValid(im)) {
        ImageResize(&im, 640, 360);
        ImageBlurGaussian(&im, 3);
        background = LoadTextureFromImage(im);
        UnloadImage(im);
        SetTextureFilter(background, TEXTURE_FILTER_BILINEAR);
    }
    for (int h = 0; h < arbiter; ++h) {
        auto& portrait = portraits[h];
        portrait = LoadTexture((assets + "heroes/" + roster[h].image + ".png").c_str());
        GenTextureMipmaps(&portrait);
        SetTextureFilter(portrait, TEXTURE_FILTER_TRILINEAR);
    }
    for (int c = 32; c < 127; c++)
        glyphs.insert(c);
    for (auto& q : queries()) {
        for (const char* p = q.label.c_str(); *p;) {
            int n;
            glyphs.insert(GetCodepointNext(p, &n));
            p += n;
        }
    }
    reloadFont();
}
Editor::~Editor() {
    if (mono.texture.id != GetFontDefault().texture.id)
        UnloadFont(mono);
    if (font.texture.id != GetFontDefault().texture.id)
        UnloadFont(font);
    UnloadTexture(background);
    for (auto portrait : portraits)
        UnloadTexture(portrait);
}
void Editor::reloadFont() {
    if (loaded == glyphs.size())
        return;
    if (loaded && font.texture.id != GetFontDefault().texture.id)
        UnloadFont(font);
    std::vector<int> codes(glyphs.begin(), glyphs.end());
    auto path = string(GetApplicationDirectory()) + "assets/fonts/BattleSC.otf";
    font = LoadFontEx(path.c_str(), 40, codes.data(), int(codes.size()));
    SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
    loaded = codes.size();
}
void Editor::label(int x, int y, string text, int size, Color color, int width, bool center) {
    if (y + size < top || y >= bottom)
        return;
    int bytes;
    int h = size;
    size = int(std::round(size * 1.34));
    y -= (size - h) / 2;
    for (auto* p = text.c_str(); *p;) {
        int c = GetCodepointNext(p, &bytes);
        glyphs.insert(c);
        p += bytes;
    }
    auto measure = [&] { return int(MeasureTextEx(font, text.c_str(), float(size), 0).x); };
    if (measure() > width) {
        while (!text.empty() && measure() > width - size) {
            GetCodepointPrevious(text.data() + text.size(), &bytes);
            text.resize(text.size() - bytes);
        }
        text += "...";
    }
    if (center)
        x += (width - measure()) / 2;
    DrawTextEx(font, text.c_str(), {float(x), float(y)}, float(size), 0, color);
}
bool Editor::over(int x, int y, int w, int h) {
    return mouse.y >= top && mouse.y < bottom && mouse.x >= x && mouse.x < x + w && mouse.y >= y &&
           mouse.y < y + h;
}
bool Editor::button(int x, int y, int w, string text, Color bg, Color fg, int h, int size) {
    bool hover = over(x, y, w, h);
    if (y + h >= top && y < bottom) {
        frame(x, y, w, h, hover ? ColorBrightness(bg, -.07f) : bg, hover ? blue : ColorBrightness(bg, -.14f));
        label(x + 4, y + (h - size) / 2 - 1, text, size, fg, w - 8, true);
    }
    return hover && pressed;
}
void Editor::clip(int t, int b) {
    top = t;
    bottom = b;
    BeginScissorMode(int(origin.x), int(origin.y + t * scale), int(1280 * scale), int((b - t) * scale));
}
void Editor::unclip() {
    EndScissorMode();
    top = 0;
    bottom = 720;
}
void Editor::change(Callback f) {
    message.clear();
    pending = std::move(f);
}
void Editor::write() {
    if (slot().builtin()) {
        message = "请先复制预设";
        return;
    }
    try {
        save(plan(), slot().path, slot().name);
        slot().saved = plan();
        message = "已保存到 " + slot().path.filename().string();
    } catch (const std::invalid_argument& e) {
        message = e.what();
    } catch (const std::exception&) {
        message = "保存失败，请检查目录权限";
    }
}
void Editor::select(string t, Strings options, Pick fn, int cols) {
    choosingPlan = false;
    columns = cols;
    title = t;
    choices = std::move(options);
    pick = std::move(fn);
    start = 0;
}
void Editor::edit(string t, string value, Input fn) {
    title = t;
    input = value;
    enter = std::move(fn);
    replacing = true;
    while (GetCharPressed()) {
    }
}
void Editor::popup() {
    DrawRectangle(0, 0, 1280, 720, Fade(navy, .62f));
    const int rows = (int(choices.size()) + columns - 1) / columns;
    const int h = pick ? std::min(10, rows) * 43 + (rows > 10 ? 119 : 75) : 206, y = 360 - h / 2;
    const int w = pick && columns == 1 ? 366 : 694;
    const int x = (1280 - w) / 2;
    frame(x, y, w, h, cream, gold);
    label(x + 26, y + 16, title, 22, ink, w - 95);
    if (button(x + w - 63, y + 12, 42, "×", paper, rust) || IsKeyPressed(KEY_ESCAPE)) {
        pick = {};
        enter = {};
        return;
    }
    if (pick) {
        int last = std::max(0, (rows - 10) * columns);
        start = std::clamp(start - int(GetMouseWheelMove()) * 4, 0, last);
        for (int i = start; i < std::min(int(choices.size()), start + 10 * columns); i++) {
            int j = i - start;
            int left = x + 25 + 328 * (j % columns), row = y + 57 + 43 * (j / columns);
            bool selected = button(left, row, 316, choices[i], paper, blue, 37);
            if (choosingPlan && slots()[i].builtin()) {
                // A small crown on a navy ribbon marks the built-in plans.
                box(left + 5, row - 2, 25, 21, navy, 4);
                DrawTriangle({float(left + 5), float(row + 15)}, {float(left + 17), float(row + 24)},
                             {float(left + 30), float(row + 15)}, navy);
                int cx = left + 17, cy = row + 10;
                DrawRectangle(cx - 6, cy, 13, 4, gold);
                for (int dx : {-5, 0, 5}) {
                    Vector2 point{float(cx + dx * 1.4f), float(cy - (dx ? 4 : 7))};
                    DrawTriangle(point, {float(cx + dx - 3), float(cy + 2)},
                                 {float(cx + dx + 3), float(cy + 2)}, gold);
                    DrawCircle(int(point.x), int(point.y), 1.3f, gold);
                }
            }
            if (selected) {
                auto f = std::exchange(pick, {});
                f(i);
                return;
            }
        }
        if (last) {
            if (button(318, y + h - 49, 98, "上一页", pale, blue))
                start = std::max(0, start - 10 * columns);
            if (button(862, y + h - 49, 98, "下一页", pale, blue))
                start = std::min(last, start + 10 * columns);
            label(480, y + h - 44,
                  to_string(start + 1) + " - " +
                      to_string(std::min(start + 10 * columns, int(choices.size()))) + " / " +
                      to_string(choices.size()),
                  16, muted, 320, true);
        }
    } else {
        auto append = [&](int c) {
            if (c < 32 || c == 127)
                return;
            if (replacing)
                input.clear();
            replacing = false;
            if (GetCodepointCount(input.c_str()) < 32) {
                int n;
                const char* s = CodepointToUTF8(c, &n);
                input.append(s, n);
            }
        };
        if (IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_V)) {
            if (auto s = GetClipboardText())
                while (*s) {
                    int n;
                    append(GetCodepointNext(s, &n));
                    s += n;
                }
        }
        for (int c; (c = GetCharPressed());)
            append(c);
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !input.empty()) {
            int n;
            GetCodepointPrevious(input.data() + input.size(), &n);
            input.resize(replacing ? 0 : input.size() - n);
            replacing = false;
        }
        frame(318, y + 65, 644, 49, replacing ? pale : paper, blue);
        label(332, y + 78, input + "|", 19, ink, 611);
        label(319, y + 147, "支持 Ctrl + V 粘贴", 15, muted);
        if (button(831, y + 134, 130, "确定", gold, ink, 43) || IsKeyPressed(KEY_ENTER)) {
            if (input.find_first_not_of(' ') == string::npos)
                return;
            auto f = std::exchange(enter, {});
            f(input);
        }
    }
}
bool Editor::draw() {
    reloadFont();
    scale = std::min(GetScreenWidth() / 1280.f, GetScreenHeight() / 720.f);
    origin = {(GetScreenWidth() - 1280 * scale) / 2, (GetScreenHeight() - 720 * scale) / 2};
    auto m = GetMousePosition();
    mouse = {(m.x - origin.x) / scale, (m.y - origin.y) / scale};
    bool blocked = modal();
    pressed = !blocked && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    exit = false;
    BeginMode2D({origin, {}, 0, scale});
    clip(0, 720);
    DrawTexturePro(background, {0, 0, float(background.width), float(background.height)}, {0, 0, 1280, 720},
                   {}, 0, {182, 193, 226, 255});
    DrawRectangleGradientV(0, 76, 1280, 644, Fade(blue, .15f), navy);
    DrawRectangle(0, 0, 1280, 76, navy);
    DrawRectangle(0, 74, 1280, 2, gold);
    if (button(28, 18, 80, "返回", blue, cream, 39) || (!blocked && IsKeyPressed(KEY_ESCAPE))) {
        back();
        pressed = false;
    }
    unclip();
    if (screen == manager)
        drawManager();
    else if (screen == lineupEditor)
        drawLineup();
    else
        drawPolicy();
    if (blocked) {
        pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        popup();
    }
    if (pending)
        std::exchange(pending, {})();
    EndMode2D();
    return !exit;
}

void Editor::drawPolicy() {
    clip(76, 720);
    if (active != arbiter)
        drawHero(active, -11, 86, 364, 485);
    else {
        DrawCircle(175, 310, 98, navy);
        DrawCircleLines(175, 310, 92, gold);
        label(75, 283, "仲裁", 44, gold, 200, true);
    }
    DrawRectangleGradientV(0, 399, 355, 176, Fade(navy, 0), navy);
    DrawRectangle(0, 575, 355, 145, navy);
    unclip();
    label(133, 20, active == arbiter ? "仲裁策略" : "策略编排", 29, cream);
    label(0, 518, active == arbiter ? slot().language() : roster[active].name, 36, cream, 350, true);
    clip(76, 720);
    if (page == rules && button(25, 644, 300, slot().name + "    v", blue, cream, 46, 17)) {
        Strings names;
        for (auto& s : slots())
            names.push_back(s.name + (s.script() ? " · " + s.language() : "") +
                            (s.plan != s.saved ? " *" : ""));
        select("切换方案", names, [this](int i) {
            selectedPolicy[active] = i;
            drag = -1;
            message.clear();
            if (slot().script())
                readSource();
        });
        choosingPlan = true;
    }
    box(348, 96, 904, 600, navy, 16);
    box(351, 99, 898, 594, gold, 14);
    box(354, 102, 892, 588, cream, 12);
    DrawRectangle(378, 174, 842, 1, border);
    if (page != rules)
        DrawRectangle(378, 642, 842, 1, border);
    unclip();
    if (page == rules)
        drawRules();
    else
        drawAdvanced();
    string status = message;
    if (status.empty() && plan() != slot().saved)
        status = "尚未保存";
    if (page == rules)
        label(380, 656, status, 15, rust, 838);
    else {
        label(380, 656, "宏按表达式展开，当前对象保留原绑定。", 15, muted);
        label(748, 656, status, 15, rust, 470);
    }
}
} // namespace strategy
