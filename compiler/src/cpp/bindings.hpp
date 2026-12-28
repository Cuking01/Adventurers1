#pragma once
#include "ast.hpp"

namespace advcc::cpp {

// A tuple-like binding may name a different type than its get<I> result.
// Resolve members and ADL once and share the decision between evaluators.
struct BindingAccessor {
    Ty element;
    Function* function;
    Index offset; // receiver adjustment for a member get<I>()
    bool member;
};

// An empty result selects ordinary data-member decomposition. A recognized
// tuple protocol with a missing element or accessor is ill-formed.
std::vector<BindingAccessor> tupleAccessors(Unit& unit, Ty type, bool lvalue, const Variable& var,
                                            const Function* active, Ty context);

// Range-for performs one lookup decision for the pair. A single begin
// member must not prevent ADL from finding both free functions.
struct RangeAccess {
    bool members = false;
    FunctionLookup begin, end;
};

RangeAccess rangeAccess(Unit& unit, Ty type, const Token& at, const Function* active, Ty context);

} // namespace advcc::cpp
