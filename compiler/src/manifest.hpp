#pragma once

#include "advcc/link.hpp"

#include <functional>
#include <string_view>

namespace advcc::cli {

// Resolve each source relative to the manifest via the CLI's input policy.
Compilation compileManifest(const Source& plan, const CompileOptions& options,
                            const std::function<Source(std::string_view)>& load);

} // namespace advcc::cli
