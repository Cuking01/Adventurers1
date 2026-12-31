#pragma once

#include "advcc/compile.hpp"
#include "../parser_token.hpp"

#include <compare>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <unordered_map>

namespace advcc::cpp {
using Token = detail::ParserToken;
using ir::Id;
using ir::Index;
using ir::none;
using ir::Op;
using ir::Word;
using Signed = std::int64_t;

// A cast from Derived::* to a non-first Base::* can produce a negative
// offset. Bias by the full object-size range so -1 cannot collide with null.
inline constexpr Word memberBias = Word{1} << 32;

// Types are interned for one translation unit. CV qualifiers belong to a
// specific declarator layer: const T* and T* const have different trees.
enum class Tag {
    Void,
    Bool,
    Char,
    Int,
    UInt,
    Double,
    Null,
    Auto,
    Query,
    Pointer,
    MemberPointer,
    Reference,
    RReference,
    Array,
    Function,
    Record,
    Enum
};
enum class RefQualifier { none, lvalue, rvalue };
struct Type;
using Ty = const Type*;

// Braces have no type until a formal parameter supplies one. Retain the
// (possibly empty or nested) element shapes during deduction and ranking,
// without creating a temporary or choosing an arbitrary list element type.
struct ArgumentType;
using BracedElements = std::shared_ptr<const std::vector<ArgumentType>>;
struct ArgumentType {
    Ty type{};
    bool lvalue{};
    bool nullConstant{};
    BracedElements elements{};
    std::string_view designator{}; // points into the braced argument's syntax
};

struct Type {
    Tag tag;
    Ty sub{}; // pointee, element, referenced type or function result
    bool readOnly{};
    Index count{};
    std::string name{};
    std::vector<Ty> parameters{};
    // Qualifiers on the implicit object of a member function type.
    // They are independent of const on the pointer itself.
    bool constMethod{};
    RefQualifier refQualifier = RefQualifier::none;
    auto operator<=>(const Type&) const = default;

    bool deducedClass() const { return tag == Tag::Auto && !name.empty() && name != "decltype(auto)"; }
    bool needsLookup() const {
        for (auto part = this; part; part = part->sub) {
            if (part->tag == Tag::Query) return true;
            for (auto param : part->parameters)
                if (param->needsLookup()) return true;
        }
        return false;
    }
    bool undeduced() const {
        for (auto part = this; part; part = part->sub)
            if (part->tag == Tag::Auto) return true;
        return false;
    }
    bool reference() const { return tag == Tag::Reference || tag == Tag::RReference; }
    bool operatorOperand() const { return tag == Tag::Record || tag == Tag::Enum; }
    bool integral() const {
        return tag == Tag::Int || tag == Tag::UInt || tag == Tag::Bool || tag == Tag::Char ||
               (tag == Tag::Enum && !count);
    }
    bool numeric() const { return integral() || tag == Tag::Double; }
    bool pointer() const { return tag == Tag::Pointer; }
    bool memberPointer() const { return tag == Tag::MemberPointer; }
    bool memberFunction() const { return memberPointer() && sub->tag == Tag::Function; }
    bool functionReference() const { return reference() && sub->tag == Tag::Function; }
    // A call or cast returning F&& is still an lvalue if F is a function.
    bool yieldsXvalue() const { return tag == Tag::RReference && sub->tag != Tag::Function; }
    bool functionPointer() const { return pointer() && sub->tag == Tag::Function; }
    bool dataPointer() const { return pointer() && sub->tag != Tag::Function; }
    bool codePointer() const { return functionPointer() || memberFunction(); }
    bool object() const { return tag == Tag::Record || tag == Tag::Array; }
};

class Types {
    std::set<Type> pool;

