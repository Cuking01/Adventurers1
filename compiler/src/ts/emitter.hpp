#pragma once

#include "program.hpp"
#include "runtime.hpp"

#include <algorithm>
#include <functional>
#include <set>

namespace advcc::ts {
using ir::Kind;
using ir::Op;
using Cell = ir::Type;
inline bool virtualCall(const Expression& e) {
    return e.method != none && !e.direct && (e.callee->owner->isInterface || e.callee->overridden) &&
           e.args[0]->args[0]->form != Form::construct;
}

// A recheck can read an inherited field through a base or interface
// layout. Flow facts retain the original member identity. Loads and loop
// hoisting must both use the actual receiver's slot.
inline const Field* storageField(const Expression& e) {
    if (!e.field || e.form != Form::member) return e.field;
    auto receiver = e.args[0]->type;
    return receiver->tag == Tag::shape || receiver->tag == Tag::record ? receiver->find(e.field->name)
                                                                       : e.field;
}

// Only these operations consume a callback synchronously, without storing
// or exposing the function object. Other arguments keep full identity.
inline Id immediateCallback(Builtin op) {
    switch (op) {
    case Builtin::indirect:
        return 0;
    case Builtin::filter:
    case Builtin::arrayFrom:
    case Builtin::map:
    case Builtin::flatMap:
    case Builtin::reduce:
    case Builtin::reduceRight:
    case Builtin::findLast:
    case Builtin::findLastIndex:
    case Builtin::some:
    case Builtin::every:
    case Builtin::findIndex:
    case Builtin::find:
    case Builtin::forEach:
        return 1;
    default:
        return none;
    }
}

struct Value {
    Ty type;
    Id id;
    Id extra = none; // immutable dispatch table for an interface
};

struct Place {
    Ty type;
    Id address;
    Id extra = none;
    // An indexed lvalue keeps the handle and index, not a pointer into
    // the backing store. The RHS of a compound assignment may grow it.
    Id array = none;
    Id index = none;
    bool checkRead = false;
};

struct LayoutFacts {
    // A managed object can originate only in this module graph. Keep the
    // common facts of *every* compatible allocation, including subclasses.
    struct Summary {
        Ty exact{};
        std::vector<Id> offsets;
        std::vector<Function*> methods;
        Id stride{};
    };
    std::map<Ty, Summary> summaries;
    std::set<Ty> origins;
    std::map<const Binding*, Word> fixedLengths;
    const Summary& summary(Ty view);
    Function* method(Ty view, Id slot, Ty source = nullptr);
};

struct Layouts : LayoutFacts {
    std::map<const Expression*, Id> redirects;
    // Direct-only scalar defaults. Missing arguments pass the literal
    // itself, so these formals don't need an extra presence cell.
    std::map<const Variable*, Word> literalDefaults;
    Object& object;
    Runtime runtime;
    Id globalRoots = 0;
    std::map<std::vector<Word>, Id> descriptors;
    std::map<std::vector<Word>, Id> strings;
    Id string(const std::vector<Word>& text);
    std::map<std::pair<Ty, Ty>, Id> adapters;
    std::vector<Ty> conversions;
    std::vector<Ty> concrete;
    std::map<Ty, Id> vtables;
    std::set<std::string> dynamicMethods;
    struct LoopUses {
        std::set<Id> fields;
        std::set<Id> methods;
    };
    std::map<const Binding*, LoopUses> loopUses;
    std::vector<Record*> classTests;
    Id classWords() const { return Id((classTests.size() + 63) / 64); }
    Id vtable(Ty src);
    Layouts(Object& object, LayoutFacts facts)
        : LayoutFacts(std::move(facts)), object(object), runtime(object) {}
    Id descriptor(Ty type, bool array);
    std::pair<Id, Id> closureDescriptor(const Function& fn);
    std::vector<Ty> tags;
    Id tag(Ty type);
    Id alternativeDescriptor(Ty type);
    Id adapter(Ty src, Ty dest);
    Id conversion(Ty dest);
    void finish();
};

class Emitter {
    Layouts& layouts;
    ir::Function& f;
    Id block = 0;
    struct Target {
        Id roots, leave, next;
        std::size_t iterators;
    };
    std::map<const Statement*, Target> controls;
    std::vector<E> iterators;
    void closeIterators(std::size_t keep);
    Id roots = 0, high = 0;
    Id secondResult = none;
    Ty result;
    Function* owner{};
    Id environment = none;
    Value placeholder{&unit, none};
    const Binding* specializedBinding{};
    Ty specializedClass{};
    struct StableView {
        Ty source{};
        Value receiver{&unit, none};
        std::map<Id, Id> fields;
        std::map<Id, Id> targets;
    };
    std::map<const Binding*, StableView> stable;
    const StableView* stableView(const E& receiver) const {
        if (receiver->form != Form::name || !receiver->binding || receiver->type != receiver->binding->type)
            return nullptr;
        auto it = stable.find(receiver->binding);
        return it == stable.end() ? nullptr : &it->second;
    }

