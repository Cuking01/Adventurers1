#pragma once

#include "advcc/ts.hpp"

namespace driver {
inline constexpr bool typescript = true;
inline constexpr auto name = "advtsc";
inline constexpr auto usage = R"(Usage: advtsc [options] main.ts | main.o | image.advm

  -O0, -O1, -O2   optimization level (default -O1)
  -c              compile the root module and its imports to a single .o
  -lgc16, -lgc32  select a managed runtime (default -lgc16)
  -L DIR          add a runtime library search directory
  -I DIR          add a module search directory
  --entry NAME    select a function (default decide, then main)
  --emit-ir       print SSA before VM lowering
  -S              disassemble an image
  --check         compile and validate only (default)
  -o FILE         save the .advm image or .o object
  --run           initialize and execute
  --arg VALUE     append a scalar argument
  --repeat N      run the same instance N times
  --budget N      maximum VM cost per run
  --init-budget N initialization budget
  --stats         report compiler and VM statistics
  --words N       VM memory in cells
  --stack-words N fixed stack size in cells
  --max-instructions N  static instruction limit
)";
using advcc::ts::compileObject;
} // namespace driver
