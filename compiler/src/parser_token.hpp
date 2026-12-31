#pragma once

#include "advcc/source.hpp"

namespace advcc::detail {
// Parser tokens are copied during overload resolution and template replay.
// The translation unit owns their file names. A diagnostic can outlive the
// unit and therefore always takes an owning Location.
struct SourcePosition {
    std::string_view file;
    unsigned line = 1, column = 1;

    operator Location() const { return {std::string(file), line, column}; }
};

struct ParserToken {
    TokenKind kind;
    std::string text;
    SourcePosition location;
};

std::string_view literalSuffix(const ParserToken& token);
std::vector<std::uint64_t> decodeLiteral(const ParserToken& token);
} // namespace advcc::detail
