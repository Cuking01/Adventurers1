#pragma once
#include "advcc/link.hpp"
#include "ast.hpp"
#include "bindings.hpp"
#include "numeric.hpp"

#include <span>

namespace advcc::cpp {

struct TypeContext;
struct Callable {
    Function* syntax;
    Id id = none;
    bool system = false;
};
struct Global {
    Ty type;
    Index address;
    const Variable* syntax;
    bool requiresStaticInit{};
    bool declaredExtern{};
};
// Direct bindings project an element or member at a fixed offset relative
// to the hidden object. A user get<I>() runs only at initialization.
struct BindingPath {
    Ty parent{};
    Index offset{};
    const Field* member{};
    BindingAccessor get{};
};
struct Translation {
    Unit& unit;
    const CompileOptions& options;
    Compilation result;
    std::map<std::string, std::vector<Callable>> functions;
    std::map<std::string, Global> globals;
    std::vector<std::pair<Index, Index>> globalRanges; // (address, width), in allocation order
    struct Vptr {
        Index offset, address;
    };
    std::map<std::string, std::vector<Vptr>> tables;
    std::map<const Function*, Id> virtualAddresses;
    Id virtualAddress(const Function& fn);
    std::map<std::pair<Id, Index>, Id> returnAdapters;
    Id covariantAdapter(Id id, const Function& fn, Index offset);
    Callable callableFor(Function& fn);
    Word functionCode(Word value, const Token& at);
    void materializeFunctions(Index slot, Ty type, const Token& at, const ActiveMembers* members = nullptr,
                              Index offset = 0);
    void materializePointers(Index first, const ConstantObject& image, const Token& at);
    struct StoredLiteral {
        Index address, length;
    };
    StoredLiteral literalAddress(E expression);
    std::map<E, StoredLiteral> literalAddresses;
    std::vector<std::pair<Index, const ConstantObject*>> constantWork;
    std::vector<Index> dataCells, pastEndCells;
    Index typeInfoAddress(Ty subject, const Token& at);
    void dispatchTables();
    void synchronize();
    std::map<Id, unsigned> generation;
    std::map<const Function*, const Function*> delegates;
    unsigned generationDepth{};
    void schedule(Callable& symbol);
    Callable require(Callable symbol);
    void define(Callable target);
    std::vector<Callable> work;
    struct StaticRange {
        Index address, cells;
    };
    std::map<const Function*, std::vector<StaticRange>> localStorage;
    std::vector<Index> functionCells;
    std::size_t declared{}, allocated{};
    bool declaring = false;
    std::set<const Function*> queuedDeclarations;
    void publish(const std::string& key);
    std::vector<Callable>& overloads(const Token& name);
    Callable specialized(Function& fn, const Token& at);
    std::set<const Variable*> pending;
    std::map<E, Ty> globalClosures;
    struct LexicalBinding {
        Ty type;
        Ty declared;
        Index staticStorage;
    };
    // Static locals and names used only for type queries are visible to the
    // generated call operator without occupying a slot in the closure.
    std::map<Ty, std::map<std::string, LexicalBinding>> closureBindings;
    void allocate(Variable& var);
    std::set<std::string> layoutDone;

