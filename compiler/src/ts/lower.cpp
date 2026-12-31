#include "emitter.hpp"

#include <bit>

namespace advcc::ts {
Id Emitter::emit(Function& fn, const Binding* binding, Ty source) {
    specializedBinding = binding;
    specializedClass = source;
    owner = &fn;
    auto params = f.blocks[0].parameters;
    Id i = 0;
    if (fn.result->pair()) secondResult = params[i++];
    if (fn.lambda) environment = params[i++];
    if (fn.self.binding) bind(*fn.self.binding, {fn.self.declared, environment});
    if (fn.owner) bind(*fn.receiver.binding, {fn.owner->type, params[i++]});
    for (auto& parameter : fn.params) {
        auto& b = *parameter.binding;
        auto value = params[i++];
        if (layouts.literalDefaults.contains(&parameter)) {
            auto& actual = *parameter.setup->var.binding;
            bind(actual, {actual.type, value});
            continue;
        }
        bind(b, {b.type, value, b.type->pair() ? params[i++] : none});
        statement(parameter.setup);
        if (parameter.setup) dropTemporary(b);
    }
    statement(fn.body);
    if (block != none) f.ret(block);
    return high;
}

Id Emitter::initialize(const Program& program) {
    for (auto* module : program.initialization)
        for (auto& s : module->statements)
            statement(s);
    f.ret(block);
    return high;
}

Id Emitter::truth(Value value) {
    if (value.type->tag == Tag::sum)
        return visit(value, &boolean, [&](Value v) { return Value{&boolean, truth(v)}; }).id;
    if (value.type->tag == Tag::missing) return constant(0, Cell::mask);
    if (value.type->tag == Tag::optional) {
        auto ok = present(value);
        auto item = project(value, value.type->element, false);
        if (stringLike(item.type) || item.type->tag == Tag::sum)
            return choice(
                       ok, &boolean, [&] { return Value{&boolean, truth(item)}; },
                       [&] { return Value{&boolean, constant(0, Cell::mask)}; })
                .id;
        if (item.type->managed()) return ok;
        return compute(Op::AND, Cell::mask, {ok, truth(item)});
    }
    if (value.type == &boolean) return value.id;
    if (stringLike(value.type)) value = {&u64, read(value.id, Cell::u64)};
    // Both signs of zero and all NaNs are false in numeric conditions.
    if (value.type == &number) {
        auto isZero = compute(Op::FEQ, Cell::mask, {value.id, constant(0, Cell::f64)});
        auto ordered = compute(Op::FEQ, Cell::mask, {value.id, value.id});
        return compute(Op::AND, Cell::mask, {compute(Op::NOT, Cell::mask, {isZero}), ordered});
    }
    return compute(Op::NE, Cell::mask, {value.id, constant(0)});
}

Id Emitter::convert(Value value, Ty to) {
    if (value.type == to || (value.type->managed() && to->managed())) return value.id;
    if (to == &boolean) return truth(value);
    if (value.type == &boolean) value = {&i64, compute(Op::NEG, Cell::i64, {value.id})};
    if (value.type == to) return value.id;
    Op op = Op::MOV;
    if (to == &number)
        op = value.type == &i64 ? Op::I2F : Op::U2F;
    else if (value.type == &number)
        op = to == &i64 ? Op::F2I : Op::F2U;
    return compute(op, to->abi, {value.id});
}

Value Emitter::binary(std::string_view op, Value lhs, Value rhs, Ty type) {
    if (lhs.type->missing || rhs.type->missing) return compareOptional(op, lhs, rhs, type);
    if (lhs.type->tag == Tag::sum || rhs.type->tag == Tag::sum) return compareUnion(op, lhs, rhs);
    Id a = convert(lhs, type);
    Id b = convert(rhs, type);
    bool fp = type == &number, sign = type == &i64;
    if (fp && op == "%") return {&number, invoke(Service::remainder, {a, b})};
    if (type == &stringType) {
        if (op == "+") return {&stringType, invoke(Service::concat, {a, b})};
        a = invoke(Service::compare, {a, b});
        b = constant(1);
    }
    Op code;
    if (compare(op)) {
        if (op == ">" || op == ">=") std::swap(a, b);
        if (op == "<" || op == ">")
            code = fp ? Op::FLT : sign ? Op::SLT : Op::ULT;
        else if (op == "<=" || op == ">=")
            code = fp ? Op::FLE : sign ? Op::SLE : Op::ULE;
        else
            code = fp ? Op::FEQ : Op::EQ;
        auto test = compute(code, Cell::mask, {a, b});
        if (op == "!=" || op == "!==") test = compute(Op::NOT, Cell::mask, {test});
        return {&boolean, test};
    }
    if (op == "+")
        code = fp ? Op::FADD : Op::ADD;
    else if (op == "-")
        code = fp ? Op::FSUB : Op::SUB;
    else if (op == "*")
        code = fp ? Op::FMUL : Op::MUL;
    else if (op == "/")
        code = fp ? Op::FDIV : sign ? Op::SDIV : Op::UDIV;
    else if (op == "%")
        code = sign ? Op::SREM : Op::UREM;
    else if (op == "&")
        code = Op::AND;
    else if (op == "|")
        code = Op::OR;
    else if (op == "^")
        code = Op::XOR;
    else if (op == "<<")
        code = Op::SHL;
    else if (op == ">>")
        code = sign ? Op::SAR : Op::SHR;
    else if (op == ">>>")
        code = Op::SHR;
    else
        throw std::logic_error("unhandled binary operator");
    return {type, compute(code, type->abi, {a, b})};
}

Value Emitter::expr(const E& expression) {
    Id mark = roots;
    auto& e = *expression;
    auto value = evaluate(e);
    // Static addresses and permanently bound local/global slots already
    // survive the parent expression. A mutable binding or an object member
    // can be overwritten during a later argument, so keep its own root.
    auto b = e.binding;
    bool stable = e.form == Form::string || e.form == Form::missing ||
                  (e.form == Form::closure && !e.callee->lambda) ||
                  (e.form == Form::name && b && !b->written && b->type == value.type &&
                   (b->global || b->owner == owner));
    // Nested expressions are roots until the parent has consumed them.
    // Never keep a raw pointer to an array buffer across a call.
    if (value.type->managed() && !stable) {
        Id old = roots;
        roots = mark;
        protect(value.id);
        if (old > roots) {
            roots = old;
            release(mark + 1);
        }
    } else
        release(mark);
    return value;
}

Value Emitter::completed(const E& expression) {
    Id mark = roots;
    // No collection point between completion and transfer to the caller.
    // Nested operands still use expr() and retain their usual protection.
    auto value = evaluate(*expression);
    release(mark);
    return value;
}

Value Emitter::evaluate(const Expression& e) {
    const auto& args = e.args;
    const auto& op = e.token.text;
    Ty type = e.type;
    switch (e.form) {
    case Form::typeOf:
        return typeOf(expr(args[0]));
    case Form::optional:
        return optional(e);
    case Form::placeholder:
        return placeholder;
    case Form::nonnull:
        return project(expr(args[0]), type);
    case Form::missing:
        return {type, constant(e.bits, Cell::pointer)};
    case Form::closure:
        return makeClosure(e);
    case Form::object:
        return makeObject(e);
    case Form::construct:
        if (e.callee) return construct(e);
        [[fallthrough]];
    case Form::array:
        return makeArray(e);
    case Form::member:
        if (e.builtin == Builtin::tupleLength) {
            expr(args[0]);
            return {type, constant(std::bit_cast<Word>(double(args[0]->type->fields.size())), Cell::f64)};
        }
        if (e.builtin == Builtin::discriminant) return discriminate(expr(args[0]), e.token.text);
        if (e.builtin == Builtin::arrayLength) {
            auto receiver = expr(args[0]);
            return {type, compute(Op::U2F, Cell::f64, {arrayLength(receiver.id)})};
        }
        [[fallthrough]];
    case Form::name:
    case Form::index:
        if (e.form == Form::name && e.binding && !e.binding->written && e.binding->type == type &&
            type->tag == Tag::array && !type->missing && !type->pair()) {
            if (currentArray() && arrayAccess.binding == e.binding) return {type, arrayAccess.handle};
            auto value = load(place(e));
            arrayAccess = {block, f.nodes.size(), e.binding, value.id};
            return value;
        }
        if (e.form == Form::index && args[0]->type->tag == Tag::array && args[0]->type->pair()) {
            auto array = expr(args[0]);
            auto at = index(expr(args[1]));
            return arrayRead(array, at);
        }
        if (e.form == Form::index && stringLike(args[0]->type)) {
            auto text = expr(args[0]);
            auto i = index(expr(args[1]));
            guard(compute(Op::ULT, Cell::mask, {i, read(text.id, Cell::u64)}), 17);
            auto at = compute(Op::U2F, Cell::f64, {i});
            return {type, invoke(Service::slice, {text.id, at, at, constant(2)})};
        }
        return project(load(place(e)), type);
    case Form::string:
        return {type, slot(true, layouts.string(e.characters))};
    case Form::number:
    case Form::boolean:
        return {type, constant(e.bits, type->abi)};
    case Form::unary:
    case Form::postfix: {
        if (op == "++" || op == "--") {
            auto target = place(*args[0]);
            auto operand = project(load(target), type);
            Value one{type, constant(type == &number ? std::bit_cast<Word>(1.0) : 1, type->abi)};
            auto updated = binary(op.substr(0, 1), operand, one, type);
            store(target, updated);
            return e.form == Form::postfix ? operand : updated;
        }
        auto operand = expr(args[0]);
        if (op == "!") return {type, compute(Op::NOT, Cell::mask, {truth(operand)})};
        if (op == "+") return operand;
        Op code = op == "~" ? Op::NOT : type == &number ? Op::FNEG : Op::NEG;
        return {type, compute(code, type->abi, {convert(operand, type)})};
    }
    case Form::assign: {
        auto target = place(*args[0]);
        if (logicalAssignment(op)) {
            // Capture the receiver and index once. resolve() rechecks the
            // backing store after a right-hand side that may reallocate.
            auto old = load(target);
            auto keep = op == coalesceAssign ? present(old) : truth(old);
            if (op == "&&=") keep = compute(Op::NOT, Cell::mask, {keep});
            return choice(
                keep, type, [&] { return project(old, type, false); },
                [&] {
                    auto value = adapt(expr(args[1]), type);
                    store(target, value);
                    return value;
                });
        }
        if (op == "=") {
            auto value = adapt(expr(args[1]), type);
            store(target, value);
            return value;
        }
        auto old = project(load(target), type);
        if (old.type->managed()) protect(old.id);
        auto rhs = expr(args[1]);
        auto value = adapt(binary(op.substr(0, op.size() - 1), old, rhs, e.operands), type);
        store(target, value);
        return value;
    }
    case Form::binary: {
        if (e.builtin == Builtin::instance) return instance(expr(args[0]), e.classTest);
        if (op == "||" || op == "&&" || op == "??") return select(e);
        auto lhs = expr(args[0]);
        auto rhs = expr(args[1]);
        return binary(op, lhs, rhs, e.operands);
    }
    case Form::conditional:
        return select(e);
    case Form::cast:
        return adapt(expr(args[0]), type);
    case Form::call:
        return call(e);
    default:
        fail(e.token, "unhandled TS expression");
    }
}

void Emitter::scoped(const S& s) {
    Id mark = roots;
    statement(s);
    release(mark);
}

void Emitter::switchStatement(const S& s) {
    auto mark = roots;
    auto subject = expr(s->expr);
    auto exit = f.addBlock(), fallback = exit;
    std::vector<Id> arms;
    for (auto& clause : s->list) {
        auto target = f.addBlock();
        arms.push_back(target);
        if (!clause->expr) {
            fallback = target;
            continue;
        }
        auto before = roots;
        auto candidate = expr(clause->expr->args[1]);
        auto matches = binary("===", subject, candidate, clause->expr->operands);
        release(before);
        auto miss = f.addBlock();
        f.branch(block, matches.id, {target}, {miss});
        block = miss;
    }
    jump(fallback);
    controls.emplace(s.get(), Target{roots, exit, none, iterators.size()});
    for (std::size_t i = 0; i < arms.size(); ++i) {
        block = arms[i];
        scoped(s->list[i]);
        jump(i + 1 < arms.size() ? arms[i + 1] : exit);
    }
    controls.erase(s.get());
    block = exit;
    release(mark);
}

void Emitter::statement(const S& s) {
    if (!s || block == none) return;
    if (!s->labels.empty() && !s->loop() && s->form != Stmt::switch_) {
        auto exit = f.addBlock();
        controls.emplace(s.get(), Target{roots, exit, none, iterators.size()});
        emitStatement(s);
        controls.erase(s.get());
        jump(exit);
        block = exit;
        return;
    }
    emitStatement(s);
}

// Emit closes on this edge only. The enclosing loops are still open
// when generating the other arm of a conditional.
void Emitter::closeIterators(std::size_t keep) {
    for (auto n = iterators.size(); n > keep; --n)
        completed(iterators[n - 1]);
}

static bool scalarArrayLiteral(const Variable& v) {
    auto b = v.binding;
    return b && !b->inactive && b->immutable && !b->written && b->type->tag == Tag::array &&
           !b->type->element->managed() && !b->type->element->pair() && v.value &&
           v.value->form == Form::array && b->type == v.value->type &&
           std::ranges::none_of(v.value->args, [](const E& item) { return item->spread; });
}

void Emitter::emitStatement(const S& s) {
    switch (s->form) {
    case Stmt::empty:
        break;
    case Stmt::block: {
        Id mark = roots;
        for (auto& item : s->list)
            statement(item);
        release(mark);
        break;
    }
    case Stmt::declarationList:
        for (auto& item : s->list)
            statement(item);
        break;
    case Stmt::declaration: {
        auto value = completed(s->var.value);
        auto b = s->var.binding;
        bind(*b, value);
        // A fresh literal has no aliases yet. Keep its initial length
        // only until the next possible mutation, even for const bindings.
        if (!b->global && scalarArrayLiteral(s->var))
            arrayAccess = {block, f.nodes.size(), b, value.id, constant(s->var.value->args.size())};
        for (auto& item : s->list)
            statement(item);
        if (s->temporary == Statement::pattern) {
            for (auto& item : s->list)
                if (item->temporary == Statement::savedDefault) dropTemporary(*item->var.binding);
            dropTemporary(*s->var.binding);
        }
        break;
    }
    case Stmt::expression:
        completed(s->expr);
        break;
    case Stmt::return_: {
        Id value = none;
        if (s->expr) {
            auto arg = expr(s->expr);
            if (result != &unit) {
                auto converted = adapt(arg, result);
                // Closing the last iterator may compact the collection
                // and collect a freshly converted return value.
                if (!iterators.empty() && result->managed()) protect(converted.id);
                if (result->pair()) write(secondResult, converted.extra);
                value = converted.id;
            }
        }
        closeIterators(0);
        f.ret(block, value);
        block = none;
        break;
    }
    case Stmt::switch_:
        switchStatement(s);
        break;
    case Stmt::break_:
    case Stmt::continue_: {
        auto target = controls.at(s->target);
        closeIterators(target.iterators);
        release(target.roots);
        jump(s->form == Stmt::break_ ? target.leave : target.next);
        block = none;
        break;
    }
    case Stmt::if_: {
        auto condition = truth(completed(s->expr));
        // Each arm has exactly one incoming edge. Its array metadata can
        // come from the condition, never from code in the sibling arm.
        // Validate against intervening nodes before saving either state.
        auto snapshot = [&] {
            return block != none && currentArray() ? arrayAccess : ArrayAccess{};
        };
        auto enter = [&](Id target, ArrayAccess state) {
            block = target;
            arrayAccess = state;
            arrayAccess.block = target;
            arrayAccess.next = f.nodes.size();
        };
        const auto incoming = snapshot();
        auto yes = f.addBlock(), no = f.addBlock();
        f.branch(block, condition, {yes}, {no});
        enter(yes, incoming);
        scoped(s->body);
        auto tail = block;
        const auto afterYes = snapshot();
        enter(no, incoming);
        scoped(s->alternate);
        if (block == none)
            enter(tail, afterYes);
        else if (tail != none) {
            auto end = f.addBlock();
            jump(end);
            f.jump(tail, end);
            block = end;
            arrayAccess = {};
        }
        break;
    }
    case Stmt::while_:
    case Stmt::do_:
    case Stmt::for_: {
        Id mark = roots;
        statement(s->init);
        auto head = f.addBlock(), body = f.addBlock(), exit = f.addBlock();
        std::vector<Binding*> counters;
        if (s->init)
            s->init->forEachBinding([&](const Variable& value) {
                if (value.binding->boxed()) counters.push_back(value.binding);
            });
        auto nextIteration = [&] {
            for (auto counter : counters)
                replaceBox(*counter, load(binding(*counter)));
        };
        if (s->capturedInInitializer) nextIteration();
        auto step = !s->steps.empty() || !counters.empty() ? f.addBlock() : head;
        if (s->cleanup) iterators.push_back(s->cleanup);
        controls.emplace(s.get(), Target{roots, exit, step, iterators.size()});
        jump(s->form == Stmt::do_ ? body : head);
        block = head;
        if (s->expr && !(s->expr->form == Form::boolean && s->expr->bits)) {
            auto test = truth(completed(s->expr));
            f.branch(block, test, {body}, {exit});
        } else
            jump(body);
        block = body;
        scoped(s->body);
        jump(step);
        if (step != head) {
            block = step;
            // Each iteration of a captured let gets its own lexical binding,
            // including the increment expression of the next iteration.
            nextIteration();
            for (auto& update : s->steps)
                completed(update);
            jump(head);
        }
        block = exit;
        controls.erase(s.get());
        if (s->cleanup) {
            completed(s->cleanup);
            iterators.pop_back();
        }
        release(mark);
        break;
    }
    }
}

namespace {
bool entry(const Function& fn) {
    if (!fn.body || fn.pattern || fn.owner || fn.lambda || fn.specialized || fn.result->managed() ||
        fn.result->pair())
        return false;
    return std::ranges::none_of(fn.params,
                                [](auto& p) { return p.declared->managed() || p.declared->pair(); });
}

// A generic collection can have many valid methods that no expression
// references. Resolve reachability before emitting their frames, descriptors,
// runtime imports and address-taken virtual entries. Every ordinary scalar
// entry in the root module stays externally selectable with --entry.
class Reachability {
    std::deque<Function*> pending;
    std::map<std::string, std::vector<Function*>> methods;
    Function* owner{};
    unsigned loops{};
    bool heapEffect{};
    const Binding* stable(const E& receiver) const {
        auto b = receiver->binding;
        if (!loops || receiver->form != Form::name || !b || b->owner != owner || b->global || b->written ||
            receiver->type != b->type)
            return nullptr;
        return b;
    }
    void include(Function* fn) {
        if (fn->owner && !fn->module->runtime) return;
        if (fn->body && !fn->pattern && live.insert(fn).second) pending.push_back(fn);
    }
    void scan(const E& e, bool immediate = false, bool elementUse = false) {
        if (!e) return;
        ++nodes;
        if (e->binding && !elementUse) facts.fixedLengths.erase(e->binding);
        // This is a cost hint only. sealFrames derives the actual collection
        // graph after all specialized and fallback calls have been emitted.
        if (e->form == Form::array || e->form == Form::object || e->form == Form::construct ||
            e->form == Form::closure || e->builtin == Builtin::collect)
            heapEffect = true;
        if (e->classTest && std::ranges::find(classTests, e->classTest) == classTests.end())
            classTests.push_back(e->classTest);
        // Include every mutable array type that can flow to a readonly view.
        // Object shapes are always backed by a literal or a new instance.
        if (e->type &&
            ((e->type->tag == Tag::array && !e->type->readOnly) ||
             (e->type->tag == Tag::record && (e->form == Form::object || e->form == Form::construct))))
            facts.origins.insert(e->type);
        if (e->field && e->form == Form::member && e->args[0]->type->tag == Tag::shape)
            if (auto b = stable(e->args[0])) loopUses[b].fields.insert(storageField(*e)->offset);
        if (e->callee) {
            // View specialization is capped by program size. For scalar
            // defaults we need every use, including a late escape.
            if (!e->callee->owner && !e->callee->lambda &&
                (nodes <= maxProgramNodes || std::ranges::any_of(e->callee->params, [](const auto& p) {
                     return p.optional && p.setup;
                 }))) {
                auto& use = users[e->callee];
                if (e->form == Form::call && e->builtin == Builtin::none &&
                    e->args.size() == e->callee->params.size() + 1)
                    use.calls.push_back(e.get());
                else
                    use.escapes = true; // Including an immediate named callback.
            }
            if (virtualCall(*e)) {
                if (auto b = stable(e->args[0]->args[0])) loopUses[b].methods.insert(e->method);
                auto& name = e->callee->name.text;
                if (dynamic.insert(name).second)
                    for (auto* candidate : methods[name])
                        include(candidate);
            } else
                include(e->callee);
            if (e->form == Form::closure && !e->callee->lambda && !immediate) namedValues.insert(e->callee);
        }
        auto direct = immediateCallback(e->builtin);
        for (std::size_t i = 0; i < e->args.size(); ++i) {
            // SYS receives the payload cells, never the array handle.
            // Every other whole-array use, including a method receiver,
            // could create an alias or resize the array.
            const bool elements =
                (i == 0 && (e->form == Form::index || e->builtin == Builtin::arrayLength)) ||
                (i == 2 && e->builtin == Builtin::system);
            scan(e->args[i], i == direct, elements);
        }
    }
    void scan(const S& stmt) {
        if (!stmt) return;
        ++nodes;
        bool loop = stmt->form == Stmt::while_ || stmt->form == Stmt::for_ || stmt->form == Stmt::do_;
        if (loop) ++loops;
        scan(stmt->var.value);
        scan(stmt->expr);
        for (auto& update : stmt->steps)
            scan(update);
        scan(stmt->cleanup);
        scan(stmt->init);
        scan(stmt->body);
        scan(stmt->alternate);
        for (auto& child : stmt->list)
            scan(child);
        if (loop) --loops;
    }

