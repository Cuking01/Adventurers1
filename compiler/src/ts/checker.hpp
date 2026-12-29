#pragma once
#include "program.hpp"
#include <algorithm>

namespace advcc::ts {
class Checker {
    Program& program;
    Module& module;
    Function* fn;
    std::vector<std::map<std::string, Binding*>> scopes;
    std::vector<const Statement*> controls;
    bool callingBase{};
    bool initializingField{};
    std::size_t depth;
    Checker* enclosing;
    void visible(Record* owner, const Token& at) const {
        if (!owner) return;
        // The embedded collection helpers share access within their own
        // module. No source module can import those private helpers.
        if (module.library && owner->module == &module) return;
        for (auto checker = this; checker; checker = checker->enclosing)
            if (checker->fn && checker->fn->owner == owner) return;
        fail(at, "private member of '" + owner->name.text + "'");
    }
    // A narrowing belongs to one resolved lexical binding and its chain
    // of concrete storage fields. Getters and computed keys have no
    // stable storage identity and never enter this map.
    struct Access {
        Binding* root;
        std::vector<const Field*> fields;
        Access(Binding* root) : root(root) {}
        explicit operator bool() const { return root != nullptr; }
        // Flow joins can intern a new union. Visiting refinements by host
        // address can change the first spelling and emitted dispatch order.
        bool operator<(const Access& other) const {
            if (root != other.root) return !root || (other.root && root->ordinal < other.root->ordinal);
            return std::ranges::lexicographical_compare(fields, other.fields, {}, &Field::ordinal,
                                                        &Field::ordinal);
        }
        Ty declared() const { return fields.empty() ? root->type : fields.back()->type; }
        bool immutable() const {
            return root->immutable &&
                   std::ranges::all_of(fields, [](const Field* f) { return f->immutable; });
        }
        bool covers(const Access& other) const {
            return root == other.root && fields.size() <= other.fields.size() &&
                   std::equal(fields.begin(), fields.end(), other.fields.begin());
        }
        bool representable(Ty narrowed) const {
            auto source = definite(declared());
            auto part = definite(narrowed);
            if (part->tag == Tag::missing || source == part) return true;
            if (source->tag != Tag::sum) return false;
            auto includes = [&](Ty t) { return std::ranges::find(source->arms, t) != source->arms.end(); };
            return part->tag == Tag::sum ? std::ranges::all_of(part->arms, includes) : includes(part);
        }
    };
    static Access access(const Expression& e, const Access* receiver = nullptr) {
        if (e.form == Form::placeholder && receiver) return *receiver;
        if (e.binding) return e.binding;
        if (!e.field || e.builtin == Builtin::commonField) return nullptr;
        auto parent = access(*e.args[0], receiver);
        if (parent) parent.fields.push_back(e.field);
        return parent;
    }
    using Flow = std::map<Access, Ty>;
    Flow flow;
    // Copies can carry a live optional value while preserving the
    // narrower source-level type for uses that require projection.
    std::map<Binding*, Ty> snapshots;
    Ty snapshot(Binding* root) const {
        for (auto scope = this; scope; scope = scope->enclosing) {
            auto it = scope->snapshots.find(root);
            if (it != scope->snapshots.end()) return it->second;
        }
        return nullptr;
    }
    bool observable(const Access& key) const {
        // A readonly view can share a mutable field. A binding itself
        // can be changed externally only if it is captured or global.
        auto root = key.root;
        return root && (!key.fields.empty() || (!root->immutable && (root->captured || root->global)) ||
                        snapshot(root));
    }
    Ty current(const Access& value) const {
        auto it = flow.find(value);
        if (it != flow.end()) return it->second;
        if (value.fields.empty() && value.root->immutable)
            if (auto type = snapshot(value.root)) return type;
        return value.declared();
    }
    void assume(const E& e, bool yes);
    // When a test rules out a short circuit, each ?. receiver was
    // present. Retain the last placeholder for discriminant tests.
    struct Chain {
        const Expression* leaf;
        Access receiver{nullptr};
        Access key() const { return access(*leaf, &receiver); }
    };
    Chain completed(const Expression& e);
    void present(const Access& key) {
        if (key) {
            auto type = current(key);
            if (type->tag == Tag::optional) flow[key] = definite(type);
        }
    }
    void narrow(const Access& binding, const Token& at, const std::function<bool(Ty)>& keep);
    void match(const E& value, const E& literal, bool yes);
    void merge(const Flow& other, const Token& at) {
        // Distinct narrowings can retain common facts. E.g. joining
        // T | null with T after a short circuit must not recover a U
        // that was already excluded before evaluating the expression.
        for (auto i = flow.begin(); i != flow.end();) {
            auto j = other.find(i->first);
            // A nominal downcast can refine a base-class reference even
            // without a union box. Never invent a new physical union tag
            // for the subclass when merging that refinement.
            if (j == other.end())
                i = flow.erase(i);
            else {
                if (i->second != j->second &&
                    (!i->first.representable(i->second) || !i->first.representable(j->second))) {
                    auto base = definite(i->first.declared());
                    i->second = program.optional(base, i->second->missing | j->second->missing);
                } else
                    i->second = program.combine(i->second, j->second, at);
                ++i;
            }
        }
    }

