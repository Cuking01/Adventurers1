#include "advcc/link.hpp"
#include "advcc/runtime.hpp"
#include "file_io.hpp"
#include <set>

#include <algorithm>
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

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifdef ADVCC_TS_DRIVER
#include "ts/driver.hpp"
#else
namespace driver {
inline constexpr bool typescript = false;
inline constexpr auto name = "advcc";
using advcc::compileObject;

constexpr auto usage = R"(Usage: advcc [options] sources.cpp... objects.o... [libraries.a...] | input.advm

  -O0, -O1, -O2     optimization level, default -O1
  -Wall              warn about unused variables, parameters and implicit fallthrough
  -Werror            reject compilation on any enabled warning
  -w                 suppress all warnings
  -c                 compile sources to relocatable .o files, no link
  -L DIR             append a library search directory
  -l NAME            search libNAME.a after the ordinary inputs
  -nostdlib          skip built-in archive search paths
  -I DIR             add a source include directory
  -DNAME[=VALUE]     define an object macro (default value 1)
  -UNAME             undefine a macro
  -nostdinc++        skip the built-in script headers (also -nostdinc)
  --entry NAME       select a source function (default decide, then main)
  -E                 print preprocessed source tokens
  --emit-ir          print the compiler's SSA representation
  -S                 disassemble the compiled or loaded image
  --check            compile and validate only
  -o FILE            save a linked .advm or a single -c object (.o)
  --run              initialize once and run the entry function
  --arg VALUE        append an entry argument (in declaration order)
  --repeat N         run N decisions on the same instance
  --budget N         maximum VM cost per decision
  --init-budget N    separate initialization budget (default --budget)
  --max-instructions N  limit static VM instructions
  --stack-words N    fixed stack size in cells for a new image
  --words N          limit VM memory in 64-bit cells
  --stats            print compiler and execution statistics to stderr
  -h, --help         show this help

With no action, advcc checks the input. Libraries follow all ordinary inputs.
Use .advm files to run previously compiled programs.
The standalone host provides no game SYS calls.
)";

} // namespace driver
#endif

