#include "training.hpp"
#ifdef ADVENTURERS_SCRIPT_HOST
#include "script_player.hpp"
#include "script_log.hpp"
#endif
#include "legacy.hpp"
#include "sunshine.hpp"
#include "mixed.hpp"
#include <filesystem>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
using namespace adventure;

void writeReport(std::ostream& out, const Battle& b, bool color = false) {
    constexpr std::array colors{"\033[0m", "\033[36m", "\033[33m", "\033[31m", "\033[35m"};
    for (const auto& line : b.report()) {
        const int ms = line.tick * (1000 / tickRate);
        if (color) out << colors.at(static_cast<unsigned>(line.style));
        out << '[' << ms / 1000 << '.' << std::setfill('0') << std::setw(3)
            << ms % 1000 << "] " << line.text;
        if (color) out << "\033[0m";
        out << '\n';
    }
}

unsigned number(std::string_view text) {
    unsigned value{};
    auto end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end) throw std::invalid_argument("参数应为非负整数");
    return value;
}

#ifdef ADVENTURERS_SCRIPT_HOST
advcc::Image loadScript(const char* path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error(std::string("无法读取脚本 ") + path);
    auto image = advcc::readImage(stream);
    if (!image.arguments.empty()) throw std::invalid_argument("战斗脚本入口不能有参数");
    return image;
}

Outcome runPlayers(Battle& battle, const Strategy& native,
                   const std::optional<advcc::Image>& red, const std::optional<advcc::Image>& blue,
                   bool debug) {
    std::optional<ScriptPlayer> a, b;
    auto bind = [&](auto& player, Side side, const auto& image) -> ScriptTeam {
        if (image) {
            player.emplace(battle, side, *image, vm::Options{}, debug ? 65536 : 0);
            return player->callbacks();
        }
        return {[](const Battle&, Side) { return vm::Result{}; },
                [&](const Battle& state, Side s) { return ScriptDecision{{}, native(state, s)}; }};
    };
    auto result = runScripts(battle, bind(a, Side::red, red), bind(b, Side::blue, blue));
    if (result.forfeit) {
        auto& f = *result.forfeit;
        std::cerr << (f.loser == Side::red ? "红" : "蓝") << "方脚本故障判负 tick=" << f.tick
                  << " pc=" << f.failure.pc << " fault=" << int(f.failure.fault) << '\n';
    }
    if (debug) {
        for (const auto* player : {&a, &b}) {
            if (!*player) continue;
            for (const auto& entry : (*player)->log())
                std::cerr << (entry.viewer == Side::red ? "[red " : "[blue ") << entry.tick << "] "
                          << formatScriptLog(entry) << '\n';
        }
    }
    return result.outcome;
}
#endif

int simulate(int argc, char** argv) {
    Options options;
#ifdef ADVENTURERS_SCRIPT_HOST
    std::optional<advcc::Image> redScript, blueScript;
    bool debug = false;
#endif
    std::string path;
    bool color = false, historical = false, swap = false;
    bool mixedMatch = false, explicitSize = false;
    bool randomSeed = false;
    bool conditionalReserve = false, heroOption = false;
    std::optional<std::string> sunshineRanks;
    bool copperOption = false, iceOption = false;
    unsigned size = 5;
    std::string copperRanks = "00012", iceRanks = "00012";
    auto config = std::filesystem::path(argv[0]).parent_path() / "skills.txt";
    unsigned runs = 1;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--reserve-if-usable" || arg == "--size" || arg == "--config" ||
            arg == "--copper" || arg == "--ice") heroOption = true;
        if (arg == "--size") explicitSize = true;
        if (arg == "--copper") copperOption = true;
        if (arg == "--ice") iceOption = true;
        if (arg == "--mixed") mixedMatch = true;
        else if (arg == "--sunshine" && i+1 < argc) sunshineRanks = argv[++i];
        else if (arg == "--reserve-if-usable") conditionalReserve = true;
#ifdef ADVENTURERS_SCRIPT_HOST
        else if (arg == "--red-script" && i+1 < argc) redScript = loadScript(argv[++i]);
        else if (arg == "--blue-script" && i+1 < argc) blueScript = loadScript(argv[++i]);
        else if (arg == "--script-log") debug = true;