    Binding* lookup(const Token& at) {
        if (fn && fn->ordinary && at.text == "this")
            fail(at, "dynamic this is not supported in function expressions");
        auto initialized = [&](Binding* binding) {
            if (!binding && fn && at.text == fn->self.name.text)
                fail(at, "recursive function expression requires a return type");
            if (!binding) fail(at, "binding '" + at.text + "' used before initialization");
            return binding;
        };
        for (auto i = scopes.rbegin(); i != scopes.rend(); ++i)
            if (auto found = i->find(at.text); found != i->end()) {
                if (initializingField && at.text != "this")
                    fail(at, "field initializer cannot access constructor locals");
                return initialized(found->second);
            }
        if (enclosing) {
            auto binding = enclosing->lookup(at);
            if (binding && !binding->global) {
                binding->captured = true;
                auto& captures = fn->captures;
                if (std::ranges::find(captures, binding) == captures.end()) captures.push_back(binding);
            }
            return binding;
        }
        auto found = module.globals.find(at.text);
        return found == module.globals.end() ? nullptr : initialized(found->second);
    }
    void reserve(const S& stmt) {
        if (!stmt || stmt->form != Stmt::declaration) return;
        auto& scope = !fn && scopes.empty() ? module.globals : scopes.back();
        auto& id = stmt->var.name;
        if (!scope.emplace(id.text, nullptr).second) fail(id, "duplicate binding '" + id.text + "'");
        for (auto& child : stmt->list)
            reserve(child);
    }
    void declare(Variable& var, Ty type) {
        if (type == &unit) fail(var.name, "variable cannot have type void");
        bool global = !fn && scopes.empty();
        auto& scope = global ? module.globals : scopes.back();
        auto* binding = &program.bindings.emplace_back(Binding{type, var.immutable, global});
        binding->ordinal = Id(program.bindings.size());
        binding->inactive = global && !module.runtime;
        binding->owner = fn;
        auto [entry, fresh] = scope.emplace(var.name.text, binding);
        auto namedType = module.types.find(var.name.text);
        bool className = namedType != module.types.end() && !namedType->second->isInterface &&
                         !namedType->second->module->library;
        if ((!fresh && entry->second) || (global && (module.names.contains(var.name.text) || className)))
            fail(var.name, "duplicate binding '" + var.name.text + "'");
        entry->second = binding;
        var.binding = binding;
    }
    void assigned(const Access& binding, Ty value) {
        std::erase_if(flow, [&](const auto& item) { return binding.covers(item.first); });
        if (value->tag == Tag::missing) return;
        auto target = definite(binding.declared());
        if (target->tag == Tag::sum) {
            auto part = definite(value);
            if (part->tag != Tag::sum) part = alternative(part, target);
            if (part) flow[binding] = program.optional(part, value->missing);
        } else if (binding.declared()->missing && !value->missing)
            flow[binding] = target;
    }
    void writable(const E& lhs) {
        if (lhs->field) {
            if (fn && fn->constructor && lhs->args[0]->binding == fn->receiver.binding &&
                lhs->field->offset >= (fn->owner->type->base ? fn->owner->type->base->cells : 1))
                return;
            if (lhs->field->immutable) fail(lhs->token, "cannot assign to readonly field");
            return;
        }
        if (lhs->form == Form::index) {
            if (lhs->args[0]->type->readOnly) fail(lhs->token, "cannot assign through a readonly array");
            if (stringLike(lhs->args[0]->type)) fail(lhs->token, "strings are immutable");
            return;
        }
        if (!lhs->binding) fail(lhs->token, "expected assignable expression");
        if (lhs->binding->global && module.importedValues.contains(lhs->token.text))
            fail(lhs->token, "cannot assign to an imported binding");
        if (lhs->binding->immutable) fail(lhs->token, "cannot assign to const binding");
        lhs->binding->written = true;
    }

