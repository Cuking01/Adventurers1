#include "object_check.hpp"

#include <algorithm>
#include <array>
#include <istream>
#include <ostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace advcc {
namespace {
using ir::Index;
using ir::Word;

// ADVO and ADVA share framing, not the executable image ABI. Changes to
// IR tag numbering, symbol identity or layout require a new object version.
constexpr Index objectVersion = adventure::vm::Version{0, 0, 7}.packed();
constexpr Index archiveVersion = adventure::vm::Version{0, 0, 1}.packed();
constexpr std::size_t objectLimit = 64u << 20, archiveLimit = 256u << 20;
constexpr std::size_t headerSize = 24;
void require(bool ok, std::string_view reason) {
    if (!ok) throw std::invalid_argument("advcc binary: " + std::string(reason));
}

Index crc32(std::string_view bytes) {
    static constexpr auto table = [] {
        std::array<Index, 256> t{};
        for (Index i = 0; i < t.size(); ++i) {
            Index n = i;
            for (int bit = 0; bit != 8; ++bit)
                n = (n >> 1) ^ ((n & 1) ? 0xedb88320u : 0u);
            t[i] = n;
        }
        return t;
    }();
    Index crc = ~Index{};
    for (unsigned char byte : bytes)
        crc = table[(crc ^ byte) & 255] ^ (crc >> 8);
    return ~crc;
}

struct Writer {
    std::string bytes;
    void integer(Word value, unsigned width) {
        for (unsigned i = 0; i < width; ++i) {
            bytes.push_back(char(value & 255));
            value >>= 8;
        }
    }
    void u32(std::size_t n) {
        require(n <= ir::none, "number out of range");
        integer(n, 4);
    }
    void word(Word n) { integer(n, 8); }
    void text(std::string_view s) {
        u32(s.size());
        bytes.append(s);
    }
    void flag(bool b) { integer(b, 1); }
    void tag(auto value, auto last) {
        require(unsigned(value) <= unsigned(last), "bad tag");
        integer(unsigned(value), 1);
    }
    void sequence(const auto& items, auto emit) {
        u32(items.size());
        for (const auto& item : items)
            emit(item);
    }
};

struct Reader {
    std::string_view bytes;
    // Bound decoded vector allocations even when all elements are tiny on disk.
    std::size_t allowance = 256u << 20;
    std::string_view take(std::size_t size) {
        require(size <= bytes.size(), "truncated data");
        auto s = bytes.substr(0, size);
        bytes.remove_prefix(size);
        return s;
    }
    Word integer(unsigned width) {
        Word n = 0;
        unsigned shift = 0;
        for (unsigned char byte : take(width)) {
            n |= Word(byte) << shift;
            shift += 8;
        }
        return n;
    }
    Index number() { return Index(integer(4)); }
    void u32(Index& n) { n = number(); }
    void word(Word& n) { n = integer(8); }
    void text(std::string& s) { s = take(number()); }
    void flag(bool& b) {
        auto value = integer(1);
        require(value <= 1, "bad flag");
        b = value != 0;
    }
    template <class T> void tag(T& target, T last) {
        auto value = integer(1);
        require(value <= unsigned(last), "bad tag");
        target = T(value);
    }
    template <class T> void sequence(std::vector<T>& items, auto consume) {
        auto size = number();
        require(size <= bytes.size() && size <= allowance / sizeof(T), "excessive vector length");
        allowance -= size * sizeof(T);
        items.clear();
        items.reserve(size);
        for (Index i = 0; i < size; ++i)
            consume(items.emplace_back());
    }
};

std::string encode(std::string_view magic, Index version, const Writer& payload, std::size_t limit) {
    require(payload.bytes.size() <= limit, "file too large");
    Writer result;
    result.bytes.append(magic);
    result.u32(version);
    result.word(payload.bytes.size());
    result.u32(crc32(payload.bytes));
    result.u32(0);
    result.bytes += payload.bytes;
    return std::move(result.bytes);
}

std::size_t checkHeader(Reader& r, std::string_view magic, Index version, std::size_t limit) {
    require(r.take(4) == magic, "wrong magic");
    require(r.number() == version, "unsupported version");
    auto size = r.integer(8);
    require(size <= limit, "file too large");
    return size;
}

std::string load(std::istream& stream, std::string_view magic, Index version, std::size_t limit) {
    std::array<char, headerSize> header{};
    require(bool(stream.read(header.data(), header.size())), "truncated header");
    Reader h{{header.data(), header.size()}};
    auto size = checkHeader(h, magic, version, limit);
    auto checksum = h.number();
    require(h.number() == 0, "bad reserved field");
    std::string data(size, '\0');
    require(bool(stream.read(data.data(), size)), "truncated payload");
    require(stream.peek() == std::char_traits<char>::eof() && !stream.bad(), "trailing data");
    require(crc32(data) == checksum, "checksum mismatch");
    return data;
}

// One traversal defines both directions. The stream contains no host
// pointers, padding, filesystem paths or compiler-specific C++ structures.
void objectFields(auto& io, auto& obj) {
    auto words = [&](auto& v) { io.sequence(v, [&](auto& x) { io.u32(x); }); };
    auto type = [&](auto& x) { io.tag(x, ir::Type::mask); };
    auto edge = [&](auto& e) {
        io.u32(e.block);
        words(e.arguments);
    };
    io.sequence(obj.symbols, [&](auto& s) {
        io.text(s.name);
        io.tag(s.kind, SymbolKind::data);
        io.u32(s.index);
        io.u32(s.cells);
        io.text(s.type);
        io.flag(s.imported);
        io.flag(s.mergeable);
        io.text(s.overload);
        io.flag(s.unbounded);
    });
    auto& m = obj.module;
    io.sequence(m.globals, [&](auto& value) { io.word(value); });
    io.sequence(m.functions, [&](auto& f) {
        io.text(f.name);
        type(f.result);
        io.u32(f.locals);
        words(f.scalars);
        io.sequence(f.nodes, [&](auto& n) {
            io.tag(n.kind, ir::Kind::system);
            type(n.type);
            io.word(n.data);
            words(n.inputs);
            io.tag(n.op, ir::Op::FRINT);
        });
        io.sequence(f.blocks, [&](auto& b) {
            words(b.parameters);
            words(b.code);
            io.tag(b.end.kind, ir::End::trap);
            io.u32(b.end.value);
            edge(b.end.yes);
            edge(b.end.no);
        });
    });
    io.sequence(obj.initializers, [&](auto& step) {
        io.u32(step.function);
        io.u32(step.owner);
    });
    words(obj.functionCells);
    words(obj.globalCells);
    words(obj.pastEndCells);
    io.sequence(obj.contracts, [&](auto& c) {
        io.text(c.name);
        io.text(c.layout);
        io.text(c.definition);
    });
}

std::string packed(const Object& object) {
    detail::checkObject(object);
    Writer payload;
    objectFields(payload, object);
    return encode("ADVO", objectVersion, payload, objectLimit);
}

std::vector<std::string> exports(const Object& obj) {
    std::vector<std::string> keys;
    for (const auto& s : obj.symbols)
        if (!s.imported) keys.push_back(s.key());
    return keys;
}

struct Directory {
    std::string name;
    std::vector<std::string> keys;
    Index size{};
};

void directory(auto& io, auto& entries) {
    std::set<std::string> names;
    io.sequence(entries, [&](auto& e) {
        io.text(e.name);
        require(!e.name.empty() && e.name != "." && e.name != ".." &&
                    e.name.find_first_of("/\\:") == e.name.npos &&
                    std::ranges::none_of(e.name, [](unsigned char c) { return c < 32 || c == 127; }),
                "invalid archive member name");
        require(names.insert(e.name).second, "duplicate archive member");
        io.sequence(e.keys, [&](auto& key) { io.text(key); });
        io.u32(e.size);
    });
}
} // namespace

