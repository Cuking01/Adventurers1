#include "template_object.hpp"
#include "explicit_object.hpp"
#include "comparison.hpp"
#include "array_init.hpp"
#include "bindings.hpp"
#include "numeric.hpp"
#include "opcodes.hpp"
#include "overload.hpp"
#include "parser.hpp"
#include "union_members.hpp"

#include <algorithm>
#include <set>
#include <span>
#include <utility>

namespace advcc::cpp {
namespace {
// All automatic storage belongs to one evaluation. Indices survive growth
// of the cell arena. Frozen views point into immutable tables or literals.
// A type-only operand (e.g. sizeof) requires neither form of storage.
// Only a complete prvalue can donate its storage. An xvalue, such as
// std::move(local), still aliases its original object.
enum class Category { lvalue, temporary, xvalue };
// A pointer to a field still needs its enclosing union choices after
// subscripting, reference binding or relocation of a temporary. Offsets
// are relative, so moving the complete object preserves the path.
struct UnionView {
    const Record& owner;
    const Field& field;
    E access{}; // expression naming this field, used only for direct assignment
    const UnionView* outer{};
    Index displacement{};
};

struct Place {
    Ty type{};
    Index first = none;
    std::span<const Word> frozen{};
    Category category = Category::lvalue;
    // An alias returned by a call may outlive the call but not the
    // full-expression containing its temporary receiver or argument.
    bool temporaryReference = false;
    Index lifetime = none;
    Index address = 0;   // address of an element, preserving its array bounds
    Ty declared{};       // unparenthesized decltype of a name or member
    bool viaReference{}; // reached through a pointer, closure or tuple-like object
    // Aliasing through const T& changes the view, not the original object.
    // Conversely const_cast cannot make genuinely const storage writable.
    bool constObject{};
    // A base view loses the array bounds of the complete object. Remember
    // its cursor so a checked downcast can restore the original position.
    Index complete{};
    Index baseOffset{};
    bool overlappingMember{};
    // Frozen subobjects retain the identity of their storage. Their ranges
    // may refer to a global constant or the same literal in a later evaluation.
    const std::string* symbol{};
    E literal{};
    const ConstantObject* image{};
    Index frozenOffset{};
    const Variable* declaration{};
    bool inactive{}; // already inactive when the pointer to a frozen field was formed
    const UnionView* view{};
    Index displacement{};
    // Functions have static identity, but no cells in the data arena.
    Word function{};
    BitField bits{};
    bool conditionalField{};
    // A local from the surrounding runtime function can bind to a reference
    // without reading it. No storage or constant address is available here.
    bool runtimeLocal{};
    bool promotesToInt() const {
        return bits && !conditionalField && bits.width < 64 && type->tag == Tag::UInt;
    }
    bool frozenMutable(Index i = 0) const {
        return image && !image->mutableCells.empty() && (image->mutableCells[frozenOffset + i] & bits.mask());
    }
};

// Only the evaluator knows these handles. The VM never sees a pointer into
// this arena. A single object has an implicit one-element range.
struct Cursor {
    Place owner;
    Index index = 0;
    bool elements = false;
    Index next = 0; // one-based list of cursors into the same complete object
    Index count() const { return elements ? owner.type->count : 1; }
};

struct Lifetime {
    Ty type{};
    Index first{};
    bool alive = true;
    bool bound = false;
    Index cursors = 0;
    // A braced aggregate can keep directly bound temporary objects alive.
    // Each has a unique owner. Copying a reference copies no lifetime edges.
    Index child = none, sibling = none;
    bool immutableView = false; // the owning reference is read-only
    void release(std::vector<Lifetime>& lives) {
        while (child != none) {
            auto& object = lives[child];
            child = object.sibling;
            object.alive = false;
            object.release(lives);
        }
    }
    void end(std::vector<Lifetime>& lives) {
        alive = false;
        release(lives);
    }
};

struct Argument {
    Literal value{};
    Place place{};
    E listSource{};
    BracedElements elements{};
    bool nullConstant{}; // only an integer literal written as zero
    Ty type() const { return place.type ? place.type : value.type; }
    bool lvalue() const { return place.type && place.category == Category::lvalue; }
    bool xvalue() const { return place.type && place.category == Category::xvalue; }
};

Argument functionValue(Literal pointer) {
    Place place{pointer.type->sub};
    place.function = pointer.bits;
    return {pointer, place};
}

struct Local {
    std::string_view name;
    Place place;
};

// Static objects can own backing arrays and directly bound temporaries
// of their subobjects. This permission follows initialization,
// never the evaluation of an arbitrary expression or function argument.
struct Initialization {
    bool zero = true;
    bool staticStorage = false;
    bool extendReferences = false;
    bool staticReference = false;
};

struct Frame {
    const Function* active{};
    std::vector<Local> locals;
    Place self;
    std::vector<Place> borrowed;
    std::vector<Index> owned;
    Index firstLocal = 0;
    bool canReturnAddress() const {
        auto result = active->type->sub;
        return result->reference() || result->pointer() || result->tag == Tag::Auto || result->needsLookup();
    }
    Ty staticContext{};
    Ty context() const { return self.type ? self.type : staticContext; }
    std::optional<Argument> result;
    Ty exactResult{};

    Place lookup(std::string_view name) const {
        for (auto i = locals.rbegin(); i != locals.rend(); ++i)
            if (i->name == name) return i->place;
        return {};
    }

    struct Scope {
        Frame& frame;
        std::vector<Lifetime>& lives;
        bool function = false;
        std::size_t start = frame.locals.size();
        std::size_t mark = frame.owned.size();
        ~Scope() {
            frame.locals.resize(start);
            // Return conversion and by-value copy run before scope exit.
            if (frame.result && !function) return;
            for (auto i = mark; i < frame.owned.size(); ++i)
                lives[frame.owned[i]].end(lives);
            frame.owned.resize(mark);
        }
    };
};

enum class Flow { normal, stop, next, ret };

bool dereferencesThis(E e) {
    return e->form == Form::unary && e->token.text == "*" && e->args.front()->form == Form::name &&
           e->args.front()->token.text == "this";
}

bool pending(E e) {
    return e->pendingTemplate || pendingTypes(e->arguments) || (e->type && e->type->needsLookup());
}

bool tupleRecord(const Record& rec) {
    return rec.primary == "std::tuple" || rec.primary == "std::pair";
}

E delegation(const Function& ctor) {
    for (auto& [name, init] : ctor.members)
        if (name.text == ctor.owner->name) {
            if (ctor.members.size() != 1) fail(name, "delegation must be the only member initializer");
            return init;
        }
    return nullptr;
}

bool returnsValue(S body) {
    if (body->kind == Stmt::ret) return body->expr != nullptr;
    // A discarded compile-time branch does not contribute to deduction.
    if (body->compileTime || body->ifConsteval) return false;
    return std::ranges::any_of(body->body, returnsValue);
}

// Members and bases are initialized recursively by construct/transfer. Only
// non-virtual objects without user-defined destruction have arena storage.
bool supportedClass(const Record& record) {
    return record.virtuals.empty() && !record.destructor && !record.lambda;
}

struct Target {
    const Function* fn{};
    Place self{};
    bool accessChecked{}; // using-declaration or a previously formed pointer
};

ArgumentType argumentType(const Argument& arg) {
    return {arg.type(), arg.lvalue(), arg.nullConstant, arg.elements};
}

void saveObject(Unit& unit, const Token& name, ConstantObject image) {
    if (unit.constantCells + image.cells.size() > 1'000'000) fail(name, "excessive constant object storage");
    unit.constantCells += image.cells.size();
    if (!unit.constantObjects.emplace(name.text, std::move(image)).second)
        fail(name, "redefinition of constexpr object");
}

class Evaluator {
    Unit& unit;
    Types& t;
    unsigned remaining = 100'000;
    unsigned depth = 0;
    enum class Borrow { none, capture, element, pointer };
    struct Cell {
        Word bits{};
        // Track uninitialized neighbours independently inside a packed cell.
        Word missing{};
        Borrow borrow{}; // evaluator-only handle, never serialized
        Cell(Word bits = 0, bool initialized = false, Borrow borrow = Borrow::none)
            : bits(bits), missing(initialized ? 0 : ~Word{}), borrow(borrow) {}

        static Cell scalar(Literal value) {
            return {value.bits, true,
                    value.type->dataPointer() && value.bits ? Borrow::pointer : Borrow::none};
        }
    };
    std::vector<Cell> cells;
    void writeScalar(Place target, Literal value) {
        auto& cell = cells[target.first];
        if (!target.bits) {
            cell = Cell::scalar(value);
            return;
        }
        cell.bits = target.bits.insert(cell.bits, value.bits);
        cell.missing &= ~target.bits.mask();
    }
    ActiveMembers activeMembers;
    std::deque<UnionView> views;
    bool active(const Place& place) const;
    void select(Index first, const Record& owner, const Field* member, const Token& at);
    void activate(Place place, E lhs, const Token& at);
    void copyMembers(ActiveMembers& target, Index first, const Place& src, Index width, const Token& at);
    std::unordered_map<E, ConstantObject> strings;
    std::unordered_map<std::string, Literal> integralGlobals;
    std::vector<Cursor> pointers;
    std::vector<Lifetime> lives;
    std::vector<Index> temporaries;
    std::vector<std::pair<Index, const Function*>> delegating;

    struct Expression {
        Evaluator& ev;
        std::size_t start = ev.temporaries.size();
        ~Expression() {
            for (auto i = start; i < ev.temporaries.size(); ++i) {
                auto& life = ev.lives[ev.temporaries[i]];
                if (!life.bound) life.end(ev.lives);
            }
            ev.temporaries.resize(start);
        }
    };

    void own(Frame& frame, Index lifetime) {
        if (lifetime == none || lives[lifetime].bound) return;
        lives[lifetime].bound = true;
        frame.owned.push_back(lifetime);
    }
    void own(Frame& frame, Place place) { own(frame, place.lifetime); }

    // Charge storage as well as expressions. In particular a loop declaring
    // large arrays cannot exceed the budget even if it never reads them.
    void charge(const Token& at, std::size_t count = 1) {
        if (count > remaining) fail(at, "constant expression exceeded evaluation step limit");
        remaining -= static_cast<unsigned>(count);
    }
    struct Step {
        Evaluator& evaluator;
        // Nesting and total work are independent. An active invocation
        // keeps more host state than a scalar expression, even when its
        // callee only executes one statement.
        static constexpr unsigned limit = 512;
        static constexpr unsigned operation = 2, call = 2, invocation = 2, initialization = 3, range = 4;
        unsigned weight;
        Step(Evaluator& ev, const Token& at, unsigned weight = 1) : evaluator(ev), weight(weight) {
            ev.charge(at);
            if (weight > limit - ev.depth) fail(at, "constant expression is too deep");
            ev.depth += weight;
        }
        ~Step() { evaluator.depth -= weight; }
    };

    bool truth(E e, Frame& frame, bool execute = true) {
        if (!execute && !substituting) return false;
        auto x = operand(e, frame, execute, t.boolean, true);
        if (!execute && !x.type->numeric() && !x.type->pointer() && !x.type->memberPointer() &&
            x.type != t.null)
            mismatch(e->token, "invalid contextual conversion to bool");
        return execute && cast(e->token, x, t.boolean).bits != 0;
    }

    Place storage(Ty type, const Token& at);
    Place string(E e);
    Place immutable(const std::string& key);
    Ty globalType(const Variable& var);
    Place namedStorage(const Variable& var);
    Place global(const std::string& name, Frame& frame, const Token& at, bool execute,
                 std::size_t through = 0);
    ConstantPointer freeze(Index slot, const Cell& cell, const Token& at);
    ConstantObject freezeObject(Place dest, const Token& at);
    Ty listDeduction(Ty type, E init, Frame& frame);
    Cell frozenCell(const Place& source, Index index, const Token& at);
    Index thaw(const ConstantPointer& address, const Token& at);
    Place part(Place base, Ty type, Index offset, const Token& at);
    Place completeObject(Place object, const Token& at);
    Place baseView(Place object, Ty type, Signed adjustment, const Token& at);
    Place element(Place base, Word index, const Token& at, bool addressable = false);
    Index remember(Cursor cursor, const Token& at);
    Index reference(Place object, const Token& at) {
        return object.address ? object.address : remember({object}, at);
    }
    const Cursor& cursor(Word handle, const Token& at) const;
    const Cursor& cursor(Literal ptr, const Token& at) const {
        if (!ptr.type->dataPointer()) fail(at, "expected a pointer in constant expression");
        return cursor(ptr.bits, at);
    }
    Literal pointer(Place object, const Token& at, bool execute, bool elements = false);
    Place dereference(Literal ptr, const Token& at, bool execute);
    Literal pointerArithmetic(const Token& at, Literal a, Literal b, bool execute);
    Literal cast(const Token& at, Literal value, Ty type, const Frame* frame = nullptr);
    Literal arrow(E object, const Token& at, Frame& frame, bool execute);
    Place receiver(E member, Frame& frame, bool execute);
    enum class Slice { reference, copy, assignment };
    Argument asBase(Argument value, Ty target, const Frame& frame, const Token& at, Slice mode);
    Place dataOwner(Place object, const Token& at);
    Place field(Place base, std::string_view name, Frame& frame, const Token& at, bool execute,
                E access = nullptr);
    const LexicalType* uncaptured(const Frame& frame, const Token& name) const;
    Place captureThis(Frame& frame, const Token& at, bool execute);
    Place requireThis(Frame& frame, const Token& at, bool execute);
    Place closure(E expr, Frame& frame, bool execute);
    ArgumentType singleArgument(E init, Frame& frame);
    void construct(Place dest, E init, Frame& frame, const Token& at, Initialization mode);
    void constructorBody(Place dest, Frame& frame, const Token& at, const Function& ctor, bool zero);
    void constructWith(Place dest, const Frame& caller, const Token& at, const Function& ctor,
                       const std::vector<Argument>& args, bool zero);
    void initializePadding(Place dest, const Record& record, const Token& at);
    void members(Place dest, E init, Frame& frame, const Token& at, Initialization mode,
                 const Function* ctor);
    Argument invokeConversion(Argument value, const Function& conversion, const Frame& frame, const Token& at,
                              bool execute);
    Argument convertRecord(Argument value, const Frame& frame, const Token& at, bool execute, Ty target,
                           bool allowExplicit);
    Place address(E e, Frame& frame, bool execute);
    Literal read(Place src, const Token& at, bool execute);
    Literal scalar(Argument arg, const Token& at, bool execute);
    Argument converted(Argument value, const Frame& frame, const Token& at, bool execute, Ty target,
                       bool allowExplicit = false);
    Literal operand(E e, Frame& frame, bool execute, Ty target = nullptr, bool allowExplicit = false);
    const Function& constructor(const Record& record, const Token& at, const std::vector<Argument>& args);
    void transferCells(Place dest, Place src, const Token& at, bool elide = false);
    void transferMembers(Place dest, Place src, const Record& rec, const Function* operation, const Token& at,
                         bool assign);
    void relocate(Place dest, Place source, Index width, const Token& at);
    void transfer(Place dest, Argument source, const Token& at, const Frame& caller, bool assign = false,
                  bool direct = false);
    Place byValue(Ty type, Argument source, const Token& at, const Frame& caller);
    void persistTemporary(Index lifetime, bool immutableView, const Token& at);
    void initializeReference(Place dest, E init, Frame& frame, const Token& at, Initialization mode);
    void initialize(Place dest, E init, Frame& frame, const Token& at, Initialization mode = {});
    void declare(const Variable& var, Frame& frame);
    Argument capture(Place place, const Token& at, bool execute);
    Argument callShape(E e, Frame& frame);
    Argument listArgument(E e, Ty param, Frame& frame, bool extend = false);
    Argument argument(E e, Frame& frame, bool execute, Ty callbackType = nullptr);
    Argument memberValue(E e, Frame& frame, bool execute, Ty callbackType = nullptr);
    template <class Select>
    std::vector<Argument> arguments(std::span<const E> expressions, Frame& frame, bool execute,
                                    const Function*& selected, Select select, std::size_t prefix = 0);
    void bind(Frame& frame, const Variable& param, Argument arg, const Frame& caller);
    void decompose(Frame& frame, const Variable& var, Argument source, bool execute = true,
                   std::string_view projected = {});
    Argument iteratorValue(Place source, const RangeAccess& access, Frame& frame, const Token& name,
                           bool first, bool execute);
    Argument probeRange(S stmt, Frame& frame);
    Argument returnedReference(const Frame& frame, Ty type, const Token& name);
    // Expression mismatches in an immediate context discard a candidate.
    // Keep syntax errors, compiler limits and nested definitions as errors.
    bool substituting{};
    [[noreturn]] void mismatch(const Token& at, std::string message) const {
        rejectOperand(substituting, at, std::move(message));
    }
    struct DefinitionScope {
        bool& flag;
        bool old = std::exchange(flag, false);
        ~DefinitionScope() { flag = old; }
    };
    Ty addressResult(Function& fn) {
        // A trailing return type uses only the signature. An auto return
        // type instantiates the body, outside the immediate context.
        if (!fn.type->sub->undeduced()) return probeResult(fn);
        DefinitionScope guard{substituting};
        Parser::completeBody(unit, fn);
        return probeResult(fn);
    }
    std::map<const Function*, Ty> probing;
    Ty probeResult(const Function& fn);
    Ty expressionType(E e, const Argument& value) {
        if (!e->parenthesized && (e->form == Form::name || e->form == Form::member))
            return value.place.declared ? value.place.declared : value.type();
        if (value.lvalue() || value.xvalue()) return t.reference(value.type(), value.xvalue());
        return value.type();
    }
    TypeContext typeContext(Frame& frame) {
        return {unit,
                [this, &frame](E e) { return expressionType(e, argument(e, frame, false)); },
                {},
                substituting};
    }
    Expr resolved(E e, Frame& frame) {
        // Parser nodes may also be inspected by a different evaluation or
        // the generator. Resolve only the current use in its lexical frame.
        Expr copy = *e;
        auto context = typeContext(frame);
        context.resolve(copy);
        copy.type = context.resolve(copy.type, copy.token);
        return copy;
    }
    Argument subscript(E e, Frame& frame, bool execute);
    Place memberOwner(Place object, std::string_view name, const Frame& frame, const Token& at, bool method);
    Place methodOwner(Place object, const Token& method, const Frame& frame) {
        return memberOwner(object, method.text, frame, method, true);
    }
    Argument invokeOperator(Function* fn, Base part, const Token& name, std::vector<Argument>& args,
                            Frame& frame, bool execute);
    std::optional<Argument> overloaded(const Token& at, std::string symbol, Argument first,
                                       std::vector<Argument> rest, Frame& frame, bool execute,
                                       E source = nullptr);

    Literal binary(const Token& at, Literal a, Literal b, bool execute);
    Argument operation(E e, Frame& frame, bool execute, Ty callbackType);
    std::optional<Literal> callback(E source, Frame& frame, Ty expected = nullptr);
    Literal closurePointer(Ty closure, Ty target, const Frame& frame, const Token& at);
    void checkArgument(const Argument& arg, Ty parameter, const Frame& frame, const Token& at);
    std::optional<Literal> methodAddress(E source, Frame& frame, Ty expected = nullptr);
    Argument projected(E e, Frame& frame, bool execute, Target* target = nullptr);
    Argument probeValue(Ty result);
    enum class ConstructionSite { expression, singleNew, arrayElement };
    void checkConstruction(E e, Frame& frame, ConstructionSite site = ConstructionSite::expression);
    Literal probeStorage(E e, Frame& frame);
    Argument modify(E e, Frame& frame, bool execute);
    Argument call(E e, Frame& frame, bool execute);
    Argument invoke(Target target, const Frame& frame, const Token& name, const std::vector<Argument>& args,
                    bool execute);
    Argument conditional(E e, Frame& frame, bool execute);
    void specializations(std::vector<Function*>& candidates, Token name, const std::vector<Argument>& args,
                         const std::vector<TemplateArgument>& explicitArgs = {},
                         const ImportedFunctions* visible = nullptr);
    Target select(E callee, const std::vector<Argument>& args, Place self, const Frame& frame);
    std::vector<Function*> freeFunctions(const Token& name, const std::vector<Argument>& args,
                                         E source = nullptr);
    const Function& choose(const Token& at, const std::vector<Function*>& candidates,
                           const std::vector<Argument>& args, Place self);
    void enter(Frame& child, const Frame& caller, const Token& at, const Function& fn,
               const std::vector<Argument>& args, bool accessChecked = false);

    // Unevaluated operands need a type without reads, writes or a function call.
    Literal expr(E e, Frame& frame, bool execute = true);
    // Keep expression and statement scratch space off the common
    // recursive paths, even in optimized builds.
#if defined(_MSC_VER)
#define ADVCC_NOINLINE __declspec(noinline)
#elif defined(__GNUC__)
#define ADVCC_NOINLINE [[gnu::noinline]]
#else
#define ADVCC_NOINLINE
#endif
    ADVCC_NOINLINE Argument resolvedArgument(E e, Frame& frame, bool execute, Ty callbackType);
    ADVCC_NOINLINE Argument materializeArgument(E e, Frame& frame, bool execute, Ty callbackType);
    ADVCC_NOINLINE void returnValue(S s, Frame& frame);
    ADVCC_NOINLINE Flow range(S s, Frame& frame);
#undef ADVCC_NOINLINE
    Flow statement(S s, Frame& frame);
    Flow switchBody(S body, Frame& frame, Literal key);

  public:
    explicit Evaluator(Unit& unit, bool substituting = false)
        : unit(unit), t(unit.types), substituting(substituting) {}

    ArgumentType initializer(E item) {
        Frame frame;
        return argumentType(argument(item, frame, false));
    }

    bool convertsClosure(Ty closure, Ty target, const Function* active, Ty context) {
        Frame frame;
        frame.staticContext = context;
        frame.active = active;
        try {
            (void)closurePointer(closure, target, frame, unit.record(closure).name);
            return true;
        } catch (const SubstitutionFailure&) {
            return false;
        }
    }

