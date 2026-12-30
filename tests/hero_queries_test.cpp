#include "advcc/runtime.hpp"
#include "hero_queries.hpp"
#include "training.hpp"
#include <adv/protocol.hpp>
#include <fstream>
#include <stdexcept>

namespace {
using namespace adventure;
using vm::Word;
void check(bool ok) {
    if (!ok) throw std::runtime_error("hero query mismatch");
}

advcc::Source load(std::string path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error(path);
    return {path, {std::istreambuf_iterator<char>(file), {}}};
}

void test(const advcc::Image& image, Side viewer) {
    const std::vector<HeroSpec> party{training::guard()};
    Battle battle(party, party);
    ScriptContext context(battle, viewer);
    advcc::Instance instance(image, {}, battleCalls(), &context);
    check(bool(instance.initialize()));
    for (Word side : {0, 1}) {
        auto& unit = battle.hero({side ? opposite(viewer) : viewer, 0});
        unit.hp = 42.5;
        unit.mp = 0;
        unit.ap = 3.5;
        for (Word slot : {0, 1, 16}) {
            Word args[]{side, slot};
            check(bool(instance.run(args)));
            check(instance.result() == (slot ? 2 : 1));
        }
        unit.hp = 77;
    }
}
}

int main() {
    for (unsigned level : {0, 1, 2}) {
        advcc::CompileOptions options;
        options.optimization = level;
        options.include = [](std::string_view name, auto, bool) {
            return load(PROJECT_ROOT + std::string(name.starts_with("adv/") ? "/sdk/" : "/compiler/stdlib/")
                        + std::string(name));
        };
        auto compilation = advcc::compile(load(PROJECT_ROOT "/tests/hero_queries.adv.cpp"), options);
        auto image = advcc::buildImage(compilation, level != 0);
        for (Side viewer : {Side::red, Side::blue}) test(image, viewer);
    }
}