  public:
    Ty get(Type type) { return &*pool.insert(std::move(type)).first; }
    Ty unit = get({Tag::Void});
    Ty boolean = get({Tag::Bool});
    Ty character = get({Tag::Char});
    Ty integer = get({Tag::Int});
    Ty natural = get({Tag::UInt});
    Ty real = get({Tag::Double});
    Ty null = get({Tag::Null});
    Ty deduced = get({Tag::Auto});
    Ty exact = get({Tag::Auto, nullptr, false, 0, "decltype(auto)"});
    Ty pointer(Ty to) { return get({Tag::Pointer, to}); }
    Ty memberPointer(Ty owner, Ty to) { return get({Tag::MemberPointer, to, false, 0, owner->name}); }
    Ty reference(Ty to, bool rv = false);
    Ty qualified(Ty type, bool readOnly = true);
    Ty plain(Ty type) { return qualified(type, false); }
    Ty array(Ty element, Index count) { return get({Tag::Array, element, false, count}); }
    Ty function(Ty result, std::vector<Ty> parameters, bool constMethod = false,
                RefQualifier ref = RefQualifier::none);
};

bool readOnly(Ty type);
// Compare the pointees (or referred-to types), including every pointer
// layer. A reinterpretation can preserve qualifiers without being similar.
struct Qualification {
    bool similar;
    bool safe;
};
Qualification qualification(Types& types, Ty from, Ty to);
Ty compositeQualification(Types& types, Ty a, Ty b);
void checkConstCast(Types& types, const Token& at, Ty from, Ty to);
ir::Type wordType(Ty type);
std::string describe(Ty type);

struct Expr;
struct LocalBinding {
    Ty type;
    std::optional<Word> integer{};
    bool typeUse = false;
    bool dependent = true;
};
struct Statement;
struct Lambda;
struct Pattern;
using E = Expr*;
using S = Statement*;

enum class Form {
    literal,
    name,
    unary,
    postfix,
    binary,
    conditional,
    allocation,
    deleteObject,
    deleteArray,
    call,
    index,
    member,
    convert,
    list,
    construct,
    lambda,
    typeInfo,
    size,
    align
};

inline constexpr std::size_t maxPackSize = 256;

struct TemplateArgument {
    Ty type = nullptr;
    // For a class parameter this is the unit-local index of one
    // canonical global object. External names encode its contents.
    std::optional<Word> value{};
    const Pattern* primary{}; // a class or alias template, not a specialization
    bool bound() const { return type || primary; }
    bool operator==(const TemplateArgument&) const = default;
};

inline bool pendingTypes(const std::vector<TemplateArgument>& args) {
    for (auto arg : args)
        if (arg.type && arg.type->needsLookup()) return true;
    return false;
}

// Canonical overload sets found by ordinary lookup. Keep the unqualified
// spelling separately: using N::f imports a name but does not disable ADL.
struct Function;
struct MemberConstraint;
struct ImportedFunctions {
    std::vector<const Function*> ordinary;
    std::set<const Pattern*> templates;
    bool contains(const Function& fn) const;
    std::size_t size() const { return ordinary.size() + templates.size(); }
};
using LookupSet = std::map<std::string, const ImportedFunctions*>; // null means unrestricted
struct FunctionLookup {
    LookupSet ordinary;
    std::string adl;
};

// Ordinary lookup sees declarations in parsing order. Source positions
// cannot order includes, macro expansions or remapped #line locations.
// Store only namespace functions here. Members use complete-class lookup.
struct FunctionHistory {
    struct Entry {
        std::size_t point;
        const Function* function;
        const Pattern* pattern;
        Ty friendOf;
    };
    std::size_t point = 1;
    std::map<std::string, std::vector<Entry>> entries;
    // Calls with the same visible declarations share one immutable window.
    using Key = std::tuple<std::string, std::size_t, std::vector<std::size_t>>;
    mutable std::map<Key, ImportedFunctions> windows;
    void add(const Function& function, Ty friendOf);
    void add(const Pattern& pattern);
    const ImportedFunctions* visible(const std::string& name, std::size_t through,
                                     const std::set<Ty>* associated = nullptr) const;
};

struct Expr {
    Form form;
    Token token; // operator, literal or name
    std::vector<E> args{};
    Ty type{}; // explicit target type, when present
    std::string member{};
    std::vector<TemplateArgument> arguments{};
    Lambda* lambda{};
    bool copyList = false;
    bool listElement = false; // immediate element of a braced list, including aggregate fields
    bool parenthesized = false;
    bool explicitTemplate = false; // includes f<>()
    bool namesConversion() const {
        return type && ((form == Form::member && member.starts_with("operator ")) ||
                        (form == Form::name && token.text.starts_with("operator ")));
    }
    // A null pointer means ordinary overloads participate. An empty
    // vector means an explicitly written <> and selects only templates.
    const std::vector<TemplateArgument>* templateId() const {
        return explicitTemplate || !arguments.empty() ? &arguments : nullptr;
    }
    const FunctionLookup* lookup{};
    LookupSet ordinaryNames() const { return lookup ? lookup->ordinary : LookupSet{{token.text, nullptr}}; }
    // Operators retain the same lexical cutoff as named calls, without
    // materializing an overload set for every arithmetic expression.
    std::size_t definitionPoint{}, adlPoint{};
    bool skipImplicitObject{};
    bool globalName() const {
        return skipImplicitObject || (lookup && lookup->adl.empty() && !token.text.contains("::"));
    }
    // A class/alias or variable template whose argument types need lexical
    // information. Lookup must precede matching specializations and caching.
    Pattern* pendingTemplate{};
    // Keep lexical identity when a stand-alone constant expression is
    // checked without its surrounding runtime frame.
    const LocalBinding* local{};
};

enum class Access { public_, protected_, private_ };

struct Attributes {
    bool maybeUnused = false;
    bool noUniqueAddress = false;
    bool fallthrough = false;
    std::optional<std::string> nodiscard;
    std::optional<std::string> deprecated;
};

struct PlaceholderConstraint {
    Token name;
    std::vector<TemplateArgument> arguments;
};

struct Flags {
    bool constant = false;
    bool immediate = false;
    bool staticInit = false;
    bool internal = false;
    bool external = false;
    bool inlined = false;
    bool explicit_ = false;
    bool virtual_ = false;
    bool override_ = false;
    bool final_ = false;
    bool pure = false;
    bool defaulted = false;
    bool deleted = false;
    bool mutable_ = false;
    Access access = Access::public_;
    const Attributes* attributes{};
    const PlaceholderConstraint* placeholder{};
};

// A stored bit-field never straddles two VM cells. A width of zero here
// denotes an ordinary member. Unnamed packing directives live on Record.
struct BitField {
    Index width{};
    Index shift{};
    explicit operator bool() const { return width != 0; }
    bool operator==(const BitField&) const = default;
    Word lowMask() const { return width ? ~Word{} >> (64 - width) : ~Word{}; }
    Word mask() const { return lowMask() << shift; }
    static bool signedType(Ty type) { return (type->tag == Tag::Enum ? type->sub : type)->tag == Tag::Int; }
    Word extract(Word cell, Ty type) const {
        if (!width) return cell;
        auto bits = (cell >> shift) & lowMask();
        if (signedType(type) && (bits >> (width - 1))) bits |= ~lowMask();
        return bits;
    }
    Word insert(Word cell, Word bits) const { return (cell & ~mask()) | ((bits & lowMask()) << shift); }
};

struct Variable {
    Token name;
    Ty type = nullptr;
    E init = nullptr;
    Flags flags{};
    std::vector<Token> bindings{};
    LocalBinding* local{};
    BitField bits{};
    bool dependent = true;
    bool expandedParameter{}; // may follow a parameter with a default argument
};

enum class Stmt {
    block,
    declarations,
    expression,
    ret,
    test,
    loop,
    doWhile,
    range,
    stop,
    next,
    switch_,
    case_,
    label,
    goto_,
    assertion
};
struct Statement {
    Stmt kind;
    Token token;
    E expr = nullptr;
    E update = nullptr;
    S init = nullptr;
    std::vector<S> body{};
    std::vector<Variable> variables{};
    bool compileTime = false;
    // A known template condition prevents substitution in the other arm.
    // Both arms are still parsed, including label and scope checks.
    std::optional<bool> selectedBranch{};
    bool ifConsteval = false;
    Ty classContext{};
    Ty aliasType{};
    bool fallthrough{};
    // The label check marks only cleanup boundaries needed by jumps.
    Index entryRegion = none;
    Index jumpRegion = none; // after a declaration, or the destination of goto
};

enum class Special { ordinary, constructor, destructor, conversion };

// In C::operator rules::Score the final :: belongs to the return type.
inline std::size_t memberSeparator(std::string_view name) {
    return name.rfind("::", name.find("operator "));
}
enum class TemplateUse { ordinary, specialization, externalInstantiation, explicitInstantiation };
struct Function {
    Token name;
    Ty type; // function type
    std::vector<Variable> parameters;
    S body = nullptr;
    Flags flags{};
    Ty owner{};
    Special special = Special::ordinary;
    std::vector<std::pair<Token, E>> members{};
    Index virtualSlot = none;
    bool templateInstance{};
    const Pattern* origin{};
    const MemberConstraint* restriction{};
    // Ref-qualification distinguishes C++ overloads. At the VM boundary
    // both forms still receive an ordinary pointer to the object.
    RefQualifier refQualifier = RefQualifier::none;
    // Independent of overload ranking. A class template's non-template
    // member can be requested explicitly too.
    TemplateUse templateUse{};
    // Keep the declaration and parsed definition available for overload
    // resolution and constant evaluation even when another unit emits it.
    bool emitsBody() const { return body && templateUse != TemplateUse::externalInstantiation; }
    // A constructor inherited via using has a distinct receiver and the
    // base constructor's original parameters, access and explicitness.
    Function* inherited{};
    // A static member can still make its enclosing expression dependent
    // through its declared result, even with no call arguments.
    bool dependentResult{};
    const Function& original() const {
        auto fn = this;
        while (fn->inherited)
            fn = fn->inherited;
        return *fn;
    }
    bool method() const { return owner && !flags.internal; }
    // A::f() and static A::f(A*) can have identical lowered parameter
    // types. Their implicit object requirements still distinguish them.
    bool sameDeclaration(const Function& other) const {
        return name.text == other.name.text && type == other.type && method() == other.method() &&
               refQualifier == other.refQualifier && restriction == other.restriction &&
               inherited == other.inherited;
    }
};

struct Capture {
    Token name;
    E init{};
    bool byRef{};
    bool copySelf{};
};

struct Lambda {
    Ty result{};
    const PlaceholderConstraint* placeholder{};
    int captureDefault{}; // 0 absent, '=' value, '&' reference
    std::vector<Capture> captures{};
    std::vector<Variable> parameters{};
    S body{};
    bool mutable_ = false;
    Pattern* generic{}; // delayed generic call operator
    std::size_t bodyStart{};
    // One closure type per defining specialization, shared by constant
    // evaluation and IR generation.
    std::map<const Function*, Ty> types{};
};

struct Field {
    Variable var;
    Index offset;
};

struct Base {
    Ty type;
    Index offset;
    Access access;
    bool dependent{};
};

// A using declaration changes lookup and access, never storage. The
// original declaration and offset in that class define &Derived::field.
struct FieldLookup {
    const Field* field;
    Ty declaring;
    Index offset; // from the class in which lookup found the name
    Access access;
};

struct MethodImport {
    Ty type; // class selected by the qualified using-declaration
    Access access;
};

struct LexicalType {
    Ty type;     // expression type, possibly const for a copy capture default
    Ty declared; // original declaration, including references
};

struct Record {
    Token name;
    Ty type;
    std::vector<Field> fields{};
    // (number of preceding named fields, width); zero starts a fresh cell.
    std::vector<std::pair<std::size_t, Index>> bitPadding{};
    std::vector<Function*> methods{};
    std::map<std::string, std::vector<MethodImport>> usingMethods{};
    std::map<std::string, FieldLookup, std::less<>> usingFields{};
    std::optional<FieldLookup> localField(std::string_view name) const;
    std::vector<Base> bases{};
    Index size{};
    bool union_ = false;
    // Computed bottom-up once per layout. These records can be stored as
    // alternatives of a union without hidden construction or destruction.
    bool plainStorage = false;
    bool assignableStorage = false;
    bool mutableStorage = false; // includes mutable subobjects of bases and fields
    const Field* selectedField(E first, const Function* ctor = nullptr) const;
    bool final_ = false;
    bool constructors = false;
    std::vector<Ty> constructorBases{};
    bool destructor = false;
    bool implicitDestructor = false;
    // Constraints can remove a special member from the viable set.
    // It still counts as user-declared for implicit copy/move generation.
    struct {
        bool copyConstructor{}, copyAssignment{}, move{};
    } inactive;
    // Class queries run before a translation allocates any virtual tables.
    bool polymorphic = false;
    bool empty = false;
    std::vector<const Function*> pureSlots{};
    bool abstract() const { return !pureSlots.empty(); }
    bool aggregate() const;
    std::vector<Function*> virtuals{};
    Index depth = 1;
    std::string primary{};
    bool pending{}; // stable type identity, no class definition selected yet
    enum class Origin { ordinary, primary, partial, specialization };
    Origin origin{};
    bool explicitInstantiation{};
    bool templatedBody() const { return origin == Origin::primary || origin == Origin::partial; }
    std::vector<TemplateArgument> arguments{};
    Lambda* lambda{};
    std::vector<Function*> callOperators{};
    Ty enclosing{};
    const Function* lexicalFunction{}; // the context defining a closure
    // A type query inside a closure can still see an enclosing local.
    std::map<std::string, LexicalType> uncaptured{};
    std::vector<Ty> friendTypes{};
    std::vector<const Function*> friendFunctions{};
    std::vector<std::pair<E, std::string>> pendingNames{};
};

struct StaticMember {
    Ty owner;
    Ty type;
    Access access;
    bool defined;
    bool staticInit{};
};

struct Literal {
    Ty type;
    Word bits;
};

// Bound packs name the individual, ordinary declarations created for one
// specialization. An empty vector still denotes a valid pack.
using Packs = std::map<std::string, std::vector<std::string>, std::less<>>;
struct TemplateParameter;
using TemplateHead = std::shared_ptr<const std::vector<TemplateParameter>>;
struct Names {
    Ty owner{};
    // A free friend has no enclosing class at its out-of-line definition.
    const Function* function{};
    std::unordered_map<std::string, Ty> aliases;
    std::unordered_map<std::string, std::string> imports;
    std::vector<std::string> usingSpaces;
    std::map<std::string, LookupSet> overloads{};
    // A null type denotes a binding whose type is known only during
    // expression checking, such as a structured binding or capture.
    std::map<std::string, LocalBinding*> locals;
    bool closureBoundary = false;
    Packs packs;
    std::string typePack;
    // A template-template argument exposes the formal's defaults and arity.
    std::unordered_map<std::string, TemplateHead> templateHeads{};
    // Local aliases and constexpr objects may have non-dependent types.
    std::vector<std::string> fixedTypes{};
    // The outermost scope keeps its cutoff during delayed template replay.
    std::size_t definitionPoint{};
};

struct TemplateParameter {
    Token name;
    Ty valueType{}; // only non-type parameters have a value type
    std::vector<Token> fallback{};
    bool pack = false;
    std::optional<std::size_t> typeParameter{}; // T in template<class T, T N>
    std::vector<Token> dependentType{};         // e.g. enable_if_t<test<T>, int>
    TemplateHead head{};                        // non-null for a template-template parameter
    bool accepts(const TemplateArgument& arg) const;
    bool sameKind(const TemplateParameter& other) const;
};
struct Instance {
    std::vector<TemplateArgument> arguments;
    std::string name;
    Ty type{};
    Function* function{};
    bool rejected{};  // cached failure of a dependent signature or alias
    bool satisfied{}; // value of a completed concept-id
    // A parameter following a pack can be deduced or defaulted but
    // cannot consume any of the explicitly written pack arguments.
    std::vector<TemplateArgument> afterPack{};
};
// Function templates can participate in overload resolution even when
// their bodies are ill-formed for the deduced arguments. Keep the lexical
// bindings of each instance until its definition is actually requested.
struct PendingBody {
    std::vector<Token> tokens;
    std::vector<Names> names;
    std::string space;
    Pattern* pattern;
    Instance* instance;
    bool parsing{};
};

struct ClassSpecialization {
    std::vector<TemplateArgument> arguments;
    std::vector<Token> definition;
    std::vector<Names> context;
};
struct TemplateEnvironment {
    Token name; // qualified primary name
    std::string space;
    std::vector<Names> context;
    std::vector<TemplateParameter> parameters;
    // Keep deduction and explicit template arguments in their source
    // slots. Trailing defaults are evaluated with the completed pack.
    std::vector<TemplateParameter> afterPack{};
    bool variadic() const { return !parameters.empty() && parameters.back().pack; }
    std::size_t fixed() const { return parameters.size() - variadic(); }
    const TemplateParameter& parameter(std::size_t i) const {
        return i < fixed() ? parameters[i] : parameters.back();
    }
};
// The outer parameters are bound before parsing the inner template-head.
// Its own non-type parameters can depend on those concrete types.
struct MemberTemplateDefinition : TemplateEnvironment {
    std::string qualifier;
    std::vector<Token> tokens;
    bool record{};
    bool partial{};
};
// Disjunctive normal form. An atom's identity comes from the original
// expression and its parameter mapping, never from its spelling alone.
struct ConstraintAtom {
    std::size_t source{};
    std::vector<std::vector<std::string>> mapping;
    auto operator<=>(const ConstraintAtom&) const = default;
};
using ConstraintTerm = std::set<ConstraintAtom>;
using Constraints = std::vector<ConstraintTerm>;
struct MemberConstraint {
    std::vector<Token> spelling;
    Constraints normal;
};

struct Pattern : TemplateEnvironment {
    std::vector<Token> leadingConstraint;
    Constraints constraints;
    std::vector<Token> tokens;
    std::vector<std::vector<Token>> formals;
    bool mentions(const TemplateParameter& param) const;
    void checkAfterPack() const;
    std::deque<Instance> instances;
    std::vector<ClassSpecialization> specializations;
    std::size_t required{};
    bool record = false;
    bool union_ = false;
    bool alias = false;
    bool concept_ = false;
    bool variable = false;
    bool parameterPack = false; // final formal parameter or specialization argument expands
    // A member's default arguments can refer to the outer template's
    // original parameters even if the definition renames both heads.
    std::shared_ptr<const TemplateEnvironment> defaults{};
    std::map<std::string, std::vector<MemberTemplateDefinition>> memberClasses;
    std::vector<MemberTemplateDefinition> memberFunctions;
    std::vector<Pattern> partials;
    std::string deductionTarget; // guides never produce a runtime function
    bool guidesReady = false;
    enum class Guide : unsigned char { none, written, constructor, aggregate, copy };
    Guide guide{};
    bool implicitGuide() const { return guide != Guide::none && guide != Guide::written; }
    bool refQualified = false;
    struct FunctionHeader {
        std::size_t open{}, close{}, end{};
        bool prototype{};
    } head{};
    Ty owner{};
    Access access = Access::public_;
};

// A constant address identifies static storage even if its value can change.
// It retains its arithmetic range across evaluations. Only the back end
// turns it into a VM cell address.
struct ConstantRange {
    Ty type{};
    Index offset{};
    Index index{};
    bool elements{};
    bool inactive{}; // addressable, but not readable through this frozen view
};
struct ConstantPointer {
    Index slot{};
    const std::string* name{}; // stable key or declaration name in this unit
    E literal{};
    ConstantRange range{};
    ConstantRange complete{};      // before conversion to a base subobject
    const Variable* declaration{}; // storage without a constexpr image
};

// Sparse evaluator metadata. Nested unions can start at the same word,
// but a parent's layout depth always exceeds its children's. Neither the
// choices nor the source-level Field pointers enter a VM image.
using ActiveMembers = std::map<std::pair<Index, Index>, const Field*>;

struct ConstantObject {
    Ty type;
    std::vector<Word> cells;
    std::vector<ConstantPointer> pointers{}; // sorted by slot
    ActiveMembers members{};
    // A constant address may still refer to a mutable subobject. The
    // optional mask follows the complete object, including pointer aliases.
    std::vector<Word> mutableCells{};
};

enum class LiteralKind { integer, floating, character, string, raw, digits };

struct Unit {
    std::set<std::string> sourceNames;
    Types types;
    const CompileOptions* options{};
    // Constant evaluation can run before IR translation starts.
    std::deque<Attributes> attributes;
    std::map<Ty, const Attributes*> annotated;
    std::set<std::tuple<std::string, unsigned, unsigned, std::string>> warned;
    bool extraWarnings() const { return options && options->onWarning && options->extraWarnings; }
    void warn(const Token& at, std::string category, std::string message);
    void deprecated(const Token& at, const Attributes* attrs);
    const Attributes* typeAttributes(Ty type);
    const Attributes* merge(const Attributes* prior, const Attributes* current);
    std::deque<Expr> expressions;
    std::vector<E> queries;
    std::deque<Statement> statements;
    std::deque<Function> functions;
    std::deque<Function> guides;
    std::deque<MemberConstraint> memberConstraints;
    std::deque<PlaceholderConstraint> placeholders;
    std::deque<Lambda> lambdas;
    std::deque<Pattern> lambdaTemplates;
    std::deque<Variable> globals;
    std::unordered_map<std::string, Word> templateObjects;
    // One immutable address per type. Descriptor storage is allocated
    // on demand, and shared across objects by a nominal type key.
    std::map<Ty, Variable*> typeDescriptors;
    Ty typeInfo(Ty subject, const Token& at);
    Variable& descriptor(Ty subject, const Token& at);
    std::vector<S> assertions;
    std::map<std::string, Record> records;
    std::map<std::string, StaticMember> staticMembers;
    std::map<std::string, Pattern> classTemplates;
    std::map<std::string, Pattern> variableTemplates;
    std::map<std::string, std::deque<Pattern>> functionTemplates;
    struct InheritedTemplates {
        Ty owner{};
        std::vector<std::string> sources;
        std::map<Function*, Function*> instances;
    };
    std::map<std::string, InheritedTemplates> inheritedTemplates;
    std::set<std::string> memberTemplateNames;
    std::size_t instanceCount{}, templateDepth{}, queryDepth{}, uniqueName{}, packTokens{};
    std::size_t layoutCount{};
    const Record& declaration(Ty type) const { return records.at(type->name); }
    Record& record(Ty type);
    void requireDefinition(Ty type, const Token& at);
    void requireSignature(const Function& fn);
    const Record& record(Ty type) const { return records.at(type->name); }