    Literal asTemplateArgument(E expr, Ty context, Ty expected) {
        Frame frame;
        frame.staticContext = context;
        auto value = argument(expr, frame, true);
        const auto& at = expr->token;
        if (expected && expected->deducedClass()) {
            // A placeholder such as template<Text Key> deduces Text<N>
            // from the undecayed argument, including a string's bound.
            Expr shape{Form::construct, {TokenKind::symbol, "(", at.location}, {expr}, expected};
            expected = Parser::deduceClass(unit, &shape, {argumentType(value)});
        }
        if (expected && expected->tag == Tag::Record && t.plain(value.type()) != t.plain(expected)) {
            if (!unit.base(value.type(), expected) &&
                !recordConversion(unit, argumentType(value), expected, false))
                fail(at, "mismatched structural template argument");
            // Copy-initialize the parameter object. An explicit constructor
            // is not a candidate, and the source is evaluated only once.
            value = converted(value, frame, at, true, expected);
        }
        if (value.type()->tag != Tag::Record) {
            auto result = scalar(converted(value, frame, at, true, nullptr), at, true);
            if (result.type->dataPointer() && result.bits)
                fail(at, "non-null pointer cannot escape constant evaluation");
            return result;
        }
        auto type = t.plain(value.type());
        // Substituting an existing template parameter object into another
        // template-id preserves its identity. In particular, deducing f(K<P>)
        // must not call a user copy constructor to form K<P> again. Other
        // constant lvalues still undergo the normal copy-initialization.
        if (expr->form == Form::name) {
            auto known = unit.templateObjects.find(at.text);
            if (known != unit.templateObjects.end() &&
                t.plain(unit.globals.at(known->second).type) == type)
                return {type, known->second};
        }
        checkStructuralType(unit, type, at);
        auto image = freezeObject(byValue(type, value, at, frame), at);
        if (!image.pointers.empty() || !image.members.empty())
            fail(at, "unsupported structural template argument representation");
        image.type = t.qualified(type);
        auto key = structuralName(unit, image, at);
        if (auto it = unit.templateObjects.find(key); it != unit.templateObjects.end())
            return {type, it->second};
        auto index = Word(unit.globals.size());
        auto name = at;
        name.kind = TokenKind::identifier;
        name.text = key;
        Flags flags;
        flags.constant = true;
        flags.inlined = true;
        unit.globals.emplace_back(name, image.type, nullptr, flags);
        unit.names.insert(key);
        saveObject(unit, name, std::move(image));
        unit.templateObjects.emplace(std::move(key), index);
        return {type, index};
    }
    Literal run(E e, Ty context = nullptr, const Function* active = nullptr, Ty target = nullptr,
                bool allowExplicit = false) {
        Frame frame;
        frame.staticContext = context;
        frame.active = active;
        auto value = operand(e, frame, true, target, allowExplicit);
        if (target && target->memberPointer()) return cast(e->token, value, target, &frame);
        if (value.type->dataPointer() && value.bits) {
            if (target && t.plain(target) == t.boolean) return cast(e->token, value, t.boolean);
            fail(e->token, "non-null pointer cannot escape constant evaluation");
        }
        return value;
    }
    Ty resolve(Ty type, const Token& at, Ty context) {
        Frame frame;
        frame.staticContext = context;
        return typeContext(frame).resolve(type, at);
    }
    ConstantObject object(Variable& var, const Function* active = nullptr, Ty context = nullptr);
};

Place Evaluator::storage(Ty type, const Token& at) {
    auto n = unit.cells(type, at.location);
    charge(at, n);
    auto start = Index(cells.size());
    cells.resize(cells.size() + n);
    Place result{type, start};
    result.constObject = readOnly(type);
    result.lifetime = Index(lives.size());
    temporaries.push_back(result.lifetime);
    lives.push_back({type, start});
    return result;
}

Place Evaluator::string(E e) {
    auto it = strings.find(e);
    if (it == strings.end()) {
        charge(e->token, e->token.text.size());
        auto data = decodeLiteral(e->token);
        data.push_back(0);
        auto type = t.array(t.qualified(t.character), Index(data.size()));
        it = strings.emplace(e, ConstantObject{type, std::move(data)}).first;
    }
    Place place{it->second.type, none, it->second.cells};
    place.literal = e;
    place.constObject = true;
    return place;
}

Place Evaluator::immutable(const std::string& key) {
    Place place;
    if (auto it = unit.constants.find(key); it != unit.constants.end()) {
        place = {t.qualified(it->second.type), none, {&it->second.bits, 1}};
        place.symbol = &it->first;
    } else {
        auto& image = *unit.constantObjects.find(key);
        place = {image.second.type, none, image.second.cells};
        place.symbol = &image.first;
        place.image = &image.second;
    }
    place.constObject = true;
    return place;
}

ConstantPointer Evaluator::freeze(Index slot, const Cell& cell, const Token& at) {
    auto handle = cell.bits;
    if (!handle || handle > pointers.size()) fail(at, "invalid constant pointer");
    const auto& value = pointers[handle - 1];
    const auto& object = value.owner;
    // A lexical constexpr local may have a frozen value but still has
    // automatic storage. Only a static object can be named in the image.
    if (!object.literal && !object.declaration &&
        (!object.symbol || object.symbol->starts_with("$constant") ||
         std::ranges::none_of(unit.globals,
                              [&](const auto& var) { return var.name.text == *object.symbol; }))) {
        if (cell.borrow == Borrow::capture) fail(at, "reference capture cannot escape constant evaluation");
        if (cell.borrow == Borrow::element) fail(at, "reference element cannot escape constant evaluation");
        fail(at, "non-null pointer cannot escape constant evaluation");
    }
    // Taking a member address does not read it. An immutable object
    // cannot later change alternatives, so a single bit survives thawing.
    auto range = [&](const Cursor& cursor) -> ConstantRange {
        auto& owner = cursor.owner;
        return {owner.type, owner.frozenOffset, cursor.index, cursor.elements, owner.image && !active(owner)};
    };
    ConstantPointer result{slot, object.symbol, object.literal, range(value)};
    result.declaration = object.declaration;
    if (object.complete) result.complete = range(cursor(object.complete, at));
    return result;
}

Index Evaluator::thaw(const ConstantPointer& address, const Token& at) {
    auto root = address.literal       ? string(address.literal)
                : address.declaration ? namedStorage(*address.declaration)
                                      : immutable(*address.name);
    auto range = [&](const ConstantRange& r) -> Cursor {
        auto place = part(root, r.type, r.offset, at);
        place.inactive = r.inactive;
        return {place, r.index, r.elements};
    };
    auto value = range(address.range);
    if (address.complete.type) {
        auto complete = range(address.complete);
        auto offset = address.complete.offset;
        if (complete.elements) offset += complete.index * unit.cells(complete.owner.type->sub, at.location);
        value.owner.complete = remember(complete, at);
        value.owner.baseOffset = address.range.offset - offset;
    }
    return remember(value, at);
}

Evaluator::Cell Evaluator::frozenCell(const Place& source, Index index, const Token& at) {
    if (source.frozenMutable(index)) fail(at, "read of mutable member outside its constant evaluation");
    if (source.image && !source.image->pointers.empty()) {
        const auto& pointers = source.image->pointers;
        auto slot = source.frozenOffset + index;
        auto it = std::ranges::lower_bound(pointers, slot, {}, &ConstantPointer::slot);
        if (it != pointers.end() && it->slot == slot) return {thaw(*it, at), true, Borrow::pointer};
    }
    return {source.frozen[index], true};
}

bool Evaluator::active(const Place& place) const {
    if (place.inactive) return false;
    if (!place.view) return true;
    if (place.first == none && !place.image) return false;
    const auto& selected = place.image ? place.image->members : activeMembers;
    auto slot = (place.image ? place.frozenOffset : place.first) - place.displacement;
    for (auto view = place.view; view; view = view->outer) {
        auto it = selected.find({slot, view->owner.depth});
        if (it == selected.end() || it->second != &view->field) return false;
        if (view->outer) slot -= view->displacement;
    }
    return true;
}

// Discard choices inside a replaced subobject. Unions enclosing it may
// begin at exactly the same address and must keep their own active member.
void forgetMembers(ActiveMembers& members, Index first, Index width, Index depth) {
    auto it = members.lower_bound({first, 0});
    while (it != members.end() && it->first.first - first < width) {
        if (it->first.second <= depth)
            it = members.erase(it);
        else
            ++it;
    }
}

void Evaluator::select(Index first, const Record& owner, const Field* field, const Token& at) {
    charge(at, owner.size);
    forgetMembers(activeMembers, first, owner.size, owner.depth);
    Index width = 0;
    if (field) {
        activeMembers.emplace(std::pair{first, owner.depth}, field);
        width = unit.cells(field->var.type, at.location);
    }
    // Old values, pointers and callbacks do not survive a switch. The
    // selected words need initialization, unused tail words are padding.
    std::fill_n(cells.begin() + first, width, Cell{});
    std::fill_n(cells.begin() + first + width, owner.size - width, Cell{0, true});
    if (field && field->var.bits) cells[first].missing = field->var.bits.mask();
}

void Evaluator::activate(Place place, E lhs, const Token& at) {
    // Only an assignment naming the variant member can start its lifetime.
    // A stale alias still refers to the old, inactive alternative.
    auto named = [&](E access) {
        auto expr = lhs;
        while (expr->form == Form::member || expr->form == Form::index) {
            if (expr == access) return true;
            expr = expr->args.front();
        }
        return expr->form == Form::name && expr == access;
    };
    auto visit = [&](auto&& self, const UnionView& view, Index slot) -> void {
        if (view.outer) self(self, *view.outer, slot - view.displacement);
        auto it = activeMembers.find({slot, view.owner.depth});
        if (it != activeMembers.end() && it->second == &view.field) return;
        if (!named(view.access)) fail(at, "assignment through inactive union member");
        if (!implicitUnionLifetime(unit, view.field.var.type, view.owner.type))
            fail(at, "inactive union member requires explicit construction");
        select(slot, view.owner, &view.field, at);
    };
    visit(visit, *place.view, place.first - place.displacement);
}

void Evaluator::copyMembers(ActiveMembers& target, Index first, const Place& src, Index width,
                            const Token& at) {
    const auto& source = src.image ? src.image->members : activeMembers;
    if (source.empty() && target.empty()) return;
    auto start = src.image ? src.frozenOffset : src.first;
    if (&source == &target && start == first) return;
    auto type = src.type;
    while (type->tag == Tag::Array)
        type = type->sub;
    if (type->tag != Tag::Record) return;
    auto depth = unit.record(type).depth;
    // An assignment either refers to the very same object (above) or to
    // disjoint storage. Freeze/thaw copies also cross distinct maps.
    forgetMembers(target, first, width, depth);
    auto it = source.lower_bound({start, 0});
    for (; it != source.end() && it->first.first - start < width; ++it) {
        charge(at);
        auto [slot, level] = it->first;
        if (level <= depth) target.emplace(std::pair{first + (slot - start), level}, it->second);
    }
}

Place Evaluator::part(Place base, Ty type, Index offset, const Token& at) {
    auto width = unit.cells(type, at.location);
    auto extent = unit.cells(base.type, at.location);
    if (offset > extent || width > extent - offset) fail(at, "subobject exceeds its enclosing object");
    Place result{type};
    if (base.first != none)
        result.first = base.first + offset;
    else if (!base.frozen.empty() || base.declaration) {
        if (!base.frozen.empty()) result.frozen = base.frozen.subspan(offset, width);
        result.declaration = base.declaration;
        result.symbol = base.symbol;
        result.literal = base.literal;
        result.image = base.image;
        result.frozenOffset = base.frozenOffset + offset;
    }
    if (base.category != Category::lvalue) result.category = Category::xvalue;
    result.inactive = base.inactive;
    result.view = base.view;
    result.displacement = base.displacement + offset;
    result.temporaryReference = base.temporaryReference;
    result.viaReference = base.viaReference;
    result.constObject = base.constObject;
    result.lifetime = base.lifetime;
    result.runtimeLocal = base.runtimeLocal;
    return result;
}

Place Evaluator::completeObject(Place object, const Token& at) {
    if (!object.complete) return object;
    auto origin = cursor(object.complete, at);
    auto root = origin.elements ? element(origin.owner, origin.index, at) : origin.owner;
    root.address = object.complete;
    root.category = object.category;
    root.viaReference = object.viaReference;
    root.temporaryReference = object.temporaryReference;
    return root;
}

Place Evaluator::baseView(Place object, Ty type, Signed adjustment, const Token& at) {
    if (object.type->name == type->name && !adjustment) {
        object.type = type;
        return object;
    }
    if (object.first == none && object.frozen.empty() && !object.declaration) {
        Place view{type};
        view.category = object.category;
        view.runtimeLocal = object.runtimeLocal;
        return view; // type probe
    }
    auto root = completeObject(object, at);
    auto offset = Signed(object.baseOffset) + adjustment;
    // The bytes of an unrelated object or a sibling base cannot serve as
    // a derived object just because they contain enough cells.
    auto contains = [&](auto&& visit, Ty current, Index pos) -> bool {
        charge(at);
        if (current->name == type->name) return !pos;
        for (auto& b : unit.record(current).bases) {
            if (b.offset <= pos && visit(visit, b.type, pos - b.offset)) return true;
        }
        return false;
    };
    if (offset < 0 || offset >= none || !contains(contains, root.type, Index(offset)))
        fail(at, "invalid base subobject in constant expression");
    if (root.type->name == type->name) {
        root.type = type;
        return root;
    }
    auto view = part(root, type, Index(offset), at);
    view.complete = reference(root, at);
    view.baseOffset = Index(offset);
    return view;
}

Place Evaluator::element(Place base, Word index, const Token& at, bool addressable) {
    if (base.type->tag != Tag::Array) fail(at, "constant subscript requires an array");
    if (index >= base.type->count) fail(at, "array subscript out of bounds in constant expression");
    auto stride = unit.cells(base.type->sub, at.location);
    auto result = part(base, base.type->sub, Index(index * stride), at);
    if (addressable) result.address = remember({base, Index(index), true}, at);
    return result;
}

Index Evaluator::remember(Cursor value, const Token& at) {
    if (value.owner.lifetime == none && value.owner.frozen.empty() && !value.owner.declaration)
        fail(at, "address of non-constant object in constant expression");
    charge(at);
    if (value.owner.lifetime != none) {
        auto& life = lives[value.owner.lifetime];
        if (!life.alive) fail(at, "dangling pointer in constant expression");
        value.next = life.cursors;
        life.cursors = Index(pointers.size()) + 1;
    }
    pointers.push_back(value);
    return Index(pointers.size());
}

const Cursor& Evaluator::cursor(Word handle, const Token& at) const {
    if (!handle || handle > pointers.size()) fail(at, "invalid or null pointer in constant expression");
    auto& value = pointers[handle - 1];
    auto lifetime = value.owner.lifetime;
    if (lifetime != none && !lives[lifetime].alive) fail(at, "dangling pointer in constant expression");
    return value;
}

Literal Evaluator::pointer(Place object, const Token& at, bool execute, bool elements) {
    if (object.bits) mismatch(at, "cannot take address of a bit-field");
    auto type = elements ? object.type->sub : object.type;
    if (type->tag == Tag::Function) return read(object, at, execute);
    if (type->tag == Tag::Void) fail(at, "unsupported constexpr pointer target");
    auto result = t.pointer(type);
    if (!execute) return {result, 0};
    auto id = elements ? remember({object, 0, true}, at) : reference(object, at);
    return {result, id};
}

Place Evaluator::dereference(Literal ptr, const Token& at, bool execute) {
    if (ptr.type->functionPointer()) {
        if (execute && !ptr.bits) fail(at, "null function pointer in constant expression");
        return functionValue(ptr).place;
    }
    if (!ptr.type->dataPointer() || ptr.type->sub->tag == Tag::Void)
        mismatch(at, "expected a pointer in constant expression");
    if (!execute) return {ptr.type->sub};
    auto value = cursor(ptr, at);
    if (value.index >= value.count()) fail(at, "dereference of past-the-end pointer in constant expression");
    auto result = value.elements ? element(value.owner, value.index, at) : value.owner;
    result.type = ptr.type->sub;
    result.category = Category::lvalue;
    result.address = Index(ptr.bits);
    result.viaReference = true;
    if (result.lifetime != none && !lives[result.lifetime].bound) result.temporaryReference = true;
    return result;
}

Literal Evaluator::cast(const Token& at, Literal value, Ty type, const Frame* frame) {
    if (value.type->dataPointer() && value.bits) {
        if (at.text == "reinterpret_cast") fail(at, "reinterpret_cast in constant expression");
        (void)cursor(value, at);
    }
    if (type->memberPointer() && value.type->memberPointer()) {
        bool explicitCast = at.text == "static_cast" || at.text == "const_cast" || at.text == "(";
        auto delta =
            unit.memberAdjustment(value.type, type, at, explicitCast, frame ? frame->active : nullptr,
                                  frame ? frame->context() : nullptr);
        return {t.plain(type), value.bits ? value.bits + delta : 0};
    }
    if (type->pointer() && value.type->pointer()) {
        auto from = value.type->sub, to = type->sub;
        auto cv = qualification(t, from, to);
        if (!cv.safe) fail(at, "invalid constexpr pointer conversion");
        // Erasure changes the pointer type, not the addressed object.
        // Keep the cursor for identity comparisons and lifetime checks.
        if (cv.similar || (to->tag == Tag::Void && from->tag != Tag::Function))
            return {t.plain(type), value.bits};
        auto base = unit.base(from, to);
        bool reverse = !base && (at.text == "static_cast" || at.text == "(");
        if (reverse) base = unit.base(to, from);
        if (!base) fail(at, "invalid constexpr pointer conversion");
        if (base->offset == none) mismatch(at, "ambiguous base class");
        if (!unit.accessibleBase(reverse ? to : from, *base, frame ? frame->active : nullptr,
                                 frame ? frame->context() : nullptr))
            mismatch(at, "inaccessible base class");
        if (!value.bits) return {t.plain(type), 0};
        // A base subobject is its own one-element range, even when the
        // derived object was an element of a larger array.
        auto object = dereference(value, at, true);
        Signed delta = base->offset;
        return pointer(baseView(object, to, reverse ? -delta : delta, at), at, true);
    }
    return castConstant(t, at, value, type);
}

Literal Evaluator::pointerArithmetic(const Token& at, Literal a, Literal b, bool execute) {
    const auto& op = at.text;
    if (a.type->functionPointer() || b.type->functionPointer()) {
        if (op != "==" && op != "!=")
            mismatch(at, "invalid function pointer operands in constant expression");
        if (a.type != b.type && a.type != t.null && b.type != t.null)
            mismatch(at, "incompatible function pointers in constant expression");
        if (execute && a.bits && b.bits && a.bits != b.bits) {
            const auto& x = unit.symbolicFunction(a.bits, at);
            const auto& y = unit.symbolicFunction(b.bits, at);
            if (x.sameDeclaration(y)) return {t.boolean, op == "=="};
        }
        return {t.boolean, execute && ((a.bits == b.bits) == (op == "=="))};
    }
    if (op == "+" && a.type->integral()) std::swap(a, b);
    if (op == "+" || op == "-") {
        if (!a.type->pointer() || b.type == t.null) mismatch(at, "invalid pointer arithmetic");
        // Even an unevaluated or zero displacement requires a stride.
        if (!hasPointerStride(unit, a.type))
            mismatch(at, "pointer arithmetic requires a complete object type");
    }
    if ((op == "+" || op == "-") && a.type->pointer() && b.type->integral()) {
        if (!execute || !b.bits) return a;
        auto value = cursor(a, at);
        auto type = b.type->tag == Tag::Enum ? b.type->sub : b.type;
        bool negative = type->tag == Tag::Int && (b.bits >> 63);
        auto distance = negative ? Word{} - b.bits : b.bits;
        bool retreat = negative != (op == "-");
        if (distance > (retreat ? value.index : value.count() - value.index))
            fail(at, "pointer arithmetic out of bounds in constant expression");
        if (retreat)
            value.index -= Index(distance);
        else
            value.index += Index(distance);
        return {a.type, remember(value, at)};
    }

    bool equality = op == "==" || op == "!=";
    bool difference = op == "-";
    if ((!a.type->pointer() && a.type != t.null) || (!b.type->pointer() && b.type != t.null) ||
        (!equality && !difference && op != "<" && op != ">" && op != "<=" && op != ">="))
        mismatch(at, "invalid pointer operands in constant expression");
    if (a.type->pointer() && b.type->pointer() && t.plain(a.type->sub) != t.plain(b.type->sub))
        mismatch(at, "incompatible pointer types in constant expression");
    if (!execute) return {difference ? t.integer : t.boolean, 0};
    if (!a.bits || !b.bits) {
        if (a.bits) (void)cursor(a, at);
        if (b.bits) (void)cursor(b, at);
        if (equality) return {t.boolean, (a.bits == b.bits) == (op == "==")};
        if (difference && !a.bits && !b.bits && a.type->pointer() && b.type->pointer()) return {t.integer, 0};
        fail(at, "invalid null pointer comparison or difference in constant expression");
    }
    auto& x = cursor(a, at);
    auto& y = cursor(b, at);
    bool same = x.elements == y.elements && x.owner.first == y.owner.first &&
                x.owner.frozen.data() == y.owner.frozen.data() && x.count() == y.count() &&
                x.owner.symbol == y.owner.symbol && x.owner.frozenOffset == y.owner.frozenOffset;
    if (!same) {
        if (equality && x.index < x.count() && y.index < y.count()) return {t.boolean, op == "!="};
        fail(at, "constant pointer operation requires positions in the same array");
    }
    if (difference) return {t.integer, Word(x.index) - Word(y.index)};
    return binary(at, {t.natural, x.index}, {t.natural, y.index}, true);
}

Literal Evaluator::arrow(E object, const Token& at, Frame& frame, bool execute) {
    auto value = argument(object, frame, execute);
    if (value.type()->tag == Tag::Record) {
        // Each intermediate proxy is evaluated once and stays alive
        // through the full expression. Only member operator-> participates.
        std::set<Ty> seen;
        auto name = at;
        name.text = "operator->";
        Expr member{Form::member, name};
        member.member = name.text;
        do {
            if (!seen.insert(value.type()).second) mismatch(at, "recursive operator->");
            auto base = methodOwner(value.place, name, frame);
            if (!base.type) mismatch(at, "expected a pointer before '->'");
            value = invoke(select(&member, {}, base, frame), frame, name, {}, execute);
        } while (value.type()->tag == Tag::Record);
    }
    return scalar(converted(value, frame, at, execute, nullptr), at, execute);
}

Place Evaluator::receiver(E member, Frame& frame, bool execute) {
    auto object = member->args[0];
    auto base = member->token.text == "->"
                    ? dereference(arrow(object, member->token, frame, execute), member->token, execute)
                    : address(object, frame, execute);
    if (base.type->tag != Tag::Record) mismatch(member->token, "expected an object for member access");
    return base;
}

Place Evaluator::dataOwner(Place object, const Token& at) {
    if (unit.record(object.type).bases.empty()) return object;
    std::vector<Place> work{object};
    Place owner;
    while (!work.empty()) {
        charge(at);
        auto next = work.back();
        work.pop_back();
        auto& rec = unit.record(next.type);
        if (!rec.fields.empty()) {
            if (owner.type) fail(at, "structured binding members must come from one subobject");
            owner = next;
        }
        for (auto base : rec.bases) {
            if (base.access != Access::public_) fail(at, "inaccessible base");
            auto type = t.qualified(base.type, readOnly(next.type));
            work.push_back(part(next, type, base.offset, at));
        }
    }
    return owner;
}

Place Evaluator::field(Place base, std::string_view name, Frame& frame, const Token& at, bool execute,
                       E access) {
    if (!unit.record(base.type).bases.empty() || name.contains("::")) {
        base = memberOwner(base, name, frame, at, false);
        if (!base.type) return {};
        if (auto pos = name.rfind("::"); pos != std::string_view::npos) name.remove_prefix(pos + 2);
    }
    auto& record = unit.record(base.type);
    if (auto found = record.localField(name)) {
        if (found->offset == none) mismatch(at, "ambiguous data member");
        const auto& member = *found->field;
        const auto& var = member.var;
        if (!unit.accessible(base.type, found->access, frame.active, frame.context()))
            mismatch(at, "inaccessible data member");
        if (!execute) {
            auto type = var.type->reference()                        ? var.type->sub
                        : base.type->readOnly && !var.flags.mutable_ ? t.qualified(var.type)
                                                                     : var.type;
            Place result{type};
            result.declared = var.type;
            result.bits = var.bits;
            if (!var.type->reference() && base.category != Category::lvalue)
                result.category = Category::xvalue;
            return result;
        }
        if (var.type->reference()) {
            auto slot = part(base, t.pointer(var.type->sub), found->offset, at);
            auto result = dereference(read(slot, at, execute), at, execute);
            result.viaReference = true;
            result.declared = var.type;
            return result;
        }
        auto type = base.type->readOnly && !var.flags.mutable_ ? t.qualified(var.type) : var.type;
        auto result = part(base, type, found->offset, at);
        result.bits = var.bits;
        if (var.flags.mutable_) result.constObject = false;
        if (record.union_) {
            result.view = &views.emplace_back(record, member, access, base.view, base.displacement);
            result.displacement = 0;
        }
        result.constObject |= readOnly(var.type);
        result.declared = var.type;
        return result;
    }
    // The receiver has already been evaluated. Static storage inherits
    // neither the receiver's value category nor its lifetime or cv qualifiers.
    if (!record.lambda && !unit.staticMembers.empty()) {
        auto key = record.type->name + "::" + std::string(name);
        if (unit.staticMembers.contains(key)) return global(key, frame, at, execute);
    }
    return {};
}

const LexicalType* Evaluator::uncaptured(const Frame& frame, const Token& name) const {
    if (!frame.active || !frame.active->owner) return {};
    const auto& names = unit.record(frame.active->owner).uncaptured;
    auto it = names.find(name.text);
    return it == names.end() ? nullptr : &it->second;
}

// A lambda has its own implicit receiver. The source spelling 'this' still
// refers to the enclosing class, through either a pointer or an owned copy.
Place Evaluator::captureThis(Frame& frame, const Token& at, bool execute) {
    if (!frame.self.type || !unit.record(frame.self.type).lambda) return frame.self;
    auto outer = field(frame.self, "$this", frame, at, execute);
    if (!outer.type || !outer.type->pointer()) return outer;
    return dereference(read(outer, at, execute), at, execute);
}

Place Evaluator::requireThis(Frame& frame, const Token& at, bool execute) {
    auto self = captureThis(frame, at, execute);
    if (self.type) return self;
    if (!execute)
        if (auto binding = uncaptured(frame, at); binding && binding->type->pointer())
            return {binding->type->sub};
    fail(at, "this was not captured");
}

Place Evaluator::closure(E expr, Frame& frame, bool execute) {
    auto& lambda = *expr->lambda;
    auto local = [&](const Token& name, bool readValue) -> Place {
        if (auto slot = frame.lookup(name.text); slot.type) return slot;
        if (frame.self.type && unit.record(frame.self.type).lambda)
            return field(frame.self, name.text, frame, name, readValue);
        return {};
    };
    Ty type{};
    if (auto it = lambda.types.find(frame.active); it != lambda.types.end()) {
        type = it->second;
    } else {
        auto captures = lambda.captures;
        auto parent = captureThis(frame, expr->token, false);
        bool hasThis = std::ranges::any_of(captures, [](auto& c) { return c.name.text == "this"; });
        std::map<std::string, LexicalType> bindings;
        for (auto& [name, needed] : lambdaUses(unit, lambda)) {
            if (!needed && name.text.starts_with("$constant") && unit.constants.contains(name.text)) continue;
            if (auto slot = local(name, false); slot.type) {
                if (needed)
                    captures.push_back({name, nullptr, lambda.captureDefault == '&'});
                else {
                    bool asConst = lambda.captureDefault == '=' && !lambda.mutable_;
                    auto seen = asConst ? t.qualified(slot.type) : slot.type;
                    bindings.emplace(name.text, LexicalType{seen, slot.declared ? slot.declared : slot.type});
                }
            } else if (auto binding = uncaptured(frame, name)) {
                bindings.emplace(name.text, *binding);
            } else if (!parent.type && !lambda.generic) {
                unit.checkEnumerator(name, expr->definitionPoint);
            } else if (parent.type && !hasThis && !unit.staticUse(parent.type, name.text)) {
                if (needed && (name.text == "this" || methodOwner(parent, name, frame).type ||
                               memberOwner(parent, name.text, frame, name, false).type)) {
                    auto receiver = name;
                    receiver.text = "this";
                    captures.push_back({receiver});
                    hasThis = true;
                } else if (name.text == "this") {
                    bindings.emplace(name.text, LexicalType{t.pointer(parent.type), nullptr});
                } else if (auto member = field(parent, name.text, frame, name, false); member.type) {
                    bindings.emplace(name.text, LexicalType{member.type, member.declared});
                }
            }
        }
        std::vector<Field> fields;
        for (auto& item : captures) {
            auto name = item.name;
            if (name.text == "this") {
                if (!parent.type) fail(name, "this capture outside a member function");
                name.text = "$this";
                fields.push_back({{name, item.copySelf ? parent.type : t.pointer(parent.type)}, 0});
                continue;
            }
            auto source = item.init ? argument(item.init, frame, false) : Argument{{}, local(name, false)};
            auto target = source.type();
            if (!target) fail(name, "expected an automatic variable for lambda capture");
            // A simple copy capture of a reference to a function keeps
            // the reference. An init-capture deduces auto and decays it.
            if (item.byRef || (!item.init && target->tag == Tag::Function)) {
                if (!source.lvalue()) fail(name, "reference capture requires an lvalue");
                target = t.reference(target);
            } else if (item.init) {
                target = t.plain(target);
                if (target->tag == Tag::Array) target = t.pointer(target->sub);
                if (target->tag == Tag::Function) target = t.pointer(target);
            }
            if (target->undeduced() || target == t.unit) fail(name, "unsupported constexpr capture type");
            fields.push_back({{name, target, item.init}, 0});
        }
        type = registerClosure(unit, expr, frame.active, std::move(fields));
        unit.record(type).uncaptured = std::move(bindings);
    }
    Place result{type};
    auto& rec = unit.record(type);
    if (execute) {
        result = storage(type, expr->token);
        if (rec.fields.empty()) cells[result.first] = {0, true};
        // Materialize each capture before visiting the next initializer.
        for (auto& [var, offset] : rec.fields) {
            auto& at = var.name;
            auto dest = part(result, var.type, offset, at);
            if (at.text == "$this") {
                auto parent = captureThis(frame, at, true);
                if (!parent.type) fail(at, "this was not captured");
                if (var.type->pointer())
                    cells[dest.first] = Cell::scalar(pointer(parent, at, true));
                else
                    transfer(dest, {{}, parent}, at, frame, false, true);
                continue;
            }
            auto arg = var.init ? argument(var.init, frame, true) : capture(local(at, true), at, true);
            if (!arg.type()) fail(at, "missing constexpr lambda capture");
            if (var.type->reference()) {
                if (arg.place.bits) fail(at, "cannot capture bit-field by reference");
                if (!arg.lvalue() || arg.type() != var.type->sub) fail(at, "invalid reference capture");
                if (var.type->functionReference()) {
                    cells[dest.first] = Cell::scalar(read(arg.place, at, true));
                    continue;
                }
                // A reference to a local pointer aliases the pointer slot,
                // independent of the object it happens to point to now.
                cells[dest.first] = {reference(arg.place, at), true, Borrow::capture};
            } else if (var.type->object())
                transfer(dest, arg, at, frame, false, !var.init);
            else {
                auto source = converted(arg, frame, at, true, var.type);
                cells[dest.first] = Cell::scalar(cast(at, scalar(source, at, true), var.type, &frame));
            }
        }
    }
    result.category = Category::temporary;
    return result;
}

Ty Evaluator::globalType(const Variable& var) {
    auto type = arrayBound(unit, var);
    if (!var.bindings.empty() && type->undeduced()) {
        Frame outer;
        auto source = argument(var.init, outer, false);
        if (!source.place.type || !source.type()->object())
            fail(var.name, "expected an array or record for structured binding");
        if (type->tag == Tag::Auto && source.type()->tag == Tag::Array)
            return type->readOnly ? t.qualified(source.type()) : source.type();
        return deduceAutoType(t, type, source.type(), source.lvalue(), var.name);
    }
    // A global lambda can be named by a static assertion before the
    // translation pass deduces auto. Only its type is needed to call a
    // captureless function or select a function pointer conversion.
    if (type->tag == Tag::Auto && var.init && var.init->form == Form::lambda) {
        const auto& lambda = *var.init->lambda;
        if (!lambda.captureDefault && lambda.captures.empty()) {
            Frame outer;
            type = t.qualified(closure(var.init, outer, false).type, type->readOnly);
        }
    }
    return type;
}

Place Evaluator::namedStorage(const Variable& var) {
    auto type = globalType(var);
    // A reference denotes its referent, never the hidden pointer cell.
    if (type->reference()) return {type->sub};
    Place place{type};
    place.constObject = readOnly(type);
    place.symbol = &var.name.text;
    place.declaration = &var;
    return place;
}

Place Evaluator::global(const std::string& name, Frame& frame, const Token& at, bool execute,
                        std::size_t through) {
    if (auto it = unit.staticMembers.find(name); it != unit.staticMembers.end()) {
        const auto& member = it->second;
        if (!unit.accessible(member.owner, member.access, frame.active, frame.context()))
            mismatch(at, "inaccessible static data member");
        if (!execute && !member.defined) {
            Place result{member.type->reference() ? member.type->sub : member.type};
            result.declared = member.type;
            return result;
        }
    }
    if (unit.constants.contains(name) || unit.constantObjects.contains(name)) {
        unit.checkEnumerator(at, through);
        auto slot = immutable(name);
        if (!slot.type->reference()) return slot;
        auto ref = slot.type;
        // The image stores one relocatable address. A lookup denotes the
        // referent, including its original range and storage identity.
        slot.type = t.pointer(ref->sub);
        auto result = dereference(read(slot, at, execute), at, execute);
        result.declared = ref;
        return result;
    }
    for (const auto& var : unit.globals) {
        if (!var.bindings.empty() &&
            std::ranges::find(var.bindings, name, &Token::text) != var.bindings.end()) {
            // Use the hidden object's identity for address constants. Never
            // run a user getter again or read unrelated reference fields.
            Frame outer;
            auto type = globalType(var);
            Argument source;
            if (type->reference()) {
                source = argument(var.init, outer, execute);
            } else {
                source.place = namedStorage(var);
            }
            decompose(outer, var, source, execute, name);
            return outer.lookup(name);
        }
        if (var.name.text != name) continue;
        if (!execute) {
            auto type = globalType(var);
            return {type->reference() ? type->sub : type};
        }
        return namedStorage(var);
    }
    return {};
}

Place Evaluator::address(E e, Frame& frame, bool execute) {
    const auto& at = e->token;
    Step step(*this, at);
    if (pending(e)) {
        auto copy = resolved(e, frame);
        return address(&copy, frame, execute);
    }
    if (at.kind == TokenKind::string) return string(e);
    if (e->form == Form::lambda) return closure(e, frame, execute);
    if (dereferencesThis(e)) return requireThis(frame, e->args.front()->token, execute);
    if (e->form == Form::construct && e->type->deducedClass()) {
        std::vector<ArgumentType> args;
        for (auto arg : e->args)
            args.push_back(argumentType(callShape(arg, frame)));
        Expr substitution = *e;
        substitution.type = Parser::deduceClass(unit, e, args);
        return address(&substitution, frame, execute);
    }
    if (e->form == Form::construct && e->type->tag == Tag::Record) {
        Place temp{e->type};
        if (execute) {
            temp = storage(e->type, at);
            initialize(temp, e, frame, at);
        }
        temp.category = Category::temporary;
        return temp;
    }
    if (e->form == Form::call || e->form == Form::conditional || e->form == Form::index ||
        e->form == Form::binary || e->form == Form::postfix ||
        (e->form == Form::unary && !dereferencesThis(e)) ||
        (e->form == Form::convert && e->type->reference())) {
        auto value = argument(e, frame, execute);
        if (!value.place.type) mismatch(at, "expected an object in constant expression");
        return value.place;
    }
    if (e->form == Form::member) {
        if (auto result = memberValue(e, frame, execute); result.place.type) return result.place;
        mismatch(at, "expected an object in constant expression");
    }
    if (e->form == Form::name) {
        auto& name = at.text;
        if (e->globalName()) {
            if (auto place = global(name, frame, at, execute, e->definitionPoint); place.type) return place;
            mismatch(at, "undeclared global identifier '" + name + "'");
        }
        if (auto local = frame.lookup(name); local.type) return local;
        if (auto binding = uncaptured(frame, at)) {
            if (execute) fail(at, "'" + name + "' was not captured");
            Place result{binding->type};
            result.declared = binding->declared;
            return result;
        }
        if (frame.self.type) {
            if (auto result = field(frame.self, name, frame, at, execute, e); result.type) return result;
            if (unit.record(frame.self.type).lambda) {
                auto parent = captureThis(frame, at, false);
                if (parent.type && memberOwner(parent, name, frame, at, false).type)
                    return field(captureThis(frame, at, execute), name, frame, at, execute, e);
            }
        }
        if (auto local = e->local) {
            if (local->integer) return {local->type, none, {&*local->integer, 1}};
            auto type = local->type;
            if (type && !type->undeduced() && !type->needsLookup()) {
                if (!execute) return {type->reference() ? type->sub : type};
                // A function such as std::size can use an array's bound
                // without reading an element or taking a persistent address.
                // An unknown reference would itself need to be evaluated.
                if (!type->reference()) {
                    Place place{type};
                    place.runtimeLocal = true;
                    return place;
                }
            }
            fail(at, "non-constant local variable '" + name + "' in constant expression");
        }
        if (!execute) {
            if (auto found = unit.qualifiedField(at, frame.active, frame.context(), substituting)) {
                auto type = found->field->var.type;
                Place result{type->reference() ? type->sub : type};
                result.bits = found->field->var.bits;
                result.declared = type;
                return result;
            }
        }
        if (auto place = global(name, frame, at, execute, e->definitionPoint); place.type) return place;
    }
    if (substituting && e->form == Form::name && !at.text.contains("::"))
        fail(at, "undeclared identifier '" + at.text + "'");
    mismatch(at, "expected an object in constant expression");
}

Literal Evaluator::read(Place src, const Token& at, bool execute) {
    // A named function stays an lvalue in decltype and reference binding,
    // but scalar operations such as == must see its decayed pointer type.
    if (src.type->tag == Tag::Function) {
        if (execute && !src.function) fail(at, "missing constexpr function target");
        return {t.pointer(src.type), execute ? src.function : 0};
    }
    if (!execute) return {t.plain(src.type), 0};
    if (src.runtimeLocal) fail(at, "read of non-constant local variable in constant expression");
    if (src.lifetime != none && !lives[src.lifetime].alive) fail(at, "dangling constexpr reference");
    if (src.type->object()) fail(at, "expected a scalar in constant expression");
    if (!active(src)) fail(at, "read of inactive union member");
    if (!src.frozen.empty())
        return {t.plain(src.type), src.bits.extract(frozenCell(src, 0, at).bits, src.type)};
    // Taking the address never reads an initializer. Even a dynamically
    // initialized const integral object has a constant address.
    if (auto* var = src.declaration; var && var->type->readOnly && var->type->integral() && var->init) {
        auto it = integralGlobals.find(var->name.text);
        if (it == integralGlobals.end()) {
            auto value = cast(at, run(var->init, nullptr, nullptr, var->type), var->type);
            it = integralGlobals.emplace(var->name.text, value).first;
        }
        return {t.plain(src.type), it->second.bits};
    }
    if (src.first == none) fail(at, "read of non-constant global in constant expression");
    const auto& cell = cells[src.first];
    if (cell.missing & src.bits.mask()) fail(at, "read of uninitialized variable in constant expression");
    return {t.plain(src.type), src.bits.extract(cell.bits, src.type)};
}

Literal Evaluator::scalar(Argument arg, const Token& at, bool execute) {
    if (arg.value.type) return arg.value;
    return read(arg.place, at, execute);
}

// References preserve the complete object's lifetime. A by-value conversion
// copies only this slice, even when the original object was a prvalue.
Argument Evaluator::asBase(Argument value, Ty target, const Frame& frame, const Token& at, Slice mode) {
    if (target->tag != Tag::Record || !value.place.type || t.plain(value.type()) == t.plain(target))
        return value;
    auto base = unit.base(value.type(), target);
    if (!base) return value;
    if (base->offset == none) mismatch(at, "ambiguous base class");
    if (!unit.accessibleBase(value.type(), *base, frame.active, frame.context()))
        mismatch(at, "inaccessible base class");
    // Converting constructors and assignment overloads can observe the
    // original derived type. Never replace such calls by a cell copy.
    const auto& rec = unit.record(base->type);
    if (mode == Slice::copy && rec.constructors)
        fail(at, "unsupported constexpr slice with user-declared constructors");
    if (mode == Slice::assignment) {
        auto key = rec.type->name + "::operator=";
        if (unit.functionTemplates.contains(key) || rec.usingMethods.contains("operator=") ||
            std::ranges::any_of(rec.methods, [&](auto fn) { return fn->name.text == key; }))
            fail(at, "unsupported constexpr slice with assignment overloads");
    }
    auto type = t.qualified(base->type, readOnly(value.type()));
    value.place = mode == Slice::reference ? baseView(value.place, type, base->offset, at)
                                           : part(value.place, type, base->offset, at);
    return value;
}

// The selected conversion may directly bind a reference, construct a
// prvalue of the destination class or supply a derived result to slice.
Argument Evaluator::convertRecord(Argument value, const Frame& frame, const Token& at, bool execute,
                                  Ty target, bool allowExplicit) {
    Step step(*this, at);
    auto type = t.plain(target->reference() ? target->sub : target);
    auto fn =
        recordConversion(unit, argumentType(value), target, allowExplicit, substituting ? nullptr : &at);
    if (!fn) mismatch(at, "invalid conversion in dependent expression");
    if (fn->special == Special::conversion) {
        auto result = invokeConversion(value, *fn, frame, at, execute);
        return asBase(result, type, frame, at, target->reference() ? Slice::reference : Slice::copy);
    }
    Place place{type};
    if (execute) {
        if (!supportedClass(unit.record(type))) fail(at, "unsupported constexpr class");
        place = storage(type, at);
        constructWith(place, frame, at, *fn, {value}, false);
    }
    place.category = Category::temporary;
    return {{}, place};
}

Argument Evaluator::converted(Argument value, const Frame& frame, const Token& at, bool execute, Ty target,
                              bool allowExplicit) {
    if (target) {
        auto type = target->reference() ? target->sub : target;
        if (type->tag == Tag::Record) {
            if (unit.base(value.type(), type) || t.plain(type) == t.plain(value.type()))
                return asBase(value, type, frame, at, target->reference() ? Slice::reference : Slice::copy);
            // A static downcast retains the identity of the existing object.
            if (allowExplicit && target->reference() && unit.base(type, value.type())) return value;
            return convertRecord(value, frame, at, execute, target, allowExplicit);
        }
    }
    if (value.type()->tag == Tag::Array &&
        (!target || !target->reference() || target->sub->pointer() || target->sub->tag == Tag::Bool)) {
        if (!value.place.type) fail(at, "expected an array object");
        return {pointer(value.place, at, execute, true)};
    }
    if (value.type()->tag != Tag::Record) return value;
    if (target) {
        auto type = target->reference() ? target->sub : target;
        if (type->functionPointer() && unit.record(value.type()).lambda)
            return {closurePointer(value.type(), type, frame, at)};
        if (type->object() || type->tag == Tag::Auto) return value;
    }
    Step step(*this, at);
    auto fn =
        conversionOperator(unit, argumentType(value), target, allowExplicit, substituting ? nullptr : &at);
    if (!fn) mismatch(at, "invalid conversion in dependent expression");
    return invokeConversion(value, *fn, frame, at, execute);
}

Argument Evaluator::invokeConversion(Argument value, const Function& conversion, const Frame& frame,
                                     const Token& at, bool execute) {
    auto fn = &conversion;
    auto base = unit.base(value.type(), fn->owner);
    if (!base || base->offset == none ||
        !unit.accessibleBase(value.type(), *base, frame.active, frame.context()) ||
        (execute && !supportedClass(unit.record(value.type()))))
        fail(at, "unsupported constexpr conversion receiver");
    if (!execute) return invoke({fn}, frame, at, {}, false);
    if (!value.place.type) fail(at, "expected a constexpr conversion receiver");
    auto receiver = baseView(value.place, base->type, base->offset, at);
    return invoke({fn, receiver}, frame, at, {}, execute);
}

Literal Evaluator::operand(E e, Frame& frame, bool execute, Ty target, bool allowExplicit) {
    bool directEnum = target && target->tag == Tag::Enum && e->form == Form::list && e->token.text == "{" &&
                      !e->copyList && unit.fixedEnums.contains(t.plain(target));
    if (target && e->form == Form::list && e->args.size() == 1) {
        allowExplicit = !e->copyList;
        e = e->args.front();
    }
    if (target && target->memberFunction() && e->form == Form::unary && e->token.text == "&") {
        if (auto method = methodAddress(e->args[0], frame, target)) return *method;
    }
    auto value = argument(e, frame, execute, target && target->functionPointer() ? target : nullptr);
    auto x = scalar(converted(value, frame, e->token, execute, target, allowExplicit), e->token, execute);
    if (execute) checkListConversion(unit, e, x.type, target, x.bits, frame.context(), frame.active);
    if (directEnum && x.type->integral()) return {t.plain(target), x.bits};
    return x;
}

const Function& Evaluator::constructor(const Record& record, const Token& at,
                                       const std::vector<Argument>& args) {
    std::vector<Function*> candidates;
    for (auto fn : record.methods)
        if (fn->special == Special::constructor && fn->method()) candidates.push_back(fn);
    auto name = at;
    name.text = record.type->name + "::" + record.name.text;
    specializations(candidates, name, args);
    return choose(at, candidates, args, {record.type});
}

// The evaluator can materialize a prvalue before learning its destination.
// Direct initialization must preserve pointers made by the constructor,
// including pointers into a member of an enclosing returned aggregate.
// Ordinary copies and moves retain the original addresses.
void Evaluator::relocate(Place dest, Place source, Index width, const Token& at) {
    if (source.lifetime == none || source.lifetime == dest.lifetime) return;
    auto& from = lives[source.lifetime];
    if (!from.cursors && from.child == none) return;
    if (dest.lifetime == none || from.bound) fail(at, "invalid constexpr temporary relocation");
    auto& to = lives[dest.lifetime];
    while (from.child != none) {
        auto id = from.child;
        auto& object = lives[id];
        from.child = object.sibling;
        object.sibling = to.child;
        to.child = id;
    }
    while (from.cursors) {
        charge(at);
        auto id = from.cursors;
        auto& cursor = pointers[id - 1];
        auto& owner = cursor.owner;
        if (owner.first < source.first || owner.first - source.first >= width)
            fail(at, "constexpr pointer outside its temporary");
        owner.first = dest.first + (owner.first - source.first);
        owner.lifetime = dest.lifetime;
        owner.temporaryReference = dest.temporaryReference;
        from.cursors = cursor.next;
        cursor.next = to.cursors;
        to.cursors = id;
    }
}

// Only plain values, the representation of a union, and a complete
// temporary already constructed for this destination can be copied raw.
void Evaluator::transferCells(Place dest, Place src, const Token& at, bool elide) {
    if (!active(src)) fail(at, "copy of inactive union member");
    if (src.runtimeLocal) fail(at, "copy of non-constant local variable in constant expression");
    if (src.first == none && src.frozen.empty())
        fail(at, "read of non-constant global in constant expression");
    auto width = unit.cells(dest.type, at.location);
    charge(at, width);
    if (elide) relocate(dest, src, width, at);
    copyMembers(activeMembers, dest.first, src, width, at);
    for (Index i = 0; i < width; ++i) {
        auto cell = src.first == none ? frozenCell(src, i, at) : cells[src.first + i];
        if (cell.missing) fail(at, "copy of uninitialized field in constant expression");
        cells[dest.first + i] = cell;
    }
}

// Complete empty objects and gaps required for distinct addresses need
// initialized image cells. An empty base owns no cells, even when its
// standalone representation would occupy the same slot as a live field.
void Evaluator::initializePadding(Place dest, const Record& record, const Token& at) {
    if (record.union_ || (record.empty && (dest.complete || dest.overlappingMember))) return;
    Index next = 0;
    auto padTo = [&](Index end) {
        while (next < end)
            cells[dest.first + next++] = {0, true};
    };
    for (const auto& base : record.bases) {
        const auto& parent = unit.record(base.type);
        if (parent.empty) continue;
        padTo(base.offset);
        next += parent.size;
    }
    for (const auto& field : record.fields) {
        if (unit.emptyMember(field.var)) continue;
        if (auto bits = field.var.bits; bits) {
            // Zero all padding bits once. Each named field remains unreadable
            // until its own initializer or assignment writes that slice.
            padTo(field.offset + 1);
            cells[dest.first + field.offset].missing |= bits.mask();
            continue;
        }
        padTo(field.offset);
        next += unit.cells(field.var.type, at.location);
    }
    padTo(record.size);
}

void Evaluator::transferMembers(Place dest, Place src, const Record& rec, const Function* operation,
                                const Token& at, bool assign) {
    // A defaulted operation has its class's access rights, independent
    // of the caller. Use the selected parameter's cv/ref qualifications
    // for every source subobject, including the elements of arrays.
    Frame context;
    context.active = operation;
    context.staticContext = rec.type;
    if (!assign) initializePadding(dest, rec, at);
    dest.category = Category::lvalue;
    auto sourceType = [&](Ty type) { return readOnly(src.type) ? t.qualified(type) : type; };
    for (auto base : rec.bases) {
        auto to = baseView(dest, base.type, base.offset, at);
        auto from = baseView(src, sourceType(base.type), base.offset, at);
        transfer(to, {{}, from}, at, context, assign, true);
    }
    for (const auto& [field, offset] : rec.fields) {
        auto to = part(dest, field.type, offset, at);
        to.overlappingMember = unit.emptyMember(field);
        auto from = part(src, field.flags.mutable_ ? field.type : sourceType(field.type), offset, at);
        if (field.flags.mutable_) from.constObject = false;
        from.constObject |= readOnly(field.type);
        if (field.bits) {
            if (assign && readOnly(field.type))
                fail(at, "assignment to a const object in constant expression");
            to.bits = from.bits = field.bits;
            writeScalar(to, read(from, at, true));
        } else
            transfer(to, {{}, from}, at, context, assign, true);
    }
}

void Evaluator::transfer(Place dest, Argument arg, const Token& at, const Frame& caller, bool assign,
                         bool direct) {
    Step step(*this, at);
    auto src = arg.place;
    if (src.lifetime != none && !lives[src.lifetime].alive) fail(at, "dangling constexpr reference");
    if (!src.type || t.plain(src.type) != t.plain(dest.type))
        fail(at, "constant object transfer requires matching types");
    if (dest.first == none) fail(at, "constant expression may only modify local variables");
    if (!assign && src.category == Category::temporary) {
        if (dest.overlappingMember ||
            (dest.complete && dest.type->tag == Tag::Record && unit.record(dest.type).empty))
            return;
        return transferCells(dest, src, at, true);
    }
    if (assign && readOnly(dest.type)) fail(at, "assignment to a const object in constant expression");

    auto type = dest.type;
    while (type->tag == Tag::Array)
        type = type->sub;
    if (type->reference()) {
        // Copy a reference's binding, never the referenced value.
        if (assign) fail(at, "assignment to a reference member requires a user-defined operator");
        if (arg.lvalue() && type->tag == Tag::RReference) fail(at, "cannot copy an rvalue reference member");
        return transferCells(dest, src, at);
    }
    if (type->numeric() || type->pointer() || type->memberPointer() || type->tag == Tag::Enum)
        return transferCells(dest, src, at);
    if (type->tag != Tag::Record) fail(at, "unsupported constexpr copy type");
    if (dest.type->tag == Tag::Array) {
        for (Index i = 0; i < dest.type->count; ++i) {
            auto to = element(dest, i, at, true);
            auto from = element(src, i, at, true);
            transfer(to, {{}, from}, at, caller, assign, direct);
        }
        return;
    }

    const auto& rec = unit.record(type);
    if (!rec.lambda && !supportedClass(rec)) fail(at, "unsupported constexpr class");
    auto choice = assign ? chooseAssignment(unit, rec, {dest.type, dest.category == Category::lvalue},
                                            argumentType(arg), at, substituting)
                         : chooseCopy(unit, rec, argumentType(arg), at, direct, substituting);
    if (auto fn = choice.fn) {
        if (!unit.accessible(fn->original().owner, fn->flags.access, caller.active, caller.context()))
            fail(at, "inaccessible member function");
        if (choice.deleted)
            fail(at, choice.parameter->tag == Tag::RReference ? "unsupported constexpr move operation"
                                                              : "unsupported constexpr copy operation");
        if (!fn->flags.defaulted) {
            if (assign) {
                (void)invoke({fn, dest, true}, caller, at, {arg}, true);
                return;
            }
            Step call(*this, at, Step::call);
            return constructWith(dest, caller, at, *fn, {arg}, false);
        }
    } else if (choice.deleted) {
        fail(at, "unsupported constexpr copy of a move-only object");
    }
    // Special-member selection has verified this particular transfer.
    if (rec.union_) {
        // The defaulted union operation copies the entire representation,
        // even when another alternative happens to be active.
        if (rec.mutableStorage && src.image)
            fail(at, "copy of union with mutable members outside its constant evaluation");
        if (assign && !rec.assignableStorage) fail(at, "assignment to a const object in constant expression");
        return transferCells(dest, src, at);
    }
    src.type = choice.parameter->sub;
    src.category = choice.parameter->tag == Tag::RReference ? Category::xvalue : Category::lvalue;
    transferMembers(dest, src, rec, choice.fn, at, assign);
}

Place Evaluator::byValue(Ty type, Argument source, const Token& at, const Frame& caller) {
    // A complete prvalue already owns its storage. A subobject of a temporary
    // still needs a distinct result and the usual special-member checks.
    if (source.place.category == Category::temporary && t.plain(source.place.type) == t.plain(type)) {
        auto value = source.place;
        value.type = type;
        value.category = Category::lvalue;
        return value;
    }
    auto dest = storage(type, at);
    transfer(dest, source, at, caller);
    return dest;
}

ArgumentType Evaluator::singleArgument(E init, Frame& frame) {
    if (!init || init->args.size() != 1 || init->args.front()->form == Form::list) return {};
    auto item = init->args.front();
    return callbackInitializer(unit, item) ? ArgumentType{} : argumentType(argument(item, frame, false));
}

void Evaluator::construct(Place dest, E init, Frame& frame, const Token& at, Initialization mode) {
    const auto& record = unit.record(dest.type);
    if (record.lambda) {
        // A lambda expression constructs the matching closure base directly.
        // Captures, including references, use the same checked storage as
        // local closures. No separately invocable constructor exists.
        if (init && init->form == Form::list && init->args.size() == 1) init = init->args.front();
        if (!init || init->form == Form::list) fail(at, "missing constexpr closure initializer");
        return transfer(dest, argument(init, frame, true), at, frame);
    }
    if (!supportedClass(record)) fail(at, "unsupported constexpr class");
    if (record.union_ && !destructible(unit, dest.type, frame.active, frame.context()))
        fail(at, "use of deleted union destructor");
    if (init && init->form != Form::list &&
        (init->form != Form::construct || t.plain(init->type) != record.type))
        return transfer(dest, converted(argument(init, frame, true), frame, at, true, record.type), at,
                        frame);
    if (record.constructors) {
        if (auto fn = listConstructor(unit, record, init,
                                      [&](E arg) { return argumentType(callShape(arg, frame)); })) {
            if (fn->flags.explicit_ && init->copyList)
                fail(at, "explicit constructor in copy-list initialization");
            Expr sequence{Form::list, init->token, init->args};
            auto list = listArgument(&sequence, fn->parameters[1].type, frame);
            return constructWith(dest, frame, at, *fn, {list}, mode.zero);
        }
    }
    auto source = singleArgument(init, frame);
    if (source.type && source.type->tag == Tag::Record) {
        if (unit.base(source.type, record.type)) {
            if (!record.constructors)
                return transfer(
                    dest,
                    asBase(argument(init->args.front(), frame, true), record.type, frame, at, Slice::copy),
                    at, frame, false, !init->copyList);
        } else if (record.constructors || init->token.text != "{") {
            auto fn = recordConversion(unit, source, record.type, true);
            if (fn && fn->special == Special::conversion) {
                auto result =
                    invokeConversion(argument(init->args.front(), frame, true), *fn, frame, at, true);
                return transfer(dest, asBase(result, record.type, frame, at, Slice::copy), at, frame);
            }
        }
    }

    if (init && listElement(unit, dest.type)) {
        auto type = checkedListElement(t, record, at);
        auto size = Index(init->args.size());
        cells[dest.first] = {0, true};
        cells[dest.first + 1] = {size, true};
        if (size) {
            auto array = storage(t.array(t.qualified(type), size), at);
            // Only the variable which initializes the backing array extends
            // its lifetime. A copied view or a call parameter never owns it.
            if (dest.lifetime != none && lives[dest.lifetime].bound) own(frame, array);
            for (Index i = 0; i < size; ++i) {
                auto item = element(array, i, at);
                initialize(item, init->args[i], frame, at, {.staticStorage = mode.staticStorage});
            }
            if (mode.staticStorage) {
                // Use the same static storage and relocation machinery as a
                // named constexpr array, including code and nested pointers.
                auto name = at;
                name.text = "$list" + std::to_string(unit.uniqueName++);
                saveObject(unit, name, freezeObject(array, at));
                unit.globals.push_back({name, array.type, nullptr, {.constant = true, .internal = true}});
                array = immutable(name.text);
            }
            cells[dest.first] = Cell::scalar(pointer(array, at, true, true));
        }
        return;
    }
    if (!record.constructors) {
        mode.zero |= init != nullptr;
        // Parenthesized aggregate initialization does not extend the
        // lifetime of temporaries bound to its members.
        mode.extendReferences = init && init->token.text == "{";
        mode.staticStorage &= mode.extendReferences;
        return members(dest, init, frame, at, mode, nullptr);
    }
    const Function* ctor = nullptr;
    auto selectCtor = [&](const std::vector<Argument>& args) -> const Function& {
        return constructor(record, at, args);
    };
    auto args = init ? arguments(init->args, frame, true, ctor, selectCtor) : std::vector<Argument>{};
    if (args.size() == 1 && t.plain(args.front().type()) == record.type)
        return transfer(dest, args.front(), at, frame, false, !init->copyList);
    if (!ctor) ctor = &selectCtor(args);
    if (ctor->flags.explicit_ && init && init->copyList)
        fail(at, "explicit constructor in copy-list initialization");
    constructWith(dest, frame, at, *ctor, args, mode.zero || init);
}

void Evaluator::constructWith(Place dest, const Frame& caller, const Token& at, const Function& ctor,
                              const std::vector<Argument>& args, bool zero) {
    Frame child;
    Frame::Scope call{child, lives, true};
    // A constructor may write the destination even when its final type is const.
    child.self = dest;
    child.self.constObject = false;
    Parser::completeBody(unit, ctor);
    enter(child, caller, at, ctor, args);
    constructorBody(dest, child, at, ctor, zero);
}

void Evaluator::constructorBody(Place dest, Frame& child, const Token& at, const Function& ctor, bool zero) {
    if (auto delegate = delegation(ctor)) {
        auto key = std::pair{dest.first, &ctor};
        if (std::ranges::find(delegating, key) != delegating.end())
            fail(at, "recursive constexpr constructor delegation");
        delegating.push_back(key);
        {
            Expression expression{*this};
            initialize(dest, delegate, child, ctor.name);
        }
        delegating.pop_back();
    } else {
        members(dest, nullptr, child, at, {.zero = zero && ctor.flags.defaulted}, &ctor);
    }
    auto flow = statement(ctor.body, child);
    if (flow == Flow::stop || flow == Flow::next || child.result)
        fail(at, "invalid control flow in constexpr constructor");
}

void Evaluator::members(Place dest, E init, Frame& frame, const Token& at, Initialization mode,
                        const Function* ctor) {
    const auto& record = unit.record(dest.type);
    auto count = init ? init->args.size() : 0;
    // In-class defaults see this but neither caller locals nor constructor parameters.
    Frame defaults;
    defaults.self = dest;
    defaults.self.type = record.type;
    defaults.self.constObject = false;
    initializePadding(dest, record, at);
    std::unordered_map<std::string_view, E> initializers;
    if (ctor)
        for (const auto& [name, value] : ctor->members)
            initializers.emplace(name.text, value);
    std::size_t next = 0;
    bool designated = count && init->args.front()->form == Form::list && !init->args.front()->member.empty();
    auto shape = [&](E e) { return argumentType(argument(e, frame, false)); };
    for (auto base : record.bases) {
        E value{};
        ArrayCursor cursor{unit, init, next};
        if (ctor) {
            if (auto entry = initializers.find(base.type->name); entry != initializers.end()) {
                value = entry->second;
                initializers.erase(entry);
            }
        } else if (!designated && next < count) {
            if (base.access != Access::public_) fail(at, "inaccessible aggregate base");
            value = cursor.take(base.type, shape);
            next = cursor.next;
        }
        auto partObject = unit.record(base.type).empty ? baseView(dest, base.type, base.offset, at)
                                                       : part(dest, base.type, base.offset, at);
        if (ctor && ctor->inherited && ctor->inherited->owner == base.type) {
            // The inherited parameters are already bound. Only the receiver
            // changes when entering this base's original constructor.
            Step step(*this, at, Step::initialization);
            auto& fn = *ctor->inherited;
            if (!fn.body) fail(at, "inherited constructor has no definition");
            Parser::completeBody(unit, fn);
            auto active = std::exchange(frame.active, &fn);
            auto self = std::exchange(frame.self, partObject);
            frame.self.constObject = false;
            constructorBody(partObject, frame, at, fn, false);
            frame.self = self;
            frame.active = active;
        } else
            initialize(partObject, value, frame, at, mode);
    }
    const Field* selected = nullptr;
    if (record.union_) {
        if (!count && (ctor ? ctor->flags.defaulted : !init || init->token.text != "{") &&
            !defaultUnionAvailable(unit, record))
            fail(at, "use of deleted default union constructor");
        selected = record.selectedField(count ? init->args.front() : nullptr, ctor);
        select(dest.first, record, selected, at);
    }
    for (std::size_t i = 0; i < record.fields.size(); ++i) {
        const auto& member = record.fields[i];
        if (record.union_ && selected != &member) continue;
        const auto& var = member.var;
        if (!ctor && var.flags.access != Access::public_ && count) fail(at, "inaccessible aggregate member");
        auto place = part(dest, var.type, member.offset, var.name);
        place.overlappingMember = !record.union_ && unit.emptyMember(var);
        place.bits = var.bits;
        if (ctor) {
            if (auto item = initializers.find(var.name.text); item != initializers.end()) {
                initialize(place, item->second, frame, var.name);
                initializers.erase(item);
                continue;
            }
        } else if (next < count) {
            auto value = init->args[next];
            if (designated != (value->form == Form::list && !value->member.empty()))
                fail(value->token, "cannot mix designated and positional initializers");
            if (designated) {
                if (value->member == var.name.text) {
                    ++next;
                    initialize(place, value->args.front(), frame, var.name, mode);
                    continue;
                }
            } else if (var.type->object()) {
                ArrayCursor cursor{unit, init, next};
                initialize(place, cursor.take(var.type, shape), frame, var.name, mode);
                next = cursor.next;
                continue;
            } else {
                ++next;
                initialize(place, value, frame, var.name, mode);
                continue;
            }
        }
        initialize(place, var.init, defaults, var.name, mode);
    }
    if (ctor) {
        if (!initializers.empty()) fail(at, "unsupported constructor initializer");
    } else if (next != count) {
        fail(at, designated ? "unknown or out-of-order designator" : "too many aggregate initializers");
    }
}

// A namespace reference bound directly to a temporary owns the whole
// object, even when it denotes a single member. Preserve every cursor's
// original range and any complete-object base adjustment.
void Evaluator::persistTemporary(Index lifetime, bool immutableView, const Token& at) {
    auto& life = lives[lifetime];
    // Save owned subobjects before freezing the references to them.
    // Merely copying an aggregate or returning one transfers no ownership.
    for (auto id = life.child; id != none; id = lives[id].sibling)
        persistTemporary(id, lives[id].immutableView, at);
    auto name = at;
    name.text = "$temporary" + std::to_string(unit.uniqueName++);
    saveObject(unit, name, freezeObject({life.type, life.first}, at));
    auto& backing =
        unit.globals.emplace_back(Variable{name, life.type, nullptr, {.constant = true, .internal = true}});
    // A writable temporary can have a constant address without its contents
    // being readable during constant evaluation.
    auto root = immutableView ? immutable(name.text) : namedStorage(backing);
    for (auto id = life.cursors; id; id = pointers[id - 1].next) {
        charge(at);
        auto& owner = pointers[id - 1].owner;
        auto saved = part(root, owner.type, owner.first - life.first, at);
        saved.inactive = !active(owner);
        saved.complete = owner.complete;
        saved.baseOffset = owner.baseOffset;
        owner = saved;
    }
}

void Evaluator::initializeReference(Place dest, E init, Frame& frame, const Token& at, Initialization mode) {
    if (!init) fail(at, "missing initializer for constexpr reference element");
    auto ref = dest.type;
    auto type = ref->sub;
    auto first = lives.size();
    Argument value;
    auto single = init->form == Form::list ? singleArgument(init, frame) : ArgumentType{};
    if (init->form == Form::list && type->object() && !referenceRelated(unit, single.type, type)) {
        auto temp = storage(type, at);
        initialize(temp, init, frame, at);
        temp.category = Category::temporary;
        value = {{}, temp};
    } else {
        if (init->form == Form::list && init->args.size() == 1) init = init->args.front();
        if (init->form == Form::list && init->args.empty() && !type->object())
            value = {{type, 0}};
        else
            value =
                converted(argument(init, frame, true, ref->functionReference() ? t.pointer(type) : nullptr),
                          frame, at, true, ref);
    }
    bool direct = value.place.type && sameReferenceSlot(t, value.type(), type) && !value.place.bits;
    if (ref->tag == Tag::RReference && value.lvalue() && !ref->functionReference() &&
        referenceRelated(unit, value.type(), type))
        fail(at, "cannot bind rvalue reference to lvalue");
    if (ref->tag == Tag::Reference && !readOnly(type) &&
        (!direct || !value.lvalue() || readOnly(value.type())))
        fail(at, "constexpr reference element requires a matching lvalue");
    if (direct) {
        if (!readOnly(type) && readOnly(value.type())) fail(at, "reference discards const");
    } else {
        if (type->object()) fail(at, "invalid constexpr reference element");
        auto x = scalar(value, at, true);
        checkListConversion(unit, init, x.type, type, x.bits, frame.context(), frame.active);
        auto temp = storage(type, at);
        cells[temp.first] = Cell::scalar(cast(at, x, type, &frame));
        temp.category = Category::temporary;
        value = {{}, temp};
    }
    auto id = value.place.lifetime;
    auto address = pointer(value.place, at, true);
    bool directTemporary = id != none && id >= first && !value.place.temporaryReference &&
                           !value.place.viaReference && !lives[id].bound;
    // Binding a const reference to a member keeps the entire object
    // alive, but does not make that enclosing temporary const.
    bool immutableView = directTemporary && readOnly(type) &&
                         (readOnly(lives[id].type) || t.plain(lives[id].type) == t.plain(type));
    if ((mode.staticReference || (mode.staticStorage && mode.extendReferences)) && directTemporary) {
        persistTemporary(id, immutableView, at);
    } else if (mode.extendReferences && dest.lifetime != none && directTemporary) {
        auto& owner = lives[dest.lifetime];
        auto& child = lives[id];
        child.sibling = owner.child;
        owner.child = id;
        child.bound = true;
        child.immutableView = immutableView;
    }
    // Keep the kind of borrow for escape diagnostics. The address itself
    // is checked only when serializing the complete object.
    cells[dest.first] = ref->functionReference() || mode.staticReference
                            ? Cell::scalar(address)
                            : Cell{address.bits, true, Borrow::element};
}

void Evaluator::initialize(Place dest, E init, Frame& frame, const Token& at, Initialization mode) {
    Step step(*this, at, Step::initialization);
    auto type = dest.type;
    if (type->reference()) return initializeReference(dest, init, frame, at, mode);
    if (type->tag == Tag::Array) {
        if (auto literal = characterInitializer(type->sub, init)) {
            auto source = string(literal).frozen;
            if (source.size() > type->count) fail(at, "string does not fit including its terminator");
            for (Index i = 0; i < type->count; ++i)
                cells[dest.first + i] = {i < source.size() ? source[i] : 0, true};
            return;
        }
        if (init && init->form != Form::list) fail(at, "invalid array initializer");
        ArrayCursor cursor{unit, init};
        auto shape = [&](E e) { return argumentType(argument(e, frame, false)); };
        for (Index i = 0; i < type->count; ++i) {
            initialize(element(dest, i, at), cursor.take(type->sub, shape), frame, at,
                       {.zero = mode.zero || init, .staticStorage = mode.staticStorage});
        }
        if (init && cursor.next != init->args.size())
            fail(init->args[cursor.next]->token, "invalid array initializer");
        return;
    }
    if (type->tag == Tag::Record) {
        construct(dest, init, frame, at, mode);
        return;
    }
    if (!init && !mode.zero) return; // default-initialized scalar, unreadable until assigned
    if (!type->numeric() && !type->pointer() && !type->memberPointer() && type->tag != Tag::Enum)
        fail(at, "unsupported constexpr object type");
    auto value = init ? cast(at, operand(init, frame, true, type), type, &frame) : Literal{type, 0};
    writeScalar(dest, value);
}

Ty Evaluator::listDeduction(Ty type, E init, Frame& frame) {
    if (type->tag != Tag::Auto || !init) return type;
    if (init->form == Form::list && (init->copyList || type->name.empty()))
        return t.qualified(deducedListType(unit, init, [&](E e) { return argument(e, frame, false).type(); }),
                           type->readOnly);
    // Deduce the final object before evaluation. Evaluating a braced
    // aggregate as a temporary would discard the lifetime of member lists.
    if (init->form == Form::construct && init->type->tag == Tag::Record &&
        (listElement(unit, init->type) ||
         (!type->deducedClass() && init->token.text == "{" && unit.record(init->type).aggregate())))
        return t.qualified(init->type, type->readOnly);
    return type;
}

ConstantObject Evaluator::object(Variable& var, const Function* active, Ty context) {
    Frame frame;
    frame.active = active;
    frame.staticContext = context;
    if (auto it = unit.staticMembers.find(var.name.text); it != unit.staticMembers.end())
        frame.staticContext = it->second.owner;
    auto pattern = arrayBound(unit, var);
    if (t.plain(pattern) == t.exact) {
        auto init = var.init;
        if (!init) fail(var.name, "decltype(auto) requires an initializer");
        if (init->form == Form::list) {
            if (init->token.text != "(" || init->args.size() != 1)
                fail(var.name, "decltype(auto) requires a single expression");
            init = init->args.front();
        }
        auto exact = expressionType(init, argument(init, frame, false));
        if (var.flags.placeholder) typeContext(frame).checkPlaceholder(var.flags, t.exact, exact);
        var.type = t.qualified(exact);
    } else {
        var.type = listDeduction(pattern, var.init, frame);
        if (var.flags.placeholder && !var.type->undeduced())
            typeContext(frame).checkPlaceholder(var.flags, pattern, var.type);
    }
    if (!var.init && var.type->tag != Tag::Record && !var.flags.staticInit)
        fail(var.name, "constexpr object requires an initializer");
    bool zero = false;
    if (!var.init && var.flags.staticInit) {
        auto element = var.type;
        while (element->tag == Tag::Array)
            element = element->sub;
        // Scalars with static storage start at zero. A class constructor
        // must still supply every required member of its constant result.
        zero = element->tag != Tag::Record;
        if (zero && readOnly(element)) fail(var.name, "const object requires an initializer");
    }
    Place dest;
    if (var.type->reference() && var.type->undeduced()) {
        auto init = var.init;
        if (!init) fail(var.name, "reference requires an initializer");
        if (init->form == Form::list && init->args.size() == 1) init = init->args.front();
        auto value = argument(init, frame, false);
        var.type = deduceAutoType(t, var.type, value.type(), value.lvalue(), var.name);
        if (var.flags.placeholder) typeContext(frame).checkPlaceholder(var.flags, pattern, var.type);
    }
    if (var.type->undeduced()) {
        auto value = argument(var.init, frame, true);
        var.type = t.qualified(deduceAutoType(t, var.type, value.type(), value.lvalue(), var.name));
        if (var.flags.placeholder) typeContext(frame).checkPlaceholder(var.flags, pattern, var.type);
        if (var.type->dataPointer()) {
            auto ptr = converted(value, frame, var.name, true, var.type);
            dest = storage(var.type, var.name);
            cells[dest.first] = Cell::scalar(cast(var.name, scalar(ptr, var.name, true), var.type, &frame));
        } else if (var.type->tag != Tag::Record) {
            if (!var.type->numeric() && !var.type->functionPointer() && !var.type->memberPointer() &&
                var.type->tag != Tag::Enum)
                fail(var.name, "unsupported constexpr auto type");
            return {var.type, {scalar(value, var.name, true).bits}};
        } else
            dest = byValue(var.type, value, var.name, frame);
    } else {
        dest = storage(var.type, var.name);
        initialize(dest, var.init, frame, var.name,
                   {.zero = zero,
                    .staticStorage = !var.local || var.flags.internal,
                    .staticReference = var.type->reference()});
    }
    return freezeObject(dest, var.name);
}

// Record the actual active subobjects once. Looking up an address later
// must not depend on how it was formed (field name, pointer-to-member,
// reference, base conversion, etc.). Never follow references here.
static void markMutable(Unit& unit, ConstantObject& image, Ty type, Index offset, const Token& at) {
    auto recordType = type;
    while (recordType->tag == Tag::Array)
        recordType = recordType->sub;
    if (recordType->tag != Tag::Record || !unit.record(recordType).mutableStorage) return;
    if (type->tag == Tag::Array) {
        auto stride = unit.cells(type->sub, at.location);
        for (Index i = 0; i < type->count; ++i)
            markMutable(unit, image, type->sub, offset + i * stride, at);
        return;
    }
    const auto& record = unit.record(type);
    auto mark = [&](const Field& field) {
        if (unit.emptyMember(field.var)) return;
        auto first = offset + field.offset;
        if (field.var.flags.mutable_) {
            if (image.mutableCells.empty()) image.mutableCells.resize(image.cells.size());
            auto count = unit.cells(field.var.type, at.location);
            for (Index i = 0; i < count; ++i)
                image.mutableCells[first + i] |= field.var.bits.mask();
        } else
            markMutable(unit, image, field.var.type, first, at);
    };
    if (record.union_) {
        auto it = image.members.find({offset, record.depth});
        if (it != image.members.end() && it->second) mark(*it->second);
        return;
    }
    for (auto base : record.bases)
        markMutable(unit, image, base.type, offset + base.offset, at);
    for (auto& field : record.fields)
        mark(field);
}

ConstantObject Evaluator::freezeObject(Place dest, const Token& at) {
    ConstantObject result{dest.type, {}};
    auto count = unit.cells(dest.type, at.location);
    result.cells.reserve(count);
    copyMembers(result.members, 0, dest, count, at);
    for (Index i = 0; i < count; ++i) {
        const auto& cell = cells[dest.first + i];
        if (cell.missing) fail(at, "uninitialized element in constexpr object");
        if (cell.borrow != Borrow::none) {
            result.pointers.push_back(freeze(i, cell, at));
            result.cells.push_back(0); // never store an evaluator cursor in the image
        } else
            result.cells.push_back(cell.bits);
    }
    markMutable(unit, result, dest.type, 0, at);
    return result;
}

void Evaluator::declare(const Variable& var, Frame& frame) {
    Expression init{*this};
    if (var.flags.internal || var.flags.external)
        fail(var.name, "expected an automatic variable in constant expression");
    if (auto it = unit.constantObjects.find(var.name.text);
        var.flags.constant && it != unit.constantObjects.end()) {
        frame.locals.push_back({var.name.text, immutable(it->first)});
        return;
    }
    auto type = listDeduction(arrayBound(unit, var, typeContext(frame).resolve(var.type, var.name),
                                         [&](E e) { return argumentType(argument(e, frame, false)); }),
                              var.init, frame);
    if (var.flags.placeholder && !type->undeduced())
        typeContext(frame).checkPlaceholder(var.flags, var.type, type);
    if (type->reference() || type->undeduced() || !var.bindings.empty()) {
        if (!var.init) fail(var.name, "missing initializer");
        if (type->reference() && var.init->form == Form::list &&
            (type->sub->tag == Tag::Array || listElement(unit, type))) {
            bind(frame, var, listArgument(var.init, type, frame, true), frame);
            return;
        }
        auto init = var.init;
        if (type->reference() && init->form == Form::list && init->args.size() == 1 &&
            init->args.front()->form != Form::list)
            init = init->args.front(); // preserve the argument's value category
        auto value = argument(init, frame, true, type->functionReference() ? t.pointer(type->sub) : nullptr);
        if (type->reference() && type->sub->tag == Tag::Record && value.type()->tag == Tag::Record &&
            var.init->form == Form::list && var.init->token.text == "(")
            value = converted(value, frame, var.name, true, type, true);
        bind(frame, var, value, frame);
        return;
    }
    if (!type->numeric() && !type->pointer() && !type->memberPointer() && !type->object() &&
        type->tag != Tag::Enum)
        fail(var.name, "unsupported local type in constant expression");
    auto place = storage(type, var.name);
    own(frame, place);
    frame.locals.push_back({var.name.text, place});
    if (var.init || type->object())
        initialize(place, var.init, frame, var.name, {.zero = false});
    else if (readOnly(type))
        fail(var.name, "missing initializer");
}

// A reference may initialize an as-yet unwritten cell. Keep the alias, and
// take a scalar snapshot now if a by-value conversion would be legal.
Argument Evaluator::capture(Place place, const Token& at, bool execute) {
    if (!place.type) mismatch(at, "expected an object in constant expression");
    if (place.type->tag == Tag::Function) return {read(place, at, execute), place};
    bool available =
        place.first != none ? !(cells[place.first].missing & place.bits.mask()) : !place.frozen.empty();
    if (!execute || place.type->object() || !available || !active(place) || place.frozenMutable())
        return {{}, place};
    return {read(place, at, true), place};
}

Argument Evaluator::callShape(E e, Frame& frame) {
    if (e->form != Form::list) return argument(e, frame, false);
    Step step(*this, e->token);
    Argument shape{{t.unit, 0}};
    shape.elements = inspectList(e, [&](E arg) { return argumentType(callShape(arg, frame)); });
    return shape;
}

Argument Evaluator::listArgument(E e, Ty param, Frame& frame, bool extend) {
    auto type = param->reference() ? param->sub : param;
    if (!type->object()) {
        if (e->args.empty()) return {{type, 0}};
        if (e->args.size() != 1) fail(e->token, "too many scalar initializers");
        if (e->args.front()->form == Form::list && !e->args.front()->member.empty())
            fail(e->token, "designators require an aggregate class");
        return argument(e->args.front(), frame, true, type->codePointer() ? type : nullptr);
    }
    if (param->reference() && type->object()) {
        auto source = singleArgument(e, frame);
        if (referenceRelated(unit, source.type, type)) return argument(e->args.front(), frame, true);
    }
    if (type->tag == Tag::Array && !type->count)
        fail(e->token, "braced array argument requires a known bound");
    auto value = storage(type, e->token);
    if (extend) own(frame, value);
    initialize(value, e, frame, e->token);
    value.category = Category::temporary;
    return {{}, value};
}

Argument Evaluator::memberValue(E e, Frame& frame, bool execute, Ty callbackType) {
    const auto& at = e->token;
    auto base = receiver(e, frame, execute);
    if (unit.record(base.type).lambda) fail(at, "cannot access a lambda capture as a member");
    if (auto result = field(base, e->member, frame, at, execute, e); result.type) {
        if (e->templateId()) mismatch(at, "expected a member template");
        return {{}, result};
    }
    auto name = at;
    name.text = e->member;
    if (auto owner = methodOwner(base, name, frame); owner.type) {
        if (auto pos = name.text.rfind("::"); pos != std::string::npos) name.text.erase(0, pos + 2);
        name.text = owner.type->name + "::" + name.text;
        Expr source{Form::name, name};
        source.arguments = e->arguments;
        source.explicitTemplate = e->explicitTemplate;
        if (auto fn = callback(&source, frame, callbackType)) return functionValue(*fn);
        mismatch(at, "cannot take an instance method through an object");
    }
    mismatch(at, "unknown member '" + e->member + "'");
}

// Type queries about allocation must neither invoke a script allocator
// nor evaluate a constructor. Only check the operand and its initialization.
Literal Evaluator::probeStorage(E e, Frame& frame) {
    const auto& at = e->token;
    auto completeObjectType = [&](Ty type) {
        while (type->tag == Tag::Array && type->count)
            type = type->sub;
        return !type->reference() && type->tag != Tag::Array && type->tag != Tag::Function &&
               type->tag != Tag::Void && (type->tag != Tag::Record || unit.record(type).size);
    };
    auto operandType = [&](E arg) {
        auto type = argument(arg, frame, false).type();
        return type->tag == Tag::Array ? t.pointer(type->sub) : type;
    };
    if (e->form != Form::allocation) {
        auto type = operandType(e->args.front());
        if (!type->dataPointer() || !completeObjectType(type->sub) ||
            !destructible(unit, type->sub, frame.active, frame.context()))
            mismatch(at, "delete requires a pointer to a destructible object");
        return {t.unit, 0};
    }
    auto type = e->type;
    auto placement = e->args[0], length = e->args[1], init = e->args[2];
    if (type->undeduced()) {
        auto source = argument(init->args.front(), frame, false);
        type = deduceAutoType(t, type, source.type(), source.lvalue(), at);
    }
    if (!completeObjectType(type)) mismatch(at, "invalid allocated type");
    if (placement) {
        auto p = operandType(placement);
        if (!p->dataPointer() || readOnly(p->sub))
            mismatch(at, "placement new requires a writable data pointer");
    }
    if (length && !operandType(length)->integral()) mismatch(at, "new array bound must be integral");
    if (!init) {
        if (!canDefaultInitialize(unit, at, type, frame.context(), !length))
            mismatch(at, "invalid default initialization");
    } else if (!length) {
        Expr construction{Form::construct, init->token, init->args, type};
        checkConstruction(&construction, frame, ConstructionSite::singleNew);
    } else {
        auto check = [&](auto& visit, Ty element, E list, std::optional<Word> bound) -> void {
            if (auto literal = characterInitializer(element, list)) {
                if (bound && decodeLiteral(literal->token).size() >= *bound)
                    mismatch(at, "string does not fit including its terminator");
                return;
            }
            if (list->form != Form::list) mismatch(at, "invalid array initializer");
            ArrayCursor cursor{unit, list};
            Word provided = 0;
            while (auto item =
                       cursor.take(element, [&](E e) { return argumentType(argument(e, frame, false)); })) {
                ++provided;
                if (bound && provided > *bound) mismatch(at, "too many initializers for new array");
                if (element->tag == Tag::Array) {
                    visit(visit, element->sub, item, element->count);
                    continue;
                }
                Expr construction{Form::construct, list->token, {item}, element};
                if (item->form == Form::list) construction.args = item->args;
                checkConstruction(&construction, frame, ConstructionSite::arrayElement);
            }
            // A known bound with every element supplied needs no default tail.
            if (!bound || provided < *bound) {
                Expr tail{Form::construct, list->token, {}, element};
                checkConstruction(&tail, frame, ConstructionSite::arrayElement);
            }
        };
        std::optional<Word> bound;
        if (length->form == Form::literal) bound = expr(length, frame, true).bits;
        check(check, type, init, bound);
    }
    return {t.pointer(type), 0};
}

void Evaluator::checkConstruction(E e, Frame& frame, ConstructionSite site) {
    const auto& at = e->token;
    auto type = e->type;
    if (type->deducedClass() || type == t.unit) return;
    if (at.text == "(" && type->tag == Tag::Array && !e->args.empty())
        mismatch(at, "array functional cast requires an empty argument list");
    auto probe = [&](E arg) { return argumentType(callShape(arg, frame)); };
    auto narrow = [&](std::size_t i, Ty from, Ty to) {
        if (from && !from->object() && !to->object())
            checkListConversion(unit, e->args[i], from, to, {}, frame.context(), frame.active, true);
    };
    if (at.text == "{" && type->tag == Tag::Record) {
        auto& rec = unit.record(type);
        if (!rec.size || rec.abstract() ||
            (site != ConstructionSite::singleNew && !destructible(unit, type, frame.active, frame.context())))
            mismatch(at, "invalid list construction");
        if (rec.aggregate() || listElement(unit, type)) {
            auto items = inspectList(e, probe);
            if (items->size() == 1 && unit.base(items->front().type, type)) {
                if (!validArgument(unit, items->front(), type, false, frame.active, frame.context(), true))
                    mismatch(at, "invalid list copy");
            } else if (!acceptsList(unit, rec, items))
                mismatch(at, "invalid aggregate initialization");
            else if (rec.bases.empty() && !rec.union_ && items->size() <= rec.fields.size()) {
                for (std::size_t i = 0; i < items->size(); ++i) {
                    auto field = rec.fields[i].var.type;
                    if (field->tag == Tag::Array || !(*items)[i].designator.empty()) break;
                    narrow(i, (*items)[i].type, field);
                }
            }
            return;
        }
        if (auto fn = listConstructor(unit, rec, e, probe)) {
            if (fn->flags.deleted ||
                !unit.accessible(fn->original().owner, fn->flags.access, frame.active, frame.context()))
                mismatch(at, "inaccessible list constructor");
            return;
        }
    }
    // A single parenthesized scalar uses explicit cast semantics.
    if (site == ConstructionSite::expression && at.text == "(" && !type->object() && !type->memberPointer() &&
        e->args.size() == 1) {
        argument(e->args.front(), frame, false);
        return;
    }
    std::vector<ArgumentType> shapes;
    for (auto arg : e->args)
        shapes.push_back(probe(arg));
    if (at.text == "{" && !type->object() && shapes.size() == 1) {
        auto from = shapes.front().type;
        narrow(0, from, type);
        if (site != ConstructionSite::arrayElement && type->tag == Tag::Enum &&
            unit.fixedEnums.contains(t.plain(type)) && from->integral())
            return;
    }
    const Function* selected = nullptr;
    if (!canConstruct(unit, at, type, shapes, frame.context(), selected, site == ConstructionSite::singleNew))
        mismatch(at, "invalid direct initialization");
    if (at.text == "{" && (selected || type->tag == Tag::Array))
        for (std::size_t i = 0; i < shapes.size(); ++i)
            narrow(i, shapes[i].type, selected ? selected->parameters[i + 1].type : type->sub);
}

Argument Evaluator::argument(E e, Frame& frame, bool execute, Ty callbackType) {
    // Forward directly to other recursive evaluators. The temporary
    // expression, conversion and storage machinery is only needed below.
    if (pending(e)) return resolvedArgument(e, frame, execute, callbackType);
    if (e->form == Form::call) return call(e, frame, execute);
    if (e->form == Form::index) return subscript(e, frame, execute);
    if (e->form == Form::conditional) return conditional(e, frame, execute);
    if (e->form == Form::binary || e->form == Form::postfix ||
        (e->form == Form::unary && !dereferencesThis(e)))
        return operation(e, frame, execute, callbackType);
    return materializeArgument(e, frame, execute, callbackType);
}

Argument Evaluator::resolvedArgument(E e, Frame& frame, bool execute, Ty callbackType) {
    Step step(*this, e->token);
    auto copy = resolved(e, frame);
    return argument(&copy, frame, execute, callbackType);
}

Argument Evaluator::materializeArgument(E e, Frame& frame, bool execute, Ty callbackType) {
    if (e->form == Form::typeInfo) {
        Step step(*this, e->token);
        const auto operand = e->type ? Argument{{e->type, 0}} : argument(e->args.front(), frame, false);
        auto subject = operand.type();
        auto info = unit.typeInfo(subject, e->token);
        if (!execute) return {{}, {info}};
        if ((operand.lvalue() || operand.xvalue()) && subject->tag == Tag::Record &&
            unit.record(subject).polymorphic)
            fail(e->token, "dynamic typeid in constant expression");
        auto place = immutable(unit.descriptor(subject, e->token).name.text);
        place.type = info;
        return {{}, place};
    }
    if (!execute && substituting && e->form == Form::construct && !e->type->deducedClass()) {
        checkConstruction(e, frame);
        if (e->type->tag == Tag::Array) return {{}, {e->type, none, {}, Category::temporary}};
    }
    if (e->form == Form::name && e->token.text == "this")
        return {pointer(requireThis(frame, e->token, execute), e->token, execute)};
    if (e->form == Form::name)
        if (auto fn = callback(e, frame, callbackType)) return functionValue(*fn);
    if (e->form == Form::member) {
        Step step(*this, e->token);
        auto value = memberValue(e, frame, execute, callbackType);
        return value.place.type ? capture(value.place, e->token, execute) : value;
    }
    if (e->form == Form::convert && e->token.text == "reinterpret_cast" && execute)
        fail(e->token, "reinterpret_cast in constant expression");
    if (e->form == Form::convert && e->token.text == "const_cast") {
        Step step(*this, e->token);
        auto value = argument(e->args.front(), frame, execute);
        if (e->type->reference()) {
            if (value.place.bits) mismatch(e->token, "cannot form reference cast to a bit-field");
            checkConstCast(t, e->token, value.type(), e->type);
            bool rvalue = e->type->tag == Tag::RReference;
            if (!value.place.type || (!rvalue && !value.lvalue()))
                fail(e->token, "const_cast requires a glvalue of the proper category");
            value.place.type = e->type->sub;
            value.place.category = e->type->yieldsXvalue() ? Category::xvalue : Category::lvalue;
            return capture(value.place, e->token, execute);
        }
        if (value.type()->tag == Tag::Array) value = {pointer(value.place, e->token, execute, true)};
        checkConstCast(t, e->token, value.type(), e->type);
        auto raw = scalar(value, e->token, execute);
        return {{t.plain(e->type), raw.bits}};
    }
    if (e->form == Form::convert && e->type->reference() && e->args.size() == 1) {
        Step step(*this, e->token);
        auto value =
            converted(argument(e->args.front(), frame, execute), frame, e->token, execute, e->type, true);
        auto target = e->type->sub;
        bool rvalue = e->type->tag == Tag::RReference;
        if (value.place.type && target->tag == Tag::Record && value.type()->tag == Tag::Record &&
            t.plain(target) != t.plain(value.type()) && (!readOnly(value.type()) || readOnly(target))) {
            if (auto base = unit.base(target, value.type())) {
                if (base->offset == none) fail(e->token, "ambiguous base class");
                if (!unit.accessibleBase(target, *base, frame.active, frame.context()))
                    fail(e->token, "inaccessible base class");
                value.place = baseView(value.place, target, -Signed(base->offset), e->token);
            }
        }
        if (value.place.bits) {
            if (!rvalue && !readOnly(target))
                mismatch(e->token, "cannot bind non-const reference to a bit-field");
            value = {scalar(value, e->token, execute)};
        }
        if (!value.place.type && (rvalue || readOnly(target)) && target->numeric()) {
            Place slot{target};
            if (execute) {
                slot = storage(target, e->token);
                cells[slot.first] = Cell::scalar(cast(e->token, value.value, target));
            }
            value = capture(slot, e->token, execute);
        }
        if (!value.place.type || !sameReferenceSlot(t, value.type(), target) ||
            (readOnly(value.type()) && !readOnly(target) && e->token.text != "(") ||
            (!rvalue && !value.lvalue() && !readOnly(target)))
            fail(e->token, "unsupported constexpr reference cast");
        value.place.type = target;
        value.place.category = e->type->yieldsXvalue() ? Category::xvalue : Category::lvalue;
        return value;
    }
    if (e->form == Form::name || e->form == Form::lambda || dereferencesThis(e) ||
        e->token.kind == TokenKind::string ||
        (e->form == Form::construct && (e->type->tag == Tag::Record || e->type->deducedClass()))) {
        return capture(address(e, frame, execute), e->token, execute);
    }
    Argument result{expr(e, frame, execute)};
    result.nullConstant = e->form == Form::literal && e->token.kind == TokenKind::number &&
                          result.value.type->integral() && !result.value.bits;
    return result;
}

Argument Evaluator::subscript(E e, Frame& frame, bool execute) {
    Step step(*this, e->token);
    auto base = argument(e->args[0], frame, execute);
    if (base.type()->tag == Tag::Record) {
        std::vector<Argument> indices;
        for (auto arg : std::span(e->args).subspan(1))
            indices.push_back(argument(arg, frame, execute));
        if (auto value = overloaded(e->token, "[]", base, std::move(indices), frame, execute)) return *value;
    }
    if (e->args.size() != 2) fail(e->token, "built-in subscript requires exactly one index");
    if (base.type()->pointer()) {
        auto index = operand(e->args[1], frame, execute);
        if (!index.type->integral()) mismatch(e->token, "array subscript must be integral");
        auto add = e->token;
        add.text = "+";
        auto ptr = pointerArithmetic(add, scalar(base, e->token, execute), index, execute);
        return capture(dereference(ptr, e->token, execute), e->token, execute);
    }
    if (base.type()->tag != Tag::Array || !base.place.type)
        mismatch(e->token, "constant subscript requires an array or operator[]");
    auto index = operand(e->args[1], frame, execute);
    if (!index.type->integral()) mismatch(e->token, "array subscript must be integral");
    auto place = element(base.place, execute ? index.bits : 0, e->token, execute);
    return capture(place, e->token, execute);
}

template <class Select>
std::vector<Argument> Evaluator::arguments(std::span<const E> expressions, Frame& frame, bool execute,
                                           const Function*& selected, Select select, std::size_t prefix) {
    // A braced argument cannot be evaluated before its parameter type
    // is known. Probe all arguments first, then materialize in source order.
    if (!selected && std::ranges::any_of(expressions, [](E e) { return e->form == Form::list; })) {
        std::vector<Argument> shapes;
        for (auto e : expressions)
            shapes.push_back(callShape(e, frame));
        selected = &select(shapes);
        if (!execute) return shapes;
    }
    std::vector<Argument> args;
    for (auto e : expressions) {
        auto arg =
            execute && selected && e->form == Form::list
                ? listArgument(e, selected->parameters[prefix + args.size() + std::size_t(selected->method())].type,
                               frame)
                : argument(e, frame, execute);
        // Even a scalar may invoke a converting constructor. Resolve its
        // parameter before executing the next argument, without evaluating
        // later side effects or re-entering this path from a type probe.
        if (execute && !selected && expressions.size() > 1) {
            std::vector<Argument> types{arg};
            for (auto later : expressions.subspan(1))
                types.push_back(argument(later, frame, false));
            selected = &select(types);
        }
        if (selected) {
            auto& param = selected->parameters[prefix + args.size() + std::size_t(selected->method())];
            arg = converted(arg, frame, e->token, true, param.type);
            // Construct the by-value parameter in source order. Capturing
            // just the storage would defer a forwarding constructor until
            // after later arguments and could lose writes to the original.
            if (execute && param.type->tag == Tag::Record && args.size() + 1 < expressions.size()) {
                arg.place = byValue(param.type, arg, e->token, frame);
                arg.place.category = Category::temporary;
            }
        }
        if (e->listElement || e->form == Form::list) arg.listSource = e;
        args.push_back(arg);
    }
    return args;
}

void Evaluator::bind(Frame& frame, const Variable& param, Argument arg, const Frame& caller) {
    if (!param.bindings.empty()) return decompose(frame, param, arg);
    auto pattern = typeContext(frame).resolve(param.type, param.name);
    if (pattern == t.exact && param.init) pattern = expressionType(param.init, arg);
    auto init = &frame == &caller ? param.init : arg.listSource;
    arg = converted(arg, caller, param.name, true, pattern);
    if (!pattern->reference() && !arg.value.type && arg.place.declaration && !arg.place.type->object())
        arg.value = read(arg.place, param.name, true);
    if (init && arg.value.type)
        checkListConversion(unit, init, arg.value.type, pattern, arg.value.bits, caller.context(),
                            caller.active);
    bool ref = pattern->reference();
    bool forward = pattern->tag == Tag::RReference && pattern->sub == t.deduced;
    bool rvalue = pattern->tag == Tag::RReference && !(forward && arg.lvalue());
    Ty type = ref ? pattern->sub : pattern;
    if (!ref && type->undeduced() && arg.type()->tag == Tag::Function)
        type = deduceAutoType(t, type, arg.type(), arg.lvalue(), param.name);
    if (type->tag == Tag::Auto)
        type = t.qualified(arg.type(), type->readOnly || (ref && readOnly(arg.type())));
    if (type->pointer() && type->sub->tag == Tag::Auto) {
        if (!arg.type()->pointer()) fail(param.name, "expected a pointer initializer");
        auto sub = t.qualified(arg.type()->sub, type->sub->readOnly || readOnly(arg.type()->sub));
        type = t.qualified(t.pointer(sub), type->readOnly);
    }
    if (param.flags.placeholder)
        typeContext(frame).checkPlaceholder(param.flags, param.type, ref ? t.reference(type, rvalue) : type);
    if (ref && arg.place.bits && !rvalue && !readOnly(type))
        fail(param.name, "cannot bind non-const reference to a bit-field");
    if (ref && rvalue && arg.lvalue() && type->tag != Tag::Function &&
        referenceRelated(unit, arg.type(), type))
        fail(param.name, "cannot bind rvalue reference to lvalue");
    if (ref && arg.place.type && !arg.place.bits && sameReferenceSlot(t, arg.place.type, type)) {
        // A reference returned by an operator does not extend the lifetime
        // of a temporary receiver. A call parameter only lasts for this call.
        if (&frame == &caller && arg.place.temporaryReference && arg.place.lifetime >= frame.firstLocal)
            fail(param.name, "dangling constexpr reference to a temporary");
        if (readOnly(arg.place.type) && !readOnly(type)) fail(param.name, "reference discards const");
        if (!rvalue && !readOnly(type) && !arg.lvalue())
            fail(param.name, "non-const reference requires an lvalue");
        arg.place.type = type;
        arg.place.declared = t.reference(type, rvalue);
        if (&frame == &caller && arg.place.lifetime >= frame.firstLocal) own(frame, arg.place);
        if (&frame != &caller) {
            if (frame.canReturnAddress()) frame.borrowed.push_back(arg.place);
            arg.place.temporaryReference = false;
        }
        arg.place.category = Category::lvalue;
        frame.locals.push_back({param.name.text, arg.place});
        return;
    }
    if (ref && !rvalue && !readOnly(type)) fail(param.name, "expected a local variable for reference");
    if (type->tag == Tag::Record) {
        auto place = byValue(type, arg, param.name, caller);
        own(frame, place);
        frame.locals.push_back({param.name.text, place});
        return;
    }
    if (!type->numeric() && !type->pointer() && !type->memberPointer() && type->tag != Tag::Enum)
        fail(param.name, "unsupported constexpr parameter type");
    if (!arg.type()) fail(param.name, "expected an initialized constant scalar argument");
    auto x = cast(param.name, scalar(arg, param.name, true), type, &caller);
    if (&frame != &caller && frame.canReturnAddress() && x.type->dataPointer() && x.bits)
        frame.borrowed.push_back(cursor(x, param.name).owner);
    auto slot = storage(type, param.name);
    if (ref) slot.declared = t.reference(type, rvalue);
    if (!ref || &frame == &caller) own(frame, slot);
    cells[slot.first] = Cell::scalar(x);
    if (ref && &frame != &caller && frame.canReturnAddress()) {
        slot.category = Category::temporary;
        frame.borrowed.push_back(slot);
        slot.category = Category::lvalue;
    }
    if (!param.name.text.empty()) frame.locals.push_back({param.name.text, slot});
}

void Evaluator::decompose(Frame& frame, const Variable& var, Argument source, bool execute,
                          std::string_view projected) {
    const auto& at = var.name;
    if (!source.place.type || !source.type()->object())
        fail(at, "expected an array or record for structured binding");
    bool ref = var.type->reference();
    bool immutable = ref ? var.type->sub->readOnly : var.type->readOnly;
    if (var.type->tag == Tag::Reference && !source.lvalue() && !immutable)
        fail(at, "cannot bind non-const reference to temporary");
    if (var.type->tag == Tag::RReference && source.lvalue() && immutable)
        fail(at, "cannot bind const rvalue reference to lvalue");
    if (execute && ref && source.place.temporaryReference && source.place.lifetime >= frame.firstLocal)
        fail(at, "dangling constexpr reference to a temporary");

    // A structured declaration creates one hidden object or reference.
    // Every name is an lvalue into it, including the elements of an array
    // copied without the usual array-to-pointer conversion of plain auto.
    auto type = source.type();
    if (immutable)
        type = t.qualified(type);
    else if (!ref && type->tag == Tag::Record)
        type = t.plain(type);
    auto object = !execute || ref || !projected.empty() ? source.place : byValue(type, source, at, frame);
    object.type = type;
    object.category = Category::lvalue;
    if (execute && projected.empty() && (!ref || object.lifetime >= frame.firstLocal)) own(frame, object);
    auto selected = [&](const Token& token) { return projected.empty() || projected == token.text; };
    std::set<std::string_view> names;
    auto expose = [&](const Token& name, Place member) {
        if (!member.type) fail(name, "missing constexpr binding element");
        if (!names.insert(name.text).second) fail(name, "duplicate structured binding name");
        member.category = Category::lvalue;
        if (!member.declared || !member.declared->reference()) member.declared = member.type;
        frame.locals.push_back({name.text, member});
    };
    if (type->tag == Tag::Record && unit.record(type).primary == "std::array") {
        object = field(object, "storage", frame, at, execute);
        if (!object.type || object.type->tag != Tag::Array) fail(at, "invalid std::array storage");
        type = object.type;
    }
    if (type->tag == Tag::Array) {
        if (var.bindings.size() != type->count) fail(at, "array binding count mismatch");
        for (Index i = 0; i < type->count; ++i)
            expose(var.bindings[i], element(object, i, at, execute));
        return;
    }
    auto& record = unit.record(type);
    if (record.union_) fail(at, "cannot decompose a union");
    if (record.lambda) fail(at, "cannot decompose a lambda closure");
    if (record.primary == "std::tuple") {
        if (record.arguments.size() != var.bindings.size()) fail(at, "tuple binding count mismatch");
        // Follow the script header's head and tail once, just as the VM
        // generator does. No get<I>() template instantiations are required.
        for (auto& name : var.bindings) {
            auto head = field(object, "head", frame, name, execute && selected(name));
            auto tail = field(object, "tail", frame, name, execute);
            if (!head.type || !tail.type || tail.type->tag != Tag::Record ||
                unit.record(tail.type).primary != "std::tuple")
                fail(name, "invalid std::tuple storage");
            expose(name, head);
            object = tail;
        }
        return;
    }
    bool lvalue = ref && (var.type->tag == Tag::Reference || source.lvalue());
    auto accessors = tupleAccessors(unit, type, lvalue, var, frame.active, frame.context());
    if (!accessors.empty()) {
        object.category = lvalue ? Category::lvalue : Category::xvalue;
        for (std::size_t i = 0; i < accessors.size(); ++i) {
            auto& name = var.bindings[i];
            auto [element, fn, delta, member] = accessors[i];
            if (!execute || !projected.empty()) {
                Place slot{element->reference() ? element->sub : element};
                slot.declared = element;
                expose(name, slot);
                continue;
            }
            if (!names.insert(name.text).second) fail(name, "duplicate structured binding name");
            Target target{fn, {}, true};
            std::vector<Argument> args;
            if (!member)
                args.push_back({{}, object});
            else if (fn->method())
                target.self = baseView(object, t.qualified(fn->owner, readOnly(type)), delta, name);
            auto value = invoke(target, frame, name, args, true);
            Variable param{name, t.reference(element, !value.lvalue())};
            bind(frame, param, value, frame);
            // The local outlives the synthetic parameter. Keep both the
            // stable spelling and the declared tuple_element type.
            auto& local = frame.locals.back();
            local.name = name.text;
            local.place.declared = element;
        }
        return;
    }
    object = dataOwner(object, at);
    if (!object.type) fail(at, "member binding count mismatch");
    if (unit.record(object.type).lambda) fail(at, "cannot decompose a lambda closure");
    auto& fields = unit.record(object.type).fields;
    if (fields.size() != var.bindings.size()) fail(at, "member binding count mismatch");
    for (std::size_t i = 0; i < fields.size(); ++i)
        if (selected(var.bindings[i]))
            expose(var.bindings[i], field(object, fields[i].var.name.text, frame, at, execute));
}

Literal Evaluator::binary(const Token& at, Literal a, Literal b, bool execute) {
    if (a.type->pointer() || b.type->pointer() || a.type == t.null || b.type == t.null)
        return pointerArithmetic(at, a, b, execute);
    // Arithmetic planning only checks the operand types. It does not
    // instantiate declarations or evaluate either operand.
    Arithmetic plan;
    try {
        plan = arithmetic(t, at, a.type, b.type);
    } catch (const Error& error) {
        if (substituting) throw SubstitutionFailure(error.location, error.what());
        throw;
    }
    if (!execute) return {plan.result, 0};
    auto x = cast(at, a, plan.lhs).bits;
    auto y = cast(at, b, plan.rhs).bits;
    if (plan.swap) std::swap(x, y);
    auto bits = adventure::vm::evaluate(plan.op, x, y);
    if (!bits) fail(at, "undefined arithmetic in constant expression");
    if (plan.result == t.boolean) *bits = (*bits != 0) != plan.invert;
    return {plan.result, *bits};
}

Argument Evaluator::modify(E e, Frame& frame, bool execute) {
    const auto& at = e->token;
    bool increment = e->form != Form::binary;
    auto lhs = e->args[0];
    Ty callbackType = nullptr;
    if (at.text == "=") {
        auto source = e->args[1];
        if (source->form == Form::unary && source->token.text == "&") source = source->args[0];
        if (source->form == Form::member || source->form == Form::name) {
            auto target = argument(lhs, frame, false).type();
            if (target->codePointer()) callbackType = target;
        }
    }
    auto value = increment ? Argument{{t.integer, 1}} : argument(e->args[1], frame, execute, callbackType);
    if (!execute && substituting && at.text == "=") {
        auto receiver = argument(lhs, frame, false);
        const Function* selected = nullptr;
        if (!canAssign(unit, at, argumentType(receiver), argumentType(value), frame.context(), selected))
            mismatch(at, "invalid assignment");
        if (selected) return invoke({selected, receiver.place, true}, frame, at, {value}, false);
        return {{}, {receiver.type()}};
    }
    if (at.text == "=" && value.type()->tag == Tag::Record) {
        auto receiver = argument(lhs, frame, false);
        auto target = receiver.type();
        if (target->tag != Tag::Record)
            value = converted(value, frame, at, execute, target);
        else if (unit.base(value.type(), target))
            value = asBase(value, target, frame, at, Slice::assignment);
        else if (!tupleRecord(unit.record(target)))
            value = converted(value, frame, at, execute, target);
        if (target->tag == Tag::Record && t.plain(target) == t.plain(value.type()) &&
            !tupleRecord(unit.record(target))) {
            auto choice = chooseAssignment(unit, unit.record(target), argumentType(receiver),
                                           argumentType(value), at, substituting);
            if (auto fn = choice.fn) {
                if (choice.deleted) mismatch(at, "use of deleted assignment operator");
                if (!unit.accessible(fn->original().owner, fn->flags.access, frame.active, frame.context()))
                    mismatch(at, "inaccessible member function");
                if (!fn->flags.defaulted) {
                    // A by-value RHS must already have its own storage when
                    // evaluating the receiver. References keep the alias.
                    if (execute && choice.parameter->tag == Tag::Record) {
                        value = converted(value, frame, at, true, choice.parameter);
                        value.place = byValue(choice.parameter, value, at, frame);
                        value.place.category = Category::temporary;
                    }
                    auto left = argument(lhs, frame, execute);
                    return invoke({fn, left.place, true}, frame, at, {value}, execute);
                }
            } else if (choice.deleted) {
                mismatch(at, "unsupported constexpr copy of a move-only object");
            }
        }
    }
    // Evaluate the index expressions exactly once, after the right hand side.
    auto left = argument(lhs, frame, execute);
    // tuple and pair assign through reference elements. Run their actual
    // operator=, keeping the checked trivial path for the empty tuple.
    if (at.text == "=" && value.type()->tag == Tag::Record && left.type()->tag == Tag::Record &&
        tupleRecord(unit.record(left.type()))) {
        if (auto result = overloaded(at, "=", left, {value}, frame, execute, e)) return *result;
    }
    // Scalar assignment operators are ordinary member calls. A class
    // copy/move still goes through the checked special-member path below.
    if ((at.text != "=" || value.type()->tag != Tag::Record) &&
        (left.type()->operatorOperand() || value.type()->operatorOperand())) {
        std::vector<Argument> rest;
        if (!increment) rest.push_back(value);
        if (e->form == Form::postfix) rest.push_back({{t.integer, 0}});
        if (auto result = overloaded(at, at.text, left, std::move(rest), frame, execute, e)) return *result;
        value = converted(value, frame, at, execute, nullptr);
    }
    if (at.text != "=" && left.type()->tag == Tag::Record)
        left = converted(left, frame, at, execute, nullptr);
    if (!execute && substituting && !increment && at.text != "=") {
        if (!left.lvalue() || readOnly(left.type()) || left.type()->object() || left.type()->tag == Tag::Enum)
            mismatch(at, "invalid compound assignment target");
        auto op = at;
        op.text.pop_back();
        auto result = binary(op, {t.plain(left.type()), 0}, scalar(value, at, false), false);
        if (!canPass(unit, {result.type}, left.type())) mismatch(at, "invalid compound assignment result");
    }
    auto slot = left.place;
    if (execute && (slot.constObject || (slot.type && readOnly(slot.type))))
        fail(lhs->token, "modification of const variable");
    if (increment) {
        if (auto error = incrementError(unit, left.type(), left.lvalue())) mismatch(at, error);
        // The prefix operation denotes the original object. The postfix
        // operation yields its old value, even in an unevaluated operand.
        if (!execute && e->form == Form::postfix) return {{t.plain(left.type()), 0}};
    }
    if (slot.type && slot.type->tag == Tag::Record && at.text == "=") {
        // An implicit or defaulted assignment returns a reference to
        // the receiver even if the receiver itself was an xvalue.
        if (execute) {
            if (slot.first == none) fail(lhs->token, "constant expression may only modify local variables");
            if (!active(slot)) activate(slot, lhs, at);
            transfer(slot, value, at, frame, true);
        }
        slot.temporaryReference |= slot.category == Category::temporary;
        slot.category = Category::lvalue;
        return {{}, slot};
    }
    if (!execute) return left;
    if (!slot.type || slot.first == none)
        fail(lhs->token, "constant expression may only modify local variables");
    if (!left.lvalue()) fail(lhs->token, "expected a modifiable lvalue in constant expression");
    if (slot.type->object()) fail(lhs->token, "expected a modifiable scalar in constant expression");
    auto rhs = scalar(value, at, true);
    Literal before{};
    if (at.text != "=") {
        before = read(slot, lhs->token, true);
        auto op = at;
        op.text.pop_back();
        auto promoted = before;
        if (slot.promotesToInt()) promoted.type = t.integer;
        if (value.place.promotesToInt()) rhs.type = t.integer;
        rhs = binary(op, promoted, rhs, true);
    }
    auto after = cast(at, rhs, slot.type, &frame);
    if (!active(slot)) activate(slot, lhs, at);
    writeScalar(slot, after);
    if (slot.bits) after = read(slot, at, true); // assignment yields the truncated value
    return e->form == Form::postfix ? Argument{before} : Argument{after, slot};
}

void Evaluator::checkArgument(const Argument& arg, Ty parameter, const Frame& frame, const Token& at) {
    if (!validArgument(unit, argumentType(arg), parameter, !arg.lvalue() && !arg.xvalue(), frame.active,
                       frame.context()))
        mismatch(at, "invalid argument initialization");
}

Literal Evaluator::closurePointer(Ty closure, Ty target, const Frame& frame, const Token& at) {
    auto& rec = unit.record(closure);
    if (!rec.fields.empty() || rec.lambda->captureDefault)
        mismatch(at, "cannot convert a capturing lambda to a function pointer");
    if (rec.lambda->generic && !target) fail(at, "generic lambda requires a target signature");
    // Captureless call operators already have no receiver. Reuse the
    // ordinary symbolic function identity and the target's exact signature.
    Expr source{Form::name, at};
    source.token.text = rec.type->name + "::operator()";
    std::vector<Function*> candidates;
    if (!rec.lambda->generic) candidates.push_back(&ordinaryClosureCall(unit, rec, at));
    return selectCallback(
        unit, &source, target ? target->sub : nullptr, std::move(candidates), frame.active, frame.context(),
        [&](Function& fn) {
            auto result = addressResult(fn);
            if (result->undeduced()) fail(at, "cannot deduce constexpr lambda return type");
            return result;
        },
        substituting);
}

std::optional<Literal> Evaluator::callback(E source, Frame& frame, Ty expected) {
    if (source->form != Form::name || source->local) return {};
    std::optional<Expr> copy;
    if (pending(source)) {
        copy = resolved(source, frame);
        source = &*copy;
    }
    const auto& at = source->token;
    const auto& name = at.text;
    auto names = source->ordinaryNames();
    const bool generic = std::ranges::any_of(
        names, [&](const auto& key) { return unit.functionTemplates.contains(key.first); });
    if ((!generic && !unit.names.contains(name) && name.find("::") == std::string::npos) ||
        (!source->globalName() && (frame.lookup(name).type || uncaptured(frame, at))) ||
        unit.constants.contains(name) || unit.constantObjects.contains(name))
        return {};
    if (!source->globalName() && frame.self.type) {
        if (memberOwner(frame.self, name, frame, at, false).type) return {};
        if (unit.record(frame.self.type).lambda) {
            auto parent = captureThis(frame, at, false);
            if (parent.type && memberOwner(parent, name, frame, at, false).type) return {};
        }
    }
    std::vector<Function*> group;
    if (!source->templateId()) {
        for (auto& fn : unit.functions) {
            auto path = names.find(fn.name.text);
            if (path == names.end() || (path->second && !path->second->contains(fn))) continue;
            auto prior = std::ranges::find_if(group, [&](auto f) { return f->sameDeclaration(fn); });
            if (prior == group.end())
                group.push_back(&fn);
            else if (fn.body)
                *prior = &fn;
        }
    }
    if (group.empty() && !generic && !unit.importingClass(name)) return {};
    return selectCallback(
        unit, source, expected ? expected->sub : nullptr, std::move(group), frame.active, frame.context(),
        [&](Function& fn) { return addressResult(fn); }, substituting);
}

std::optional<Literal> Evaluator::methodAddress(E source, Frame& frame, Ty expected) {
    if (source->form != Form::name) return {};
    std::optional<Expr> copy;
    if (pending(source)) {
        copy = resolved(source, frame);
        source = &*copy;
    }
    return selectMethodAddress(
        unit, source, expected, frame.active, frame.context(),
        [&](Function& fn) { return addressResult(fn); }, substituting);
}

Argument Evaluator::probeValue(Ty result) {
    if (result->tag == Tag::Record) return {{}, {result, none, {}, Category::temporary}};
    if (result->reference())
        return {{}, {result->sub, none, {}, result->yieldsXvalue() ? Category::xvalue : Category::lvalue}};
    return {{result, 0}};
}

Argument Evaluator::projected(E e, Frame& frame, bool execute, Target* target) {
    auto& at = e->token;
    auto& op = at.text;
    auto access = e->args[0];
    auto input = argument(access, frame, execute);
    auto object = op == ".*" ? input.place : dereference(scalar(input, at, execute), at, execute);
    if (!object.type) mismatch(at, "expected an object for data member access");
    auto member = scalar(argument(e->args[1], frame, execute), at, execute);
    auto path = unit.memberBase(object.type, member.type, at, frame.active, frame.context(), substituting);
    auto type = member.type->sub;
    if (member.type->memberFunction()) {
        if (!target) fail(at, "member function access requires a call");
        checkMethodObject(type, object.type, object.category == Category::lvalue, at, substituting);
        if (!execute) return {{type, 0}};
        if (!member.bits) fail(at, "null member function pointer in constant expression");
        auto& fn = unit.symbolicFunction(member.bits, at);
        if (fn.virtualSlot != none) fail(at, "virtual member pointer call in constant expression");
        auto adjustment = static_cast<Signed>(member.bits) >> 32;
        Signed offset = Signed(path.offset) + adjustment;
        auto self = baseView(object, t.qualified(fn.owner, type->constMethod), offset, at);
        // Access was checked at address formation, not at the call site.
        *target = Target{&fn, self, true};
        return {{type, member.bits}};
    }
    if (object.type->readOnly) type = t.qualified(type);
    if (!execute) {
        Place result{type};
        if (object.category != Category::lvalue) result.category = Category::xvalue;
        return {{}, result};
    }
    if (!member.bits) fail(at, "null data member pointer in constant expression");
    if (unit.record(object.type).union_) fail(at, "constexpr union field requires a named access");
    Word offset = member.bits - memberBias + path.offset + object.baseOffset;
    if (offset >= none) fail(at, "invalid data member offset");
    return capture(part(completeObject(object, at), type, Index(offset), at), at, true);
}

Argument Evaluator::operation(E e, Frame& frame, bool execute, Ty callbackType) {
    const auto& at = e->token;
    const auto& op = at.text;
    Step step(*this, at, Step::operation);
    if (op == "++" || op == "--" ||
        (op.ends_with('=') && op != "!=" && op != "==" && op != "<=" && op != ">="))
        return modify(e, frame, execute);
    // Built-in &a[i] and &*p form an address, even at the end of the range.
    // Probe the base's type without re-evaluating its side effects. Keep the
    // usual overload path when a class can define its own operator&.
    auto access = e->args[0];
    if (op == "&" && e->form == Form::unary) {
        if (!callbackType || callbackType->memberFunction())
            if (auto fn = methodAddress(access, frame, callbackType)) return {*fn};
        if (auto fn = callback(access, frame, callbackType)) return {*fn};
        if (auto member = unit.memberAddress(access, frame.active, frame.context(), substituting))
            return {*member};
    }
    if (op == ".*" || op == "->*") return projected(e, frame, execute);
    if (execute && op == "&" && e->form == Form::unary &&
        ((access->form == Form::index && access->args.size() == 2) ||
         (access->form == Form::unary && access->token.text == "*"))) {
        auto type = argument(access->args[0], frame, false).type();
        auto key = at;
        key.text = "operator&";
        if ((type->pointer() || type->tag == Tag::Array) &&
            (type->sub->tag != Tag::Record ||
             (!methodOwner({type->sub}, key, frame).type && !unit.names.contains(key.text) &&
              !unit.adlNames.contains(key.text)))) {
            auto pos = operand(access->args[0], frame, true);
            if (access->form == Form::unary) return {pos};
            auto index = operand(access->args[1], frame, true);
            if (!index.type->integral()) mismatch(at, "array subscript must be integral");
            key.text = "+";
            return {pointerArithmetic(key, pos, index, true)};
        }
    }
    auto first =
        argument(access, frame, execute, op == "&" && e->form == Form::unary ? callbackType : nullptr);
    auto number = [&](Argument arg) {
        auto result = scalar(converted(arg, frame, at, execute, nullptr), at, execute);
        if (arg.place.promotesToInt()) result.type = t.integer;
        return result;
    };
    auto boolean = [&](Argument arg) {
        if (!execute && !substituting) return false;
        auto x = scalar(converted(arg, frame, at, execute, t.boolean, true), at, execute);
        if (!execute) {
            if (!x.type->numeric() && !x.type->pointer() && !x.type->memberPointer() && x.type != t.null)
                mismatch(at, "invalid contextual conversion to bool");
            return false;
        }
        return cast(at, x, t.boolean).bits != 0;
    };
    if (e->form != Form::binary) {
        if (auto result = overloaded(at, op, first, {}, frame, execute, e)) return *result;
        if (op == "+" && first.type()->tag == Tag::Record && unit.record(first.type()).lambda)
            return {closurePointer(first.type(), nullptr, frame, at)};
        if (op == "!") return {{t.boolean, !boolean(first)}};
        if (op == "&") {
            // Static function values are represented by their symbol. A
            // pointer-valued data member always has a distinct place.
            if (access->form == Form::member && !first.place.type && first.type()->functionPointer())
                return first;
            if (!first.lvalue()) mismatch(at, "address of a temporary in constant expression");
            return {pointer(first.place, at, execute)};
        }
        if (op == "*") {
            auto ptr = number(first);
            return capture(dereference(ptr, at, execute), at, execute);
        }
        auto x = number(first);
        if (op == "+" && x.type->pointer()) return {x};
        if (x.type->numeric()) {
            auto promoted = common(t, x.type, t.integer);
            if (op == "+") return {{promoted, x.bits}};
            if (op == "-")
                return {
                    {promoted, *adventure::vm::evaluate(promoted == t.real ? Op::FNEG : Op::NEG, x.bits)}};
            if (op == "~" && promoted != t.real) return {{promoted, ~x.bits}};
        }
        mismatch(at, "not a constant expression");
    }
    if (op == ",") {
        auto second = argument(e->args[1], frame, execute);
        if (first.type() != t.unit && second.type() != t.unit)
            if (auto result = overloaded(at, op, first, {second}, frame, execute, e)) return *result;
        return second;
    }
    if (op == "&&" || op == "||") {
        // A user-defined logical operator is a call. Probe its signature
        // without evaluating the RHS of a built-in short-circuit operation.
        auto method = at;
        method.text = "operator" + op;
        if (methodOwner(first.place, method, frame).type || unit.adlNames.contains(method.text) ||
            unit.names.contains(method.text) || unit.functionTemplates.contains(method.text)) {
            auto type = argument(e->args[1], frame, false);
            if (auto result = overloaded(at, op, first, {type}, frame, false, e)) {
                if (!execute) return *result;
                auto second = argument(e->args[1], frame, true);
                if (auto value = overloaded(at, op, first, {second}, frame, true, e)) return *value;
                fail(at, "no matching overloaded logical operator");
            }
        }
        bool lhs = boolean(first);
        if (!execute && substituting) {
            boolean(argument(e->args[1], frame, false));
            return {{t.boolean, 0}};
        }
        if (lhs == (op == "||")) return {{t.boolean, lhs}};
        return {{t.boolean, truth(e->args[1], frame, execute)}};
    }
    // Even a scalar LHS can construct a class parameter before a
    // reversed comparison. Probe the RHS without running its effects.
    bool delayed = execute && comparisonOperator(op);
    auto second = argument(e->args[1], frame, execute && !delayed);
    auto threeWay = [&](Literal a, Literal b) {
        auto name = at;
        name.text = "std::__adv_compare_scalar";
        if (!unit.functionTemplates.contains(name.text)) mismatch(at, "three-way comparison requires <compare>");
        if (!scalarThreeWay(t, a.type, b.type)) mismatch(at, "invalid three-way comparison operands");
        if (a.type->pointer())
            compositePointer(unit, at, {a.type}, {b.type}, substituting, frame.active, frame.context());
        std::vector<Argument> args{{a}, {b}};
        auto& fn = choose(name, freeFunctions(name, args), args, {});
        return invoke({&fn}, frame, name, args, execute);
    };
    if (first.type()->operatorOperand() || second.type()->operatorOperand()) {
        if (!comparisonOperator(op)) {
            if (auto result = overloaded(at, op, first, {second}, frame, execute, e)) return *result;
        } else {
            auto lookup = [&](const Token& name, bool reverse) {
                std::vector<Argument> args{first, second};
                if (reverse) std::swap(args.front(), args.back());
                auto owner = unit.memberPath(args.front().type(), name.text, true, frame.active,
                                             frame.context(), [&] { charge(name); });
                return ComparisonGroup{owner, freeFunctions(name, args, e)};
            };
            auto choice = chooseComparison(unit, e, {argumentType(first), argumentType(second)}, lookup, {},
                                           substituting);
            if (choice) {
                auto [name, target, owner, rewrite] = *choice;
                auto [fn, part] = target;
                bool reversed = rewrite == Rewrite::reversed;
                if (delayed) {
                    if (reversed || !fn->method()) {
                        auto param = fn->parameters[reversed].type;
                        first = converted(first, frame, access->token, true, param);
                        if (param->tag == Tag::Record) {
                            first.place = byValue(param, first, access->token, frame);
                            first.place.category = Category::temporary;
                        }
                    }
                    second = argument(e->args[1], frame, true);
                }
                std::vector<Argument> args{first, second};
                if (reversed) std::swap(args.front(), args.back());
                auto result = invokeOperator(fn, part, name, args, frame, execute);
                if (rewrite != Rewrite::none && name.text == "operator==" &&
                    (result.type()->tag != Tag::Bool || result.lvalue() || result.xvalue()))
                    mismatch(at, "rewritten operator== must return bool");
                auto negate = [&](Argument value) { return Argument{{t.boolean, !boolean(value)}}; };
                auto compare = [&](Argument order, bool reverse) {
                    Argument zero{{t.integer, 0}};
                    zero.nullConstant = true;
                    if (reverse) std::swap(zero, order);
                    if (auto result = overloaded(at, op, order, {zero}, frame, execute, e)) return *result;
                    if (op == "<=>") return threeWay(number(order), number(zero));
                    return Argument{binary(at, number(order), number(zero), execute)};
                };
                return comparisonResult(op, rewrite, result, negate, compare);
            }
        }
    }
    if (delayed) second = argument(e->args[1], frame, true);
    if (op == "<=>") return threeWay(number(first), number(second));
    auto a = number(first);
    auto b = number(second);
    auto commonAddress = [&] {
        return compositePointer(unit, at, {a.type, false, first.nullConstant},
                                {b.type, false, second.nullConstant}, substituting, frame.active,
                                frame.context());
    };
    if (a.type->memberPointer() || b.type->memberPointer()) {
        if (op != "==" && op != "!=") mismatch(at, "invalid data member pointer operands");
        auto type = commonAddress();
        if (!execute) return {{t.boolean, 0}};
        auto x = cast(at, a, type, &frame);
        auto y = cast(at, b, type, &frame);
        return {{t.boolean, (x.bits == y.bits) == (op == "==")}};
    }
    if ((a.type->pointer() || b.type->pointer() || a.type == t.null || b.type == t.null) &&
        (op == "==" || op == "!=" || op == "<" || op == ">" || op == "<=" || op == ">=")) {
        auto common = commonAddress();
        if (!execute) return {{t.boolean, 0}};
        if (first.nullConstant) a.type = t.null;
        if (second.nullConstant) b.type = t.null;
        if (a.type->pointer() && b.type->pointer() && a.type != b.type) {
            a = cast(at, a, common, &frame);
            b = cast(at, b, common, &frame);
        }
    }
    return {binary(at, a, b, execute)};
}

void Evaluator::specializations(std::vector<Function*>& candidates, Token name,
                                const std::vector<Argument>& args,
                                const std::vector<TemplateArgument>& explicitArgs,
                                const ImportedFunctions* visible) {
    if (!unit.functionTemplates.contains(name.text)) return;
    std::vector<ArgumentType> actual;
    for (auto& a : args)
        actual.push_back(argumentType(a));
    auto instances = Parser::specialize(unit, name, explicitArgs, actual, visible);
    candidates.insert(candidates.end(), instances.begin(), instances.end());
}

// Resolve the same overloads as the generator, then check whether the selected
// definition is constexpr. Template arguments and deduction share Parser's cache.
Target Evaluator::select(E callee, const std::vector<Argument>& args, Place self, const Frame& frame) {
    Token name = callee->token;
    if (callee->form == Form::member) name.text = callee->member;
    auto owner = !self.type && callee->form == Form::name ? unit.importingClass(name.text) : nullptr;
    if (!self.type && !owner) {
        if (callee->form == Form::member) mismatch(name, "unknown class member '" + name.text + "'");
        auto group = freeFunctions(name, args, callee);
        if (substituting && group.empty() && args.empty() && !callee->templateId() &&
            !name.text.contains("::"))
            fail(name, "undeclared function '" + name.text + "'");
        return {&choose(name, group, args, {})};
    }

    if (auto pos = name.text.rfind("::"); pos != std::string::npos) name.text.erase(0, pos + 2);
    auto& record = unit.record(owner ? owner : self.type);
    if (record.usingMethods.contains(name.text)) {
        std::vector<ArgumentType> types;
        for (auto& arg : args)
            types.push_back(argumentType(arg));
        auto lookup = owner ? owner : self.type;
        auto [fn, base] = chooseImported(unit, {lookup, self.category == Category::lvalue}, name, types,
                                         callee->templateId(), {}, substituting);
        if (owner && fn->method()) mismatch(name, "expected an object for member call");
        // Check the using-declaration in its own class, then invoke on the
        // selected subobject even if the original base method is protected.
        if (!unit.accessible(lookup, base.access, frame.active, frame.context()))
            mismatch(name, "inaccessible member function");
        if (!fn->method()) return {fn, {}, true};
        if (base.type != record.type)
            self = baseView(self, t.qualified(base.type, readOnly(self.type)), base.offset, name);
        return {fn, self, true};
    }
    if (record.lambda && name.text == "operator()") {
        if (record.lambda->mutable_ && self.type->readOnly)
            mismatch(name, "mutable lambda requires a non-const closure");
        if (!record.lambda->generic) {
            if (callee->templateId()) fail(name, "expected a template lambda");
            auto& fn = ordinaryClosureCall(unit, record, name);
            return {&choose(name, {&fn}, args, self), self};
        }
    }

    Token qualified = name;
    qualified.text = self.type->name + "::" + name.text;
    std::vector<Function*> candidates;
    if (!callee->templateId())
        for (auto fn : record.methods)
            if ((fn->special == Special::ordinary || fn->special == Special::conversion) &&
                fn->name.text == qualified.text)
                candidates.push_back(fn);
    specializations(candidates, qualified, args, callee->arguments);
    return {&choose(name, candidates, args, self), self};
}

std::vector<Function*> Evaluator::freeFunctions(const Token& name, const std::vector<Argument>& args,
                                                E source) {
    std::vector<Function*> candidates;
    std::vector<Ty> types;
    for (auto& arg : args)
        types.push_back(arg.type());
    auto names = unit.callNames(name, source, std::move(types));
    for (const auto& [full, visible] : names) {
        auto target = name;
        target.text = full;
        if (source)
            specializations(candidates, target, args, source->arguments, visible);
        else
            specializations(candidates, target, args, {}, visible);
    }
    if (!source || !source->templateId()) {
        for (auto& fn : unit.functions) {
            auto path = names.find(fn.name.text);
            if (path == names.end() || (path->second && !path->second->contains(fn))) continue;
            auto prior = std::ranges::find_if(candidates, [&](auto f) { return f->sameDeclaration(fn); });
            if (prior == candidates.end())
                candidates.push_back(&fn);
            else if (fn.body)
                *prior = &fn;
        }
    }
    return candidates;
}

// Look up a declaration before overload resolution. Each declaration hides
// names in its own bases. Sibling paths must not be combined unless the
// class explicitly forms an overload set using a using-declaration.
Place Evaluator::memberOwner(Place object, std::string_view name, const Frame& frame, const Token& at,
                             bool method) {
    if (!object.type || object.type->tag != Tag::Record) return {};
    if (!method && unit.record(object.type).lambda) return {};
    auto found =
        unit.memberPath(object.type, name, method, frame.active, frame.context(), [&] { charge(at); });
    if (!found) return {};
    if (found->offset == none) mismatch(at, "ambiguous base class");
    if (!unit.accessibleBase(object.type, *found, frame.active, frame.context()))
        mismatch(at, "inaccessible base class");
    if (found->type == t.plain(object.type)) return object;
    return baseView(object, t.qualified(found->type, readOnly(object.type)), found->offset, at);
}

Argument Evaluator::invokeOperator(Function* fn, Base part, const Token& name, std::vector<Argument>& args,
                                   Frame& frame, bool execute) {
    if (!fn->method()) return invoke({fn}, frame, name, args, execute);
    auto self = methodOwner(args.front().place, name, frame);
    if (!unit.accessible(self.type, part.access, frame.active, frame.context()))
        mismatch(name, "inaccessible member function");
    if (part.type != t.plain(self.type))
        self = baseView(self, t.qualified(part.type, readOnly(self.type)), part.offset, name);
    args.erase(args.begin());
    return invoke({fn, self, true}, frame, name, args, execute);
}

std::optional<Argument> Evaluator::overloaded(const Token& at, std::string symbol, Argument first,
                                              std::vector<Argument> rest, Frame& frame, bool execute,
                                              E source) {
    if (!first.type()->operatorOperand() &&
        std::ranges::none_of(rest, [](const Argument& x) { return x.type()->operatorOperand(); }))
        return {};
    Token name = at;
    name.text = "operator" + symbol;
    bool sequenced = sequencedOperator(symbol);
    bool fallback = sequenced || comparisonOperator(symbol);
    if (fallback || unit.adlNames.contains(name.text) || unit.functionTemplates.contains(name.text) ||
        unit.names.contains(name.text)) {
        rest.insert(rest.begin(), first);
        auto candidates = freeFunctions(name, rest, source);
        std::erase_if(candidates, [&](const Function* fn) {
            return !freeOperatorCandidate(unit, *fn, argumentType(first),
                                          rest.size() > 1 ? argumentType(rest[1]) : ArgumentType{});
        });
        if (!candidates.empty() || fallback) {
            // Lookup does not require the path to be accessible. Check
            // base and member access only if a member wins.
            std::optional<Base> owner;
            if (first.type()->tag == Tag::Record)
                owner = unit.memberPath(first.type(), name.text, true, frame.active, frame.context(),
                                        [&] { charge(name); });
            if (!owner && !fallback) {
                auto& fn = choose(name, candidates, rest, {});
                return invoke({&fn}, frame, name, rest, execute);
            }
            std::vector<ArgumentType> types;
            for (auto& arg : rest)
                types.push_back(argumentType(arg));
            auto [fn, part] = chooseOperator(unit, owner ? owner->type : nullptr, name, candidates, types, {},
                                             substituting);
            if (!fn) return {};
            return invokeOperator(fn, part, name, rest, frame, execute);
        }
        rest.erase(rest.begin());
    }
    auto self = methodOwner(first.place, name, frame);
    if (!self.type) return {};
    Expr member{Form::member, name};
    member.member = name.text;
    if (explicitObjectGroup(unit, self.type, name)) rest.insert(rest.begin(), first);
    return invoke(select(&member, rest, self, frame), frame, name, rest, execute);
}

const Function& Evaluator::choose(const Token& name, const std::vector<Function*>& candidates,
                                  const std::vector<Argument>& args, Place self) {
    std::vector<ArgumentType> types;
    for (auto& arg : args)
        types.push_back(argumentType(arg));
    return chooseOverload(unit, name, candidates, types, {self.type, self.category == Category::lvalue},
                          substituting);
}

void Evaluator::enter(Frame& child, const Frame& caller, const Token& at, const Function& fn,
                      const std::vector<Argument>& args, bool accessChecked) {
    child.active = &fn;
    if (!accessChecked &&
        !unit.accessible(fn.original().owner, fn.flags.access, caller.active, caller.context()))
        fail(at, "inaccessible member function");
    if (fn.owner && !fn.method()) {
        const auto& owner = unit.record(fn.owner);
        if (!owner.size && !owner.templatedBody())
            fail(at, "constant call before the class definition is complete");
    }
    bool defaultCtor = fn.special == Special::constructor && fn.flags.defaulted && args.empty();
    // Lambda call operators are implicitly constexpr when their executed
    // operations satisfy the same rules as a constexpr function body.
    bool closureCall = fn.owner && unit.record(fn.owner).lambda;
    if ((!fn.flags.constant && !defaultCtor && !closureCall) || !fn.body || fn.flags.deleted ||
        (fn.flags.defaulted && !defaultCtor))
        fail(at, "call to '" + fn.name.text + "' requires a constexpr definition");
    auto skip = std::size_t(fn.method());
    if (fn.method()) {
        if (child.canReturnAddress()) child.borrowed.push_back(child.self);
        child.self.type = fn.parameters.front().type->sub;
        child.self.category = Category::lvalue;
        child.self.temporaryReference = false;
    }
    Frame defaults;
    defaults.staticContext = fn.original().owner;
    defaults.active = &fn;
    for (std::size_t i = 0; i + skip < fn.parameters.size(); ++i) {
        auto& p = fn.parameters[i + skip];
        if (i < args.size()) {
            bind(child, p, args[i], caller);
            continue;
        }
        // A default is evaluated anew in the declaration context. Just as
        // for an explicit argument, its parameter supplies the type for
        // braces and overloaded function names.
        auto expr = defaultArgument(unit, fn, i + skip);
        if (!expr) fail(at, "missing default argument");
        auto arg = expr->form == Form::list
                       ? listArgument(expr, p.type, defaults)
                       : argument(expr, defaults, true, p.type->codePointer() ? p.type : nullptr);
        if (expr->form == Form::list) arg.listSource = expr;
        bind(child, p, arg, defaults);
    }
    child.firstLocal = Index(lives.size());
}

Argument Evaluator::call(E e, Frame& frame, bool execute) {
    Step step(*this, e->token, Step::call);
    auto callee = e->args[0];
    std::optional<Expr> replacement;
    if (pending(callee)) {
        replacement = resolved(callee, frame);
        callee = &*replacement;
    }
    auto name = callee->token;
    if (callee->namesConversion()) {
        if (e->args.size() != 1 || callee->templateId()) mismatch(name, "invalid conversion function call");
        auto base = callee->form == Form::name ? frame.self : receiver(callee, frame, execute);
        if (!base.type) mismatch(name, "conversion function requires an object");
        Argument source{{}, base};
        auto& fn = namedConversion(unit, argumentType(source), callee->type, name, substituting);
        return invokeConversion(source, fn, frame, name, execute);
    }
    if (callee->form == Form::name && name.text == "__adv_trap") {
        if (e->args.size() != 2) mismatch(name, "expected one integer trap code");
        auto code = argument(e->args[1], frame, false);
        if (!code.type()->integral()) mismatch(name, "trap code must be an integer");
        if (execute) fail(name, "trap invoked in a constant expression");
        return {{t.unit, 0}};
    }
    if (callee->form == Form::name && name.text == "__adv_bit_cast") {
        auto [to, value] =
            bitCastOperand(t, e, [&](E arg) { return scalar(argument(arg, frame, execute), name, execute); });
        return {{to, value.bits}};
    }
    if (callee->form == Form::name && name.text == "__adv_addressof") {
        if (e->args.size() != 2) fail(name, "expected a single address operand");
        auto value = argument(e->args[1], frame, execute);
        if (!value.lvalue()) fail(name, "address of a temporary in constant expression");
        return {pointer(value.place, name, execute)};
    }
    if (callee->form == Form::name && name.text == "__adv_move") {
        if (e->args.size() != 2) fail(name, "expected a single move operand");
        auto value = argument(e->args[1], frame, execute);
        if (value.place.bits) fail(name, "cannot bind a bit-field to move");
        if (!value.place.type) fail(name, "expected an object to move");
        if (value.type()->tag != Tag::Function) value.place.category = Category::xvalue;
        return value;
    }
    auto indirect = [&](Ty signature, Target target) {
        auto rest = std::span(e->args).subspan(1);
        if (rest.size() != signature->parameters.size()) mismatch(name, "wrong number of arguments");
        if (!execute) {
            if (substituting) {
                for (std::size_t i = 0; i < rest.size(); ++i) {
                    auto arg = callShape(rest[i], frame);
                    checkArgument(arg, signature->parameters[i], frame, rest[i]->token);
                }
            }
            return probeValue(signature->sub);
        }
        auto fn = target.fn;
        auto args = arguments(rest, frame, true, fn, [&](const auto&) -> const Function& { return *fn; });
        return invoke(target, frame, name, args, true);
    };
    auto callbackCall = [&](Argument value) {
        Target target;
        if (execute) {
            auto pointer = scalar(value, name, true);
            if (!pointer.bits) fail(name, "null function pointer in constant expression");
            target.fn = &unit.symbolicFunction(pointer.bits, name);
            target.accessChecked = true;
        }
        return indirect(value.type()->sub, target);
    };
    Place self, object;
    if (callee->form == Form::binary && (name.text == ".*" || name.text == "->*")) {
        Target target;
        auto value = projected(callee, frame, execute, &target);
        if (value.type()->tag == Tag::Function) return indirect(value.type(), target);
        object = value.place;
        if (!object.type) mismatch(name, "expected a callable in constant expression");
    } else if (callee->form == Form::member) {
        auto base = receiver(callee, frame, execute);
        if (unit.record(base.type).lambda && callee->member != "operator()")
            fail(name, "cannot access a lambda capture as a member");
        name.text = callee->member;
        self = methodOwner(base, name, frame);
        if (!self.type && callee->templateId()) mismatch(name, "expected a member template");
        if (!self.type) object = field(base, name.text, frame, name, execute);
    } else if (callee->form == Form::name) {
        if ((!callee->globalName() && (frame.lookup(name.text).type || uncaptured(frame, name))) ||
            unit.constantObjects.contains(name.text) || unit.constants.contains(name.text) || callee->local)
            object = address(callee, frame, execute);
        else if (!callee->globalName() && frame.self.type) {
            self = methodOwner(frame.self, name, frame);
            if (!self.type) object = field(frame.self, name.text, frame, name, execute);
            if (!self.type && !object.type && unit.record(frame.self.type).lambda) {
                auto parent = captureThis(frame, name, false);
                if (methodOwner(parent, name, frame).type)
                    self = methodOwner(captureThis(frame, name, execute), name, frame);
                else if (parent.type && memberOwner(parent, name.text, frame, name, false).type)
                    object = field(captureThis(frame, name, execute), name.text, frame, name, execute);
            }
        }
        // A constexpr member may use the receiver without reading its
        // runtime storage. Leave all reads subject to the usual checks.
        if (!object.type && !self.type) object = global(name.text, frame, name, execute);
    } else {
        auto value = argument(callee, frame, execute);
        if (value.type()->functionPointer()) return callbackCall(value);
        object = value.place;
        if (!object.type) mismatch(name, "expected a callable in constant expression");
    }
    // A function reference from declval or a forwarding call already
    // denotes a function. No pointer value is needed to check its arguments.
    if (object.type && object.type->tag == Tag::Function) {
        if (!execute) return indirect(object.type, {});
        return callbackCall({read(object, name, true)});
    }
    if (object.type && object.type->functionPointer()) return callbackCall(capture(object, name, execute));
    Expr functor{Form::member, name};
    if (object.type) {
        functor.arguments = callee->arguments;
        functor.explicitTemplate = callee->explicitTemplate;
        name.text = functor.member = "operator()";
        self = methodOwner(object, name, frame);
        if (!self.type) mismatch(name, "expected a callable in constant expression");
        callee = &functor;
    } else if (!self.type && callee->form == Form::name && !callee->globalName() &&
               unit.qualifyClassCall(name, frame.active, frame.context(), substituting,
                                     [&] { charge(name); })) {
        functor.form = Form::name;
        functor.token = name;
        functor.arguments = callee->arguments;
        functor.explicitTemplate = callee->explicitTemplate;
        callee = &functor;
    }
    const Function* fn = nullptr;
    Target selected;
    auto pick = [&](const std::vector<Argument>& args) -> const Function& {
        selected = select(callee, args, self, frame);
        return *selected.fn;
    };
    auto expressions = std::span(e->args).subspan(1);
    if (self.type && explicitObjectGroup(unit, self.type, name)) {
        auto receiver = capture(self, name, execute);
        std::vector<Argument> shapes{receiver};
        for (auto expr : expressions)
            shapes.push_back(callShape(expr, frame));
        fn = &pick(shapes);
        if (!execute) return invoke(selected, frame, name, shapes, false);
        auto type = fn->parameters[std::size_t(fn->method())].type;
        if (type->tag == Tag::Record && (fn->method() || !expressions.empty())) {
            receiver.place = byValue(type, receiver, name, frame);
            receiver.place.category = Category::temporary;
            if (fn->method()) selected.self = receiver.place;
        }
        auto args = arguments(expressions, frame, true, fn, pick, 1);
        args.insert(args.begin(), receiver);
        return invoke(selected, frame, name, args, true);
    }
    auto args = arguments(expressions, frame, execute, fn, pick);
    if (!self.type && args.empty())
        if (auto result = intrinsicConstant(t, name.text)) return {*result};
    if (!fn) pick(args);
    if (explicitObject(*selected.fn)) mismatch(name, "explicit object member requires a receiver");
    return invoke(selected, frame, name, args, execute);
}

// Type-only calls must retain the category of small forwarding functions
// without running the function or creating any actual objects.
Ty Evaluator::probeResult(const Function& fn) {
    auto result = fn.type->sub;
    if (!result->needsLookup() && !result->undeduced()) return result;
    Frame frame;
    frame.active = &fn;
    if (fn.method()) frame.self.type = fn.parameters.front().type->sub;
    for (auto i = std::size_t(fn.method()); i < fn.parameters.size(); ++i) {
        const auto& param = fn.parameters[i];
        auto type = typeContext(frame).resolve(param.type, param.name);
        Place slot{type->reference() ? type->sub : type};
        slot.declared = type;
        frame.locals.push_back({param.name.text, slot});
    }
    if (result->needsLookup()) return typeContext(frame).resolve(result, fn.name);
    if (!fn.body) return result;
    // Only declaration types and non-discarded returns contribute to
    // deduction. Never execute a statement or take a runtime branch just
    // to evaluate decltype or an invocability trait.
    auto [where, inserted] = probing.emplace(&fn, nullptr);
    if (!inserted) {
        if (!where->second) fail(fn.name, "recursive use before deduction of return type");
        return where->second;
    }
    struct Finish {
        decltype(probing)& active;
        const Function* fn;
        ~Finish() { active.erase(fn); }
    } finish{probing, &fn};
    auto& deduced = where->second;
    auto declareType = [&](const Variable& var, Argument item = {}) {
        if (var.local && var.local->integer) return;
        if (!var.bindings.empty()) {
            if (!item.type()) item = argument(var.init, frame, false);
            return decompose(frame, var, item, false);
        }
        auto type = typeContext(frame).resolve(var.type, var.name);
        if (type->tag == Tag::Array && !type->count && var.init)
            type = arrayBound(unit, var, type, [&](E e) { return argumentType(argument(e, frame, false)); });
        type = listDeduction(type, var.init, frame);
        if (type->undeduced()) {
            auto source = var.init;
            if (!item.type()) {
                if (!source) return;
                if (source->form == Form::list && source->args.size() == 1) source = source->args.front();
                item = argument(source, frame, false);
            }
            type = source && type == t.exact ? expressionType(source, item)
                                             : deduceAutoType(t, type, item.type(), item.lvalue(), var.name);
        }
        Place slot{type->reference() ? type->sub : type};
        slot.declared = type;
        frame.locals.push_back({var.name.text, slot});
    };
    auto visit = [&](auto& self, S stmt) -> void {
        if (!stmt) return;
        charge(stmt->token);
        if (stmt->kind == Stmt::ret) {
            Ty type = t.unit;
            if (stmt->expr) {
                auto arg = argument(stmt->expr, frame, false);
                type = result == t.exact ? expressionType(stmt->expr, arg)
                                         : deduceAutoType(t, result, arg.type(), arg.lvalue(), stmt->token);
            }
            if (deduced && deduced != type) fail(stmt->token, "inconsistent deduced return types");
            deduced = type;
            return;
        }
        if (stmt->kind == Stmt::declarations) {
            for (const auto& var : stmt->variables)
                declareType(var);
            return;
        }
        if (stmt->body.empty()) return;
        Frame::Scope scope{frame, lives};
        if (stmt->init) self(self, stmt->init);
        if (stmt->kind == Stmt::range)
            declareType(stmt->variables.front(), probeRange(stmt, frame));
        else
            for (const auto& var : stmt->variables)
                declareType(var);
        if (stmt->kind == Stmt::test && stmt->compileTime) {
            Expression condition{*this};
            auto branch =
                std::size_t(!(stmt->selectedBranch ? *stmt->selectedBranch : truth(stmt->expr, frame)));
            if (branch < stmt->body.size()) self(self, stmt->body[branch]);
            return;
        }
        for (auto child : stmt->body) {
            if (stmt->kind == Stmt::block)
                self(self, child);
            else {
                Frame::Scope arm{frame, lives};
                self(self, child);
            }
        }
    };
    visit(visit, fn.body);
    if (!deduced) deduced = t.unit;
    if (fn.flags.placeholder) typeContext(frame).checkPlaceholder(fn.flags, result, deduced);
    return deduced;
}

Argument Evaluator::invoke(Target target, const Frame& frame, const Token& name,
                           const std::vector<Argument>& args, bool execute) {
    // Invocation also occurs without a call expression, e.g. for
    // overloaded operators. Count the active frame on every route.
    Step step(*this, name, Step::invocation);
    const auto& fn = *target.fn;
    if (fn.flags.deleted) mismatch(name, "use of deleted function");
    if (substituting) {
        if (!target.accessChecked &&
            !unit.accessible(fn.original().owner, fn.flags.access, frame.active, frame.context()))
            mismatch(name, "inaccessible member function");
        const std::size_t skip = fn.method();
        for (std::size_t i = 0; i < args.size(); ++i) {
            if (i + skip >= fn.parameters.size()) mismatch(name, "too many call arguments");
            checkArgument(args[i], fn.parameters[i + skip].type, frame, name);
        }
    }
    // Instantiating another definition to deduce its auto return type is a
    // side effect of substitution, outside the immediate context.
    DefinitionScope guard{substituting};
    if (execute || fn.type->sub->undeduced()) Parser::completeBody(unit, fn);
    Ty result = execute && !fn.type->sub->needsLookup() ? fn.type->sub : probeResult(fn);
    if (result->tag != Tag::Record) result = t.plain(result);
    if (!execute) return probeValue(result);
    if (!result->numeric() && result->tag != Tag::Enum && result->tag != Tag::Record && result != t.unit &&
        result != t.deduced && result != t.exact && !result->pointer() && !result->memberPointer() &&
        !result->reference())
        fail(name, "unsupported constexpr return type");

    Frame child;
    Frame::Scope scope{child, lives, true};
    if (fn.method()) child.self = target.self;
    enter(child, frame, name, fn, args, target.accessChecked);
    auto flow = statement(fn.body, child);
    if (flow == Flow::stop || flow == Flow::next) fail(name, "invalid control flow in constexpr call");
    if (!child.result) {
        if (result == t.unit || ((result == t.deduced || result == t.exact) && !returnsValue(fn.body))) {
            if (fn.flags.placeholder) typeContext(child).checkPlaceholder(fn.flags, result, t.unit);
            return {{t.unit, 0}};
        }
        fail(name, "missing return value in constexpr call");
    }
    if (result == t.exact) result = child.exactResult;
    if (result->undeduced())
        result = deduceAutoType(t, result, child.result->type(), child.result->lvalue(), name);
    if (fn.flags.placeholder) typeContext(child).checkPlaceholder(fn.flags, fn.type->sub, result);
    if (result->tag == Tag::Record) {
        auto value = byValue(result, converted(*child.result, child, name, true, result), name, child);
        // A return statement does not extend the lifetime of a temporary
        // bound to a reference member of the returned object.
        if (value.lifetime != none) lives[value.lifetime].release(lives);
        value.category = Category::temporary;
        return {{}, value};
    }
    if (result->reference()) return returnedReference(child, result, name);
    auto value = converted(*child.result, child, name, true, result);
    auto returned = cast(name, scalar(value, name, true), result, &child);
    if (result->dataPointer() && returned.bits) {
        auto id = cursor(returned, name).owner.lifetime;
        if (id != none) {
            bool borrowed =
                std::ranges::any_of(child.borrowed, [&](auto owner) { return owner.lifetime == id; });
            if ((!borrowed && id >= child.firstLocal) ||
                std::find(child.owned.begin(), child.owned.end(), id) != child.owned.end())
                fail(name, "dangling constexpr pointer return");
        }
    }
    return {returned};
}

// Index order alone cannot prove that a cell predates a call: a by-value
// parameter may take over a prvalue's existing storage. Only an immutable
// table, this object or storage borrowed from the caller can supply a
// lasting alias, including the range reached via a pointer argument.
Argument Evaluator::returnedReference(const Frame& frame, Ty result, const Token& name) {
    auto value = asBase(*frame.result, result->sub, frame, name, Slice::reference);
    auto source = value.place;
    if (source.bits) fail(name, "cannot return a constexpr reference to a bit-field");
    auto type = result->sub;
    bool rvalue = result->tag == Tag::RReference && !(type == t.deduced && value.lvalue());
    if (type->tag == Tag::Auto) type = t.qualified(value.type(), readOnly(type) || readOnly(value.type()));
    if (type->tag == Tag::Function) rvalue = false;
    bool compatible = rvalue ? value.xvalue() : value.lvalue() || (value.xvalue() && readOnly(type));
    if (!compatible || !sameReferenceSlot(t, source.type, type) ||
        (readOnly(source.type) && !readOnly(type)))
        fail(name, "invalid constexpr reference return");
    source.type = type;
    source.category = rvalue ? Category::xvalue : Category::lvalue;
    if (!source.frozen.empty() || source.declaration || source.function) return capture(source, name, true);
    // A reference element can point outside its enclosing object. Preserve
    // that provenance through nested get<I> calls, while rejecting both
    // local storage and by-value arguments owned by the current function.
    if (source.viaReference && source.lifetime < frame.firstLocal &&
        std::ranges::find(frame.owned, source.lifetime) == frame.owned.end()) {
        source.temporaryReference |= !lives[source.lifetime].bound;
        return capture(source, name, true);
    }
    if (source.first != none) {
        auto width = unit.cells(type, name.location);
        for (auto& owner : frame.borrowed) {
            if (owner.first == none || owner.first > source.first) continue;
            auto extent = unit.cells(owner.type, name.location);
            if (width > extent || source.first - owner.first > extent - width) continue;
            source.temporaryReference |=
                owner.temporaryReference || (owner.lifetime != none && !lives[owner.lifetime].bound);
            return capture(source, name, true);
        }
    }
    fail(name, "dangling constexpr reference return");
}

Argument Evaluator::conditional(E e, Frame& frame, bool execute) {
    Step step(*this, e->token);
    bool yes = truth(e->args[0], frame, execute);
    auto a = argument(e->args[1], frame, yes);
    auto b = argument(e->args[2], frame, execute && !yes);
    if (((a.lvalue() && b.lvalue()) || (a.xvalue() && b.xvalue())) &&
        t.plain(a.type()) == t.plain(b.type())) {
        auto chosen = yes ? a : b;
        if (a.place.bits || b.place.bits) {
            if (!chosen.place.bits) chosen.place.bits = {64, 0};
            chosen.place.conditionalField = true;
        }
        chosen.place.type = t.qualified(a.type(), readOnly(a.type()) || readOnly(b.type()));
        return chosen;
    }
    if (a.type()->tag == Tag::Record || b.type()->tag == Tag::Record) {
        auto chosen = yes ? a : b;
        auto type = t.qualified(a.type(), readOnly(a.type()) || readOnly(b.type()));
        if (t.plain(a.type()) != t.plain(b.type())) {
            type = classConditional(unit, e->token, argumentType(a), a.xvalue(), argumentType(b), b.xvalue(),
                                    frame.active, frame.context(), substituting);
            if (!execute) return probeValue(type);
            chosen = converted(chosen, frame, e->token, true, type);
            if (type->reference()) {
                chosen.place.type = type->sub;
                chosen.place.category = type->yieldsXvalue() ? Category::xvalue : Category::lvalue;
                return chosen;
            }
            if (type->tag != Tag::Record)
                return {cast(e->token, scalar(chosen, e->token, true), type, &frame)};
        }
        Place value = execute ? byValue(type, chosen, e->token, frame) : Place{type};
        value.category = Category::temporary;
        return {{}, value};
    }
    auto lhs = scalar(converted(a, frame, e->token, yes, nullptr), e->token, yes);
    auto rhs = scalar(converted(b, frame, e->token, execute && !yes, nullptr), e->token, execute && !yes);
    auto chosen = yes ? lhs : rhs;
    if (lhs.type == rhs.type) return {chosen};
    if (lhs.type->memberPointer() || rhs.type->memberPointer() || lhs.type->pointer() ||
        rhs.type->pointer()) {
        auto target =
            compositePointer(unit, e->token, {lhs.type, false, a.nullConstant},
                             {rhs.type, false, b.nullConstant}, substituting, frame.active, frame.context());
        return {execute ? cast(e->token, chosen, target, &frame) : Literal{target, 0}};
    }
    if (!lhs.type->numeric() || !rhs.type->numeric()) mismatch(e->token, "incompatible conditional operands");
    auto result = common(t, a.place.promotesToInt() ? t.integer : lhs.type,
                         b.place.promotesToInt() ? t.integer : rhs.type);
    return {execute ? cast(e->token, chosen, result) : Literal{result, 0}};
}

Literal Evaluator::expr(E e, Frame& frame, bool execute) {
    const auto& at = e->token;
    Step step(*this, at);
    auto arg = [&](int i) { return operand(e->args[i], frame, execute); };
    switch (e->form) {
    case Form::allocation:
    case Form::deleteObject:
    case Form::deleteArray:
        if (!execute) return probeStorage(e, frame);
        fail(at, "new and delete are not supported in constant expressions");
    case Form::lambda:
        fail(at, "lambda in scalar constant expression");
    case Form::literal:
        return literal(t, at);
    case Form::list:
        if (e->args.empty()) return {t.integer, 0};
        if (e->args.size() == 1) return arg(0);
        break;
    case Form::construct:
    case Form::convert:
        if (e->type->tag == Tag::Void && e->args.size() <= 1) {
            // A discarded-value expression still performs side effects
            // but need not read a scalar or invoke a conversion operator.
            if (!e->args.empty()) argument(e->args.front(), frame, execute);
            return {e->type, 0};
        }
        if (!execute && e->type->tag == Tag::Record) return {e->type, 0};
        if (e->args.size() <= 1 && (e->type->numeric() || e->type->pointer() || e->type->memberPointer() ||
                                    e->type->tag == Tag::Enum || e->type->tag == Tag::Null)) {
            if (!execute) {
                if (substituting && !e->args.empty()) {
                    auto source = argument(e->args.front(), frame, false);
                    if (e->type->tag == Tag::Null && source.type()->tag != Tag::Null &&
                        !source.nullConstant) {
                        const Function* selected = nullptr;
                        if (!canConstruct(unit, at, e->type, {argumentType(source)}, frame.context(),
                                          selected))
                            mismatch(at, "invalid conversion to nullptr_t");
                    }
                }
                return {t.plain(e->type), 0};
            }
            auto x = e->args.empty() ? Literal{e->type->tag == Tag::Null ? t.null : t.integer, 0}
                                     : operand(e->args[0], frame, true, e->type, true);
            return cast(at, x, e->type, &frame);
        }
        break;
    case Form::size:
    case Form::align: {
        auto type = e->type;
        if (!type) {
            auto arg = argument(e->args[0], frame, false);
            if (arg.place.bits) mismatch(at, "sizeof applied to a bit-field");
            type = arg.type();
        }
        if (type->reference()) type = type->sub;
        if (substituting) {
            auto object = type;
            while (object->tag == Tag::Array && object->count)
                object = object->sub;
            if (object->tag == Tag::Array || object->tag == Tag::Void || object->tag == Tag::Function ||
                (object->tag == Tag::Record && !unit.record(object).size))
                mismatch(at, "incomplete type in dependent size query");
        }
        const auto cells = unit.cells(type, at.location);
        return {t.natural, e->form == Form::size ? cells : 1};
    }
    default:
        break;
    }
    fail(at, "not a constant expression");
}

// A compound statement can be active for every nested expression and
// recursive call. Keep the return object's scratch storage out of that frame.
void Evaluator::returnValue(S s, Frame& frame) {
    auto type = t.plain(frame.active->type->sub);
    if (type->tag == Tag::Record && s->expr->form == Form::list) {
        auto temp = storage(type, s->token);
        auto init = *s->expr;
        init.copyList = true;
        initialize(temp, &init, frame, s->token);
        temp.category = Category::temporary;
        frame.result = Argument{{}, temp};
    } else {
        auto callbackType = type->functionReference() ? t.pointer(type->sub) : type;
        auto value = argument(s->expr, frame, true, callbackType->functionPointer() ? callbackType : nullptr);
        if (value.value.type)
            checkListConversion(unit, s->expr, value.value.type, type, value.value.bits, frame.context(),
                                frame.active);
        if (type == t.exact) {
            frame.exactResult = expressionType(s->expr, value);
            type = frame.exactResult;
        }
        // A named local or a by-value parameter can be moved on
        // return. Do not implicitly move an ordinary reference.
        if ((type->tag == Tag::Record || type == t.deduced) && s->expr->form == Form::name &&
            value.type()->tag == Tag::Record && frame.lookup(s->expr->token.text).type &&
            (!value.place.declared || value.place.declared->tag != Tag::Reference))
            value.place.category = Category::xvalue;
        frame.result = value;
    }
}

Flow Evaluator::statement(S s, Frame& frame) {
    // A range-for keeps the range, iterators and synthesized expressions
    // alive throughout every statement in its body.
    Step step(*this, s->token, s->kind == Stmt::range ? Step::range : 1);
    auto branch = [&](S body) {
        Frame::Scope scope{frame, lives};
        return statement(body, frame);
    };
    auto test = [&] {
        Expression condition{*this};
        return !s->expr || truth(s->expr, frame);
    };
    auto discard = [&](E expr) {
        Expression guard{*this};
        if (expr) argument(expr, frame, true);
    };
    switch (s->kind) {
    case Stmt::block: {
        Frame::Scope scope{frame, lives};
        for (auto child : s->body)
            if (auto flow = statement(child, frame); flow != Flow::normal) return flow;
        break;
    }
    case Stmt::declarations:
        for (const auto& var : s->variables)
            declare(var, frame);
        break;
    case Stmt::expression:
        discard(s->expr);
        break;
    case Stmt::ret:
        if (s->expr) returnValue(s, frame);
        return Flow::ret;
    case Stmt::next:
        return Flow::next;
    case Stmt::label:
        return statement(s->body.front(), frame);
    case Stmt::goto_:
        fail(s->token, "goto is not allowed during constant evaluation");
    case Stmt::stop:
        return Flow::stop;
    case Stmt::test:
    case Stmt::switch_: {
        Frame::Scope scope{frame, lives};
        if (s->init) statement(s->init, frame);
        if (!s->variables.empty()) declare(s->variables.front(), frame);
        if (s->kind == Stmt::switch_) {
            auto key = [&] {
                Expression condition{*this};
                return operand(s->expr, frame, true);
            }();
            return switchBody(s->body.front(), frame, key);
        }
        if (s->ifConsteval || (s->selectedBranch ? *s->selectedBranch : test())) return branch(s->body[0]);
        if (s->body.size() == 2) return branch(s->body[1]);
        break;
    }
    case Stmt::loop:
    case Stmt::doWhile: {
        Frame::Scope scope{frame, lives};
        if (s->init) statement(s->init, frame);
        const bool post = s->kind == Stmt::doWhile;
        for (;;) {
            Frame::Scope iteration{frame, lives};
            if (!s->variables.empty()) declare(s->variables.front(), frame);
            if (!post && !test()) break;
            auto flow = branch(s->body.front());
            if (flow == Flow::ret) return flow;
            if (flow == Flow::stop) break;
            discard(s->update);
            if (post && !test()) break;
        }
        break;
    }
    case Stmt::assertion:
        if (!test()) fail(s->token, "static assertion failed");
        break;
    case Stmt::range:
        return range(s, frame);
    case Stmt::case_:
        fail(s->token, "unsupported nested case label in constant expression");
    }
    return Flow::normal;
}

Argument Evaluator::iteratorValue(Place source, const RangeAccess& access, Frame& frame, const Token& name,
                                  bool first, bool execute) {
    if (access.members) {
        auto loc = name.location;
        Expr base{Form::name, {TokenKind::identifier, "$range", loc}};
        Expr member{Form::member, {TokenKind::symbol, ".", loc}, {&base}};
        member.member = name.text;
        Expr invokeMember{Form::call, {TokenKind::symbol, "(", loc}, {&member}};
        return call(&invokeMember, frame, execute);
    }
    Expr call{Form::name, name};
    call.lookup = first ? &access.begin : &access.end;
    std::vector<Argument> args{{{}, source}};
    auto& fn = choose(name, freeFunctions(name, args, &call), args, {});
    return invoke({&fn}, frame, name, args, execute);
}

// The range variable is deduced from *begin. Neither begin nor an iterator
// operation may run when we are inspecting a function's return type.
Argument Evaluator::probeRange(S stmt, Frame& frame) {
    auto expr = stmt->expr;
    if (expr->form == Form::list) {
        if (expr->args.empty()) fail(expr->token, "invalid range length");
        return {{}, {t.qualified(argument(expr->args.front(), frame, false).type())}};
    }
    auto source = argument(expr, frame, false).place;
    if (!source.type) mismatch(expr->token, "expected an array or class range");
    if (source.type->tag == Tag::Array) return {{}, {source.type->sub}};
    source.category = Category::lvalue;
    auto access = rangeAccess(unit, source.type, stmt->token, frame.active, frame.context());
    if (access.members) frame.locals.push_back({"$range", source});
    auto loc = stmt->token.location;
    Token at{TokenKind::identifier, "begin", loc};
    auto begin = iteratorValue(source, access, frame, at, true, false);
    frame.locals.push_back({"$begin", {t.plain(begin.type())}});
    Expr first{Form::name, {TokenKind::identifier, "$begin", loc}};
    Expr item{Form::unary, {TokenKind::symbol, "*", loc}, {&first}};
    return argument(&item, frame, false);
}

Flow Evaluator::range(S s, Frame& frame) {
    Frame::Scope outer{frame, lives};
    if (s->init) statement(s->init, frame);
    auto source = [&]() {
        Expression init{*this};
        auto expr = s->expr;
        Place object;
        if (expr->form == Form::list) {
            if (expr->args.empty() || expr->args.size() >= none) fail(expr->token, "invalid range length");
            auto type = t.plain(argument(expr->args.front(), frame, false).type());
            for (auto e : expr->args)
                if (t.plain(argument(e, frame, false).type()) != type)
                    fail(e->token, "inconsistent range element types");
            object = storage(t.array(t.qualified(type), Index(expr->args.size())), expr->token);
            initialize(object, expr, frame, expr->token);
        } else {
            object = address(expr, frame, true);
            if (object.lifetime != none && !lives[object.lifetime].alive)
                fail(expr->token, "dangling constexpr range reference");
        }
        // Retain each live temporary created by this full expression. An
        // expired function local or value parameter never becomes live again.
        for (auto i = init.start; i < temporaries.size(); ++i)
            if (lives[temporaries[i]].alive) own(frame, temporaries[i]);
        object.temporaryReference = false;
        object.category = Category::lvalue;
        return object;
    }();
    auto& var = s->variables.front();
    auto iterate = [&](auto test, auto current, auto advance) {
        while (test()) {
            {
                Frame::Scope scope{frame, lives};
                {
                    Expression init{*this};
                    bind(frame, var, current(), frame);
                }
                auto flow = statement(s->body.front(), frame);
                if (flow == Flow::ret) return flow;
                if (flow == Flow::stop) break;
            }
            advance();
        }
        return Flow::normal;
    };
    auto loc = s->token.location;
    Token different{TokenKind::symbol, "!=", loc};
    Token add{TokenKind::symbol, "+", loc};
    auto pointers = [&](Literal first, Literal last) {
        return iterate([&] { return pointerArithmetic(different, first, last, true).bits; },
                       [&] { return capture(dereference(first, s->token, true), s->token, true); },
                       [&] { first = pointerArithmetic(add, first, {t.integer, 1}, true); });
    };
    if (source.type->tag == Tag::Array) {
        auto first = pointer(source, s->token, true, true);
        return pointers(first, pointerArithmetic(add, first, {t.integer, source.type->count}, true));
    }

    auto access = rangeAccess(unit, source.type, s->token, frame.active, frame.context());
    if (access.members) frame.locals.push_back({"$range", source});
    auto iterator = [&](bool first, const Token& hidden) {
        Expression init{*this};
        Token at{TokenKind::identifier, first ? "begin" : "end", loc};
        auto value = iteratorValue(source, access, frame, at, first, true);
        // auto begin = ... and auto end = ... are independent locals. This
        // copies an iterator returned by reference and keeps prvalues alive.
        Variable local{hidden, t.plain(value.type())};
        bind(frame, local, value, frame);
        frame.locals.back().name = hidden.text;
        return frame.locals.back().place;
    };
    Expr first{Form::name, {TokenKind::identifier, "$begin", loc}};
    Expr last{Form::name, {TokenKind::identifier, "$end", loc}};
    auto begin = iterator(true, first.token);
    auto end = iterator(false, last.token);
    if (begin.type->pointer() && end.type->pointer())
        return pointers(read(begin, first.token, true), read(end, last.token, true));

    // Use the regular overload machinery for heterogeneous iterators and
    // sentinels, including conversion of the comparison to bool.
    Expr test{Form::binary, different, {&first, &last}};
    Expr item{Form::unary, {TokenKind::symbol, "*", loc}, {&first}};
    Expr increment{Form::unary, {TokenKind::symbol, "++", loc}, {&first}};
    return iterate(
        [&] {
            Expression guard{*this};
            return truth(&test, frame);
        },
        [&] { return argument(&item, frame, true); },
        [&] {
            Expression guard{*this};
            argument(&increment, frame, true);
        });
}

Flow Evaluator::switchBody(S body, Frame& frame, Literal key) {
    if (body->kind != Stmt::block || !key.type->integral())
        fail(body->token, "expected an integral switch with a block in constant expression");
    const auto& items = body->body;
    auto start = items.size(), fallback = items.size();
    for (auto i = std::size_t{}; i < items.size(); ++i) {
        for (auto s = items[i]; s->kind == Stmt::case_ || s->kind == Stmt::label; s = s->body.front()) {
            if (s->kind == Stmt::label) continue;
            if (!s->expr)
                fallback = i;
            else if (run(s->expr).bits == key.bits)
                start = i;
        }
    }
    for (auto i = start == items.size() ? fallback : start; i < items.size(); ++i) {
        auto s = items[i];
        while (s->kind == Stmt::case_ || s->kind == Stmt::label)
            s = s->body.front();
        auto flow = statement(s, frame);
        if (flow == Flow::stop) break;
        if (flow != Flow::normal) return flow;
    }
    return Flow::normal;
}
} // namespace

ArgumentType initializerType(Unit& unit, E item) {
    return Evaluator(unit).initializer(item);
}

bool validClosureConversion(Unit& unit, Ty closure, Ty target, const Function* active, Ty context) {
    return Evaluator(unit, true).convertsClosure(closure, target, active, context);
}

Literal evaluateConstant(Unit& unit, E expr, Ty context, const Function* active, Ty target,
                         bool allowExplicit) {
    return Evaluator(unit).run(expr, context, active, target, allowExplicit);
}

Ty Parser::resolveDeclaredType(Ty type, const Token& at) const {
    if (!type->needsLookup()) return type;
    return Evaluator(unit, substituting).resolve(type, at, enclosingClass());
}

Literal templateOperand(Unit& unit, E expr, Ty context, Ty expected, bool substituting) {
    Evaluator evaluator(unit, substituting);
    if (expected && expected->tag != Tag::Auto && expected->tag != Tag::Record)
        return evaluator.run(expr, context);
    return evaluator.asTemplateArgument(expr, context, expected);
}

Literal Parser::templateValue(E expression) const {
    return Evaluator(unit, substituting).run(expression, enclosingClass());
}

ConstantObject evaluateStaticImage(Unit& unit, Variable variable, const Function* active, Ty context) {
    return Evaluator(unit).object(variable, active, context);
}

void prepareConstantObject(Unit& unit, Variable& variable) {
    auto image = Evaluator(unit).object(variable);
    if (!image.type->object() && !image.type->reference() && image.pointers.empty()) {
        unit.constants[variable.name.text] = {image.type, image.cells.front()};
        return;
    }
    saveObject(unit, variable.name, std::move(image));
}
} // namespace advcc::cpp