namespace {
using namespace advcc;
namespace fs = std::filesystem;
namespace vm = adventure::vm;
using ir::Index;
using ir::Type;
using ir::Word;

enum class Action { check, run, assembly, ir, preprocess, object };

struct Command {
    CompileOptions compile;
    vm::Options limits;
    fs::path input, output;
    std::vector<fs::path> inputs, search;
    struct Library {
        fs::path path;
        bool search;
    };
    Index stackWords{};
    std::vector<Library> libraries;
    bool noStdLib = false;
    std::vector<fs::path> includes;
    std::vector<std::string> args;
    Index repeat = 1;
    std::optional<Index> initBudget;
    Action action = Action::check;
    bool stats = false;
    bool quiet = false, warningsAsErrors = false;
    bool noStdInc = false;
};

using namespace advcc::cli;
void macroOption(std::string& preamble, bool define, std::string_view spec) {
    const auto equal = spec.find('=');
    const auto name = spec.substr(0, equal);
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    auto valid = [&](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || digit(c) ||
               static_cast<unsigned char>(c) >= 128;
    };
    if (name.empty() || digit(name.front()) || !std::ranges::all_of(name, valid) ||
        (!define && equal != spec.npos))
        throw std::invalid_argument("invalid macro name for " + std::string(define ? "-D" : "-U"));
    // Each option takes effect in order, with the last definition winning.
    preamble.append("#undef ").append(name).push_back('\n');
    if (!define) return;
    auto value = equal == spec.npos ? std::string_view("1") : spec.substr(equal + 1);
    if (value.find_first_of("\r\n") != value.npos || value.ends_with('\\'))
        throw std::invalid_argument("expected a single-line macro value for -D");
    preamble.append("#define ").append(name).append(" ").append(value).push_back('\n');
}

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

Command parse(const std::vector<std::string>& argv) {
    Command cmd;
    bool haveAction = false, endOptions = false, repeated = false;
    auto choose = [&](Action action) {
        if (haveAction) throw std::invalid_argument("select one of -E, --emit-ir, -S, --check or --run");
        cmd.action = action;
        haveAction = true;
    };
    for (std::size_t i = 1; i < argv.size(); ++i) {
        const auto& arg = argv[i];
        auto next = [&]() -> const std::string& {
            if (i + 1 >= argv.size() || argv[i + 1].empty())
                throw std::invalid_argument("expected a value after " + arg);
            return argv[++i];
        };
        auto attached = [&]() -> std::string_view {
            if (arg.size() == 2) return next();
            return std::string_view(arg).substr(2);
        };
        auto quantity = [&]() { return Index(number(next(), std::numeric_limits<Index>::max(), arg)); };
        if (endOptions || !arg.starts_with('-')) {
            auto path = nativePath(arg);
            if (path.extension() == ".a")
                cmd.libraries.push_back({path, false});
            else {
                if (!driver::typescript && !cmd.libraries.empty())
                    throw std::invalid_argument("object and source inputs must precede libraries");
                cmd.inputs.push_back(path);
            }
        } else if (arg == "--")
            endOptions = true;
        else if (arg == "-h" || arg == "--help") {
            std::cout << driver::usage;
            std::exit(0);
        } else if (arg == "-O0" || arg == "-O1" || arg == "-O2")
            cmd.compile.optimization = arg.back() - '0';
        else if (arg == "-Wall")
            cmd.compile.extraWarnings = true;
        else if (arg == "-Werror")
            cmd.warningsAsErrors = true;
        else if (arg == "-w")
            cmd.quiet = true;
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
        else if (arg == "-c")
            choose(Action::object);
        else if (arg == "-nostdlib")
            cmd.noStdLib = true;
        else if (arg.starts_with("-L"))
            cmd.search.push_back(nativePath(attached()));
        else if (arg.starts_with("-l"))
            cmd.libraries.push_back({nativePath("lib" + std::string(attached()) + ".a"), true});
        else if (arg.starts_with("-I"))
            cmd.includes.push_back(nativePath(attached()));
        else if (arg.starts_with("-D") || arg.starts_with("-U"))
            macroOption(cmd.compile.preamble, arg[1] == 'D', attached());
        else if (arg == "-nostdinc++" || arg == "-nostdinc")
            cmd.noStdInc = true;
        else if (arg == "--arg")
            cmd.args.push_back(next());
        else if (arg == "--repeat") {
            cmd.repeat = quantity();
            repeated = true;
        } else if (arg == "--budget")
            cmd.limits.budget = quantity();
        else if (arg == "--init-budget")
            cmd.initBudget = quantity();
        else if (arg == "--stack-words") {
            if (!(cmd.stackWords = quantity())) throw std::invalid_argument("--stack-words must be positive");
        } else if (arg == "--words")
            cmd.limits.words = quantity();
        else if (arg == "--max-instructions")
            cmd.limits.maxInstructions = quantity();
        else if (arg == "-o")
            cmd.output = nativePath(next());
        else
            throw std::invalid_argument("unknown option " + arg);
    }
    if (cmd.inputs.empty()) throw std::invalid_argument("expected source, object or image input");
    cmd.input = cmd.inputs.front();
    for (auto& file : cmd.inputs) {
        auto ext = file.extension();
        if (ext == ".advm" &&
            (cmd.inputs.size() != 1 || !cmd.libraries.empty() || cmd.action == Action::object))
            throw std::invalid_argument("an image must be the only input");
        if (ext == ".o" && (cmd.action == Action::object || cmd.action == Action::preprocess))
            throw std::invalid_argument("-c and -E require source input");
    }
    if (cmd.action == Action::preprocess && (cmd.inputs.size() != 1 || !cmd.libraries.empty()))
        throw std::invalid_argument("-E requires a single source");
    if (cmd.action == Action::object &&
        (cmd.stackWords || !cmd.libraries.empty() || !cmd.compile.entry.empty() ||
         (!cmd.output.empty() && (cmd.inputs.size() != 1 || cmd.output.extension() != ".o"))))
        throw std::invalid_argument("-c requires sources and optionally -o file.o for one source");
    if (!cmd.repeat) throw std::invalid_argument("--repeat must be positive");
    if ((!cmd.args.empty() || repeated || cmd.initBudget) && cmd.action != Action::run)
        throw std::invalid_argument("--arg, --repeat and --init-budget require --run");
    if (cmd.action != Action::object && !cmd.output.empty() &&
        (cmd.output.extension() != ".advm" || cmd.action == Action::preprocess))
        throw std::invalid_argument("-o requires a binary .advm output and compilation");
    if (cmd.input.extension() == ".advm" &&
        (cmd.stackWords || !cmd.compile.entry.empty() || !cmd.includes.empty() || cmd.noStdInc ||
         !cmd.compile.preamble.empty() || !cmd.output.empty() || cmd.action == Action::preprocess ||
         cmd.action == Action::ir))
        throw std::invalid_argument("this option requires C++ source input");
    if constexpr (driver::typescript) {
        if (cmd.inputs.size() != 1 || cmd.libraries.size() > 1 || cmd.action == Action::preprocess ||
            !cmd.compile.preamble.empty() || cmd.noStdInc || cmd.noStdLib ||
            cmd.compile.extraWarnings || cmd.quiet || cmd.warningsAsErrors)
            throw std::invalid_argument("expected one TS module, object or image (see --help)");
        if (!cmd.libraries.empty()) {
            auto& lib = cmd.libraries.front();
            if (!lib.search || (lib.path != "libgc16.a" && lib.path != "libgc32.a"))
                throw std::invalid_argument("only -lgc16 and -lgc32 are supported by advtsc");
        }
        const auto ext = cmd.input.extension();
        if (ext != ".ts" && ext != ".o" && ext != ".advm")
            throw std::invalid_argument("expected .ts, .o or .advm input");
    }
    return cmd;
}

Source loadSource(const fs::path& file, const Command& cmd) {
    const auto path = fs::canonical(file);
    auto name = utf8(path);
    if (!cmd.output.empty() && fs::exists(cmd.output) && fs::equivalent(cmd.output, path))
        throw std::invalid_argument("output aliases an input file");
    if (!fs::is_regular_file(path)) throw std::runtime_error("not a regular file: " + name);
    const auto bytes = fs::file_size(path);
    if (bytes > cmd.compile.limits.maxBytes) throw Error({name}, "source byte limit exceeded");
    std::ifstream in(path, std::ios::binary);
    std::string text(bytes, '\0');
    if (!in.read(text.data(), std::streamsize(bytes))) throw Error({name}, "source read failed");
    return {std::move(name), std::move(text)};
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
    case vm::Fault::host:
        return "host callback";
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

fs::path executableDirectory(std::string_view invocation) {
    std::error_code ec;
    fs::path file;
#if defined(_WIN32)
    std::wstring buffer(32768, L'\0');
    auto count = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (count && count < buffer.size()) file = buffer.substr(0, count);
#elif defined(__linux__)
    file = fs::read_symlink("/proc/self/exe", ec);
#endif
    if (file.empty()) file = nativePath(invocation);
    // A bare argv[0] found via PATH does not identify the working directory.
    if (!file.has_parent_path()) return {};
    auto real = fs::canonical(file, ec);
    return (ec ? fs::absolute(file) : real).parent_path();
}

void addLibrary(Command& cmd, std::string_view invocation) {
    auto bin = executableDirectory(invocation);
    if (!cmd.noStdLib && !bin.empty()) {
        cmd.search.push_back(bin.parent_path() / "share" / "advcc" / "lib");
        cmd.search.push_back(bin / "lib");
    }
    if (cmd.noStdInc || driver::typescript) return;
    if (!bin.empty()) {
        // Pick a single library root so an installed distribution cannot
        // accidentally mix headers with the source tree it was built from.
        for (const auto& dir : {bin.parent_path() / "share" / "advcc" / "include", bin / "stdlib"}) {
            if (fs::is_directory(dir)) {
                cmd.includes.push_back(dir);
                return;
            }
        }
    }
#ifdef ADVCC_STDLIB
    cmd.includes.push_back(nativePath(ADVCC_STDLIB));
#endif
}

int mainImpl(const std::vector<std::string>& argv) {
    auto cmd = parse(argv);
    Image image;
    if (cmd.input.extension() == ".advm") {
        std::ifstream in(cmd.input, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open " + utf8(cmd.input));
        image = readImage(in, cmd.limits);
    } else {
        addLibrary(cmd, argv.front());
        bool warningFailure = false;
        if (!cmd.quiet)
            cmd.compile.onWarning = [&](const Warning& warning) {
                auto& at = warning.location;
                warningFailure |= cmd.warningsAsErrors;
                std::cerr << at.file << ':' << at.line << ':' << at.column
                          << (cmd.warningsAsErrors ? ": error: " : ": warning: ") << warning.message << " [-W"
                          << warning.category << "]\n";
            };
        cmd.compile.include = [&](std::string_view name, std::string_view from,
                                  bool angled) -> std::optional<Source> {
            const auto relative = nativePath(name);
            if (!angled) {
                const auto candidate = nativePath(from).parent_path() / relative;
                if (fs::is_regular_file(candidate)) return loadSource(candidate, cmd);
            }
            for (const auto& dir : cmd.includes) {
                const auto candidate = dir / relative;
                if (fs::is_regular_file(candidate)) return loadSource(candidate, cmd);
            }
            return std::nullopt;
        };
        if (cmd.action == Action::preprocess) {
            auto source = loadSource(cmd.input, cmd);
            printTokens(preprocess(std::move(source), cmd.compile.include, cmd.compile.limits,
                                   std::move(cmd.compile.preamble)));
            return 0;
        }
        std::vector<Object> objects;
        std::vector<fs::path> outputs;
        for (auto& file : cmd.inputs) {
            if (file.extension() == ".o") {
                objects.push_back(loadBinary(file, readObject));
                if constexpr (driver::typescript) {
                    if (std::ranges::none_of(objects.back().symbols,
                                             [](const auto& s) { return s.type == "$advts.v1"; }))
                        throw std::invalid_argument("expected an advtsc object file");
                }
            } else
                objects.push_back(driver::compileObject(loadSource(file, cmd), cmd.compile));
            if (cmd.action == Action::object) {
                auto path = cmd.output.empty() ? file.filename().replace_extension(".o") : cmd.output;
                if (std::ranges::find(outputs, path) != outputs.end())
                    throw std::invalid_argument("duplicate object output " + utf8(path));
                outputs.push_back(path);
            }
        }
        if (warningFailure) return 1;
        if (cmd.action == Action::object) {
            for (std::size_t i = 0; i < outputs.size(); ++i)
                save(outputs[i], "ADVO", [&](auto& stream) { writeObject(stream, objects[i]); });
            return 0;
        }
        if constexpr (driver::typescript) {
            if (cmd.libraries.empty() &&
                std::ranges::any_of(objects.front().symbols, [](const auto& s) { return s.imported; }))
                cmd.libraries.push_back({"libgc16.a", true});
        }
        std::vector<Archive> libraries;
        for (auto& lib : cmd.libraries) {
            auto path = lib.path;
            if (lib.search) {
                auto dir = std::ranges::find_if(cmd.search,
                                                [&](auto& d) { return fs::is_regular_file(d / lib.path); });
                if (dir == cmd.search.end()) throw std::invalid_argument("cannot find library " + utf8(path));
                path = *dir / lib.path;
            }
            for (auto& previous : libraries)
                if (fs::equivalent(path, nativePath(previous.name)))
                    throw std::invalid_argument("duplicate library " + utf8(path));
            libraries.push_back(loadBinary(path, readArchive));
        }
        auto compilation = link(objects, {cmd.compile.entry, cmd.compile.optimization}, libraries);
        if (cmd.stats) {
            for (const auto& pass : compilation.passes)
                std::cerr << pass.function << ' ' << pass.pass << " IR " << pass.before << " -> "
                          << pass.after << '\n';
        }
        if (cmd.action == Action::ir) std::cout << ir::dump(compilation.module);
        image = buildImage(compilation, cmd.compile.optimization != 0, cmd.stackWords);
        vm::validate(image.program, cmd.limits, {});
        if (!cmd.output.empty()) save(cmd.output, "ADVM", [&](auto& out) { writeImage(out, image); });
    }
    if (cmd.stats)
        std::cerr << "instructions " << image.program.code.size() << ", functions "
                  << image.program.functions.size() << ", globals " << image.program.globals.size() << '\n';
    if (cmd.action == Action::assembly) std::cout << disassemble(image);
    if (cmd.action == Action::run) return run(std::move(image), cmd);
    return 0;
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        std::vector<std::string> args;
        for (int i = 0; i < argc; ++i)
            args.push_back(utf8(argv[i]));
        return mainImpl(args);
    } catch (const advcc::Error& e) {
        const auto& pos = e.location;
        std::cerr << pos.file << ':' << pos.line << ':' << pos.column << ": " << e.what() << '\n';
    } catch (const std::exception& e) {
        std::cerr << driver::name << ": " << e.what() << '\n';
    }
    return 1;
}
