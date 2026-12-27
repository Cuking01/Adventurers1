#pragma once

#include "ast.hpp"

#include <functional>
#include <span>

namespace advcc::cpp {

// The constant evaluator and the IR generator should select the same
// declaration before either one evaluates the body.
struct ArgumentType {
    Ty type;
    bool lvalue{};
    bool nullConstant{};
};

// Negative if a is strictly more specialized, positive if b is. Zero
// includes both equivalent and incomparable patterns.
int orderPatterns(const Pattern& a, const Pattern& b, std::size_t count, bool call);
bool preferredTemplate(const Function& a, const Function& b, std::size_t count);
bool sameTemplateParameters(const Pattern& a, const Pattern& b);

bool canPass(Unit& unit, ArgumentType arg, Ty parameter);

// Candidates for one implicit conversion. Each constructor argument must
// bind by a standard conversion, without invoking another user conversion.
std::vector<Function*> conversionConstructors(Unit& unit, ArgumentType arg, Ty target);
// Select a conversion to a scalar or scalar reference. For a built-in
// operator without a fixed operand type, to is null. During overload
// probing there is no diagnostic location and failure is non-fatal.
Function* conversionOperator(Unit& unit, ArgumentType from, Ty to, bool allowExplicit,
                             const Token* at = nullptr);
Function& chooseOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                         std::span<const ArgumentType> args, ArgumentType receiver = {},
                         bool substituting = false);
struct MemberChoice {
    Function* fn;
    Base receiver; // subobject offset and access through the using-declaration
};
std::vector<MemberChoice> memberCandidates(Unit& unit, Ty owner, const Token& name,
                                           std::span<const ArgumentType> args,
                                           const std::vector<TemplateArgument>& explicitArgs, bool deduce);
std::vector<Function*> addressSpecializations(Unit& unit, const Token& name,
                                              const std::vector<TemplateArgument>& arguments);
Literal selectCallback(Unit& unit, E source, Ty signature, std::vector<Function*> candidates,
                       const Function* active, Ty context, const std::function<Ty(Function&)>& deduce);
void checkMethodObject(Ty method, Ty object, bool lvalue, const Token& at);
std::optional<Literal> selectMethodAddress(Unit& unit, E source, Ty expected, const Function* active,
                                           Ty context, const std::function<Ty(Function&)>& deduce);
MemberChoice chooseImported(Unit& unit, ArgumentType receiver, const Token& name,
                            std::span<const ArgumentType> args,
                            const std::vector<TemplateArgument>& explicitArgs,
                            const std::function<void()>& synchronize = {}, bool substituting = false);
E defaultArgument(const Unit& unit, const Function& fn, std::size_t index);

} // namespace advcc::cpp
