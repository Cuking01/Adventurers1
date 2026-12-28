#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace advcc::detail {

// The IR API has no source locations. A manifest can map the consumer's
// name and import back to its bind directive. Empty import identifies the
// module itself, empty instance identifies the entry directive.
struct LinkError : std::invalid_argument {
    std::string instance, binding;
    LinkError(const std::string& message, std::string_view owner, std::string_view name)
        : std::invalid_argument("link: " + message), instance(owner), binding(name) {}
};

} // namespace advcc::detail
