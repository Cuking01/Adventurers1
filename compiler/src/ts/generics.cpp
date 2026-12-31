#include "program.hpp"

#include <algorithm>

namespace advcc::ts {
namespace {
struct Expansion {
    Program& program;
    Expansion(Program& p, const Token& at) : program(p) {
        if (++p.instantiationDepth > 64) fail(at, "generic instantiation limit exceeded");
    }
    void count(const Token& at) {
        if (++program.instantiations > 1024) fail(at, "generic instantiation limit exceeded");
    }
    ~Expansion() { --program.instantiationDepth; }
};

std::string suffix(const Types& args, const Token& at) {
    std::string name = "<";
    for (auto type : args) {
        if (name.size() > 1) name += ", ";
        if (name.size() + type->name.size() > 4096) fail(at, "generic type name too long");
        name += type->name;
    }
    return name + ">";
}

// Substitution retains concrete type identities. In particular, names in an
// imported generic are looked up in its defining module, while caller-supplied
// types need not be exported back to that module.
class Substitution {
    Program& program;
    const Parameters& params;
    const Types& args;
    std::map<const Expression*, E> expressions;

  public:
    Substitution(Program& p, const Parameters& params, const Types& args)
        : program(p), params(params), args(args) {}

    TypeName type(TypeName t) const {
        if (!t || t.concrete) return t;
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (t.name.text != params[i].name.text) continue;
            if (!t.args.empty()) fail(t.name, "a type parameter cannot take type arguments");
            if (i >= args.size() || !args[i])
                fail(t.name, "cannot infer type argument '" + t.name.text + "'");
            t.concrete = args[i];
            return t;
        }
        for (auto& child : t.args)
            child = type(std::move(child));
        return t;
    }

    Variable variable(Variable v) {
        v.annotation = type(std::move(v.annotation));
        v.value = expression(v.value);
        v.setup = statement(v.setup);
        return v;
    }
    E expression(const E& source) {
        if (!source) return {};
        auto& e = expressions[source.get()];
        if (e) return e;
        e = std::make_shared<Expression>(*source);
        e->annotation = type(source->annotation);
        for (auto& argument : e->typeArguments)
            argument = type(std::move(argument));
        for (auto& child : e->args)
            child = expression(child);
        if (source->form == Form::closure) e->callee = &function(*source->callee, nullptr);
        return e;
    }
    S statement(const S& source) {
        if (!source) return {};
        auto s = std::make_shared<Statement>(*source);
        s->var = variable(source->var);
        s->expr = expression(source->expr);
        for (auto& step : s->steps)
            step = expression(step);
        s->cleanup = expression(source->cleanup);
        s->init = statement(source->init);
        s->body = statement(source->body);
        s->alternate = statement(source->alternate);
        for (auto& child : s->list)
            child = statement(child);
        return s;
    }
    Function& function(const Function& source, Record* owner) {
        auto& f = source.module->functions.emplace_back();
        f.module = source.module;
        f.owner = owner;
        f.name = source.name;
        if (!owner) f.name.text += suffix(args, f.name);
        f.constructor = source.constructor;
        f.override_ = source.override_;
        f.visibility = source.visibility;
        f.getter = source.getter;
        f.lambda = source.lambda;
        f.ordinary = source.ordinary;
        f.self.name = source.self.name;
        f.specialized = true;
        for (auto& p : source.params)
            f.params.push_back(variable(p));
        f.annotation = type(source.annotation);
        f.predicateType = type(source.predicateType);
        f.guardIndex = source.guardIndex;
        f.body = statement(source.body);
        program.signature(f);
        return f;
    }
};

void deduce(const Parameters& params, Types& result, const TypeName& formal, Ty actual, const Token& at) {
    if (formal.concrete) return;
    auto& name = formal.name.text;
    for (std::size_t i = 0; i < params.size(); ++i)
        if (name == params[i].name.text) {
            if (!result[i])
                result[i] = actual;
            else if (!compatible(actual, result[i]))
                fail(at, "conflicting deductions for '" + name + "'");
            return;
        }
    if (formal.args.empty()) return;
    if (name == "|" && actual->tag != Tag::missing) {
        for (const auto& part : formal.args)
            if (part.name.text != "null" && part.name.text != "undefined")
                deduce(params, result, part, definite(actual), at);
    } else if ((name == "Array" || name == "ReadonlyArray") && actual->tag == Tag::array) {
        deduce(params, result, formal.args[0], actual->element, at);
    } else if ((name == "$tuple" || name == "$readonlyTuple") && actual->tag == Tag::tuple &&
               formal.args.size() == actual->fields.size()) {
        for (std::size_t i = 0; i < formal.args.size(); ++i)
            deduce(params, result, formal.args[i], actual->fields[i].type, at);
    } else if (name == "=>" && actual->tag == Tag::callable &&
               formal.args.size() == 1 + actual->parameters.size()) {
        for (std::size_t i = 0; i < actual->parameters.size(); ++i)
            deduce(params, result, formal.args[i], actual->parameters[i], at);
        deduce(params, result, formal.args.back(), actual->element, at);
    } else if (auto record = actual->declaration;
               record && record->origin && formal.args.size() == record->arguments.size()) {
        for (std::size_t i = 0; i < record->arguments.size(); ++i)
            deduce(params, result, formal.args[i], record->arguments[i], at);
    }
}
} // namespace

