#pragma once
#include "model.hpp"
#include <functional>
#include <raylib.h>
#include <set>
#include <vector>
namespace strategy {
using Callback = std::function<void()>;
using Pick = std::function<void(int)>;
using Input = std::function<void(string)>;
enum class Kind { simple, cpp, ts };
struct Slot {
    Kind kind = Kind::simple;
    bool script() const { return kind != Kind::simple; }
    std::filesystem::path sourceFile() const {
        return path / (kind == Kind::cpp ? "strategy.cpp" : "strategy.ts");
    }
    string language() const { return kind == Kind::cpp ? "C++" : "TS-like"; }
    string name;
    std::filesystem::path path;
    bool builtin() const { return path.empty(); }
    Plan plan, saved;
    int open = 1, scroll = 0;
    bool advanced = false;
    std::set<string> folded;
};
class Editor {
    std::filesystem::path dir;
    static constexpr int arbiter = int(roster.size());
    std::array<std::vector<Slot>, arbiter + 1> library;
    std::array<Texture2D, arbiter> portraits{};
    int active = 0;
    auto& slots() { return library[active]; }
    string key() const { return active == arbiter ? "arbiter" : roster[active].key; }
    struct TeamFile {
        std::filesystem::path path;
        Lineup data;
    };
    std::vector<TeamFile> teams;
    enum Screen { manager, policyEditor, lineupEditor };
    Screen screen = manager;
    int tab = 0, listScroll = 0, teamIndex = 0, memberIndex = 0;
    void drawManager();
    void drawLineup();
    void drawPolicy();
    void drawHero(int h, int x, int y, int w, int height);
    void back();
    void openPolicy(int h, int i);
    void addHero(bool creating);
    void createTeam(Lineup);
    void updateTeam(Lineup, int);
    string reference(int h, int i) const;
    string policyName(int h, const string& id) const;
    string usedBy(const string& id) const;
    void chooseLanguage();

    std::array<int, arbiter + 1> selectedPolicy{};
    void archive(const std::filesystem::path&);
    Slot& slot() { return slots()[selectedPolicy[active]]; }
    Plan& plan() { return slot().plan; }
    struct CodeGlyph {
        int column, codepoint;
        Color color;
    };
    std::vector<std::vector<CodeGlyph>> lines;
    int column = 0, maxColumns = 0;
    Font font{}, mono{};
    Texture2D background{};
    std::set<int> glyphs;
    size_t loaded = 0;
    float scale = 1;
    Vector2 origin{}, mouse{};
    int top = 0, bottom = 720, drag = -1;
    bool pressed = false, exit = false;
    string message, title, input;
    Strings choices;
    int start = 0, columns = 2;
    Pick pick;
    Input enter;
    Callback pending;
    bool replacing = false, choosingPlan = false;
    bool modal() const { return bool(pick) || bool(enter); }
    enum Page { rules, definitions, macro, expression };
    Page page = rules;
    int subScroll = 0, defIndex = 0;
    Definition draft;
    Expr expr;
    Expr Rule::* field = nullptr;
    void createPlan(Kind kind, const Slot* original = nullptr);
    void chooseKind();
    void deletePlan();
    void drawScript();
    void readSource();
    void createSource(const Slot&, const Slot*);
    void writeScriptName(const Slot&, const string&);
    void renamePlan();
    void change(Callback);
    void write();
    void select(string, Strings, Pick, int columns = 2);
    void edit(string, string, Input);
    void popup();
    void reloadFont();
    void label(int, int, string, int, Color, int = 1280, bool = false);
    bool over(int, int, int, int);
    bool button(int, int, int, string, Color, Color, int = 32, int = 15);
    void clip(int, int);
    void unclip();
    void drawRules();
    void group(Expr&, int, int&, string);
    void drawAdvanced();
    void node(Expr&, int, int&, string, Type, Type, string);
    void chooseNode(Expr&, Type, Type);
    void startExpression(Expr Rule::*);
    void apply();

  public:
    Editor();
    ~Editor();
    bool draw();
};
} // namespace strategy
