#pragma once

#include "ast.hpp"

#include <functional>
#include <span>

namespace advcc::cpp {

// Dependent conversion types have no concrete operator name until deduction.
inline constexpr char conversionTemplate[] = "operator $conversion";

// A single reference-related initializer names the original object,
// including an array. The usual binding checks still enforce cv and
// value category. Do not decay an array before trying this rule.
inline bool referenceRelated(Unit& unit, Ty source, Ty target) {
    return source && (qualification(unit.types, source, target).similar || unit.base(source, target));
}

// After any base adjustment, a safe nested qualification conversion can
// preserve the original slot too: const int* const& can alias an int*.
// Leave top-level const and value category checks to the individual binders.
inline bool sameReferenceSlot(Types& types, Ty source, Ty target) {
    if (types.plain(source) == types.plain(target)) return true;
    auto cv = qualification(types, source, target);
    return cv.similar && cv.safe;
}

// A type probe is shared by the constant evaluator and the IR generator.
// No expression is executed, even for competing overloads.
template <class Inspect> BracedElements inspectList(E list, Inspect inspect) {
    auto children = std::make_shared<std::vector<ArgumentType>>();
    children->reserve(list->args.size());
    for (auto arg : list->args) {
        bool designated = arg->form == Form::list && !arg->member.empty();
        auto& item = children->emplace_back(inspect(designated ? arg->args.front() : arg));
        if (designated) item.designator = arg->member;
    }
    return children;
}

Ty listElement(Unit& unit, Ty target);
Ty deducedListType(Unit& unit, E expr, const std::function<Ty(E)>& inspect);
Function* listOverload(Unit& unit, const Token& name, const std::function<BracedElements()>& inspect,
                       const Record* record = nullptr, bool empty = false,
                       const std::function<bool(Ty)>& accepts = {},
                       const ImportedFunctions* visible = nullptr);
Function* listConstructor(Unit& unit, const Record& record, E init,
                          const std::function<ArgumentType(E)>& inspect);
Ty checkedListElement(Types& t, const Record& rec, const Token& at);
bool acceptsList(Unit& unit, const Record& record, const BracedElements& items);

// Negative if a is strictly more specialized, positive if b is. Zero
// includes both equivalent and incomparable patterns.
int orderConstraints(const Pattern& a, const Pattern& b);
int orderPatterns(const Pattern& a, const Pattern& b, std::size_t count, bool call);
int orderOperatorPatterns(Unit& unit, Ty owner, const Function& member, const Function& other,
                          std::size_t count);
bool preferredMember(const Function& a, const Function& b);
bool preferredTemplate(const Function& a, const Function& b, std::size_t count);
bool sameTemplateParameters(const Pattern& a, const Pattern& b);

bool canPass(Unit& unit, ArgumentType arg, Ty parameter);
// Unevaluated initialization and assignment use the same special-member
// selection as the type traits. A custom operator= may change the result.
bool canConstruct(Unit& unit, const Token& at, Ty type, const std::vector<ArgumentType>& args, Ty context,
                  const Function*& selected, bool singleAllocation = false);
// Unlike value initialization, default initialization of a const object
// must initialize every field not covered by a user-provided constructor.
bool canDefaultInitialize(Unit& unit, const Token& at, Ty type, Ty context, bool singleAllocation);
bool validInheritedConstructor(Unit& unit, const Function& fn);
bool canAssign(Unit& unit, const Token& at, ArgumentType lhs, ArgumentType rhs, Ty context,
               const Function*& selected);
// Shared type check for comparisons and the conditional operator. Keep
// the literal-zero flag even when a probe has no runtime value.
Ty compositePointer(Unit& unit, const Token& at, ArgumentType a, ArgumentType b, bool substituting = false,
                    const Function* active = nullptr, Ty context = nullptr);
bool destructible(Unit& unit, Ty type, const Function* active = nullptr, Ty context = nullptr);

// Check the selected lambda call operator, including deduced results.
bool validClosureConversion(Unit& unit, Ty closure, Ty target, const Function* active, Ty context);

// After selecting an overload, check conversion access and deleted operations.
bool validArgument(Unit& unit, ArgumentType arg, Ty parameter, bool prvalue, const Function* active,
                   Ty context, bool directCopy = false);

// Candidates for one implicit conversion. Each constructor argument must
// bind by a standard conversion, without invoking another user conversion.
std::vector<Function*> conversionConstructors(Unit& unit, ArgumentType arg, Ty target);
// A declared copy/move constructor or assignment operator, including
// one with extra defaulted parameters. Templates are never special members.
Ty transferParameter(Unit& unit, const Function& fn);

// Implicit copy/move operations still participate in overload resolution
// in the presence of templates. They have no AST declarations.
struct CopyChoice {
    Function* fn;
    Ty parameter;
    bool deleted;
};
CopyChoice chooseCopy(Unit& unit, const Record& rec, ArgumentType arg, const Token& at, bool direct,
                      bool substituting = false);
CopyChoice chooseAssignment(Unit& unit, const Record& rec, ArgumentType lhs, ArgumentType rhs,
                            const Token& at, bool substituting = false);
// Resolve a single user conversion to a class or a class reference. The
// result is either a converting constructor or a conversion function.
// Without a diagnostic location, failure is a non-viable conversion.
Function* recordConversion(Unit& unit, ArgumentType from, Ty to, bool direct, const Token* at = nullptr);
// Conditional with at least one class operand. A reference result means
// both arms bind directly and the conditional itself remains a glvalue.
Ty classConditional(Unit& unit, const Token& at, ArgumentType a, bool ax, ArgumentType b, bool bx,
                    const Function* active, Ty context, bool substituting = false);
// Select a conversion to a scalar or scalar reference. For a built-in
// operator without a fixed operand type, to is null. During overload
// probing there is no diagnostic location and failure is non-fatal.
Function* conversionOperator(Unit& unit, ArgumentType from, Ty to, bool allowExplicit,
                             const Token* at = nullptr);
// A call written obj.operator T() must name the result exactly.
Function& namedConversion(Unit& unit, ArgumentType from, Ty to, const Token& at, bool substituting = false);
Function& chooseOverload(Unit& unit, const Token& name, std::span<Function* const> candidates,
                         std::span<const ArgumentType> args, ArgumentType receiver = {},
                         bool substituting = false);
// If neither operand is a class, a free operator must use the actual
// enumeration as a parameter. Unrelated overloads leave built-ins visible.
bool freeOperatorCandidate(Unit& unit, const Function& fn, ArgumentType first, ArgumentType second);
// These operators have special built-in sequencing rules when no viable
// user overload is found. An ambiguous set must still be diagnosed.
inline bool sequencedOperator(std::string_view symbol) {
    constexpr std::string_view prefix = "operator";
    if (symbol.starts_with(prefix)) symbol.remove_prefix(prefix.size());
    return symbol == "," || symbol == "&&" || symbol == "||";
}

struct MemberChoice {
    Function* fn;
    Base receiver; // subobject offset and access through the using-declaration
};
// Operators compare the implicit object against the first parameter of
// free functions. A free-function winner has no receiver subobject.
// For comma and logical operators a null winner selects the built-in.
MemberChoice chooseOperator(Unit& unit, Ty owner, const Token& name, std::span<Function* const> free,
                            std::span<const ArgumentType> operands,
                            const std::function<void()>& synchronize = {}, bool substituting = false);
std::vector<ArgumentType> callbackArguments(Ty signature);
std::vector<MemberChoice> memberCandidates(Unit& unit, Ty owner, const Token& name,
                                           std::span<const ArgumentType> args,
                                           const std::vector<TemplateArgument>* explicitArgs, bool deduce);
std::vector<Function*> addressSpecializations(Unit& unit, const Token& name,
                                              const std::vector<TemplateArgument>& arguments,
                                              const ImportedFunctions* visible = nullptr);
Literal selectCallback(Unit& unit, E source, Ty signature, std::vector<Function*> candidates,
                       const Function* active, Ty context, const std::function<Ty(Function&)>& deduce,
                       bool substituting = false);
void checkMethodObject(Ty method, Ty object, bool lvalue, const Token& at, bool substituting = false);
std::optional<Literal> selectMethodAddress(Unit& unit, E source, Ty expected, const Function* active,
                                           Ty context, const std::function<Ty(Function&)>& deduce,
                                           bool substituting = false);
MemberChoice chooseImported(Unit& unit, ArgumentType receiver, const Token& name,
                            std::span<const ArgumentType> args,
                            const std::vector<TemplateArgument>* explicitArgs,
                            const std::function<void()>& synchronize = {}, bool substituting = false);
E defaultArgument(const Unit& unit, const Function& fn, std::size_t index);

} // namespace advcc::cpp