    std::set<std::string> names;
    // Namespace scope outlives each individual namespace definition.
    // Keys (including the global empty key) have no trailing separator.
    struct Namespace {
        Token name{};
        bool inlined{};
        std::set<std::string> inlineChildren;
        std::map<std::string, std::size_t> directives;
        std::map<std::string, LookupSet> imports;
        std::map<std::string, Token> importSites;
        std::map<std::string, std::vector<std::pair<std::size_t, LookupSet>>> importHistory;
    };
    std::map<std::string, Namespace> namespaces{{"", {}}};
    std::deque<FunctionLookup> lookups;
    FunctionHistory history;
    LookupSet callNames(const Token& name, E source, std::vector<Ty> types) const;
    std::set<std::pair<std::string, LiteralKind>> literalOperators;
    std::set<std::string> adlNames; // unqualified names with namespace-scope overloads
    LookupSet associated(const std::string& name, std::vector<Ty> types, std::size_t through = 0) const;
    std::unordered_map<std::string, Ty> aliases;
    // Visibility belongs to the nested name, not to the aliased type.
    struct TypeMember {
        Ty owner;
        Access access;
    };
    std::unordered_map<std::string, TypeMember> typeMembers;
    std::unordered_map<std::string, Literal> constants;
    // Compile-time function identity is independent of the order in which
    // functions acquire an IR slot. The high half remains the adjustment.
    std::vector<Function*> functionSymbols;
    std::unordered_map<Function*, Index> functionNumbers;
    Index functionSymbol(Function& fn);
    Function& symbolicFunction(Word value, const Token& at);
    std::deque<LocalBinding> bindings;
    std::set<Ty> fixedEnums;
    bool probingListConstant = false;
    std::map<std::string, std::vector<std::string>> enumerators;
    // A namespace enumerator only becomes visible at its definition.
    // Class members use complete-class lookup, local enums have lexical IDs.
    std::unordered_map<std::string, std::size_t> enumeratorPoints;
    void checkEnumerator(const Token& use, std::size_t through) const;
    std::unordered_map<std::string, ConstantObject> constantObjects;
    std::size_t constantCells{};
    std::set<std::string> pendingConstants;
    std::map<S, PendingBody> pendingBodies;