void Program::signature(Function& fn) {
    if (fn.pattern || fn.signatureReady) return;
    fn.signatureReady = true;
    if (fn.annotation) fn.result = resolve(*fn.module, fn.annotation);
    if (fn.constructor) fn.result = &unit;
    for (auto& param : fn.params) {
        if (fn.lambda && !param.annotation) continue;
        param.declared = resolve(*fn.module, param.annotation);
        if (param.rest && param.declared->tag != Tag::array)
            fail(param.name, "rest parameter requires an array type");
        if (param.declared == &unit) fail(param.name, "parameter cannot have type void");
        if (param.optional) param.declared = optional(param.declared, hasUndefined);
    }
    if (fn.predicateType && fn.owner) {
        // Structural assignment can precede checking the method body, for
        // example when a global holds a class instance through an interface.
        // Publish the declaration now and verify both outcomes in function().
        fn.result = &boolean;
        fn.accepted = resolve(*fn.module, fn.predicateType);
        if (fn.accepted == &unit) fail(fn.predicateType.name, "type predicate cannot select void");
        auto input = fn.params[fn.guardIndex].declared;
        auto source = definite(input), yes = definite(fn.accepted);
        auto preserve = [&](Ty part) {
            if (part == yes || (yes->tag == Tag::sum && std::ranges::find(yes->arms, part) != yes->arms.end()))
                return;
            fn.rejected = fn.rejected ? combine(fn.rejected, part, fn.name) : part;
        };
        if (source->tag == Tag::sum)
            for (Ty part : source->arms)
                preserve(part);
        else if (source->tag != Tag::missing)
            preserve(source);
        if (auto absent = input->missing & ~fn.accepted->missing)
            fn.rejected = fn.rejected ? optional(fn.rejected, absent) : missingOnly(absent);
        if (fn.rejected == input) fn.rejected = nullptr;
    }
}

Types Program::arguments(Module& module, const Parameters& params, Types args, const Token& at) {
    if (args.size() > params.size()) fail(at, "too many type arguments");
    args.resize(params.size());
    Substitution subst(*this, params, args);
    for (std::size_t i = 0; i < params.size(); ++i) {
        auto& param = params[i];
        if (!args[i] && param.fallback) args[i] = resolve(module, subst.type(param.fallback));
        if (!args[i]) fail(at, "cannot infer type argument '" + param.name.text + "'");
        if (param.bound) {
            auto bound = resolve(module, subst.type(param.bound));
            for (auto t : {bound, args[i]})
                if (t->declaration && t->declaration->state == Record::pending) declare(*t->declaration);
            assignable(args[i], bound, at);
        }
    }
    return args;
}

