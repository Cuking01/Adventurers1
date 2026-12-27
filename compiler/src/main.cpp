#include "advcc/runtime.hpp"

#include <array>
#include <bit>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {
using namespace advcc;
namespace fs = std::filesystem;
namespace vm = adventure::vm;
using ir::Index;
using ir::Type;
using ir::Word;

constexpr auto usage = R"(Usage: advcc [options] input.cpp | input.advm

  -O0, -O1, -O2     optimization level, default -O1
  -I DIR             add a source include directory
  --entry NAME       select a source function (default decide, then main)
  -E                 print preprocessed source tokens
  --emit-ir          print the compiler's SSA representation
  -S                 disassemble the compiled or loaded image
  --check            compile and validate only
  -o FILE.advm       save a compiled binary image
  --run              initialize once and run the entry function
  --arg VALUE        append an entry argument (in declaration order)
  --repeat N         run N decisions on the same instance
  --budget N         maximum VM cost per decision
  --init-budget N    separate initialization budget (default --budget)
  --max-instructions N  limit static VM instructions
  --words N          limit VM memory in 64-bit cells
  --stats            print compiler and execution statistics to stderr
  -h, --help         show this help

With no action, advcc checks the input. Use binary .advm files to run
previously compiled programs. The standalone host provides no game SYS calls.
)";

enum class Action { check, run, assembly, ir, preprocess };

struct Command {
    CompileOptions compile;
    vm::Options limits;
    fs::path input, output;
    std::vector<fs::path> includes;
    std::vector<std::string> args;
    Index repeat = 1;
    std::optional<Index> initBudget;
    Action action = Action::check;
    bool stats = false;
};

Word number(std::string_view text, Word max, std::string_view option) {
    int base = 10;
    if (text.starts_with("0x") || text.starts_with("0X")) {
        text.remove_prefix(2);
        base = 16;
    }
    Word n = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), n, base);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || n > max)
        throw std::invalid_argument("invalid number for " + std::string(option));
    return n;
}

Command parse(int argc, char** argv) {
    Command cmd;
    bool haveAction = false, endOptions = false, repeated = false;
    auto choose = [&](Action action) {
        if (haveAction) throw std::invalid_argument("select one of -E, --emit-ir, -S, --check or --run");
        cmd.action = action;
        haveAction = true;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc || !*argv[i + 1]) throw std::invalid_argument("expected a value after " + arg);
            return argv[++i];
        };
        auto quantity = [&]() { return Index(number(next(), std::numeric_limits<Index>::max(), arg)); };
        if (endOptions || !arg.starts_with('-')) {
            if (!cmd.input.empty()) throw std::invalid_argument("expected one input file");
            cmd.input = arg;
        } else if (arg == "--")
            endOptions = true;
        else if (arg == "-h" || arg == "--help") {
            std::cout << usage;
            std::exit(0);
        } else if (arg == "-O0" || arg == "-O1" || arg == "-O2")
            cmd.compile.optimization = arg.back() - '0';
        else if (arg == "--entry")
            cmd.compile.entry = next();
        else if (arg == "--stats")
            cmd.stats = true;
        else if (arg == "--check")
            choose(Action::check);
        else if (arg == "-E")
            choose(Action::preprocess);
        else if (arg == "-S")
            choose(Action::assembly);
        else if (arg == "--emit-ir")
            choose(Action::ir);
        else if (arg == "--run")
            choose(Action::run);
        else if (arg == "-I")
            cmd.includes.emplace_back(next());
        else if (arg.starts_with("-I"))
            cmd.includes.emplace_back(arg.substr(2));
        else if (arg == "--arg")
            cmd.args.push_back(next());
        else if (arg == "--repeat") {
            cmd.repeat = quantity();
            repeated = true;
        } else if (arg == "--budget")
            cmd.limits.budget = quantity();
        else if (arg == "--init-budget")
            cmd.initBudget = quantity();
        else if (arg == "--words")
            cmd.limits.words = quantity();
        else if (arg == "--max-instructions")
            cmd.limits.maxInstructions = quantity();
        else if (arg == "-o")
            cmd.output = next();
        else
            throw std::invalid_argument("unknown option " + arg);
    }
    if (cmd.input.empty()) throw std::invalid_argument("expected input.cpp or input.advm");
    if (!cmd.repeat) throw std::invalid_argument("--repeat must be positive");
    if ((!cmd.args.empty() || repeated || cmd.initBudget) && cmd.action != Action::run)
        throw std::invalid_argument("--arg, --repeat and --init-budget require --run");
    if (!cmd.output.empty() && (cmd.output.extension() != ".advm" || cmd.action == Action::preprocess))
        throw std::invalid_argument("-o requires a binary .advm output and compilation");
    if (cmd.input.extension() == ".advm" &&
        (!cmd.compile.entry.empty() || !cmd.includes.empty() || !cmd.output.empty() ||
         cmd.action == Action::preprocess || cmd.action == Action::ir))
        throw std::invalid_argument("this option requires C++ source input");
    return cmd;
}