    Ty query(E expression) {
        queries.push_back(expression);
        return types.get({Tag::Query, nullptr, false, Index(queries.size() - 1)});
    }

    E make(Form kind, Token token, std::vector<E> args = {}, Ty type = nullptr) {
        expressions.push_back({kind, std::move(token), std::move(args), type});
        return &expressions.back();
    }

    S make(Stmt kind, Token token) {
        statements.push_back({kind, std::move(token)});
        return &statements.back();
    }

    Index cells(Ty type, const detail::SourcePosition& where);
    std::optional<Base> base(Ty derived, Ty target);
    std::optional<Base> base(Ty derived, Ty target) const;
    Ty memberClass(Ty member) const { return records.at(member->name).type; }
    std::optional<FieldLookup> qualifiedField(const Token& at, const Function* active, Ty context,
                                              bool substituting = false);
    std::optional<Literal> memberAddress(E name, const Function* active, Ty context,
                                         bool substituting = false);
    Ty commonMember(Ty a, Ty b, const Token& at);
    Word memberAdjustment(Ty from, Ty to, const Token& at, bool explicitCast, const Function* active,
                          Ty context);
    Base memberBase(Ty object, Ty member, const Token& at, const Function* active, Ty context,
                    bool substituting = false) const;
    bool emptyMember(const Variable& var) {
        return var.flags.attributes && var.flags.attributes->noUniqueAddress &&
               var.type->tag == Tag::Record && record(var.type).empty;
    }
    void layout(Record& record);
    bool accessible(Ty owner, Access access, const Function* active, Ty context = nullptr) const;
    bool accessibleBase(Ty derived, Base target, const Function* active, Ty context = nullptr) const;
    Ty importingClass(const std::string& name) const;
    bool hasFunctionTemplate(const std::string& name) const;
    bool staticMember(Ty owner, std::string_view name, bool method) const;
    std::optional<Base> memberPath(Ty type, std::string_view name, bool method, const Function* active,
                                   Ty context, const std::function<void()>& charge = {});
    bool qualifyClassCall(Token& name, const Function* active, Ty context, bool substituting = false,
                          const std::function<void()>& charge = {});
    bool staticUse(Ty owner, const std::string& name) const;
};

[[noreturn]] inline void fail(const Token& token, std::string message) {
    throw Error(token.location, std::move(message));
}

Literal literal(Types& types, const Token& token);
std::vector<std::pair<Token, bool>> lambdaUses(Unit& unit, const Lambda& lambda);
Ty registerClosure(Unit& unit, E expr, const Function* context, std::vector<Field> fields);
Function& ordinaryClosureCall(Unit& unit, Record& closure, const Token& at);
Literal evaluateConstant(Unit& unit, E expr, Ty context = nullptr, const Function* active = nullptr,
                         Ty target = nullptr, bool allowExplicit = false);
ConstantObject evaluateStaticImage(Unit& unit, Variable variable, const Function* active, Ty context);
void prepareConstantObject(Unit& unit, Variable& variable);
void prepareConstantDeclaration(Unit& unit, Variable& variable, Ty context);
void parse(Unit& unit, std::vector<advcc::Token> tokens);
Compilation generate(Unit& unit, const CompileOptions& options);

} // namespace advcc::cpp
