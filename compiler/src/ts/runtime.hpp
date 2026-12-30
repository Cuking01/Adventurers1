#pragma once

#include "syntax.hpp"

namespace advcc::ts {

enum class Service {
    push,
    pop,
    allocate,
    collect,
    array,
    append,
    remainder,
    concat,
    compare,
    slice,
    code,
    scalar,
    search,
    join,
    trim,
    repeat,
    pad,
    split,
    replace
};

// Runtime declarations are appended only after every user function has
// finished lowering. This keeps references into the IR function vector stable.
class Runtime {
    struct Import {
        std::string name;
        ir::Type result;
        std::vector<ir::Type> arguments;
    };
    Id base;
    std::vector<Import> declarations;
    std::map<Service, Id> imports;
    static Import signature(Service s);

  public:
    explicit Runtime(const Object& object) : base(Id(object.module.functions.size())) {}
    Id invoke(ir::Function& f, Id block, Service service, std::vector<Id> args = {});
    void finish(Object& object);
};

} // namespace advcc::ts