Source loadSource(const fs::path& file, const Command& cmd) {
    const auto path = fs::canonical(file);
    if (!cmd.output.empty() && fs::exists(cmd.output) && fs::equivalent(cmd.output, path))
        throw std::invalid_argument("output aliases an input file");
    if (!fs::is_regular_file(path)) throw std::runtime_error("not a regular file: " + path.string());
    const auto bytes = fs::file_size(path);
    if (bytes > cmd.compile.limits.maxBytes) throw Error({path.string()}, "source byte limit exceeded");
    std::ifstream in(path, std::ios::binary);
    std::string text(bytes, '\0');
    if (!in.read(text.data(), std::streamsize(bytes))) throw Error({path.string()}, "source read failed");
    return {path.string(), std::move(text)};
}

void printTokens(const std::vector<Token>& tokens) {
    const Token* last = nullptr;
    for (const auto& token : tokens) {
        if (token.kind == TokenKind::end) break;
        if (last) {
            bool same =
                token.location.file == last->location.file && token.location.line == last->location.line;
            std::cout << (same ? ' ' : '\n');
        }
        std::cout << token.text;
        last = &token;
    }
    std::cout << '\n';
}

// Serialize to a fresh directory on the destination filesystem. Only replace
// an earlier image once all bytes have been written and the stream closed.
void save(const fs::path& path, const Image& image) {
    if (fs::is_symlink(path)) throw std::runtime_error("refusing symlink output");
    if (fs::exists(path)) {
        if (!fs::is_regular_file(path)) throw std::runtime_error("output is not a regular file");
        std::array<char, 4> header{};
        std::ifstream old(path, std::ios::binary);
        if (!old.read(header.data(), 4) || std::string_view(header.data(), 4) != "ADVM")
            throw std::runtime_error("refusing to replace non-image output");
    }
    auto staging = path;
    staging += ".tmp";
    if (!fs::create_directory(staging)) throw std::runtime_error("temporary output path already in use");
    const auto temp = staging / "data";
    try {
        std::ofstream out(temp, std::ios::binary);
        writeImage(out, image);
        out.close();
        if (!out) throw std::runtime_error("binary output failed");
        fs::rename(temp, path);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        fs::remove(staging, ignored);
        throw;
    }
    fs::remove(staging);
}

Word argument(const std::string& text, Type type) {
    if (type == Type::f64) {
        char* end = nullptr;
        errno = 0;
        const double value = std::strtod(text.c_str(), &end);
        if (end == text.c_str() || end != text.c_str() + text.size() ||
            (errno == ERANGE && (std::isinf(value) || value == 0.0)))
            throw std::invalid_argument("invalid floating point argument");
        return std::bit_cast<Word>(value);
    }
    if (type == Type::mask) {
        if (text == "true" || text == "1") return ~Word(0);
        if (text == "false" || text == "0") return 0;
        throw std::invalid_argument("expected mask argument 0 or 1");
    }
    if (type == Type::pointer && text == "nullptr") return 0;
    if (type == Type::i64) {
        constexpr Word high = Word(1) << 63;
        if (text.starts_with('-')) return 0 - number(std::string_view(text).substr(1), high, "--arg");
        return number(text, high - 1, "--arg");
    }
    return number(text, ~Word(0), "--arg");
}

void printResult(Word value, Type type) {
    switch (type) {
    case Type::unit:
        break;
    case Type::i64:
        std::cout << std::bit_cast<std::int64_t>(value) << '\n';
        break;
    case Type::u64:
    case Type::pointer:
        std::cout << value << '\n';
        break;
    case Type::mask:
        std::cout << (value != 0) << '\n';
        break;
    case Type::f64:
        std::cout << std::setprecision(std::numeric_limits<double>::max_digits10)
                  << std::bit_cast<double>(value) << '\n';
        break;
    }
}