    Translation(Unit& unit, const CompileOptions& options) : unit(unit), options(options) {}
    void declare(Function& f);
    void allocate();
    Index storage(Global& global);
    void build(Object& object);
    void finishObject(Object& object);
    bool sharedData(const Variable& var) const;
    struct GlobalBinding {
        const Variable* owner;
        BindingPath path;
        Index saved = none; // address of a reference returned by get<I>()
    };
    std::map<std::string, GlobalBinding> globalBindings;
};

// Scalar expressions hold a value or the address of a place. Records and
// arrays are backed by storage even when they are temporaries.
struct LocalUse {
    Token name;
    const Attributes* attrs;
    bool parameter, used;
};

struct Value {
    Ty type{};
    Id id = none;
    bool place = false;
    bool expiring = false;
    Ty declared{};
    bool nullConstant = false;  // retained for overload resolution in unevaluated operands
    Index staticStorage = none; // address of the static declaration, including reference cells
    const Attributes* warning{};
    LocalUse* localUse{};
    E listSource{}; // conversion function still to be selected
    BracedElements elements{};
    BitField bits{};
    // A conditional lvalue can select fields with different widths or offsets.
    Id dynamicShift = none, dynamicExcess = none;
    bool bitField() const { return bool(bits) || dynamicShift != none; }
    bool lvalue() const { return place && !expiring; }
    ArgumentType argumentType() const { return {type, lvalue(), nullConstant, elements}; }
};

class Generator {
    friend struct Translation;
    Translation& tx;
    Unit& unit;
    Types& t;
    ir::Function f;
    Ty result;
    Id block = 0;
    Id returnAddress = none;
    std::vector<std::unordered_map<std::string, Value>> scopes{1};
    std::deque<LocalUse> uses;
    void track(const Variable& var, bool parameter = false);
    void useLocal(const Value& value, const Token& at);
    bool fallsThrough(Id label) const;
    void finishWarnings();
    void discard(E expression);
    void discardedResult(E expression, Value value);
    const Function* active{};
    Function* deducing{};
    Ty deductionPattern{};
    Ty deduce(Ty pattern, E expr, Value value, const Token& at);
    TypeContext typeContext();
    Ty resolveType(Ty type, const Token& at);
    void resolveTemplate(E expression);
    void prepareConstant(E expression);
    void completeConstant(Variable& var);
    void resolveSignature(Function& syntax);
    std::map<E, Value> inspected;
    Value inspect(E expr);
    void deduceResult(Ty type, const Token& at);
    Value self{};
    Ty staticContext{};
    bool inDefaultMember = false;
    bool hasPackedStores = false;
    struct Jump {
        Id block;
        std::size_t depth;
    };
    std::vector<Jump> breaks, continues;
    std::map<std::string_view, Id> namedLabels;
    std::map<Index, std::size_t> jumpCleanup;
    Id label(const Token& name);
    void allowSkippedDeclaration(Id address);
    struct Cleanup {
        Value object;
        Token token;
        std::size_t scope;
        Index flag = none;
    };
    std::vector<Cleanup> automatic, temporaries;
    std::map<Id, Value> enclosingTemporary;
    void subobject(Value base, Id address);
    void conditionalLifetime(Value result, Value arm, Id first);
    Id exposedAddress(Id address);
    Id initializeReference(E initializer, Ty ref, const Token& at, Id owner, bool permanent = false);
    Id staticReference(E initializer, Ty ref, const Token& at) {
        return initializeReference(initializer, ref, at, none, true);
    }
    Id keepReference(Id bound, Value value, Ty ref, const Token& at, Id owner, bool permanent,
                     std::size_t first);
    void persist(Value storage, const Token& at);
    std::vector<Index> guards;
    unsigned conditionalDepth{};
    void cleanup(Cleanup item);
    void remember(Value object, const Token& at);
    void schedule(Value object, const Token& at);
    void extend(Value object, const Token& at);
    bool needsDestruction(Ty type) const;
    void destroy(Value object, const Token& at);
    Id dynamicTarget(const Function& fun, Value& receiver);
    Id destroyDynamic(Value object, const Token& at);
    Value heapCall(const Token& at, const char* function, Value argument);
    void requireOrTrap(Id condition, Word code = 2);
    Value allocate(E e);
    Value release(E e);
    void endExpression(std::size_t mark = 0);
    void unwind(std::size_t remaining);
    void endScope();
    void prologue();
    void epilogue();
    struct Switch {
        std::size_t level;
        Id fallback = none;
        std::map<Word, Id> cases;
        Id current = none;
        bool annotated{};
    };
    std::vector<Switch> switches;
    std::size_t depth{};
    bool unevaluated = false;
    std::map<E, Ty> closures;
    Value lambda(E e, Value destination = {});
    Ty closureType(E e);
    const Translation::LexicalBinding* lexicalBinding(const std::string& name) const;
    bool localName(const std::string& name) const;
    Value captureThis(const Token& at);
    Callable closureFunction(Record& record, const std::vector<Value>& args, const Token& at,
                             const std::vector<TemplateArgument>* explicitArgs = nullptr);
    Value callClosure(Value closure, E call, Value destination);
    Value closurePointer(Value closure, Ty target, const Token& at);