  public:
    std::set<Function*> live, namedValues;
    std::set<std::string> dynamic;
    LayoutFacts facts;
    static constexpr std::size_t maxProgramNodes = 512, maxBody = 48, maxCopies = 2;
    struct Uses {
        std::vector<const Expression*> calls;
        bool escapes{};
        bool cheap{};
    };
    std::map<Function*, Uses> users;
    std::size_t nodes{};
    std::map<const Binding*, Layouts::LoopUses> loopUses;
    std::vector<Record*> classTests;
    explicit Reachability(Program& program) {
        // Record candidates before scanning any initializer. A use in
        // another module, or in an earlier initializer, also counts.
        for (auto* module : program.initialization) {
            for (const auto& stmt : module->statements) {
                const auto& v = stmt->var;
                if (stmt->form == Stmt::declaration && scalarArrayLiteral(v) && v.binding->global)
                    facts.fixedLengths.emplace(v.binding, v.value->args.size());
            }
        }
        for (auto& [name, binding] : program.modules.front().published)
            if (auto fn = binding.function; fn && entry(*fn)) include(fn);
        for (auto module : program.initialization)
            for (auto& fn : module->functions) {
                if (fn.owner && !fn.constructor && !fn.pattern && fn.body)
                    methods[fn.name.text].push_back(&fn);
                if (module == &program.modules.front() && entry(fn)) include(&fn);
            }
        for (auto module : program.initialization)
            for (auto& top : module->statements)
                scan(top);
        while (!pending.empty()) {
            auto fn = pending.front();
            pending.pop_front();
            owner = fn;
            auto before = nodes;
            heapEffect = false;
            for (auto& parameter : fn->params)
                scan(parameter.setup);
            scan(fn->body);
            if (nodes <= maxProgramNodes)
                users[fn].cheap =
                    !heapEffect && nodes - before <= maxBody && !fn->result->managed() && !fn->result->pair();
        }
    }
};

// The parser models a default as a declaration initialized by
// "argument === undefined ? fallback : argument". Specialize the private
// calling convention only when no caller needs a dynamic presence test.
// Keep the original checked binding, including capture and write semantics.
std::map<const Variable*, Word> literalDefaults(const Reachability& reachable) {
    std::map<const Variable*, Word> result;
    for (const auto& [fn, uses] : reachable.users) {
        if (fn->owner || fn->lambda || uses.escapes || uses.calls.empty() || !reachable.live.contains(fn))
            continue;
        for (std::size_t i = 0; i < fn->params.size(); ++i) {
            const auto& p = fn->params[i];
            if (!p.optional || !p.setup || p.setup->form != Stmt::declaration ||
                p.declared->tag != Tag::optional || p.declared->missing != hasUndefined ||
                p.declared->managed())
                continue;
            const auto& v = p.setup->var;
            if (!v.binding || v.binding->type != p.declared->element || !v.value ||
                v.value->form != Form::conditional)
                continue;
            const auto& fallback = v.value->args[1];
            if ((fallback->form != Form::number && fallback->form != Form::boolean) ||
                fallback->type->abi != v.binding->type->abi)
                continue;
            if (std::ranges::all_of(uses.calls, [&](const Expression* call) {
                    const auto& arg = call->args[i + 1];
                    return arg->type && (!arg->type->missing ||
                                         (arg->form == Form::missing && arg->token.text == "undefined"));
                }))
                result.emplace(&p, fallback->bits);
        }
    }
    return result;
}

struct Body {
    Function* fn;
    const Binding* parameter{};
    Ty source{};
};

struct Receivers {
    Ty first{}, second{};
};

// Layouts agree for fields inherited from a class, but virtual overrides
// still need a single target across its reachable subclasses. A call
// through an interface or a third class rules out this parameter.
Receivers receivers(Reachability& reachable, const Reachability::Uses& uses, std::size_t index, Ty view,
                    const std::set<Id>& methods) {
    Receivers result;
    auto& facts = reachable.facts;
    bool cheap = uses.cheap;
    for (auto call : uses.calls) {
        auto source = call->args[index + 1]->type;
        if (!source || source->tag != Tag::record || !source->declaration) return {};
        if (source == result.first || source == result.second) continue;
        if (result.second || !compatible(source, view)) return {};
        bool useful = false;
        for (auto slot : methods) {
            if (facts.method(view, slot)) continue;
            auto target = facts.method(view, slot, source);
            if (!target || target->id == none) return {};
            useful = true;
            cheap = cheap && reachable.users.at(target).cheap;
        }
        if (!useful) return {};
        if (!result.first)
            result.first = source;
        else if (cheap)
            result.second = source;
        else
            return {};
    }
    return result;
}

// A managed formal cannot be a host entry. All calls must be visible
// and direct. The first version reuses the ordinary slot. Any escape,
// including an immediate callback, leaves the function untouched.
// Both versions keep the same ABI, activation roots and object identity.
void specialize(Reachability& reachable, ir::Module& module, std::vector<Body>& bodies,
                std::map<const Expression*, Id>& redirects) {
    // ADVO is shared by all optimization levels. Keep ample room in
    // unoptimized programs and never generate a cross product of formals.
    if (reachable.nodes > Reachability::maxProgramNodes) return;
    auto original = Id(bodies.size());
    for (Id id = 0; id < original; ++id) {
        auto fn = bodies[id].fn;
        if (fn->owner || fn->lambda) continue;
        auto& uses = reachable.users.at(fn);
        if (uses.escapes || uses.calls.empty()) continue;
        for (std::size_t i = 0; i < fn->params.size(); ++i) {
            auto& param = fn->params[i];
            auto binding = param.binding;
            if (binding->type->tag != Tag::shape || param.setup || binding->written) continue;
            auto use = reachable.loopUses.find(binding);
            if (use == reachable.loopUses.end() || use->second.methods.empty()) continue;
            auto types = receivers(reachable, uses, i, binding->type, use->second.methods);
            if (!types.first) continue;
            if (types.second) {
                if (bodies.size() - original >= Reachability::maxCopies) continue;
                auto second = Id(bodies.size());
                auto copy = module.functions[id];
                // '$' is legal in a source identifier. Reserve '#' for generated labels.
                copy.name += "$view#" + std::to_string(second);
                module.functions.push_back(std::move(copy));
                bodies.push_back({fn, binding, types.second});
                for (auto call : uses.calls)
                    if (call->args[i + 1]->type == types.second) redirects.emplace(call, second);
            }
            bodies[id] = {fn, binding, types.first};
            break;
        }
    }
}

// At this point every direct application call has its final module index.
// Runtime imports are above that range, and indirect calls have no static
// target. A SYS can read and overwrite the scalar buffer, but cannot
// re-enter this VM to run the guest collector. Its argument expressions
// still contribute their own edges, including any allocation. This fact
// only affects root registration, never ordering or elimination of SYS.
void sealFrames(Layouts& layouts, const std::vector<Id>& slots) {
    auto& functions = layouts.object.module.functions;
    std::vector<std::vector<Id>> callers(functions.size());
    std::vector<unsigned char> collects(functions.size());
    std::vector<Id> work;
    auto mark = [&](Id id) {
        if (collects[id]) return;
        collects[id] = true;
        work.push_back(id);
    };
    for (Id i = 0; i < functions.size(); ++i) {
        for (auto& node : functions[i].nodes) {
            if (node.kind == Kind::call && node.data < functions.size())
                callers[node.data].push_back(i);
            else if (node.kind == Kind::call || node.kind == Kind::callIndirect)
                mark(i);
        }
    }
    while (!work.empty()) {
        auto id = work.back();
        work.pop_back();
        for (auto caller : callers[id])
            mark(caller);
    }
    auto& initializers = layouts.object.initializers;
    auto init = initializers.empty() ? none : initializers.front().function;
    for (Id i = 0; i < functions.size(); ++i) {
        auto globals = i == init ? layouts.globalRoots : 0;
        if (slots[i] || globals) Emitter(layouts, i, &unit).frame(slots[i], globals, collects[i]);
    }
}
} // namespace

Object lower(Program& program) {
    Reachability reachable(program);
    auto defaults = literalDefaults(reachable);
    Object out;
    auto& m = out.module;
    out.name = program.modules.front().name;
    Id globalRoots = 0;
    for (auto& b : program.bindings)
        if (b.global && !b.inactive && b.type->managed()) b.slot = 3 + globalRoots++;
    if (globalRoots) m.globals.resize(2 + globalRoots);
    auto cell = [&] {
        m.globals.push_back(0);
        return Id(m.globals.size());
    };
    for (auto& b : program.bindings) {
        if (!b.global || b.inactive) continue;
        if (!b.type->managed()) b.slot = cell();
        if (b.type->pair()) b.extra = cell();
    }
    std::vector<Body> bodies;
    bool initialized = false;
    for (auto* module : program.initialization) {
        initialized |= !module->statements.empty();
        for (auto& fn : module->functions) {
            if (!reachable.live.contains(&fn)) continue;
            fn.id = Id(m.functions.size());
            bodies.push_back({&fn});
            auto label = fn.owner ? fn.owner->name.text + "." + fn.name.text : fn.name.text;
            auto& f = m.functions.emplace_back(label, fn.result->abi);
            if (fn.result->pair()) f.parameter(0, Cell::pointer);
            if (fn.owner || fn.lambda) f.parameter(0, Cell::pointer);
            for (auto& param : fn.params) {
                auto type = param.binding->type;
                f.parameter(0, type->abi);
                if (type->pair() && !defaults.contains(&param)) f.parameter(0, Cell::pointer);
            }
            // Managed values never enter through the host's untyped argument list.
            if (entry(fn) && module == &program.modules.front() && !fn.name.text.contains('#'))
                out.symbols.push_back({fn.name.text, SymbolKind::function, fn.id, 0, "$advts.v1"});
        }
    }
    std::map<const Expression*, Id> redirects;
    specialize(reachable, m, bodies, redirects);
    // A forwarding module can be the root even if the implementation
    // belongs to a dependency. ADVO allows one symbol per function, so
    // only additional entry names need a thin scalar forwarding wrapper.
    for (auto& [name, binding] : program.modules.front().published) {
        auto fn = binding.function;
        if (!fn || !entry(*fn)) continue;
        if (fn->module == &program.modules.front() && fn->name.text == name) continue;
        if (std::ranges::find(out.symbols, name, &Symbol::name) != out.symbols.end())
            fail(fn->name, "duplicate entry '" + name + "'");
        auto index = fn->id;
        if (std::ranges::find(out.symbols, index, &Symbol::index) != out.symbols.end()) {
            index = Id(m.functions.size());
            auto& wrapper = m.functions.emplace_back("$entry." + name, fn->result->abi);
            std::vector<Id> args;
            for (auto& param : fn->params)
                args.push_back(wrapper.parameter(0, param.declared->abi));
            auto value = wrapper.emit(0, {Kind::call, fn->result->abi, fn->id, std::move(args)});
            wrapper.ret(0, fn->result == &unit ? none : value);
        }
        out.symbols.push_back({name, SymbolKind::function, index, 0, "$advts.v1"});
    }
    for (auto* module : program.initialization)
        for (auto& fn : module->functions)
            if (reachable.namedValues.contains(&fn)) namedClosure(out, fn);
    if (initialized) {
        out.initializers.push_back({Id(m.functions.size())});
        m.functions.emplace_back("$ts.init");
    }
    Layouts layouts(out, std::move(reachable.facts));
    layouts.literalDefaults = std::move(defaults);
    layouts.redirects = std::move(redirects);
    layouts.loopUses = std::move(reachable.loopUses);
    layouts.classTests = std::move(reachable.classTests);
    layouts.dynamicMethods = std::move(reachable.dynamic);
    layouts.globalRoots = globalRoots;
    std::vector<Id> slots(m.functions.size());
    if (initialized) {
        auto init = out.initializers.front().function;
        slots[init] = Emitter(layouts, init, &unit).initialize(program);
    }
    for (Id id = 0; id < bodies.size(); ++id) {
        auto& body = bodies[id];
        slots[id] = Emitter(layouts, id, body.fn->result).emit(*body.fn, body.parameter, body.source);
    }
    sealFrames(layouts, slots);
    layouts.finish();
    return out;
}
} // namespace advcc::ts