#endif
        else if (arg == "--color") color = true;
        else if (arg == "--legacy") historical = true;
        else if (arg == "--swap") swap = true;
        else if (arg == "--size" && i+1 < argc) size = number(argv[++i]);
        else if (arg == "--copper" && i+1 < argc) copperRanks = argv[++i];
        else if (arg == "--ice" && i+1 < argc) iceRanks = argv[++i];
        else if (arg == "--config" && i+1 < argc) config = argv[++i];
        else if (arg == "--first" && i+1 < argc) {
            std::string_view first = argv[++i];
            if (first == "red") options.first = Side::red;
            else if (first == "blue") options.first = Side::blue;
            else throw std::invalid_argument("先手须为 red 或 blue");
        }
        else if (arg == "--seed" && i+1 < argc) {
            std::string_view seed = argv[++i];
            randomSeed = seed == "random";
            if (!randomSeed) options.seed = Seed::parse(seed);
        }
        else if (arg == "--report" && i+1 < argc) path = argv[++i];
        else if (arg == "--runs" && i+1 < argc) runs = number(argv[++i]);
        else {
            std::cout << "simulator [--mixed | --legacy | --sunshine 10002] [--reserve-if-usable] [--size 1..5] "
                         "[--copper 00012] [--ice 00012] [--config FILE] [--swap] [--first red|blue] "
#ifdef ADVENTURERS_SCRIPT_HOST
                         "[--red-script FILE] [--blue-script FILE] [--script-log] "
#endif
                         "[--color] [--seed N|0xHEX|random] [--report FILE | --runs N]\n";
            return arg == "--help" ? 0 : 2;
        }
    }
    if (sunshineRanks && (historical || (iceOption && copperOption)))
        throw std::invalid_argument("--sunshine 请选择 --ice 或 --copper 作为对手，不与 --legacy 混用");
    if (mixedMatch && (historical || sunshineRanks || copperOption || iceOption || conditionalReserve || (explicitSize && size != 3)))
        throw std::invalid_argument("--mixed 使用固定的三人阵容和加点");
    if (heroOption && !historical && !sunshineRanks && !mixedMatch)
        throw std::invalid_argument("英雄参数需与 --legacy 或 --sunshine 一起使用");
    if (sunshineRanks && copperOption && conditionalReserve)
        throw std::invalid_argument("--reserve-if-usable 仅适用于冰棍");
    if (!runs || (runs > 1 && !path.empty())) throw std::invalid_argument("仅单局支持导出战报，局数必须为正");
#ifdef _WIN32
    if (color) {
        auto console = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode{};
        if (GetConsoleMode(console, &mode))
            color = SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#endif
    options.record = runs == 1;
    std::array<unsigned, 4> results{};
    if (size < 1 || size > Formation::capacity) throw std::invalid_argument("队伍人数应为 1 到 5");
    std::vector<HeroSpec> red, blue;
    Strategy strategy = training::choose;
    const auto hunterSide = swap ? Side::blue : Side::red;
    if (historical || sunshineRanks || mixedMatch) {
        strategy = [conditionalReserve, hunters = sunshineRanks.has_value(), hunterSide](const Battle& b, Side side) {
            if (hunters && side == hunterSide) return simulation::chooseSunshine(b, side);
            return legacy::choose(b, side, conditionalReserve);
        };
        std::ifstream file(config);
        if (!file) throw std::runtime_error("无法读取技能配置 " + config.string());
        heroes::Tuning tuning(file);
        if (mixedMatch) {
            mixed::Lineup lineup(tuning);
            red = std::move(lineup.red);
            blue = std::move(lineup.blue);
            strategy = mixed::choose;
        } else {
            red.assign(size, sunshineRanks ? heroes::sunshine(tuning, legacy::build(*sunshineRanks))
                                           : heroes::copper(tuning, legacy::build(copperRanks)));
            blue.assign(size, sunshineRanks && copperOption ? heroes::copper(tuning, legacy::build(copperRanks))
                                                            : heroes::ice(tuning, legacy::build(iceRanks)));
        }
    } else {
        red.push_back(training::guard());
        blue.push_back(training::mage());
    }
    if (swap) std::swap(red, blue);
    std::uint64_t totalTicks = 0;
    for (unsigned i = 0; i < runs; ++i, ++options.seed) {
        if (randomSeed) options.seed = Seed::generate();
        try {
            Battle b(red, blue, options);
            if (sunshineRanks && options.record)
                b.log(Style::info, "每队 " + std::to_string(size) + " 人，" +
                      (swap ? "蓝方阳光加冰 " : "红方阳光加冰 ") + *sunshineRanks +
                      " 对 " + (copperOption ? "王者铜 " + copperRanks : "冰棍 " + iceRanks));
            if (historical && options.record)
                b.log(Style::info, "每队 " + std::to_string(size) + " 人，" +
                      (swap ? "蓝方王者铜 " : "红方王者铜 ") + copperRanks +
                      (swap ? "，红方冰棍 " : "，蓝方冰棍 ") + iceRanks +
                      (conditionalReserve ? "，仅在人数和 MP 足够时预留 AP" : "，旧版预留 AP 策略"));
            auto result =
#ifdef ADVENTURERS_SCRIPT_HOST
                redScript || blueScript ? runPlayers(b, strategy, redScript, blueScript, debug) :
#endif
                b.run(strategy, strategy);
            totalTicks += b.tick();
            ++results[static_cast<unsigned>(result)];
            if (!options.record) continue;
            writeReport(std::cout, b, color);
            if (!path.empty()) {
                std::ofstream file(path);
                file.exceptions(std::ios::failbit | std::ios::badbit);
                writeReport(file, b);
                file.close();
            }
        } catch (...) {
            std::cerr << "出错时种子为 " << options.seed.str() << '\n';
            throw;
        }
    }
    if (runs > 1)
        std::cout << runs << " 局，红胜 " << results[1] << "，蓝胜 " << results[2]
                  << "，平局 " << results[3] << "，平均时长 " << double(totalTicks) / runs / tickRate << " 秒" << '\n';
    return 0;
}
} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try { return simulate(argc, argv); }
    catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