    Ty expr(const E& e, Ty hint = nullptr) {
        if (!e->type) e->type = infer(*e, hint);
        hint = definite(hint);
        if (hint && hint->tag == Tag::shape) {
            for (auto method : hint->methods) {
                auto slot = e->type->method(method->name.text);
                if (slot == none) continue;
                auto* actual = e->type->methods[slot];
                if (!actual->result) Checker(program, *actual->module, actual, depth + 1).function();
            }
        }
        return e->type;
    }
    // Unlike a value use, an explicit test must see what is currently
    // stored, even if a call or alias invalidated an earlier refinement.
    enum class Test { any, fallback, receiver };
    Ty inspect(const E& e, Ty hint = nullptr, Test mode = Test::any);
    Ty transfer(const E& e, Ty expected);
    Ty condition(const E& e) {
        if (e->form == Form::binary && (e->token.text == "&&" || e->token.text == "||")) e->predicate = true;
        auto t = inspect(e);
        if (t == &unit) fail(e->token, "expected condition");
        return t;
    }
    Ty infer(Expression& e, Ty hint);
    Ty object(Expression& e, Ty hint);
    Ty assertion(Expression& e);
    Ty arithmetic(Expression& e, std::string_view op, Ty lhs, Ty rhs);
    Ty invoke(Expression& e);
    void inferGuard();
    static Function* guardFunction(const E& value) {
        if (value->form == Form::closure) return value->callee;
        return value->binding ? value->binding->guard : nullptr;
    }
    Ty superReceiver(const E& receiver);
    static void pack(Expression& e, const Function& fn, std::size_t first);
    static void pack(Expression& e, std::size_t first, std::size_t count, Id minimum);
    Ty indirect(Expression& e);
    Ty callable(Function& target, Ty hint);
    Ty arrayMethod(Expression& e, Ty array);
    Ty arrayFrom(Expression& e);
    Ty callbackType(const E& callback, const Types& inputs, Ty requested, const Token& at);
    Ty iterable(E& input, Ty hint = nullptr);
    bool collectionLoop(const S& wrapper);
    E collectionCall(Record& record, std::string name, const E& receiver);
    Ty library(Expression& e, std::string_view space);
    Ty arguments(Expression& e, Function& target, std::size_t first);
    bool block(const S& s);
    bool switchStatement(const S& s);
    bool statement(const S& s);
    bool checkStatement(const S& s);
    const Statement* destination(const Statement& transfer) const;
    bool nested(const S& s) {
        scopes.emplace_back();
        bool result = statement(s);
        scopes.pop_back();
        return result;
    }

  public:
    Checker(Program& p, Module& m, Function* f = nullptr, std::size_t level = 0, Checker* enclosing = nullptr)
        : program(p), module(m), fn(f), depth(level), enclosing(enclosing) {}
    void globals() {
        // Dependencies have already been checked in initialization order.
        // Alias their storage to keep live bindings and object identity.
        for (auto& [name, value] : module.importedValues) {
            if (!value->binding) fail(value->name, "imported value has no binding");
            module.globals.emplace(name, value->binding);
        }
        for (auto& s : module.statements)
            reserve(s);
        for (auto& s : module.statements)
            statement(s);
    }
    void function();
};

} // namespace advcc::ts
