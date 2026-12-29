#pragma once

#include "advcc/link.hpp"

namespace advcc::ts {

// A source unit includes the transitive closure of its named imports.
// resolve(name, from, false) supplies a module with a stable source name.
Object compileObject(Source source, const CompileOptions& options = {});

} // namespace advcc::ts
