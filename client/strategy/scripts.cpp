#include "style.hpp"
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace strategy {
namespace fs = std::filesystem;

void Editor::chooseKind() {
    if (active == arbiter) {
        chooseLanguage();
        return;
    }
    select("新建策略", {"简易策略", "脚本策略"}, [this](int choice) {
        if (choice == 0) {
            createPlan(Kind::simple);
            return;
        }
        chooseLanguage();
    });
}
void Editor::chooseLanguage() {
    select("选择脚本语言", {"C++", "TS-like"},
           [this](int language) { createPlan(language == 0 ? Kind::cpp : Kind::ts); });
}

void Editor::archive(const fs::path& path) {
    // Archive the whole managed directory in one operation for scripts.

    const auto backup = dir / "deleted";
    fs::create_directories(backup);
    auto dest = backup / path.filename();
    for (int i = 1; fs::exists(dest); ++i)
        dest = backup / (path.stem().string() + "-" + to_string(i) + path.extension().string());
    fs::rename(path, dest);
}
void Editor::deletePlan() {
    if (slot().builtin())
        return;
    if (auto team = usedBy(reference(active, selectedPolicy[active])); !team.empty()) {
        message = "「" + team + "」正在使用此策略";
        return;
    }
    string prompt = "删除「" + slot().name + "」？";
    if (slot().plan != slot().saved)
        prompt = "放弃未保存的编辑并" + prompt;
    select(prompt, {"取消", "确认删除"}, [this](int confirm) {
        if (!confirm || slot().builtin())
            return;
        try {
            archive(slot().path);
        } catch (const std::exception&) {
            message = "删除失败，请检查存档目录";
            return;
        }
        slots().erase(slots().begin() + selectedPolicy[active]);
        selectedPolicy[active] = 0;
        if (active == arbiter)
            screen = manager;
        drag = -1;
        message = "已删除，备份保留在 strategies/deleted";
    });
}

void Editor::writeScriptName(const Slot& s, const string& name) {
    auto tmp = s.path / "name.txt.tmp";
    std::ofstream out(tmp, std::ios::binary);
    out << name;
    out.close();
    if (!out)
        throw std::runtime_error("cannot write script name");
    fs::rename(tmp, s.path / "name.txt");
}

void Editor::createSource(const Slot& s, const Slot* original) {
    const auto src =
        original ? original->sourceFile()
                 : dir.parent_path() / "sdk" / "templates" / (key() + (s.kind == Kind::cpp ? ".cpp" : ".ts"));
    if (!fs::create_directories(s.path))
        throw std::runtime_error("script folder exists");
    try {
        fs::copy_file(src, s.sourceFile());
        writeScriptName(s, s.name);
    } catch (...) {
        std::error_code ec;
        fs::remove(s.path / "name.txt.tmp", ec);
        fs::remove(s.sourceFile(), ec);
        fs::remove(s.path, ec);
        throw;
    }
}

namespace {
constexpr Color keyword{233, 166, 255, 255}, typeColor{106, 220, 220, 255}, literal{175, 226, 157, 255},
    comment{150, 175, 198, 255}, numeric{255, 179, 135, 255};

// Lightweight preview only. Keep block comments across lines, independent of scrolling.
Color token(std::string_view line, size_t& i, bool& block) {
    const auto start = i;
    auto rest = line.substr(i);
    if (block || rest.starts_with("/*")) {
        const auto end = line.find("*/", i + (block ? 0 : 2));
        block = end == line.npos;
        i = block ? line.size() : end + 2;
        return comment;
    }
    if (rest.starts_with("//")) {
        i = line.size();
        return comment;
    }
    const unsigned char c = line[i++];
    if (c == '"' || c == '\'' || c == '`' ||
        (c == '<' && line.substr(0, start).find("#include") != line.npos)) {
        const char close = c == '<' ? '>' : c;
        while (i < line.size()) {
            const char ch = line[i++];
            if (ch == close)
                break;
            if (ch == '\\' && i < line.size())
                ++i;
        }
        return literal;
    }
    if (c >= 128) {
        while (i < line.size() && (line[i] & 0xc0) == 0x80)
            ++i;
        return pale;
    }
    if (!std::isalnum(c) && c != '_' && c != '#')
        return pale;
    while (i < line.size() && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '_'))
        ++i;
    if (std::isdigit(c))
        return numeric;
    const auto word = line.substr(start, i - start);
    static constexpr std::string_view keywords[] = {
        "#include", "#define", "auto",      "if",     "else",     "for",      "while",    "do",
        "switch",   "case",    "default",   "break",  "continue", "return",   "const",    "constexpr",
        "static",   "using",   "namespace", "class",  "struct",   "enum",     "template", "typename",
        "public",   "private", "new",       "delete", "let",      "function", "import",   "export",
        "from",     "as",      "interface", "type",   "readonly", "this"};
    static constexpr std::string_view types[] = {"unsigned", "signed", "int",     "long",  "float",
                                                 "double",   "bool",   "void",    "char",  "u64",
                                                 "i64",      "number", "boolean", "string"};
    if (std::ranges::find(keywords, word) != std::end(keywords))
        return keyword;
    if (word == "true" || word == "false" || word == "undefined" || word == "null" || word == "nullptr")
        return numeric;
    if (std::isupper(c) || std::ranges::find(types, word) != std::end(types))
        return typeColor;
    const auto next = line.find_first_not_of(" \t", i);
    return next != line.npos && line[next] == '(' ? gold : pale;
}
} // namespace

