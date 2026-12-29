#include "advcc/image.hpp"
#include "sys_probe.hpp"
#include "opcodes.hpp"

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
                             "\x02\0\0\0"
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
    for (auto offset : {0, 4, 5, 6, 7, 8, 12, 19, 23, 27, 31, 35, 36, 40, 41, 48, 52})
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

void fills() {
    Image image;
    image.names = {"clear"};
    image.program.functions = {{0, vm::maxFill}};
    image.program.code = {{Op::FILL, vm::local(0), vm::imm(42), {}, {}, vm::maxFill}, Op::RET};
    image.program.extensions = vm::blockFill;
    const auto data = encode(image);
    const auto copy = decode(data);
    CHECK(encode(copy) == data && copy.program.extensions == vm::blockFill);
    const auto text = disassemble(copy);
    CHECK(text.find("FILL ") != std::string::npos && text.find(", 8\n") != std::string::npos);
    vm::Machine machine(copy.program);
    CHECK(machine.execute() && machine.entryFrame().back() == 42);
    reject([&] { decode(data, {.enabled = vm::allExtensions ^ vm::blockFill}); });
    image.program.code[0].extra = 1;
    reject([&] { decode(encode(image)); });
}

void indexedTransfers() {
    Image image;
    image.names = {"indexed"};
    image.program.functions = {{0, 1}};
    image.program.globals = {0};
    image.program.code = {
        {Op::STX, vm::imm(vm::globalBase), vm::imm(1), vm::imm(~Word{}), vm::imm(73)},
        {Op::LDX, vm::local(0), vm::imm(vm::globalBase), vm::imm(0), vm::imm(0)}, Op::RET};
    image.program.extensions = vm::indexedMemory;
    const auto data = encode(image);
    const auto copy = decode(data);
    CHECK(encode(copy) == data && copy.program.extensions == vm::indexedMemory);
    const auto text = disassemble(copy);
    CHECK(text.find("LDX ") != std::string::npos && text.find("STX ") != std::string::npos);
    vm::Machine machine(copy.program);
    CHECK(machine.execute() && machine.entryFrame()[0] == 73);
    reject([&] { decode(data, {.enabled = vm::allExtensions ^ vm::indexedMemory}); });
}

void integralRounding() {
    for (vm::Index mode = 0; mode < 5; ++mode) {
        Compilation c;
        auto& f = c.module.functions.emplace_back("round", Type::f64);
        Id x = f.parameter(0, Type::f64);
        f.ret(0, f.compute(0, Op::FRINT, Type::f64, {x}, mode));
        auto data = encode(buildImage(c));
        const auto copy = decode(data);
        CHECK(encode(copy) == data && copy.program.extensions == vm::integralRounding);
        const auto text = disassemble(copy);
        CHECK(text.find("FRINT ") != std::string::npos &&
              text.find(", " + std::to_string(mode) + "\n") != std::string::npos);
        vm::Machine machine(copy.program);
        machine.entryFrame()[1] = 0xbfe0000000000000ULL;
        const bool minusOne = mode == 1 || mode == 3;
        CHECK(machine.execute() &&
              machine.entryFrame()[0] == (minusOne ? 0xbff0000000000000ULL : 0x8000000000000000ULL));
        reject([&] { decode(data, {.enabled = vm::allExtensions ^ vm::integralRounding}); });
    }
}

void permutation() {
    Compilation c;
    auto& f = c.module.functions.emplace_back("reverse", Type::u64);
    Id x = f.parameter(0, Type::u64);
    f.ret(0, f.compute(0, Op::GREV, Type::u64, {x}, 56));
    auto data = encode(buildImage(c));
    const auto copy = decode(data);
    CHECK(encode(copy) == data && copy.program.extensions == vm::permutation);
    const auto text = disassemble(copy);
    CHECK(text.find("GREV ") != std::string::npos && text.find(", 56\n") != std::string::npos);
    vm::Machine machine(copy.program);
    machine.entryFrame()[1] = 0x1234;
    CHECK(machine.execute() && machine.entryFrame()[0] == 0x3412000000000000ULL);
    reject([&] { decode(data, {.enabled = vm::allExtensions ^ vm::permutation}); });
}

