#pragma once

#include "advcc/ts.hpp"

#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <vector>

namespace advcc::ts {
using ir::Id;
using ir::none;
using ir::Word;
using namespace std::string_view_literals;

inline constexpr auto coalesceAssign = "?\?="sv;
inline bool logicalAssignment(std::string_view op) {
    return op == coalesceAssign || op == "||=" || op == "&&=";
}

[[noreturn]] inline void fail(const Token& at, const std::string& message) {
    throw Error(at.location, message);
}

std::vector<Token> lex(const Source& source, const SourceLimits& limits);
std::vector<Word> decodeString(const Token& token);
std::string propertyText(const std::vector<Word>& scalars);

struct Module;
struct Function;
struct Statement;
struct Expression;
struct Type;
struct Binding;
struct Field;
struct Record;
using E = std::shared_ptr<Expression>;
using S = std::shared_ptr<Statement>;
using Ty = const Type*;

struct TypeName {
    Token name{};
    std::vector<TypeName> args{};
    Ty concrete{};
    Id minimum = none;
    bool variadic{};
    explicit operator bool() const { return !name.text.empty(); }
};

struct TypeParameter {
    Token name;
    TypeName bound;
    TypeName fallback;
};
using Parameters = std::vector<TypeParameter>;
using Types = std::vector<Ty>;

enum class Form {
    name,
    number,
    string,
    boolean,
    unary,
    postfix,
    binary,
    conditional,
    assign,
    call,
    member,
    index,
    array,
    object,
    construct,
    closure,
    missing,
    optional,
    placeholder,
    nonnull,
    typeOf,
    cast
};

enum class Builtin {
    none,
    system,
    bitCast,
    collect,
    canonicalKey,
    arrayLength,
    arrayPush,
    pop,
    arrayAt,
    arrayShift,
    arrayUnshift,
    arrayIncludes,
    arrayIndexOf,
    arrayLastIndexOf,
    arraySlice,
    arrayWith,
    arrayToSpliced,
    arrayToReversed,
    arraySplice,
    arrayReverse,
    arrayFill,
    arrayCopyWithin,
    arrayConcat,
    arrayFlat,
    arrayFrom,
    discriminant,
    commonField,
    tupleLength,
    find,
    findLast,
    findLastIndex,
    indirect,
    map,
    flatMap,
    filter,
    reduce,
    reduceRight,
    some,
    every,
    findIndex,
    forEach,
    abs,
    sqrt,
    min,
    max,
    trunc,
    floor,
    ceil,
    round,
    finite,
    nan,
    integer,
    safeInteger,
    isArray,
    instance,
    sameValue,
    sign,
    imul,
    clz32,
    slice,
    substring,
    charAt,
    charCodeAt,
    stringAt,
    codePointAt,
    fromCodePoint,
    trim,
    trimStart,
    trimEnd,
    repeat,
    arrayJoin,
    indexOf,
    lastIndexOf,
    includes,
    startsWith,
    endsWith,
    padStart,
    padEnd,
    split,
    replace,
    replaceAll
};

struct Expression {
    Form form;
    Token token;
    std::vector<E> args;
    std::vector<Token> keys;           // object literal, in evaluation order
    std::vector<Id> initializers;      // last writer for each physical field
    std::vector<std::string> excluded; // explicit keys before a rest binding
    TypeName annotation;
    std::vector<TypeName> typeArguments;
    // Populated by the type checker.
    unsigned height = 1;
    Ty type{};
    Ty operands{}; // common numeric type or type of an assignment's destination
    Ty selected{}; // exact element accepted by a filtering callback
    Binding* binding{};
    Function* callee{};
    Record* classTest{};
    Id method = none;
    bool direct{};
    bool predicate{};
    bool grouped{};
    bool defaulted{};
    bool spread{};
    bool packed{}; // tail arguments lowered to a single rest array
    Id skip{};     // leading elements excluded by an array rest binding
    bool frozen{};
    const Field* field{};
    Builtin builtin{};
    Word bits{};
    std::vector<Word> characters;