const char* faultName(vm::Fault fault) {
    switch (fault) {
    case vm::Fault::none:
        return "success";
    case vm::Fault::budget:
        return "budget exhausted";
    case vm::Fault::address:
        return "invalid address";
    case vm::Fault::stack:
        return "stack overflow";
    case vm::Fault::divideByZero:
        return "division by zero";
    case vm::Fault::conversion:
        return "numeric conversion";
    case vm::Fault::trap:
        return "trap";
    case vm::Fault::system:
        return "system call";
    case vm::Fault::reentry:
        return "reentry";
    case vm::Fault::jumpTarget:
        return "invalid jump";
    case vm::Fault::functionPointer:
        return "invalid function pointer";
    }
    return "unknown fault";
}

int run(Image image, const Command& cmd) {
    if (cmd.args.size() != image.arguments.size())
        throw std::invalid_argument("expected " + std::to_string(image.arguments.size()) +
                                    " entry arguments");
    std::vector<Word> args;
    for (std::size_t i = 0; i < cmd.args.size(); ++i)
        args.push_back(argument(cmd.args[i], image.arguments[i]));
    const auto result = image.result;
    Instance instance(std::move(image), cmd.limits);
    auto check = [&](const vm::Result& status, const char* phase, Index budget) {
        if (cmd.stats) std::cerr << phase << " cost " << budget - status.remaining << '/' << budget << '\n';
        if (status) return true;
        std::cerr << phase << " failed at PC " << status.pc << " (" << faultName(status.fault) << ")";
        if (status.fault == vm::Fault::trap) std::cerr << " code " << status.trapCode;
        std::cerr << '\n';
        return false;
    };
    if (!check(instance.initialize(cmd.initBudget), "initialization",
               cmd.initBudget.value_or(cmd.limits.budget)))
        return 1;
    for (Index i = 0; i < cmd.repeat; ++i) {
        if (!check(instance.run(args), "decision", cmd.limits.budget)) return 1;
        if (auto value = instance.result()) printResult(*value, result);
    }
    return 0;
}

int mainImpl(int argc, char** argv) {
    auto cmd = parse(argc, argv);
    Image image;
    if (cmd.input.extension() == ".advm") {
        std::ifstream in(cmd.input, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open " + cmd.input.string());
        image = readImage(in, cmd.limits);
    } else {
        // A bare argv[0] can come from PATH. Do not mistake the working
        // directory for the tool installation.
        fs::path binary = argv[0];
#ifdef __linux__
        std::error_code ec;
        const auto executable = fs::read_symlink("/proc/self/exe", ec);
        if (!ec) binary = executable;
#endif
        if (binary.has_parent_path()) {
            const auto bin = fs::absolute(binary).parent_path();
            cmd.includes.push_back(bin / "stdlib");
            cmd.includes.push_back(bin.parent_path() / "share" / "advcc" / "include");
        }
#ifdef ADVCC_STDLIB
        cmd.includes.emplace_back(ADVCC_STDLIB);
#endif
        cmd.compile.include = [&](std::string_view name, std::string_view from,
                                  bool angled) -> std::optional<Source> {
            const fs::path relative(name);
            if (!angled) {
                const auto candidate = fs::path(from).parent_path() / relative;
                if (fs::is_regular_file(candidate)) return loadSource(candidate, cmd);
            }
            for (const auto& dir : cmd.includes) {
                const auto candidate = dir / relative;
                if (fs::is_regular_file(candidate)) return loadSource(candidate, cmd);
            }
            return std::nullopt;
        };
        auto source = loadSource(cmd.input, cmd);
        if (cmd.action == Action::preprocess) {
            printTokens(preprocess(std::move(source), cmd.compile.include, cmd.compile.limits));
            return 0;
        }
        auto compilation = compile(std::move(source), cmd.compile);
        if (cmd.stats) {
            for (const auto& pass : compilation.passes)
                std::cerr << pass.function << ' ' << pass.pass << " IR " << pass.before << " -> "
                          << pass.after << '\n';
        }
        if (cmd.action == Action::ir) std::cout << ir::dump(compilation.module);
        image = buildImage(compilation, cmd.compile.optimization != 0);
        vm::validate(image.program, cmd.limits, {});
        if (!cmd.output.empty()) save(cmd.output, image);
    }
    if (cmd.stats)
        std::cerr << "instructions " << image.program.code.size() << ", functions "
                  << image.program.functions.size() << ", globals " << image.program.globals.size() << '\n';
    if (cmd.action == Action::assembly) std::cout << disassemble(image);
    if (cmd.action == Action::run) return run(std::move(image), cmd);
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        return mainImpl(argc, argv);
    } catch (const advcc::Error& e) {
        const auto& pos = e.location;
        std::cerr << pos.file << ':' << pos.line << ':' << pos.column << ": " << e.what() << '\n';
    } catch (const std::exception& e) {
        std::cerr << "advcc: " << e.what() << '\n';
    }
    return 1;
}
