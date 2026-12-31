#include "skill_points.hpp"
#include "preview.hpp"
#include "strategy/editor.hpp"
#include <memory>
#include <raylib.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace {
using adventure::SkillPoints;
constexpr Color ink{20, 23, 43, 255}, panel{35, 39, 67, 255}, muted{157, 164, 201, 255};
constexpr Color gold{255, 193, 91, 255}, jade{94, 225, 190, 255}, paper{247, 240, 220, 255};
constexpr std::array<const char*, SkillPoints::count> names{
    "Fortitude", "Basic attack", "Charge slash", "Taunt", "War gale"
};

void drawHelm(int x, int y) {
    constexpr std::string_view rows[]{
        "      rrrrrr    ", "     rgggrrrr   ", "     grr   rrr  ",
        "    gggg    rr  ", "   wwggww    r  ", "  wwsggssw      ",
        " wwswggssss     ", " wswsggsssd     ", " wwwgggggggg    ",
        " sgggggggggg    ", " sdd        d   ", " ssd  jj  jj    ",
        "  ssg      g    ", "  dsgg    gg    ", "   ddgggggg     ",
        "     ddddd      "
    };
    for (int row = 0; auto line : rows) {
        for (int col = 0; char c : line) {
            const auto pixel = c == 'r' ? Color{240, 90, 91, 255} : c == 'g' ? gold :
                c == 'w' ? paper : c == 's' ? muted : c == 'j' ? jade : ink;
            if (c != ' ') DrawRectangle(x + col * 10, y + row * 10, 10, 10, pixel);
            ++col;
        }
        ++row;
    }
}

