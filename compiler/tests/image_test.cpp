#include "advcc/image.hpp"

#include <sstream>
#include <stdexcept>

using namespace advcc;
using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
std::string encode(const Image& image) {
    std::ostringstream out;
    writeImage(out, image);
    return out.str();
}

Image decode(const std::string& bytes, vm::Options options = {}) {
    std::istringstream in(bytes);
    return readImage(in, options);
}

void reject(auto fn) {
    try {
        fn();
        CHECK(false);
    } catch (const std::invalid_argument&) {
    }
}

void golden() {
    // A single void function containing RET, with name "entry". No compiler
    // internals are used to produce the wire fixture.
    constexpr char bytes[] = "ADVM"
                             "\x01\0\0\0"
                             "\0\0\0\0"
                             "\xff\xff\xff\xff"
                             "\0\0\0\0"
                             "\x01\0\0\0"
                             "\x01\0\0\0"
                             "\0\0\0\0"
                             "\0\0\0\0"
                             "\0"
                             "\0\0\0\0"
                             "\0\0\0\0"
                             "\0\0\0\0"
                             "\x05\0\0\0"
                             "entry"
                             "\x27\0\0\0"
                             "\0\0\0\0"
                             "\0\0\0\0\0\0\0\0"
                             "\0\0\0\0\0\0\0\0"
                             "\0\0\0\0\0\0\0\0"
                             "\0\0\0\0\0\0\0\0";
    const std::string data(bytes, sizeof(bytes) - 1);
    auto image = decode(data);
    CHECK(image.program.code.size() == 1 && image.program.code[0].op == Op::RET);
    CHECK(image.names == std::vector<std::string>{"entry"});
    CHECK(image.initializer == none && image.result == Type::unit);
    CHECK(encode(image) == data);
    CHECK(decode(data, {.words = none, .maxInstructions = none}).program.code.size() == 1);

    for (std::size_t i = 0; i < data.size(); ++i)
        reject([&] { decode(data.substr(0, i)); });
    reject([&] { decode(data + "x"); });
    reject([&] { decode(data, {.words = 0}); });
    reject([&] { decode(data, {.maxInstructions = 0}); });
    auto mutate = [&](std::size_t offset, unsigned byte) {
        auto tmp = data;
        tmp.at(offset) = char(byte);
        reject([&] { decode(tmp); });
    };
    // Invalid magic, version, entry, initializer, extension, section lengths.
    for (auto offset : {0, 4, 8, 12, 16, 23, 27, 31, 35, 36, 40, 41, 48, 52})
        mutate(offset, 128);
    mutate(53, 10);   // line break in function label
    mutate(36, 1);    // non-void result doesn't fit the declared empty frame
    mutate(58, 255);  // unknown opcode
    mutate(58, 41);   // NOP would fall through the end of the function
    mutate(59, 0x1f); // invalid mode
    mutate(60, 1);    // unused operand
    mutate(61, 1);    // reserved byte
    mutate(62, 1);    // unused control field
    mutate(97, 1);    // unused payload
    image.names[0].resize(65536);
    reject([&] { encode(image); });
    image.names.clear();
    reject([&] { disassemble(image); });
}

void roundTrip() {
    Compilation c;
    c.module.globals = {0x0123456789abcdefULL, ~Word(0)};
    c.module.systems = {{"sample", {Type::u64}, Type::u64, true}};
    auto& init = c.module.functions.emplace_back("init");
    init.ret(0);
    auto& entry = c.module.functions.emplace_back("dispatch", Type::u64);
    const auto param = entry.parameter(0, Type::u64);
    const auto ptr = entry.emit(0, {Kind::global, Type::pointer, 1});
    const auto val = entry.emit(0, {Kind::load, Type::u64, 0, {ptr}});
    const auto bits = entry.compute(0, Op::LOP3, Type::u64, {param, val, val}, 0x96);
    const auto result = entry.emit(0, {Kind::system, Type::u64, 0, {bits}});
    entry.ret(0, result);
    c.module.entry = 1;
    c.initializer = 0;
    const Image image = buildImage(c);
    const auto data = encode(image);
    const Image restored = decode(data);
    CHECK(restored.initializer == 0 && restored.program.entry == 1);
    CHECK(restored.program.extensions == vm::compound);
    CHECK(restored.result == Type::u64 && restored.arguments == std::vector<Type>{Type::u64});
    CHECK(restored.names == image.names);
    CHECK(restored.systems.size() == 1 && restored.systems[0].stable);
    CHECK(restored.systems[0].name == "sample" && restored.systems[0].result == Type::u64);
    CHECK(restored.systems[0].arguments == std::vector<Type>{Type::u64});
    CHECK(restored.program.globals == c.module.globals);
    CHECK(encode(restored) == data);
    const auto text = disassemble(restored);
    CHECK(text == disassemble(image));
    CHECK(text.find("LOP3") != std::string::npos && text.find("SYS 0, #") != std::string::npos);
    vm::Machine machine(restored.program, {}, {{1, 1, 1, [](auto args, auto out) {
                                                    out[0] = args[0] * 7;
                                                    return true;
                                                }}});
    machine.entryFrame()[1] = 17;
    CHECK(machine.execute() && machine.entryFrame()[0] == 119);
    reject([&] { decode(data, {.enabled = 0}); });
    reject([&] { decode(data, {.words = 3}); });
    auto broken = data;
    broken[41] = 0; // void entry argument
    reject([&] { decode(broken); });
    broken = data;
    broken[52] = 2; // stable flag
    reject([&] { decode(broken); });
    c.initializer = 1;
    reject([&] { buildImage(c); });
    c.initializer = 100;
    reject([&] { buildImage(c); });
}
} // namespace

int main() {
    golden();
    roundTrip();
}
