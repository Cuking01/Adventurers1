#pragma once

#include "advcc/compile.hpp"

#include <iosfwd>

namespace advcc {

// Internal-linkage names never enter this table. A reference points at
// a typed placeholder. Definitions and references use the same key.
enum class SymbolKind { function, data };
struct Symbol {
    std::string name;
    SymbolKind kind;
    ir::Index index;  // zero-based function ID or one-based global address
    ir::Index cells;  // zero for functions
    std::string type; // full ABI including return type and record layouts
    bool imported{};
    bool mergeable{};       // inline entity or template instantiation
    std::string overload{}; // parameter types and member qualifiers
    bool unbounded{};       // import of an array of unknown bound, placeholder covers one element
    std::string key() const { return name + overload; }
};

struct InitStep {
    ir::Id function;
    // For inline data, run only the winning definition's initializer.
    ir::Index owner = 0;
};

// Type-only checks never provide a symbol or pull a member from an archive.
// Declarations commit to a layout. Only definitions commit to the contents.
struct TypeContract {
    std::string name;
    std::string layout;
    std::string definition; // empty for a declaration, nonempty even for {}
};

struct Object {
    ir::Module module; // unoptimized, entry ignored
    std::vector<InitStep> initializers;
    std::vector<Symbol> symbols;
    // Only these zero-based global cells hold symbolic addresses. For a
    // past-end address rebase the preceding cell, then add one.
    std::vector<ir::Index> functionCells, globalCells, pastEndCells;
    std::string name; // diagnostic label, not part of the symbol identity
    std::vector<TypeContract> contracts;
};

struct LinkOptions {
    std::string entry; // defaults to decide, then main
    unsigned optimization = 1;
};

struct Archive;
struct ArchiveMember {
    std::string name;
    ArchiveMember(std::string name, const Object& object);
    const auto& keys() const { return index; }
    Object unpack() const;

  private:
    ArchiveMember() = default;
    std::vector<std::string> index;
    std::string bytes;
    friend Archive readArchive(std::istream&);
    friend void writeArchive(std::ostream&, const Archive&);
};
struct Archive {
    std::vector<ArchiveMember> members;
    std::string name;
};

Object compileObject(Source source, const CompileOptions& options = {});
Compilation link(std::span<const Object> objects, const LinkOptions& options = {},
                 std::span<const Archive> libraries = {});

void writeObject(std::ostream& out, const Object& object);
Object readObject(std::istream& in);
void writeArchive(std::ostream& out, const Archive& archive);
Archive readArchive(std::istream& in);

} // namespace advcc