    ir::Module& module() { return tx.result.module; }
    Id functionConstant(Word value, const Token& at);
    Id constant(Word value, Ty type) {
        if (value && type->codePointer()) return functionConstant(value, active ? active->name : Token{});
        return f.constant(block, value, wordType(type));
    }
    Id op(Op code, ir::Type type, std::vector<Id> args) {
        return f.compute(block, code, type, std::move(args));
    }
    Id op(Op code, Ty type, std::vector<Id> args) { return op(code, wordType(type), std::move(args)); }
    Id address(Index index, bool global = false);
    Id offset(Id pointer, Index delta);
    Id load(Id pointer, Ty type);
    void store(Id pointer, Id value);
    void writeScalar(Value dest, Id value);
    // Numeric constexpr objects remain lvalues through overload resolution.
    // The corresponding SSA address is needed only when a reference escapes.
    struct ConstantPlace {
        Word bits;
        Global* global;
    };
    std::map<Id, ConstantPlace> constantPlaces;
    bool constantPlace(const Variable& variable, Ty type, Id id, Global* global = nullptr);
    void materializeConstantPlaces();
    Id readScalar(Value source);
    Id temporary(Ty type, const Token& at);
    Value read(Value value, const Token& at);
    Callable conversionTarget(Function& fn, const Token& name);
    Value invokeConversion(Value source, Function& fn, const Token& at, Value destination = {});
    Value scalarConversion(Value value, Ty to, const Token& at, bool allowExplicit = false);
    Value asBool(Value value, const Token& at, bool flip = false);
    Value comparison(Id mask, bool invert = false);
    Value retype(Value value, Ty to, const Token& at);
    Value convert(Value value, Ty to, const Token& at, bool explicitCast = false);
    Id bind(Value value, Ty ref, const Token& at);
    Value lookupNamespace(const Token& token, std::size_t through = 0);
    Value lookup(const Token& token, std::size_t through = 0);
    std::optional<Value> lookupGlobal(const Token& token);
    void define(const Token& name, Value value);
    void assign(Value lhs, Value rhs, const Token& token);
    // Direct brace initialization passes the complete object's address
    // through its subobjects. A call or copy starts a new lifetime instead.
    void initialize(Id dest, Ty type, E init, const Token& at) { initialize(dest, type, init, at, dest); }
    void initialize(Id dest, Ty type, E init, const Token& at, Id lifetimeOwner, BitField bits = {});
    bool staticArray(Index index, Ty type, E init, const Token& at);
    Id element(Id base, Id index, Index stride);
    void arrayLoop(Id count, bool reverse, const std::function<void(Id)>& emit);
    static bool largeArray(Index count, Index stride);
    void initializeArray(Id dest, Ty type, E init, const Token& at, Id lifetimeOwner);
    void local(const Variable& var);
    void staticLocal(const Variable& var, Ty type);
    Ty storageType(const Variable& var, Ty pattern);

    bool accessible(Ty owner, Access access) const;
    Value adjust(Value object, Base to, const Token& at);
    Id adjustPointer(Id pointer, Word delta);
    void installTables(Value object);
    std::optional<Base> memberOwner(Ty type, const std::string& name, bool method) const;
    Value resolve(Value base, Token& name, bool method);
    Value object(E member, bool destructor = false);
    std::optional<Value> field(Value base, const Token& at);
    void copy(Id dest, Ty type, Value from, const Token& at, bool assignment = false, bool direct = false);
    void memberwise(Id dest, Ty type, Value from, const Token& at, bool assignment);
    void constructFromOperator(Id dest, Ty type, Value from, Function& fn, const Token& at);
    Value convertObject(Value from, Ty target, const Token& at, Id destination = none,
                        bool explicitCast = false);
    void construct(Id dest, Ty type, E init, const Token& at, bool subobject, Id lifetimeOwner = none,
                   bool directCopy = false);
    void members(const Function& fn);
    void defaultOperation(const Function& fn, const std::vector<Id>& params);
    void defaultMember(Id dest, const Variable& var, Value parent, Id lifetimeOwner = none);
    Value materialize(Ty type, E init, const Token& at);
    // Directly bound temporaries and list backing arrays in construction
    // order. Copying a reference or view never duplicates this ownership.
    std::map<Id, std::vector<Value>> ownedTemporaries;
    bool listType(Ty type) const;
    Ty deduceList(E expr);
    void list(Id dest, const Record& rec, E init, const Token& at, Id owner);
    E functionName(E expr) const;
    E conversionTemplateAddress(E expr) const;
    Value contextual(E expr, Ty expected);
    Value memberValue(E member, Ty expected = nullptr);
    Value callbackAddress(E source, Ty expected);
    Value callShape(E expr);
    Value argument(E expr, Ty param);
    std::vector<Callable> specialize(const Token& name, std::span<const Value> args,
                                     const std::vector<TemplateArgument>& explicitArgs = {},
                                     bool onlyTemplates = false, const ImportedFunctions* visible = nullptr);
    enum class CallMode { ordinary, dynamic, copyList };
    Value callNamed(const Token& name, std::span<const E> expressions, Value receiver = {},
                    Value destination = {}, CallMode mode = CallMode::ordinary,
                    const std::vector<TemplateArgument>* explicitArgs = nullptr, E delayedReceiver = nullptr);
    Value callSet(const Token& name, const std::vector<Callable>& choices, std::span<const E> expressions,
                  Value receiver, Value destination = {}, CallMode mode = CallMode::ordinary,
                  E delayedReceiver = nullptr);
    void arguments(std::vector<Value>& values, std::span<const E> expressions, Ty signature);
    std::vector<Callable> associated(const Token& name, std::span<const Value> args, E source = nullptr);
    Value direct(Token name, std::vector<Value> args, Value receiver = {});
    std::optional<Value> overloaded(const Token& at, std::string symbol, Value lhs, std::vector<Value> rest,
                                    const Value* snapshot = nullptr, E delayed = nullptr, E source = nullptr);
    Value method(Value base, Token name, std::vector<Value> args, Value destination = {});
    bool hasMethod(Ty owner, const std::string& name) const;

