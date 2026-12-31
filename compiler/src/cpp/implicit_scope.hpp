#pragma once
#include "ast.hpp"

#include <utility>

namespace advcc::cpp {

// Implicit special members are emitted inline, but access belongs to
// their class. Neither inherit the caller's friendship nor leak the
// class's privileges after a nested operation or a failed probe.
struct ImplicitScope {
    const Function*& active;
    Ty& context;
    bool& inDefault;
    const Function* caller;
    Ty callerContext;
    bool callerDefault;

    ImplicitScope(const Function*& fn, Ty& access, bool& member, Ty owner)
        : active(fn), context(access), inDefault(member), caller(std::exchange(fn, nullptr)),
          callerContext(std::exchange(access, owner)), callerDefault(std::exchange(member, false)) {}
    ImplicitScope(const ImplicitScope&) = delete;
    ImplicitScope& operator=(const ImplicitScope&) = delete;
    ~ImplicitScope() {
        inDefault = callerDefault;
        context = callerContext;
        active = caller;
    }
};

} // namespace advcc::cpp