void writeObject(std::ostream& out, const Object& obj) {
    out << packed(obj);
    if (!out) throw std::runtime_error("object write failed");
}

Object readObject(std::istream& in) {
    auto payload = load(in, "ADVO", objectVersion, objectLimit);
    Reader reader{payload};
    Object obj;
    objectFields(reader, obj);
    require(reader.bytes.empty(), "trailing object fields");
    detail::checkObject(obj);
    return obj;
}

ArchiveMember::ArchiveMember(std::string label, const Object& object)
    : name(std::move(label)), index(exports(object)), bytes(packed(object)) {}

Object ArchiveMember::unpack() const {
    std::istringstream file(bytes, std::ios::binary);
    auto obj = readObject(file);
    require(exports(obj) == index, "archive index mismatch");
    obj.name = name;
    return obj;
}

void writeArchive(std::ostream& out, const Archive& archive) {
    std::vector<Directory> entries;
    std::string data;
    for (const auto& member : archive.members) {
        const auto& bytes = member.bytes;
        require(bytes.size() <= archiveLimit - data.size(), "archive too large");
        entries.push_back({member.name, member.keys(), Index(bytes.size())});
        data += bytes;
    }
    Writer payload;
    directory(payload, entries);
    payload.bytes += data;
    out << encode("ADVA", archiveVersion, payload, archiveLimit);
    if (!out) throw std::runtime_error("archive write failed");
}

Archive readArchive(std::istream& in) {
    auto payload = load(in, "ADVA", archiveVersion, archiveLimit);
    Reader reader{payload};
    std::vector<Directory> entries;
    directory(reader, entries);
    Archive archive;
    for (auto& e : entries) {
        // Validate framing eagerly. Decode and verify IR only on extraction.
        const auto bytes = reader.take(e.size);
        Reader header{bytes};
        require(checkHeader(header, "ADVO", objectVersion, objectLimit) + headerSize == bytes.size(),
                "invalid member length");
        ArchiveMember member;
        member.bytes = bytes;
        member.name = std::move(e.name);
        member.index = std::move(e.keys);
        archive.members.push_back(std::move(member));
    }
    require(reader.bytes.empty(), "trailing archive fields");
    return archive;
}
} // namespace advcc