    Value binary(const Token& op, Value lhs, Value rhs);
    Value increment(Value place, const Token& op, bool postfix);
    Value conditional(E expr, Value destination = {});
    std::optional<Value> sequencedCall(E expr, Value left);
    Value logical(E expr);
    Value unary(E expr, Value operand = {});
    Value memberAccess(E expr, Value* receiver = nullptr);
    std::optional<Value> methodAddress(E name, Ty expected = nullptr);
    Value convertMember(Value value, Ty to, const Token& at, bool explicitCast);
    Value call(E expr, Value destination = {});
    Value invoke(const Token& at, Ty signature, ir::Kind kind, Id id, const std::vector<Value>& args,
                 Value destination = {}, bool constructor = false);
    Callable select(const Token& name, std::span<const Value> args, const std::vector<Callable>& group,
                    Value receiver = {});
    Callable requireSelected(const Token& name, Callable target, Ty owner, Access access);
    Callable memberTarget(const Token& name, Ty owner, Function* fn, Base& subobject);
    std::pair<Callable, Base> importedTarget(Value receiver, const Token& name, std::span<const Value> args,
                                             const std::vector<TemplateArgument>* explicitArgs = nullptr);
    Value invokeSelected(Callable target, const Token& name, std::vector<Value> args, Value destination,
                         bool dispatch);
    Value eval(E expr);
    Ty deducedClass(E e);
    Value evaluate(E expr);
    Ty typeOf(E expr);
    Value rvalue(E expr) { return read(eval(expr), expr->token); }

    bool open() const { return f.blocks[block].end.kind == ir::End::missing; }
    void go(Id to) {
        if (open()) f.jump(block, to);
    }
    void emit(S stmt);
    void scoped(S stmt);
    void loop(S stmt);
    void range(S stmt);
    void decompose(const Variable& var);
    std::vector<BindingPath> bindingPaths(const Variable& var, Ty type, bool lvalue);
    Value projectBinding(const BindingPath& path, Value object);
    Value getBinding(const BindingAccessor& accessor, Value object, const Token& name, bool permanent);
    void initializeBindings(const Variable& var);
    void switchStatement(S stmt);
    void exit(E expr, const Token& token);

  public:
    Generator(Translation& tx, std::string name, Ty result)
        : tx(tx), unit(tx.unit), t(unit.types),
          f(std::move(name), result->object() || result->undeduced() ? ir::Type::unit : wordType(result)),
          result(result) {}
    ir::Function body(Function& syntax);
    void initializeStaticImage(Index start, const Variable& var, Ty type);
    void initializeGlobal(const Variable& var);
    void staticAddresses(const Variable& var, std::size_t first);
    void finishInitializer();
};

} // namespace advcc::cpp