    Expression(Form form, Token token, std::vector<E> args)
        : form(form), token(std::move(token)), args(std::move(args)) {}
};

// Ordered so that an override may widen access but cannot narrow it.
enum class Visibility : unsigned char { public_, protected_, private_ };

struct Variable {
    Token name{};
    TypeName annotation;
    E value;
    bool immutable{};
    Binding* binding{};
    Ty declared{};
    bool optional{};
    Visibility visibility{};
    S setup{};
    bool rest{};
    bool promoted{};
};

enum class Stmt {
    empty,
    block,
    declaration,
    declarationList,
    expression,
    if_,
    while_,
    for_,
    do_,
    switch_,
    return_,
    break_,
    continue_
};

struct Statement {
    Stmt form;
    Token token;
    E expr, cleanup;
    std::vector<E> steps;
    Variable var;
    S init, body, alternate;
    std::vector<S> list;
    enum Temporary { ordinary, pattern, savedDefault } temporary = ordinary;
    bool fieldInitializer{};
    bool forOfWrapper{};
    bool capturedInInitializer{};
    std::vector<Token> labels;
    Token destination{};
    const Statement* target{};
    bool loop() const { return form == Stmt::for_ || form == Stmt::while_ || form == Stmt::do_; }
    bool control() const { return loop() || form == Stmt::switch_ || !labels.empty(); }
    // A declaration list shares the enclosing lexical scope. A binding
    // pattern in any item also owns its hidden and extracted declarations.
    template <class F> void forEachBinding(F&& visit) {
        if (form == Stmt::declaration)
            visit(var);
        else if (form != Stmt::declarationList)
            return;
        for (auto& item : list)
            item->forEachBinding(visit);
    }
    Statement(Stmt form, const Token& at) : form(form), token(at) {}
};

struct Function {
    Token name{};
    std::vector<Variable> params;
    bool variadic() const { return !params.empty() && params.back().rest; }
    Id minimum() const {
        Id n = Id(params.size()) - Id(variadic());
        while (n && params[n - 1].optional)
            --n;
        return n;
    }
    TypeName annotation;
    S body;
    bool exported{};
    Module* module{};
    Ty result{};
    Ty accepted{}, rejected{};
    Id guardIndex = none; // argument refined by a predicate, excluding the receiver
    TypeName predicateType;
    Record* owner{};
    Variable receiver;
    Variable self;
    bool constructor{};
    bool override_{};
    bool overridden{};
    bool lambda{};
    bool ordinary{}; // function expression, without lexical this
    bool pattern{}, specialized{}, signatureReady{};
    Visibility visibility{};
    bool restricted() const { return visibility != Visibility::public_; }
    bool getter{}, discardResult{};
    Parameters generics;
    std::vector<std::pair<Types, Function*>> instances;
    Id callable = none;
    std::vector<Binding*> captures;
    enum { pending, active, done } state{};
    Id id = none;
};

struct Record {
    Token name{};
    Module* module{};
    bool exported{}, isInterface{};
    std::vector<Variable> fields;
    std::vector<TypeName> bases, contracts;
    Parameters generics;
    Record* origin{};
    Types arguments;
    std::vector<std::pair<Types, Record*>> instances;
    std::vector<Function*> methods;
    Function* constructor{};
    bool inheritConstructor{};
    Type* type{};
    enum { pending, active, done } state{};
};

struct Import {
    Token name;
    Token local;
    Token path;
    bool typeOnly{};
    bool forward{};
};

struct Alias {
    Token name;
    TypeName definition;
    Module* module;
    bool exported;
    Ty type{};
    bool resolving{};
    Parameters generics{};
    std::vector<std::pair<Types, Ty>> instances{};
};

// Forwarders alias the original declarations. Resolving all four names
// here avoids manufacturing copies or performing lookups at runtime.
struct Export {
    Alias* alias{};
    Record* type{};
    Function* function{};
    Variable* value{};
    bool typeOnly{};
    explicit operator bool() const { return alias || type || function || value; }
};

struct Module {
    std::string name;
    bool needsCollections{};
    bool library{};
    bool runtime{};
    std::deque<Function> functions;
    std::deque<Record> records;
    std::map<std::string, Record*> types;
    std::deque<Alias> typeAliases;
    std::map<std::string, Alias*> aliases;
    std::vector<S> statements;
    std::vector<Import> imports;
    std::vector<Import> forwards;
    std::vector<Module*> dependencies;
    std::map<std::string, Export> published;
    std::set<std::string> typeOnlyClasses;
    std::map<std::string, Variable*> declaredValues;
    std::map<std::string, Function*> names;
    std::map<std::string, Variable*> exportedValues;
    std::map<std::string, Variable*> importedValues;
    std::map<std::string, Binding*> globals;
};

void parse(Module& module, const Source& source, const SourceLimits& limits);

} // namespace advcc::ts
