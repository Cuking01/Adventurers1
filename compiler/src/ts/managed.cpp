#include "emitter.hpp"

namespace advcc::ts {

// Reference roots occupy a fixed range after the ordinary locals. During
// lowering their offsets count down from none. frame() assigns concrete
// offsets once all ordinary and temporary slots have been allocated.
Id Emitter::reserve() {
    auto id = none - roots++;
    high = std::max(roots, high);
    return id;
}

Id Emitter::protect(Id object) {
    auto id = reserve();
    write(slot(false, id), object);
    return id;
}

void Emitter::release(Id mark) {
    if (block != none && mark < roots) {
        auto empty = constant(0, Cell::pointer);
        for (auto i = mark; i < roots; ++i)
            write(slot(false, none - i), empty);
    }
    roots = mark;
}

// Destructuring temporaries are interleaved with user-visible bindings.
// They cannot rewind the root stack, but can clear their individual slots
// as soon as every member and default has been read, even at module scope.
void Emitter::dropTemporary(const Binding& b) {
    if (b.type->managed() && !b.captured) {
        auto empty = constant(0, Cell::pointer);
        write(slot(b.global, b.slot), empty);
    }
}

void Emitter::frame(Id slots, Id globals, bool canCollect) {
    if (!slots && !globals) return;
    // Reference slots are ordinary one-cell locals when no descendant
    // can run the collector. Never elide a persistent global root.
    bool registerFrame = globals || canCollect;
    Id base = f.locals;
    if (slots) {
        auto first = base + (registerFrame ? 2 : 0);
        f.locals = first + slots;
        for (auto& n : f.nodes)
            if (n.kind == Kind::local && n.data > none - slots) n.data = first + (none - n.data);
        if (!registerFrame) {
            for (Id i = 0; i < slots; ++i)
                f.scalars.push_back(first + i);
            return;
        }
    }
    // Prefix registration only after sealing the frame. The global root
    // record outlives all calls, including the end of this initializer.
    block = 0;
    auto& entry = f.blocks.front();
    auto code = std::move(entry.code);
    auto end = std::exchange(entry.end, {});
    entry.code.clear();
    if (globals) invoke(Service::push, {slot(true, 1), constant(globals)});
    if (slots) invoke(Service::push, {slot(false, base), constant(slots)});
    entry.code.insert(entry.code.end(), code.begin(), code.end());
    entry.end = std::move(end);
    if (!slots) return;
    for (Id i = 0; i < f.blocks.size(); ++i) {
        if (f.blocks[i].end.kind != ir::End::ret) continue;
        block = i;
        auto ret = std::exchange(f.blocks[i].end, {});
        invoke(Service::pop);
        f.blocks[i].end = std::move(ret);
    }
}

void Emitter::guard(Id valid, Word code) {
    Id good = f.addBlock(), bad = f.addBlock();
    f.branch(block, valid, {good}, {bad});
    // Only the successful arm can continue. A different block ID starts
    // a fresh chain unless the emitter carries a known predecessor state.
    if (arrayAccess.block == block) arrayAccess.block = good;
    block = bad;
    f.blocks[block].end = {ir::End::trap, constant(code)};
    block = good;
}

Value Emitter::adapt(Value value, Ty to) {
    if (value.type == to) return value;
    if (to->missing) {
        auto result = nullable(value, to);
        if (definite(to)->tag == Tag::sum) protect(result.id);
        return result;
    }
    if (to->tag == Tag::sum) return pack(value, to);
    if (to->tag == Tag::array && to->pair()) {
        // Nonzero view metadata identifies an original one-cell concrete
        // array. Zero denotes pairs with distinct per-element layout tables.
        if (value.type->pair()) return {to, value.id, value.extra};
        auto source = definite(value.type->element);
        auto table = source->tag == Tag::shape ? constant(0, Cell::pointer)
                                               : slot(true, layouts.adapter(source, definite(to->element)));
        return {to, value.id, table};
    }
    if (to->tag != Tag::shape) return {to, convert(value, to)};
    Id table;
    if (value.type->tag == Tag::shape) {
        if (auto exact = layouts.summary(to).exact)
            return {to, value.id, slot(true, layouts.adapter(exact, to))};
        auto row = read(value.extra, Cell::pointer);
        table = read(offset(row, layouts.conversion(to)), Cell::pointer);
    } else
        table = slot(true, layouts.adapter(value.type, to));
    return {to, value.id, table};
}

Place Emitter::binding(const Binding& b) {
    if (b.boxed()) return field(b.type, box(b));
    if (b.captured && b.owner != owner) return field(b.type, captureSlot(b));
    return {b.type,  slot(b.global, b.slot), b.extra == none ? none : slot(b.global, b.extra), none, none,
            b.global};
}

void Emitter::bind(Binding& b, Value value) {
    if (b.boxed()) {
        b.slot = reserve();
        replaceBox(b, value);
        return;
    }
    if (!b.global) {
        if (b.type->managed())
            b.slot = reserve();
        else {
            b.slot = f.locals++;
            f.scalars.push_back(b.slot);
        }
        if (b.type->pair()) {
            b.extra = f.locals++;
            f.scalars.push_back(b.extra);
        }
    }
    if (auto use = layouts.loopUses.find(&b); use != layouts.loopUses.end()) {
        // The binding remains a live root. Nonmoving objects, immutable
        // layout tables and fixed virtual dispatch let us reuse addresses,
        // never the mutable field contents, across loop iterations and calls.
        auto& view = stable[&b];
        view.receiver = value = adapt(value, b.type);
        if (specializedBinding == &b) view.source = specializedClass;
        for (auto slot : use->second.fields) {
            auto& member = b.type->fields[slot];
            view.fields[slot] = view.source ? offset(value.id, view.source->find(member.name)->offset)
                                            : fieldAddress(value, member);
        }
        for (auto slot : use->second.methods)
            if (!layouts.method(b.type, slot, view.source)) view.targets[slot] = methodTarget(value, slot);
    }
    store(binding(b), value);
}

Place Emitter::field(Ty type, Id data) {
    return {type, data, type->pair() ? offset(data, 1) : none, none, none, true};
}

Id Emitter::index(Value v) {
    if (v.type != &number) return convert(v, &u64);
    auto i = convert(v, &u64);
    auto exact = compute(Op::U2F, Cell::f64, {i});
    guard(compute(Op::FEQ, Cell::mask, {v.id, exact}), 17);
    return i;
}

Id Emitter::fieldAddress(Value object, const Field& member) {
    auto at = member.offset;
    if (object.type->tag == Tag::shape) {
        auto fixed = layouts.summary(object.type).offsets[at];
        if (fixed != none) return offset(object.id, fixed);
        auto delta = read(offset(object.extra, at + 1), Cell::u64);
        return compute(Op::ADD, Cell::pointer, {object.id, delta});
    }
    return offset(object.id, at);
}

Id Emitter::methodTarget(Value receiver, Id method) {
    auto table = read(receiver.id, Cell::pointer);
    Id address;
    if (receiver.type->tag == Tag::shape) {
        auto field = offset(receiver.extra, 1 + receiver.type->cells + method);
        auto delta = read(field, Cell::u64);
        address = compute(Op::ADD, Cell::pointer, {table, delta});
    } else
        address = offset(table, method);
    return read(address, Cell::pointer);
}

Place Emitter::place(const Expression& e) {
    if (e.binding) return binding(*e.binding);
    auto member = storageField(e);
    if (member)
        if (auto view = stableView(e.args[0])) {
            auto it = view->fields.find(member->offset);
            if (it != view->fields.end()) return field(member->type, it->second);
        }
    auto object = expr(e.args[0]);
    if (e.form == Form::index && !e.field) return {e.type, none, none, object.id, index(expr(e.args[1]))};
    if (object.type->tag == Tag::sum) {
        // Only the source object is a root. An interior address never
        // escapes through an expression value or into the collector.
        static const Type address{Tag::record, Cell::pointer, "$address"};
        auto data = visit(object, &address, [&](Value part) {
            return Value{&address, fieldAddress(part, *part.type->find(e.token.text))};
        });
        return field(e.field->type, data.id);
    }
    // A branch can refine a nullable or union field. Its physical layout
    // always remains that of its declaration, including a presence tag.
    return field(member->type, fieldAddress(object, *member));
}

bool Emitter::currentArray() {
    if (arrayAccess.block != block || !arrayAccess.binding) return false;
    // Check all code emitted since the previous use, including evaluation
    // of indices and assignment RHSs. Calls may grow an alias, and a pop
    // can write the length directly. SYS can change only element contents.
    while (arrayAccess.next < f.nodes.size()) {
        auto kind = f.nodes[arrayAccess.next++].kind;
        if (kind == Kind::call || kind == Kind::callIndirect || kind == Kind::store) {
            arrayAccess = {};
            return false;
        }
    }
    return true;
}

Id Emitter::arrayLength(Id handle) {
    if (!currentArray() || arrayAccess.handle != handle) return read(handle, Cell::u64);
    if (arrayAccess.length == none) {
        // The handle is already loaded, including the check for a read
        // before module initialization. Only its length can be constant.
        auto it = layouts.fixedLengths.find(arrayAccess.binding);
        arrayAccess.length =
            it == layouts.fixedLengths.end() ? read(handle, Cell::u64) : constant(it->second);
    }
    return arrayAccess.length;
}

Id Emitter::arrayData(Id handle) {
    if (!currentArray() || arrayAccess.handle != handle) return read(offset(handle, 2), Cell::pointer);
    if (arrayAccess.data == none) arrayAccess.data = read(offset(handle, 2), Cell::pointer);
    return arrayAccess.data;
}

Place Emitter::resolve(Place p) {
    if (p.array == none) return p;
    auto length = arrayLength(p.array);
    guard(compute(Op::ULT, Cell::mask, {p.index, length}), 17);
    auto data = arrayData(p.array);
    auto address = compute(Op::IMAD, Cell::pointer, {p.index, constant(p.type->width()), data});
    return field(p.type, address);
}

Value Emitter::load(Place p) {
    p = resolve(p);
    auto value = read(p.address, p.type->abi);
    // A virtual call during construction or top-level initialization can
    // observe fields before the corresponding initializer has executed.
    auto extra = p.type->pair() ? read(p.extra, Cell::pointer) : none;
    if (p.checkRead && !p.type->zeroable())
        guard(compute(Op::NE, Cell::mask, {p.type->managed() ? value : extra, constant(0, Cell::pointer)}),
              18);
    return {p.type, value, extra};
}

void Emitter::store(Place p, Value value) {
    auto mark = roots;
    value = adapt(value, p.type);
    const Id array = p.array;
    p = resolve(p);
    write(p.address, value.id);
    if (p.type->pair()) write(p.extra, value.extra);
    // A checked store into this array cannot modify its own header.
    if (array != none && arrayAccess.block == block && arrayAccess.handle == array)
        arrayAccess.next = f.nodes.size();
    release(mark);
}

Id Emitter::descriptor(Ty type, bool array) {
    auto address = layouts.descriptor(type, array);
    return address ? slot(true, address) : constant(0, Cell::pointer);
}

Value Emitter::allocateArray(Ty type, Id length) {
    auto element = type->element;
    return {type, invoke(Service::array, {length, constant(element->width()), descriptor(element, true)})};
}

Value Emitter::arrayRead(Value array, Id index) {
    auto element = array.type->element;
    if (!array.type->pair()) return load({element, none, none, array.id, index});
    auto n = read(array.id, Cell::u64);
    guard(compute(Op::ULT, Cell::mask, {index, n}), 17);
    auto data = read(offset(array.id, 2), Cell::pointer);
    auto fixed = layouts.summary(array.type).stride;
    auto direct = fixed ? none : compute(Op::NE, Cell::mask, {array.extra, constant(0, Cell::pointer)});
    auto stride = fixed ? constant(fixed) : compute(Op::SEL, Cell::u64, {direct, constant(1), constant(2)});
    auto address = compute(Op::IMAD, Cell::pointer, {index, stride, data});
    auto object = read(address, Cell::pointer);
    if (!element->zeroable()) guard(compute(Op::NE, Cell::mask, {object, constant(0, Cell::pointer)}), 18);
    auto view = definite(element);
    auto projectView = [&]() -> Value {
        if (auto exact = layouts.summary(view).exact)
            return {view, object, slot(true, layouts.adapter(exact, view))};
        // Do not touch address+1 on the single-cell path, even for the final
        // element in a block at the end of memory.
        Id table;
        if (fixed == 1)
            table = array.extra;
        else if (fixed == 2)
            table = read(offset(address, 1), Cell::pointer);
        else {
            auto pair = f.addBlock(), join = f.addBlock();
            f.branch(block, direct, {join, {array.extra}}, {pair});
            block = pair;
            f.jump(block, join, {read(offset(address, 1), Cell::pointer)});
            block = join;
            table = f.parameter(block, Cell::pointer);
        }
        auto row = read(table, Cell::pointer);
        auto result = read(offset(row, layouts.conversion(view)), Cell::pointer);
        return {view, object, result};
    };
    if (!element->missing) return projectView();
    // A null or undefined pair has no layout table to dereference.
    return choice(present({element, object}), element, projectView,
                  [&] { return Value{&nullishType, object}; });
}

Value Emitter::makeArray(const Expression& e) {
    if (e.form == Form::construct)
        return allocateArray(e.type, e.args.empty() ? constant(0) : index(expr(e.args.front())));
    if (std::ranges::any_of(e.args, [](const E& arg) { return arg->spread; })) return expand(e);
    auto result = allocateArray(e.type, constant(e.args.size()));
    if (e.args.empty()) return result;
    protect(result.id);
    auto data = read(offset(result.id, 2), Cell::pointer);
    auto element = e.type->element;
    for (Id i = 0; i < e.args.size(); ++i) {
        auto mark = roots;
        auto value = expr(e.args[i]);
        store(field(element, offset(data, i * element->width())), value);
        release(mark);
    }
    return result;
}

Value Emitter::makeObject(const Expression& e) {
    auto ptr = invoke(Service::allocate, {constant(e.type->cells), descriptor(e.type)});
    protect(ptr);
    // The last writer determines each member's type and layout. Still
    // evaluate overridden inputs in source order, keeping individual
    // property reads before any later expression can mutate the source.
    std::vector<std::vector<const Field*>> writes(e.args.size());
    for (std::size_t i = 0; i < e.type->fields.size(); ++i)
        writes[e.initializers.empty() ? i : e.initializers.at(i)].push_back(&e.type->fields[i]);
    for (std::size_t i = 0; i < e.args.size(); ++i) {
        auto mark = roots;
        auto value = expr(e.args[i]);
        for (auto dest : writes[i]) {
            auto item = value;
            if (e.args[i]->spread) {
                auto source = value.type->find(dest->name);
                item = load(field(source->type, fieldAddress(value, *source)));
            }
            store(field(dest->type, offset(ptr, dest->offset)), item);
        }
        release(mark);
    }
    return {e.type, ptr};
}

Value Emitter::construct(const Expression& e) {
    std::vector<Id> args;
    args.push_back(none);
    for (std::size_t i = 0; i < e.args.size(); ++i) {
        auto value = adapt(expr(e.args[i]), e.callee->params[i].declared);
        args.push_back(value.id);
        if (value.type->pair()) args.push_back(value.extra);
    }
    auto ptr = invoke(Service::allocate, {constant(e.type->cells), descriptor(e.type)});
    protect(ptr);
    args[0] = ptr;
    if (auto table = layouts.vtable(e.type)) write(ptr, slot(true, table));
    f.emit(block, {Kind::call, Cell::unit, e.callee->id, std::move(args)});
    return {e.type, ptr};
}

Value Emitter::call(const Expression& e) {
    if (immediateCallback(e.builtin) == 1) return arrayMethod(e);
    switch (e.builtin) {
    case Builtin::system: {
        // Evaluate arguments in order before reading the current backing block.
        // Only live scalar elements are exposed, never array or GC metadata.
        auto id = expr(e.args[1]).id;
        auto array = expr(e.args[2]).id;
        auto count = arrayLength(array);
        auto data = arrayData(array);
        return {&u64, f.emit(block, {Kind::system, Cell::u64, 0, {id, data, count}})};
    }
    case Builtin::bitCast:
        return {e.type, compute(Op::MOV, e.type->abi, {expr(e.args[1]).id})};
    case Builtin::arrayAt:
    case Builtin::arrayShift:
    case Builtin::arrayUnshift:
    case Builtin::arrayIncludes:
    case Builtin::arrayIndexOf:
    case Builtin::arrayLastIndexOf:
    case Builtin::arrayWith:
    case Builtin::arrayToSpliced:
    case Builtin::arrayToReversed:
    case Builtin::arraySlice:
    case Builtin::arraySplice:
    case Builtin::arrayReverse:
    case Builtin::arrayFill:
    case Builtin::arrayCopyWithin:
    case Builtin::arrayConcat:
    case Builtin::arrayFlat:
        return arrayOperation(e);
    case Builtin::pop:
        return pop(e);
    case Builtin::indirect: {
        auto callee = callback(e.args[0]);
        std::vector<Value> args;
        for (std::size_t i = 1; i < e.args.size(); ++i)
            args.push_back(expr(e.args[i]));
        return apply(callee, std::move(args));
    }
    default:
        break;
    }
    if (e.builtin == Builtin::collect) return {&u64, invoke(Service::collect)};
    if (e.builtin == Builtin::arrayPush) {
        auto array = expr(e.args[0]->args[0]);
        if (e.packed) {
            // A single spread does not need a snapshot. All reads use
            // the original length and append only writes beyond it.
            auto& items = e.args[1];
            appendAll(array, expr(items->args.size() == 1 ? items->args.front() : items));
            return {&number, compute(Op::U2F, Cell::f64, {read(array.id, Cell::u64)})};
        }
        auto element = array.type->element;
        // Evaluate all arguments before mutating the receiver.
        std::vector<Value> items;
        for (std::size_t i = 1; i < e.args.size(); ++i)
            items.push_back(expr(e.args[i]));
        for (auto value : items) {
            auto data =
                invoke(Service::append, {array.id, constant(element->width()), descriptor(element, true)});
            store(field(element, data), value);
        }
        return {&number, compute(Op::U2F, Cell::f64, {read(array.id, Cell::u64)})};
    }
    if (e.builtin != Builtin::none) return builtin(e);
    if (!e.callee) return {e.type, convert(expr(e.args[1]), e.type)};
    std::vector<Id> inputs;
    Id second = none;
    if (e.type->pair()) {
        second = slot(false, f.locals++);
        inputs.push_back(second);
    }
    bool dynamic = virtualCall(e);
    Function* target = e.callee;
    if (e.callee->owner) {
        const auto& callee = e.args[0];
        auto& self = e.method == none ? callee : callee->args[0];
        auto view = stableView(self);
        auto receiver = view ? view->receiver : expr(self);
        if (dynamic) {
            if (auto actual = layouts.method(receiver.type, e.method, view ? view->source : nullptr)) {
                target = actual;
                dynamic = false;
            }
        }
        if (dynamic) {
            auto pointer = view && view->targets.contains(e.method) ? view->targets.at(e.method)
                                                                    : methodTarget(receiver, e.method);
            inputs.insert(inputs.begin(), pointer);
        }
        inputs.push_back(receiver.id);
    }
    for (std::size_t i = 0; i < e.callee->params.size(); ++i) {
        const auto& param = e.callee->params[i];
        const auto& arg = e.args[i + 1];
        if (auto it = layouts.literalDefaults.find(&param); it != layouts.literalDefaults.end()) {
            auto type = param.declared->element;
            inputs.push_back(arg->form == Form::missing ? constant(it->second, type->abi)
                                                        : adapt(expr(arg), type).id);
            continue;
        }
        auto input = adapt(expr(arg), param.declared);
        inputs.push_back(input.id);
        if (input.type->pair()) inputs.push_back(input.extra);
    }
    if (!dynamic && target->owner && !target->module->runtime) {
        // A type-only class may occur in a nullable signature even
        // though no constructor for it exists in the runtime graph.
        // Do not activate its module or emit an unresolved direct call.
        guard(constant(0, Cell::mask), 20);
        return {e.type, e.type == &unit ? none : constant(0, e.type->abi),
                e.type->pair() ? constant(0, Cell::pointer) : none};
    }
    auto kind = dynamic ? Kind::callIndirect : Kind::call;
    Id id = dynamic ? 0 : target->id;
    if (auto it = layouts.redirects.find(&e); it != layouts.redirects.end()) id = it->second;
    auto result = f.emit(block, {kind, e.type->abi, id, std::move(inputs)});
    return {e.type, result, second == none ? none : read(second, Cell::pointer)};
}
} // namespace advcc::ts
