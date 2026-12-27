#pragma once

#include "advcc/compile.hpp"

#include <iosfwd>

namespace advcc {

struct Image {
    adventure::vm::Program program;
    ir::Id initializer = ir::none;
    std::vector<ir::Type> arguments;
    ir::Type result = ir::Type::unit;
    std::vector<ir::System> systems;
    std::vector<std::string> names; // function labels for diagnostics
};

Image buildImage(const Compilation& compilation, bool optimized = true);
std::string disassemble(const Image& image);
void writeImage(std::ostream& out, const Image& image);
Image readImage(std::istream& in, const adventure::vm::Options& limits = {});

} // namespace advcc