void Editor::readSource() {
    auto& s = slot();
    lines.clear();
    column = maxColumns = 0;
    bool block = false;
    s.scroll = 0;
    std::ifstream in(s.sourceFile());
    if (!in) {
        message = "读取源文件失败";
        return;
    }
    string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (lines.size() >= 4096) {
            message = "仅预览前 4096 行";
            break;
        }
        auto& row = lines.emplace_back();
        int col = 0;
        for (size_t i = 0; i < line.size();) {
            size_t j = i;
            auto color = token(line, i, block);
            while (j < i && j < 512) {
                int bytes;
                const int cp = GetCodepointNext(line.c_str() + j, &bytes);
                j += bytes;
                if (cp == '\t')
                    col += 4 - col % 4;
                else {
                    if (cp > 32)
                        row.push_back({col, cp, color});
                    col += cp < 128 ? 1 : 2;
                }
            }
        }
        maxColumns = std::max(maxColumns, col);
    }
    if (in.bad())
        message = "读取源文件失败";
}

void Editor::drawScript() {
    auto& s = slot();
    const auto file = s.sourceFile();
    label(380, 122, "脚本策略", 24, ink);
    label(513, 128, s.language(), 17, blue);
    label(623, 128, active == arbiter ? "仲裁入口  arbitrate" : "单英雄入口  choose", 15, muted);
    if (button(925, 119, 136, "复制源码", paper, blue, 38)) {
        std::ifstream in(file, std::ios::binary);
        if (in) {
            string content{std::istreambuf_iterator<char>(in), {}};
            SetClipboardText(content.c_str());
            message = "已复制源码";
        } else
            message = "读取源文件失败";
    }
    if (button(1071, 119, 141, "复制路径", paper, blue, 38)) {
        auto path = file.u8string();
        SetClipboardText(string(path.begin(), path.end()).c_str());
        message = "已复制源文件路径";
    }
    label(384, 189, "strategies/" + s.path.filename().string() + "/" + file.filename().string(), 16, blue,
          430);
    label(831, 189, "外部编辑保存后，点击「重新读取」预览", 15, muted);
    box(379, 222, 839, 420, navy, 10);
    constexpr int visible = 83, cell = 9;
    if (!modal()) {
        const int wheel = int(GetMouseWheelMove() * 3);
        const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        if (shift)
            column = std::clamp(column - wheel, 0, std::max(0, maxColumns - visible));
        else
            s.scroll = std::clamp(s.scroll - wheel, 0, std::max(0, int(lines.size()) - 16));
    }
    clip(229, 634);
    for (int i = s.scroll; i < std::min(int(lines.size()), s.scroll + 16); ++i) {
        const float y = 234 + (i - s.scroll) * 25;
        DrawTextEx(mono, TextFormat("%4d", i + 1), {389, y}, 18, 0, comment);
        for (auto [pos, cp, color] : lines[i]) {
            if (pos < column)
                continue;
            const bool ascii = cp < 128;
            if (pos + (ascii ? 1 : 2) > column + visible)
                break;
            if (!ascii)
                glyphs.insert(cp);
            DrawTextCodepoint(ascii ? mono : font, cp,
                              {float(446 + cell * (pos - column)), y - (ascii ? 0 : 1)}, ascii ? 18 : 21,
                              color);
        }
    }
    unclip();
    if (maxColumns > visible)
        box(446 + cell * visible * column / maxColumns, 634, cell * visible * visible / maxColumns, 4,
            comment);
    if (lines.size() > 16)
        box(1205, 231 + 396 * s.scroll / int(lines.size()), 5, std::max(4, 396 * 16 / int(lines.size())),
            pale);
}
} // namespace strategy
