#include "advcc/link.hpp"
#include "file_io.hpp"

#include <algorithm>
#include <iostream>
#include <set>

namespace {
using namespace advcc;
using namespace advcc::cli;

constexpr auto usage = R"(Usage: advar rcs library.a input.o...
       advar t   library.a [member.o...]
       advar x   library.a [member.o...]

Create or replace members, list names, or extract objects to the current directory.
Members retain their order on replacement. New members are appended in input order.
)";

void run(const std::vector<std::string>& args) {
    if (args.size() == 2 && (args[1] == "-h" || args[1] == "--help")) {
        std::cout << usage;
        return;
    }
    if (args.size() < 3) throw std::invalid_argument(usage);
    auto op = std::string_view(args[1]);
    if (op.starts_with('-')) op.remove_prefix(1);
    const auto path = nativePath(args[2]);
    if (op == "rcs") {
        if (args.size() < 4) throw std::invalid_argument("no objects supplied");
        auto archive = fs::exists(path) ? loadBinary(path, readArchive) : Archive{};
        std::set<std::string> seen;
        for (std::size_t i = 3; i < args.size(); ++i) {
            const auto source = nativePath(args[i]);
            auto name = utf8(source.filename());
            if (!seen.insert(name).second) throw std::invalid_argument("duplicate input member " + name);
            auto object = loadBinary(source, readObject);
            auto found = std::ranges::find(archive.members, name, &ArchiveMember::name);
            if (found == archive.members.end())
                archive.members.emplace_back(name, object);
            else
                *found = ArchiveMember(name, object);
        }
        save(path, "ADVA", [&](auto& out) { writeArchive(out, archive); });
        return;
    }
    if (op != "x" && op != "t") throw std::invalid_argument(usage);
    const auto archive = loadBinary(path, readArchive);
    const std::set<std::string> selected(args.begin() + 3, args.end());
    for (const auto& name : selected)
        if (std::ranges::find(archive.members, name, &ArchiveMember::name) == archive.members.end())
            throw std::invalid_argument("unknown member " + name);
    for (const auto& member : archive.members) {
        if (!selected.empty() && !selected.contains(member.name)) continue;
        if (op == "t")
            std::cout << member.name << '\n';
        else
            save(nativePath(member.name), "ADVO", [&](auto& out) { writeObject(out, member.unpack()); });
    }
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
            args.push_back(advcc::cli::utf8(argv[i]));
        run(args);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "advar: " << error.what() << '\n';
        return 1;
    }
}
