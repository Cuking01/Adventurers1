#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace advcc {

// One-based lines and byte columns. #line can remap the filename and line.
struct Location {
    std::string file;
    unsigned line = 1, column = 1;
};

struct Error : std::runtime_error {
    Location location;
    Error(Location where, std::string message)
        : std::runtime_error(std::move(message)), location(std::move(where)) {}
};

enum class TokenKind { identifier, number, character, string, symbol, end };

struct Token {
    TokenKind kind;
    std::string text;
    Location location;
};

struct Source {
    std::string name;
    std::string text;
};

// Resolve a header in the caller's source space. Return a stable name for #pragma once.
using Include = std::function<std::optional<Source>(std::string_view name, std::string_view from, bool angled)>;

// Translation-unit limits apply separately to source and macro work.
// Includes count each time a file is processed. Macro work counts
// intermediate tokens including argument prescans and token pastes.
struct SourceLimits {
    std::size_t maxBytes = 8 * 1024 * 1024;
    std::size_t maxTokens = 1'000'000;
    std::size_t maxIncludeDepth = 64;
    std::size_t maxExpansionDepth = 128;
};

// The optional preamble is processed as a separate <command line> source.
// It shares macros and work limits, leaving the main file's identity and
// line numbers, including the end token, intact.
std::vector<Token> preprocess(Source source, Include include = {}, SourceLimits limits = {},
                              std::string preamble = {});

// The underscore-prefixed user-defined suffix, if any, borrows token.text.
// The spelling (including the suffix) stays intact throughout preprocessing.
std::string_view literalSuffix(const Token& token);

// One cell per Unicode scalar value. Characters produce exactly one cell.
// Strings omit their implicit trailing zero so callers can size the object.
std::vector<std::uint64_t> decodeLiteral(const Token& token);

// Invoke after preprocessing, before parsing. Validate surviving literals and
// merge adjacent strings. Each fragment is decoded independently so an escape
// cannot absorb digits from the next fragment.
void concatenateStrings(std::vector<Token>& tokens);

} // namespace advcc