bool button(int x, int y, int width, const char* label, bool enabled = true) {
    const bool hover = enabled && CheckCollisionPointRec(GetMousePosition(),
        {float(x), float(y), float(width), 36});
    DrawRectangle(x, y, width, 36, hover ? jade : ink);
    DrawText(label, x + (width - MeasureText(label, 20)) / 2, y + 8, 20,
             hover ? ink : enabled ? paper : Color{77, 82, 110, 255});
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

void drawPanel(SkillPoints& points) {
    DrawText("ADVENTURERS", 40, 32, 30, gold);
    DrawText("01  /  SKILL BUILD", 40, 74, 20, muted);
    DrawCircle(161, 251, 107, panel);
    drawHelm(86, 169 + int(3 * std::sin(GetTime() * 3)));
    DrawText("Copper King", 161 - MeasureText("Copper King", 30)/2, 383, 30, paper);
    DrawText("KNIGHT", 161 - MeasureText("KNIGHT", 20)/2, 424, 20, muted);

    DrawText("Skill points", 320, 46, 30, paper);
    DrawText(TextFormat("%i / %i", points.remaining(), SkillPoints::budget), 760, 46, 30, jade);
    for (std::size_t i = 0; i < names.size(); ++i) {
        const int y = 107 + 70 * int(i);
        DrawRectangle(320, y, 520, 60, panel);
        DrawText(names[i], 342, y + 20, 20, paper);
        for (int rank = 0; rank < SkillPoints::max_rank; ++rank)
            DrawRectangle(590 + rank * 40, y + 25, 32, 10, points.rank(i) > rank ? gold : ink);
        if (button(714, y + 12, 44, "-", points.rank(i) > 0)) points.refund(i);
        if (button(774, y + 12, 44, "+", points.remaining() && points.rank(i) < SkillPoints::max_rank))
            points.invest(i);
    }
    DrawText("ESC   Quit", 40, 480, 20, muted);
    DrawText("[R]   Reset", 320, 480, 20, muted);
    DrawRectangle(712, 466, 128, 40, muted);
    if (button(714, 468, 124, "Reset") || IsKeyPressed(KEY_R)) points = {};
}

// The interval includes buffer swap and waiting. It is not GPU execution time.
struct FrameHistory {
    std::array<float, 180> intervals{};
    int next = 0;
    unsigned int frame = 0;

    void record(float dt) {
        ++frame;
        intervals[next] = dt * 1000;
        next = (next + 1) % intervals.size();
    }

    void draw(bool sync, int hz) const {
        const float budget = 1000.f / (sync && hz > 0 ? hz : 60);
        const float peak = *std::max_element(intervals.begin(), intervals.end());
        DrawRectangle(12, 12, 384, 128, {18, 21, 38, 228});
        const char* refresh = hz > 0 ? TextFormat("%d Hz", hz) : "-- Hz";
        DrawText(TextFormat("%s   %s   %d FPS   max %.1f ms",
                            sync ? "Sync" : "Cap 60", refresh, GetFPS(), peak), 24, 22, 18, paper);
        const float last = intervals[(next + intervals.size() - 1) % intervals.size()];
        DrawText(TextFormat("Frame %u   %.2f ms", frame, last), 24, 110, 18, paper);
        DrawLine(24, 84, 384, 84, muted);
        for (int i = 0; i < int(intervals.size()); ++i) {
            const float ratio = intervals[(next + i) % intervals.size()] / budget;
            const int h = int(std::round(std::min(ratio, 3.f) * 20));
            DrawRectangle(24 + i*2, 104 - h, 2, h, ratio > 1.5f ? ORANGE : jade);
        }
    }
};

int run() {
    Preview preview;
    if (!preview.load()) {
        TraceLog(LOG_ERROR, "Missing preview assets beside the executable");
        return 1;
    }
    std::unique_ptr<strategy::Editor> editor;
    bool editing = false;
    SetExitKey(KEY_NULL);
    SkillPoints points;
    bool panelOpen = false;
    bool sync = true;
    bool showHistory = false;
    FrameHistory history;
    double nextMonitorCheck = 0;
    int hz = -1;
    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_F3)) showHistory = !showHistory;
        const bool toggle = IsKeyPressed(KEY_F4);
        if (toggle) {
            sync = !sync;
            if (sync) SetWindowState(FLAG_VSYNC_HINT);
            else ClearWindowState(FLAG_VSYNC_HINT);
        }
        int refresh = hz;
        if (toggle || GetTime() >= nextMonitorCheck) {
            refresh = GetMonitorRefreshRate(GetCurrentMonitor());
            nextMonitorCheck = GetTime() + 1;
        }
        if (toggle || hz < 0 || refresh != hz) {
            hz = refresh;
            // Leave headroom for swap pacing while bounding work if the driver ignores sync.
            SetTargetFPS(sync ? std::max(120, hz + hz/2) : 60);
            history = {};
        } else {
            history.record(GetFrameTime());
        }
        const Rectangle strategyButton{float(GetScreenWidth()/2-66), 9, 132, 32};
        if (IsKeyPressed(KEY_F2) || (!editing && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                                      CheckCollisionPointRec(GetMousePosition(),strategyButton))) {
            if (!editor) editor = std::make_unique<strategy::Editor>();
            editing = !editing;
        }
        if (editing) {
            BeginDrawing();
            ClearBackground(ink);
            editing = editor->draw();
            EndDrawing();
            continue;
        }
        if (IsKeyPressed(KEY_ESCAPE)) break;
        if (IsKeyPressed(KEY_TAB)) panelOpen = !panelOpen;
        if (!panelOpen) preview.update();

        BeginDrawing();
        ClearBackground(ink);
        if (panelOpen) {
            const int x = (GetScreenWidth() - 880) / 2;
            const int y = (GetScreenHeight() - 540) / 2;
            SetMouseOffset(-x, -y);
            BeginMode2D({{float(x), float(y)}, {}, 0, 1});
            drawPanel(points);
            EndMode2D();
            SetMouseOffset(0, 0);
        } else {
            preview.draw();
        }
        DrawRectangleRounded(strategyButton, .4f, 8, Fade(ink,.85f));
        DrawTextEx(preview.uiFont(), "F2  策略管理", {strategyButton.x+11,10}, 26, 1, paper);
        if (showHistory) history.draw(sync, hz);
        EndDrawing();
    }
    return 0;
}
} // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "Adventurers");
    if (!IsWindowReady()) return 1;
    SetWindowMinSize(880, 540);
    const int result = run();
    CloseWindow();
    return result;
}
