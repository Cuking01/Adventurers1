// Command-line test harness for trusted, parameterless C++ fixtures.
// Compile each translation unit once, then link independently at all levels.
#include "advcc/link.hpp"
#include "advcc/runtime.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {
namespace fs = std::filesystem;
namespace vm = adventure::vm;
using namespace advcc;

Source load(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path.string());
    return {path.lexically_normal().generic_string(), std::string(std::istreambuf_iterator<char>{in}, {})};
}

class Corpus {
    // Headers are immutable during one batch. Each translation unit still
    // owns its include guards, preprocessor state and source locations.
    std::map<fs::path, Source> headers;
    std::vector<Archive> runtime;
    fs::path artifacts;
    void save(std::size_t index, const std::string& suffix, auto write) const {
        const fs::path path = artifacts / (std::to_string(index) + suffix);
        std::ofstream out(path, std::ios::binary);
        out.exceptions(std::ios::failbit | std::ios::badbit);
        write(out);
        out.close();
    }

    std::optional<Source> include(std::string_view name, std::string_view from, bool angled) {
        auto path = fs::path("stdlib") / name;
        if (!angled) {
            auto local = fs::path(from).parent_path() / name;
            if (fs::is_regular_file(local)) path = std::move(local);
        }
        auto it = headers.find(path);
        if (it != headers.end()) return it->second;
        if (!fs::is_regular_file(path)) return std::nullopt;
        return headers.emplace(path, load(path)).first->second;
    }

    static vm::Index cost(const vm::Result& status, std::optional<vm::Index> turn = {}) {
        if (!status) {
            const auto phase = turn ? "decision " + std::to_string(*turn) : "initialization";
            throw std::runtime_error(phase + " fault " + std::to_string(int(status.fault)) +
                                     " at pc " + std::to_string(status.pc));
        }
        return vm::Options{}.budget - status.remaining;
    }

  public:
    explicit Corpus(fs::path output) : artifacts(std::move(output)) {
        if (!artifacts.empty() && !fs::create_directory(artifacts))
            throw std::runtime_error("expected a new artifact directory");
    }

    void run(std::size_t index, const std::string& name, vm::Index stack, bool allocation, vm::Index repeat) {
        if (allocation && runtime.empty()) {
            std::ifstream lib("libnew.a", std::ios::binary);
            if (!lib) throw std::runtime_error("cannot open libnew.a");
            runtime.push_back(readArchive(lib));
        }
        CompileOptions options;
        options.include = [this](auto file, auto from, bool angled) { return include(file, from, angled); };
        const auto object = compileObject(load(name), options);
        if (!artifacts.empty()) save(index, ".o", [&](auto& out) { writeObject(out, object); });
        for (unsigned level = 0; level <= 2; ++level) {
            try {
                const auto program = advcc::link(std::span(&object, 1), {"", level},
                                                 std::span(runtime).first(allocation ? 1 : 0));
                auto image = buildImage(program, level != 0, stack);
                if (!artifacts.empty())
                    save(index, "." + std::to_string(level) + ".advm",
                         [&](auto& out) { writeImage(out, image); });
                const auto instructions = image.program.code.size();
                const auto slots = std::ranges::max_element(image.program.functions, {},
                                                             &vm::Function::slots)->slots;
                Instance instance(std::move(image));
                const auto setup = cost(instance.initialize());
                // Each optimization level starts with fresh globals. A
                // sequence of decisions shares that level's instance.
                for (vm::Index i = 0; i < repeat; ++i) {
                    const auto decision = cost(instance.run(), i);
                    if (!instance.result()) throw std::runtime_error("missing integer result");
                    std::cout << std::int64_t(*instance.result()) << ' ' << instructions << ' ' << slots
                              << ' ' << setup << ' ' << decision << '\n';
                }
            } catch (const std::exception& error) {
                throw std::runtime_error("-O" + std::to_string(level) + ": " + error.what());
            }
        }
    }
};
} // namespace

int main(int argc, char** argv) {
    std::string name;
    try {
        constexpr auto usage =
            "usage: advcc_corpus LIST [--artifacts NEW_DIRECTORY] [--repeat COUNT] [--keep-going]";
        if (argc < 2) throw std::runtime_error(usage);
        fs::path output;
        vm::Index repeat = 1;
        bool repeated = false, keepGoing = false;
        for (int i = 2; i < argc; ++i) {
            const std::string_view option = argv[i];
            if (option == "--keep-going" && !keepGoing) {
                keepGoing = true;
                continue;
            }
            if (++i == argc) throw std::runtime_error(usage);
            const std::string_view argument = argv[i];
            if (option == "--artifacts" && output.empty() && !argument.empty()) {
                output = argument;
            } else if (option == "--repeat" && !repeated) {
                const auto end = argument.data() + argument.size();
                const auto result = std::from_chars(argument.data(), end, repeat);
                if (result.ec != std::errc{} || result.ptr != end || !repeat)
                    throw std::runtime_error(usage);
                repeated = true;
            } else {
                throw std::runtime_error(usage);
            }
        }
        std::ifstream list(argv[1]);
        if (!list) throw std::runtime_error("cannot read fixture list");
        Corpus corpus(std::move(output));
        std::string line;
        std::size_t count = 0, failed = 0;
        while (std::getline(list, line)) {
            std::istringstream row(line);
            vm::Index stack;
            bool allocation;
            if (!(row >> stack >> allocation) || !std::getline(row >> std::ws, name) || name.empty())
                throw std::runtime_error("invalid fixture list");
            // Keep artifact indices tied to input order even if an earlier
            // fixture failed partway through writing its three images.
            try {
                corpus.run(count++, name, stack, allocation, repeat);
                continue;
            } catch (const Error& error) {
                const auto& loc = error.location;
                std::cerr << name << ": " << loc.file << ':' << loc.line << ':' << loc.column << ": "
                          << error.what() << '\n';
            } catch (const std::exception& error) {
                std::cerr << name << ": " << error.what() << '\n';
            }
            if (!keepGoing) return 1;
            ++failed;
        }
        if (!list.eof() || name.empty()) throw std::runtime_error("incomplete fixture list");
        if (failed) {
            std::cerr << failed << " of " << count << " fixtures failed\n";
            return 1;
        }
    } catch (const std::exception& error) {
        std::cerr << name << ": " << error.what() << '\n';
        return 1;
    }
}