void comparisonJumps() {
    for (Op op : {Op::JEQ, Op::JNE, Op::JSLT, Op::JULT, Op::JSLE, Op::JULE, Op::JFEQ, Op::JFNE,
                  Op::JFLT, Op::JFNLT, Op::JFLE, Op::JFNLE}) {
        Image image;
        image.names = {"branch"};
        image.program.functions = {{0, 0}};
        image.program.code = {vm::Instruction::branch(op, vm::imm(7), vm::imm(11), 1), Op::RET};
        image.program.extensions = vm::signature(op).feature;
        const auto data = encode(image);
        const auto copy = decode(data);
        CHECK(encode(copy) == data && copy.program.code[0].op == op);
        const auto text = disassemble(copy);
        CHECK(text.find(vm::signature(op).name) != std::string::npos);
        CHECK(text.find(", 1\n") != std::string::npos);
        reject([&] { decode(data, {.enabled = vm::allExtensions ^ image.program.extensions}); });
    }
}

void roundTrip() {
    Compilation c;
    c.module.globals = {0x0123456789abcdefULL, ~Word(0)};
    auto& init = c.module.functions.emplace_back("init");
    init.ret(0);
    auto& entry = c.module.functions.emplace_back("dispatch", Type::u64);
    const auto param = entry.parameter(0, Type::u64);
    const auto ptr = entry.emit(0, {Kind::global, Type::pointer, 1});
    const auto val = entry.emit(0, {Kind::load, Type::u64, 0, {ptr}});
    const auto bits = entry.compute(0, Op::LOP3, Type::u64, {param, val, val}, 0x96);
    const auto byte = entry.compute(0, Op::BFE, Type::u64, {bits}, vm::bitField(0, 8));
    const auto result = probes::emit(entry, 0, Type::u64, 0, {byte});
    entry.ret(0, result);
    c.module.entry = 1;
    c.initializer = 0;
    Image image = buildImage(c);
    image.program.stackWords = 99;
    const auto data = encode(image);
    const Image restored = decode(data);
    CHECK(restored.initializer == 0 && restored.program.entry == 1);
    CHECK(restored.program.extensions == (vm::compound | vm::bitOps));
    CHECK(restored.result == Type::u64 && restored.arguments == std::vector<Type>{Type::u64});
    CHECK(restored.names == image.names);
    CHECK(restored.program.stackWords == 99);
    CHECK(restored.program.globals == c.module.globals);
    CHECK(encode(restored) == data);
    const auto text = disassemble(restored);
    CHECK(text == disassemble(image));
    CHECK(text.find("BFE ") != std::string::npos && text.find(", 0, 8\n") != std::string::npos);
    CHECK(text.find("LOP3") != std::string::npos && text.find("SYS %") != std::string::npos);
    vm::Machine machine(restored.program, {}, {probes::handler(1, 1, [](auto args, auto out) {
                            out[0] = args[0] * 7;
                            return true;
                        })});
    machine.entryFrame()[1] = 17;
    CHECK(machine.execute() && machine.entryFrame()[0] == 119);
    reject([&] { decode(data, {.enabled = 0}); });
    reject([&] { decode(data, {.words = 3}); });
    auto broken = data;
    broken[41] = 0; // void entry argument
    reject([&] { decode(broken); });
    broken = data;
    broken[35] = 1; // stack is larger than available memory
    reject([&] { decode(broken); });
    c.initializer = 1;
    reject([&] { buildImage(c); });
    c.initializer = 100;
    reject([&] { buildImage(c); });
}
} // namespace

int main() {
    golden();
    permutation();
    fills();
    indexedTransfers();
    integralRounding();
    comparisonJumps();
    roundTrip();
}