Types Program::infer(Module& module, const Parameters& params, const std::vector<Variable>& formal,
                     const std::vector<E>& args, std::size_t start, const Token& at,
                     const std::function<Ty(const E&)>& getType) {
    if (formal.size() + start < args.size() ||
        (formal.size() + start > args.size() && !formal[args.size() - start].optional))
        fail(at, "wrong number of arguments");
    Types types(params.size());
    Substitution partial(*this, params, types);
    // Infer direct occurrences first, then contextually type arrow inputs
    // from those deductions before inferring a callback's return type.
    for (bool arrows : {false, true}) {
        for (std::size_t i = 0; start + i < args.size(); ++i) {
            auto& arg = args[start + i];
            if (formal[i].rest && arg->form == Form::array && arg->args.empty()) continue;
            if (formal[i].optional && arg->form == Form::missing) continue;
            if ((arg->form == Form::closure) != arrows) continue;
            auto& expected = formal[i].annotation;
            if (arrows && expected.name.text == "=>") {
                auto& inputs = arg->callee->params;
                for (std::size_t j = 0; j < inputs.size() && j + 1 < expected.args.size(); ++j)
                    if (!inputs[j].declared)
                        inputs[j].declared = resolve(module, partial.type(expected.args[j]));
            }
            deduce(params, types, expected, getType(arg), arg->token);
        }
    }
    return types;
}

Function& Program::instantiate(Function& pattern, Types args, const Token& at) {
    Expansion scope(*this, at);
    args = arguments(*pattern.module, pattern.generics, std::move(args), at);
    for (auto& [key, fn] : pattern.instances)
        if (key == args) return *fn;
    scope.count(at);
    Substitution subst(*this, pattern.generics, args);
    auto& fn = subst.function(pattern, nullptr);
    pattern.instances.emplace_back(std::move(args), &fn);
    return fn;
}

Ty Program::instantiate(Alias& pattern, Types args, const Token& at) {
    Expansion scope(*this, at);
    args = arguments(*pattern.module, pattern.generics, std::move(args), at);
    for (auto& [key, type] : pattern.instances)
        if (key == args) return type;
    scope.count(at);
    Substitution subst(*this, pattern.generics, args);
    auto result = resolve(*pattern.module, subst.type(pattern.definition));
    pattern.instances.emplace_back(std::move(args), result);
    return result;
}

Ty Program::instantiate(Record& pattern, Types args, const Token& at) {
    Expansion scope(*this, at);
    args = arguments(*pattern.module, pattern.generics, std::move(args), at);
    for (auto& [key, record] : pattern.instances)
        if (key == args) return record->type;
    scope.count(at);
    Substitution subst(*this, pattern.generics, args);
    auto& record = pattern.module->records.emplace_back();
    record.name = pattern.name;
    record.name.text += suffix(args, at);
    record.module = pattern.module;
    record.origin = &pattern;
    record.arguments = args;
    record.isInterface = pattern.isInterface;
    record.inheritConstructor = pattern.inheritConstructor;
    auto tag = record.isInterface ? Tag::shape : Tag::record;
    record.type = &types.emplace_back(Type{tag, ir::Type::pointer, record.name.text});
    record.type->declaration = &record;
    // Publish identity before resolving the fields of a recursive shape.
    pattern.instances.emplace_back(args, &record);
    for (auto& base : pattern.bases)
        record.bases.push_back(subst.type(base));
    for (auto& iface : pattern.contracts)
        record.contracts.push_back(subst.type(iface));
    for (auto& field : pattern.fields)
        record.fields.push_back(subst.variable(field));
    if (pattern.constructor) record.constructor = &subst.function(*pattern.constructor, &record);
    for (auto fn : pattern.methods)
        record.methods.push_back(&subst.function(*fn, &record));
    declare(record);
    return record.type;
}
} // namespace advcc::ts
