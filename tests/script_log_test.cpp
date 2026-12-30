#include "advcc/runtime.hpp"
#include "script_log.hpp"
#include "training.hpp"
#include <adv/protocol.hpp>
#include <fstream>
#include <stdexcept>

namespace {
using namespace adventure;
using game::SysStatus;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

advcc::Image image(unsigned level) {
    advcc::CompileOptions options;
    options.optimization = level;
    options.include = [](std::string_view name, auto, bool) {
        auto path = PROJECT_ROOT + std::string(name.starts_with("adv/") ? "/sdk/" : "/compiler/stdlib/")
                    + std::string(name);
        std::ifstream in(path);
        if (!in) throw std::runtime_error(path);
        return advcc::Source{path, {std::istreambuf_iterator<char>(in), {}}};
    };
    auto compilation = advcc::compile({"log.cpp", R"cpp(
        #include <adv/debug.hpp>
        unsigned decide() {
            if (game::debug<4>("too long") != game::SysStatus::BufferTooSmall) return 1;
            if (game::debug("冰🙂 ", -17, " ", ~0u, " ", -2.75,
                            std::string_view("XYZ", 2)) != game::SysStatus::Success) return 2;
            if (game::debug() != game::SysStatus::Success) return 3;
            if (game::debug(1,2,3,4,5,6,7,8,9,0,1,2,3,4,5,6,7,8,9,0,
                            1,2,3,4,5,6,7,8,9,0,1,-2.5, -12, "end", game::SysStatus::Success) != game::SysStatus::Success) return 4;
            unsigned bad[] = {1,0,10};
            if (__builtin_sys(game::sys::debug, bad, 3) != static_cast<unsigned>(game::SysStatus::BufferTooSmall))
                return 5;
            return 0;
        }
    )cpp"}, options);
    return advcc::buildImage(compilation, level != 0);
}

void verify(unsigned level) {
    Battle battle({training::guard()}, {training::guard()});
    battle.step({});
    auto script = image(level);
    auto run = [&](unsigned capacity, unsigned expected) {
        ScriptContext context(battle, Side::blue, capacity);
        advcc::Instance instance(script, {}, battleCalls(), &context);
        CHECK(instance.initialize());
        auto result = instance.run();
        CHECK(result);
        CHECK(instance.result() == 0);
        CHECK(context.log.size() == expected);
        if (expected == 3) {
            const auto& entry = context.log[0];
            CHECK(entry.tick == battle.tick() && entry.viewer == Side::blue);
            CHECK(formatScriptLog(entry) == "冰🙂 -17 18446744073709551615 -2.75XY");
            CHECK(formatScriptLog(context.log[1]).empty());
            CHECK(formatScriptLog(context.log[2]) == "1234567890123456789012345678901-2.5-12end0");
        }
        return result.remaining;
    };
    auto budget = run(1024, 3);
    CHECK(run(0, 0) == budget);
    CHECK(run(1, 1) == budget);
}
}

int main() {
    for (auto level : {0, 1, 2}) verify(level);
    using vm::Word;
    Word bad[]{1, 0, ~Word{}};
    CHECK(parseScriptLog(bad) == SysStatus::BufferTooSmall);
    Word trailing[]{0, 1};
    CHECK(parseScriptLog(trailing) == SysStatus::InvalidArgument);
    CHECK(formatScriptLog({0, Side::red, {1, 0, 2, 0xd800, 0x110000}}) == "��");
}