    Id constant(Word word, Cell type = Cell::u64) { return f.constant(block, word, type); }
    Id compute(Op op, Cell type, std::initializer_list<Id> args) { return f.compute(block, op, type, args); }
    Id slot(bool global, Id offset) {
        return f.emit(block, {global ? Kind::global : Kind::local, Cell::pointer, offset});
    }
    Id offset(Id base, Id n) { return n ? compute(Op::ADD, Cell::pointer, {base, constant(n)}) : base; }
    Id read(Id address, Cell type) { return f.emit(block, {Kind::load, type, 0, {address}}); }
    void write(Id address, Id value) { f.emit(block, {Kind::store, Cell::unit, 0, {address, value}}); }
    Id invoke(Service service, std::vector<Id> args = {}) {
        return layouts.runtime.invoke(f, block, service, std::move(args));
    }
    void jump(Id to) {
        if (block != none) f.jump(block, to);
    }
    void guard(Id valid, Word code);
    Id truth(Value value);
    Id marker(Value value);
    Id present(Value value);
    Value project(Value value, Ty type, bool checked = true);
    Value nullable(Value value, Ty to);
    Value optional(const Expression& e);
    Value pack(Value value, Ty type);
    Value unpack(Value value, Ty type, bool checked);
    Value visit(Value value, Ty result, const std::function<Value(Value)>& apply);
    Value typeOf(Value value);
    Value discriminate(Value value, std::string_view key);
    Value compareUnion(std::string_view op, Value lhs, Value rhs);
    Value canonicalKey(Value value);
    Value predicate(Builtin operation, Value value);
    Value instance(Value value, Record* target);
    Value sameValue(Value lhs, Value rhs);
    Value compareOptional(std::string_view op, Value lhs, Value rhs, Ty operands);
    Value pop(const Expression& e);
    Value choice(Id condition, Ty type, const std::function<Value()>& yes, const std::function<Value()>& no);
    Id convert(Value value, Ty to);
    Value adapt(Value value, Ty to);
    Id reserve();
    Id protect(Id object);
    void release(Id mark);
    void dropTemporary(const Binding& b);
    void bind(Binding& b, Value value);
    Id box(const Binding& b);
    Id captureSlot(const Binding& b);
    void replaceBox(const Binding& b, Value value);
    Place binding(const Binding& b);
    Place field(Ty type, Id data);
    Id fieldAddress(Value object, const Field& field);
    Id methodTarget(Value receiver, Id method);
    Place place(const Expression& expr);
    Place resolve(Place p);
    Value load(Place p);
    void store(Place p, Value value);
    Id index(Value v);
    Id descriptor(Ty type, bool array = false);
    Value allocateArray(Ty type, Id length);
    Value arrayRead(Value array, Id index);
    Value makeObject(const Expression& e);
    Value makeArray(const Expression& e);
    Value call(const Expression& e);
    Value construct(const Expression& e);
    Value builtin(const Expression& e);
    Value arrayMethod(const Expression& e);
    Value arrayFrom(const Expression& e);
    Value arrayOperation(const Expression& e);
    void append(Value dest, Value item);
    void appendAll(Value dest, Value source);
    struct Piece {
        Value source;
        bool expand;
        Id skip{};
    };
    Id sequenceSize(Value source, Id skip);
    void elements(Value source, Id skip, Id count, const std::function<void(Value, Id)>& body);
    Value combine(Ty type, const std::vector<Piece>& pieces);
    Value expand(const Expression& e);
    void indices(Id count, const std::function<void(Id)>& body);
    Value arraySearch(Builtin op, Value array, Value needle, Id start, Id length);
    enum class Position { start, exact, through, count };
    Id position(Value value, Id length, Position mode);
    struct Callback {
        Value closure;
        Function* target{};
    };
    void capture(const Function& fn, Id destination);
    Value makeClosure(const Expression& e);
    Callback callback(const E& expression);
    Value apply(Callback callback, std::vector<Value> args);
    Value binary(std::string_view op, Value lhs, Value rhs, Ty type);
    Value select(const Expression& e);
    Value evaluate(const Expression& e);
    Value expr(const E& expression);
    Value completed(const E& expression);
    void statement(const S& s);
    void emitStatement(const S& s);
    void switchStatement(const S& s);
    void scoped(const S& s);

    // Reuse one array handle along a straight-line sequence of accesses.
    // The backing store may be replaced even if the binding is const.
    struct ArrayAccess {
        Id block = none;
        std::size_t next = 0;
        const Binding* binding = nullptr;
        Id handle = none, length = none, data = none;
    } arrayAccess;
    bool currentArray();
    Id arrayLength(Id handle);
    Id arrayData(Id handle);

  public:
    Emitter(Layouts& layouts, Id id, Ty result)
        : layouts(layouts), f(layouts.object.module.functions[id]), result(result) {}
    Id emit(Function& fn, const Binding* binding, Ty source);
    Id initialize(const Program& program);
    void frame(Id slots, Id globals, bool canCollect);
};

void namedClosure(Object& object, Function& fn);
} // namespace advcc::ts
