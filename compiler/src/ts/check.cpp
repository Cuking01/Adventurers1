#include "program.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <limits>
#include <numbers>
#include <set>

namespace advcc::ts {
namespace {

class Loader {
    Program& program;
    const CompileOptions& options;
    std::map<std::string, Module*> loaded;
    std::set<std::string> loading;
    std::size_t bytes{};

  public:
    Loader(Program& p, const CompileOptions& opts) : program(p), options(opts) {}
    Module& load(const Source& source) {
        program.collectionsRequested |=
            source.text.find("Map") != std::string::npos || source.text.find("Set") != std::string::npos;
        if (auto it = loaded.find(source.name); it != loaded.end()) return *it->second;
        if (!loading.insert(source.name).second) throw Error({source.name}, "cyclic module import");
        if (loading.size() > options.limits.maxIncludeDepth)
            throw Error({source.name}, "module nesting limit exceeded");
        if (source.text.size() > options.limits.maxBytes - bytes)
            throw Error({source.name}, "module byte limit exceeded");
        bytes += source.text.size();
        auto& module = program.modules.emplace_back();
        module.name = source.name;
        parse(module, source, options.limits);
        std::map<std::string, Module*> resolved;
        for (const auto& imp : module.imports) {
            auto& dependency = resolved[imp.path.text];
            if (!dependency) {
                auto path = imp.path.text;
                if (!path.ends_with(".ts")) path += ".ts";
                if (!options.include) fail(imp.path, "no module resolver");
                auto dep = options.include(path, module.name, false);
                if (!dep) fail(imp.path, "cannot find module '" + path + "'");
                dependency = &load(*dep);
            }
            auto alias = dependency->aliases.find(imp.name.text);
            if (alias != dependency->aliases.end() && alias->second->exported &&
                alias->second->module == dependency) {
                if (module.types.contains(imp.local.text) ||
                    !module.aliases.emplace(imp.local.text, alias->second).second)
                    fail(imp.local, "duplicate imported type");
                continue;
            }
            auto type = dependency->types.find(imp.name.text);
            if (type != dependency->types.end() && type->second->exported &&
                type->second->module == dependency) {
                if (module.aliases.contains(imp.local.text) ||
                    !module.types.emplace(imp.local.text, type->second).second)
                    fail(imp.local, "duplicate imported type");
                continue;
            }
            auto fn = dependency->names.find(imp.name.text);
            if (fn == dependency->names.end() || !fn->second->exported || fn->second->module != dependency)
                fail(imp.name, "no export named '" + imp.name.text + "'");
            if (!module.names.emplace(imp.local.text, fn->second).second)
                fail(imp.local, "duplicate import binding");
        }
        loading.erase(module.name);
        loaded.emplace(module.name, &module);
        program.order.push_back(&module);
        return module;
    }
};

Ty common(Ty a, Ty b, const Token& at) {
    if (compatible(a, b)) return b;
    if (compatible(b, a)) return a;
    if (numeric(a) && numeric(b)) {
        if (a == &number || b == &number) return &number;
        fail(at, "mixed signed and unsigned operands require an explicit conversion");
    }
    fail(at, "incompatible operands '" + a->name + "' and '" + b->name + "'");
}

bool literal(const E& expr) {
    return expr->form == Form::number ||
           (expr->form == Form::unary && expr->token.text == "-" && expr->args[0]->form == Form::number);
}

Ty parseNumber(Expression& expr, Ty hint, bool negative = false) {
    std::string text = expr.token.text;
    const auto prefix = std::string_view(text).substr(0, 2);
    int base = prefix == "0x" || prefix == "0X"   ? 16
               : prefix == "0b" || prefix == "0B" ? 2
               : prefix == "0o" || prefix == "0O" ? 8
                                                  : 10;
    if (base == 10 && text.size() > 1 && text.front() == '0' &&
        (text[1] == '_' || (text[1] >= '0' && text[1] <= '9')))
        fail(expr.token, "invalid leading zero in decimal literal");
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '_') continue;
        auto digit = [base](char c) {
            return (c >= '0' && c <= '9') ||
                   (base == 16 && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')));
        };
        if (!i || i + 1 == text.size() || !digit(text[i - 1]) || !digit(text[i + 1]))
            fail(expr.token, "invalid numeric separator");
    }
    std::erase(text, '_');
    const char* begin = text.data() + (base == 10 ? 0 : 2);
    const char* end = text.data() + text.size();
    if (base == 10 && (!integer(hint) || text.find_first_of(".eE") != std::string::npos)) {
        double value;
        auto [pos, error] = std::from_chars(begin, end, value);
        if (pos == end && error == std::errc::result_out_of_range) {
            // A syntactically valid decimal outside binary64 rounds to zero
            // or infinity. The sign of the leading digit's decimal exponent
            // distinguishes the two without locale-dependent strtod.
            auto stop = text.find_first_of("eE");
            auto mantissa = std::string_view(text).substr(0, stop);
            auto dot = mantissa.find('.');
            if (dot == mantissa.npos) dot = mantissa.size();
            auto first = mantissa.find_first_not_of("0.");
            std::int64_t scale = 0;
            if (stop != text.npos) {
                auto cursor = stop + 1;
                bool minus = text[cursor] == '-';
                if (minus || text[cursor] == '+') ++cursor;
                while (cursor < text.size() && scale <= static_cast<std::int64_t>(text.size()))
                    scale = scale * 10 + text[cursor++] - '0';
                if (minus) scale = -scale;
            }
            bool tiny = first == mantissa.npos ||
                        static_cast<std::int64_t>(dot) + scale < static_cast<std::int64_t>(first);
            value = tiny ? 0. : std::numeric_limits<double>::infinity();
            error = {};
        }
        if (error != std::errc{} || pos != end) fail(expr.token, "invalid number literal");
        expr.bits = std::bit_cast<Word>(value);
        return &number;
    }
    auto [pos, error] = std::from_chars(begin, end, expr.bits, base);
    if (error != std::errc{} || pos != end || (hint == &i64 && expr.bits > (Word(1) << 63) - !negative))
        fail(expr.token, "invalid or out-of-range integer literal");
    if (integer(hint)) return hint;
    expr.bits = std::bit_cast<Word>(static_cast<double>(expr.bits));
    return &number;
}

class Checker {
    Program& program;
    Module& module;
    Function* fn;
    std::vector<std::map<std::string, Binding*>> scopes;
    unsigned loops{};
    unsigned switches{};
    bool callingBase{};
    std::size_t depth;
    Checker* enclosing;
    void visible(Record* owner, const Token& at) const {
        if (!owner) return;
        for (auto checker = this; checker; checker = checker->enclosing)
            if (checker->fn && checker->fn->owner == owner) return;
        fail(at, "private member of '" + owner->name.text + "'");
    }
    using Flow = std::map<Binding*, Ty>;
    Flow flow;
    void assume(const E& e, bool yes);
    void match(const E& value, const E& literal, bool yes);
    void merge(const Flow& other) {
        std::erase_if(flow, [&](const auto& entry) {
            auto i = other.find(entry.first);
            return i == other.end() || i->second != entry.second;
        });
    }

    Binding* lookup(const Token& at) {
        auto initialized = [&](Binding* binding) {
            if (!binding) fail(at, "binding '" + at.text + "' used before initialization");
            return binding;
        };
        for (auto i = scopes.rbegin(); i != scopes.rend(); ++i)
            if (auto found = i->find(at.text); found != i->end()) return initialized(found->second);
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
    void assigned(Binding* binding, Ty value) {
        flow.erase(binding);
        if (value->tag == Tag::missing) return;
        auto target = definite(binding->type);
        if (target->tag == Tag::sum) {
            auto part = definite(value);
            if (part->tag != Tag::sum) part = alternative(part, target);
            if (part) flow[binding] = program.optional(part, value->missing);
        } else if (binding->type->missing && !value->missing)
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
        if (lhs->binding->immutable) fail(lhs->token, "cannot assign to const binding");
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
    Ty condition(const E& e) {
        if (e->form == Form::binary && (e->token.text == "&&" || e->token.text == "||")) e->predicate = true;
        auto t = expr(e);
        if (t == &unit) fail(e->token, "expected condition");
        return t;
    }
    Ty infer(Expression& e, Ty hint);
    Ty arithmetic(Expression& e, std::string_view op, Ty lhs, Ty rhs);
    Ty invoke(Expression& e);
    Ty indirect(Expression& e);
    Ty callable(Function& target, Ty hint);
    Ty arrayMethod(Expression& e, Ty array);
    Ty library(Expression& e, std::string_view space);
    Ty arguments(Expression& e, Function& target, std::size_t first);
    bool block(const S& s);
    bool switchStatement(const S& s);
    bool statement(const S& s);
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
        for (auto& s : module.statements)
            reserve(s);
        for (auto& s : module.statements)
            statement(s);
    }
    void function();
};

void Checker::match(const E& value, const E& literal, bool yes) {
    auto isType = value->form == Form::typeOf;
    auto field = value->builtin == Builtin::discriminant;
    auto* binding = (isType || field ? value->args[0] : value)->binding;
    if (!binding) return;
    auto type = flow.contains(binding) ? flow.at(binding) : binding->type;
    auto actual = definite(type);
    if (actual->tag != Tag::sum && !isType) return;
    Ty result = nullptr;
    auto inspect = [&](Ty part) {
        bool matches = false;
        if (isType)
            matches = std::ranges::equal(typeName(part), literal->characters);
        else {
            Ty candidate = part;
            if (field) {
                auto member = part->find(value->token.text);
                candidate = member ? member->type : nullptr;
            }
            if (candidate && candidate->tag == Tag::literal)
                matches = candidate->text == literal->characters;
            else if (candidate == &stringType)
                matches = yes;
        }
        if (matches == yes) result = result ? program.combine(result, part, value->token) : part;
    };
    if (actual->tag == Tag::sum)
        for (auto part : actual->arms)
            inspect(part);
    else if (actual->tag != Tag::missing)
        inspect(actual);
    if (type->missing & hasNull) inspect(&nullType);
    if (type->missing & hasUndefined) inspect(&undefinedType);
    if (result) flow[binding] = result;
}

// Facts belong to bindings, not source spellings. A shadowing declaration
// cannot accidentally inherit a fact about its outer namesake.
void Checker::assume(const E& e, bool yes) {
    auto& op = e->token.text;
    auto& args = e->args;
    if (e->form == Form::unary && op == "!") {
        assume(args[0], !yes);
        return;
    }
    if (e->form == Form::binary && ((op == "&&" && yes) || (op == "||" && !yes))) {
        assume(args[0], yes);
        assume(args[1], yes);
        return;
    }
    auto binding = e->binding;
    unsigned mask = both;
    bool retain = !yes;
    if (e->form == Form::binary && (op == "==" || op == "!=" || op == "===" || op == "!==")) {
        if (args[0]->form == Form::string || args[1]->form == Form::string) {
            auto i = args[0]->form == Form::string ? 0 : 1;
            match(args[1 - i], args[i], yes == (op[0] == '='));
            return;
        }
        auto i = args[0]->form == Form::missing ? 0 : 1;
        if (args[i]->form != Form::missing) return;
        if (op.size() == 3) mask = args[i]->type->missing;
        binding = args[1 - i]->binding;
        retain = yes == (op[0] == '=');
    } else if (binding && retain) {
        auto type = definite(binding->type);
        if (!type->managed() || stringLike(type) || type->tag == Tag::sum) return;
    }
    if (!binding || !binding->type->missing) return;
    auto type = flow.contains(binding) ? flow.at(binding) : binding->type;
    if (!type->missing) return;
    if (retain) {
        if (auto bits = type->missing & mask) flow[binding] = missingOnly(bits);
    } else if (type->tag == Tag::optional) {
        flow[binding] = program.optional(type->element, type->missing & ~mask);
    }
}

Ty Checker::arithmetic(Expression& e, std::string_view op, Ty lhs, Ty rhs) {
    if (lhs->missing || rhs->missing) {
        if (!(op == "==" || op == "!=" || op == "===" || op == "!=="))
            fail(e.token, "possibly null or undefined");
        if (lhs->tag == Tag::missing || rhs->tag == Tag::missing) {
            e.operands = &nullishType;
            return &boolean;
        }
        lhs = definite(lhs);
        rhs = definite(rhs);
    }
    if (lhs->tag == Tag::sum || rhs->tag == Tag::sum) {
        if (op != "==" && op != "===" && op != "!=" && op != "!==")
            fail(e.token, "narrow a union before arithmetic");
        if (lhs == &unit || rhs == &unit) fail(e.token, "cannot compare void");
        e.operands = lhs;
        return &boolean;
    }
    if (stringLike(lhs)) lhs = &stringType;
    if (stringLike(rhs)) rhs = &stringType;
    if (lhs == &stringType || rhs == &stringType) {
        if (lhs != rhs || (!compare(op) && op != "+")) fail(e.token, "expected string operands");
        e.operands = lhs;
        return compare(op) ? &boolean : lhs;
    }
    if (lhs->managed() && rhs->managed() && (op == "==" || op == "!=" || op == "===" || op == "!==")) {
        e.operands = lhs;
        return &boolean;
    }
    Ty type = common(lhs, rhs, e.token);
    if (compare(op)) {
        if (!numeric(type) &&
            !(type == &boolean && op.find('=') != op.npos && op.front() != '<' && op.front() != '>'))
            fail(e.token, "unsupported comparison");
        e.operands = type;
        return &boolean;
    }
    if (!numeric(type)) fail(e.token, "expected numeric operands");
    if (bitwise(op) && type == &number) type = &i64;
    e.operands = type;
    return type;
}

Ty Checker::library(Expression& e, std::string_view space) {
    struct Method {
        std::string_view receiver, key;
        Builtin op;
        Ty result;
        std::size_t lo = 1, hi = 1;
        Ty first = &number;
    };
    static constexpr Method methods[] = {
        {"Math", "abs", Builtin::abs, &number},
        {"Math", "sqrt", Builtin::sqrt, &number},
        {"Math", "trunc", Builtin::trunc, &number},
        {"Math", "ceil", Builtin::ceil, &number},
        {"Math", "floor", Builtin::floor, &number},
        {"Math", "round", Builtin::round, &number},
        {"Math", "min", Builtin::min, &number, 0, none},
        {"Math", "max", Builtin::max, &number, 0, none},
        {"Number", "isNaN", Builtin::nan, &boolean},
        {"Number", "isInteger", Builtin::integer, &boolean},
        {"Number", "isFinite", Builtin::finite, &boolean},
        {"String", "fromCodePoint", Builtin::fromCodePoint, &stringType},
        {"string", "slice", Builtin::slice, &stringType, 0, 2},
        {"string", "substring", Builtin::substring, &stringType, 1, 2},
        {"string", "charAt", Builtin::charAt, &stringType, 0, 1},
        {"string", "charCodeAt", Builtin::charCodeAt, &number, 0, 1},
        {"string", "indexOf", Builtin::indexOf, &number, 1, 2, &stringType},
        {"string", "includes", Builtin::includes, &boolean, 1, 2, &stringType},
        {"string", "startsWith", Builtin::startsWith, &boolean, 1, 2, &stringType},
        {"string", "endsWith", Builtin::endsWith, &boolean, 1, 2, &stringType},
    };
    auto& key = e.args[0]->token;
    for (auto& method : methods) {
        if (space != method.receiver || key.text != method.key) continue;
        auto count = e.args.size() - 1;
        if (count < method.lo || count > method.hi) fail(key, "wrong number of arguments");
        for (std::size_t i = 1; i <= count; ++i) {
            auto expected = i == 1 ? method.first : &number;
            assignable(expr(e.args[i], expected), expected, e.args[i]->token);
        }
        e.builtin = method.op;
        return method.result;
    }
    fail(key, "unknown method '" + key.text + "'");
}

Ty Checker::callable(Function& target, Ty hint) {
    std::vector<Ty> types;
    if (target.lambda && hint && hint->tag == Tag::callable) {
        while (target.params.size() < hint->parameters.size()) {
            auto ignored = target.name;
            ignored.text = "$unused#" + std::to_string(target.params.size());
            target.params.push_back({ignored, {}, nullptr});
        }
        if (!target.annotation && hint->element == &unit) target.discardResult = true;
    }
    for (auto& param : target.params) {
        if (!param.declared) {
            if (!hint || hint->tag != Tag::callable || hint->parameters.size() <= types.size())
                fail(param.name, "arrow parameter requires a type or contextual signature");
            param.declared = hint->parameters[types.size()];
        }
        types.push_back(param.declared);
    }
    if (target.lambda) {
        if (!target.result && hint && hint->tag == Tag::callable) target.result = hint->element;
        Checker(program, *target.module, &target, depth + 1, this).function();
    } else {
        if (!target.result) Checker(program, *target.module, &target, depth + 1).function();
    }
    return program.functionOf(std::move(types), target.result);
}

Ty Checker::indirect(Expression& e) {
    auto type = expr(e.args[0]);
    if (type->tag != Tag::callable) fail(e.token, "value is not callable");
    if (type->parameters.size() + 1 != e.args.size()) fail(e.token, "wrong number of arguments");
    for (std::size_t i = 0; i < type->parameters.size(); ++i) {
        auto expected = type->parameters[i];
        auto& arg = e.args[i + 1];
        assignable(expr(arg, expected), expected, arg->token);
    }
    e.builtin = Builtin::indirect;
    return type->element;
}

Ty Checker::arrayMethod(Expression& e, Ty array) {
    auto& at = e.args[0]->token;
    const auto& name = at.text;
    if (name == "map")
        e.builtin = Builtin::map;
    else if (name == "filter")
        e.builtin = Builtin::filter;
    else if (name == "some")
        e.builtin = Builtin::some;
    else if (name == "every")
        e.builtin = Builtin::every;
    else if (name == "find")
        e.builtin = Builtin::find;
    else if (name == "findIndex")
        e.builtin = Builtin::findIndex;
    else if (name == "forEach")
        e.builtin = Builtin::forEach;
    else if (name == "reduce")
        e.builtin = Builtin::reduce;
    else
        fail(at, "unknown array method '" + name + "'");
    bool reduce = e.builtin == Builtin::reduce;
    if (e.args.size() != (reduce ? 3u : 2u)) fail(at, "wrong number of arguments");
    Ty requested = nullptr;
    if (!e.typeArguments.empty()) {
        if (e.typeArguments.size() != 1 || (!reduce && e.builtin != Builtin::map))
            fail(at, "unexpected type arguments");
        requested = program.resolve(module, e.typeArguments[0]);
        if (requested == &unit) fail(at, "expected a result type");
    }
    std::vector<Ty> available;
    if (reduce) {
        auto initial = expr(e.args[2], requested);
        if (requested) {
            assignable(initial, requested, e.args[2]->token);
            initial = requested;
        }
        if (initial == &unit) fail(at, "reduce requires an initial value");
        available.push_back(initial);
    }
    available.insert(available.end(), {array->element, &number, array});
    auto& callback = e.args[1];
    if (callback->form == Form::closure) {
        if (!callback->callee->result && requested) callback->callee->result = requested;
        auto& params = callback->callee->params;
        for (std::size_t i = 0; i < std::min(params.size(), available.size()); ++i)
            if (!params[i].declared) params[i].declared = available[i];
    }
    auto type = expr(callback);
    if (type->tag != Tag::callable || type->parameters.size() > available.size())
        fail(at, "invalid array callback");
    for (std::size_t i = 0; i < type->parameters.size(); ++i)
        assignable(available[i], type->parameters[i], at);
    if (e.builtin == Builtin::forEach) return &unit;
    if (type->element == &unit) fail(at, "array callback must return a value");
    if (reduce) {
        assignable(type->element, available[0], at);
        return available[0];
    }
    if (e.builtin == Builtin::map) {
        if (requested) assignable(type->element, requested, at);
        return program.arrayOf(requested ? requested : type->element);
    }
    if (e.builtin == Builtin::filter) return program.arrayOf(array->element);
    if (e.builtin == Builtin::findIndex) return &number;
    if (e.builtin == Builtin::find) return program.optional(array->element, hasUndefined);
    return &boolean;
}

Ty Checker::invoke(Expression& e) {
    const auto& callee = e.args[0];
    if (!e.typeArguments.empty()) {
        if (callee->form == Form::name) {
            auto it = module.names.find(callee->token.text);
            if (lookup(callee->token) || it == module.names.end() || it->second->generics.empty())
                fail(callee->token, "not a generic function");
        } else if (callee->form == Form::member && expr(callee->args[0])->tag == Tag::array)
            return arrayMethod(e, callee->args[0]->type);
        else
            fail(callee->token, "unexpected type arguments");
    }
    if (callee->form == Form::member) {
        const auto& receiver = callee->args.front();
        if (receiver->form == Form::name && !lookup(receiver->token)) {
            auto& name = receiver->token.text;
            if (name == "Math" || name == "String" || name == "Number") return library(e, name);
        }
        if (receiver->form == Form::name && receiver->token.text == "gc" && !lookup(receiver->token) &&
            callee->token.text == "collect") {
            if (e.args.size() != 1) fail(callee->token, "collect takes no arguments");
            e.builtin = Builtin::collect;
            return &u64;
        }
        Ty type;
        if (receiver->form == Form::name && receiver->token.text == "super") {
            if (!fn || !fn->owner || !fn->owner->type->base || callingBase)
                fail(receiver->token, "super requires a derived class");
            type = receiver->type = fn->owner->type->base;
            receiver->binding = fn->receiver.binding;
            e.direct = true;
        } else
            type = expr(receiver);
        if (stringLike(type)) return library(e, "string");
        auto index = type->method(callee->token.text);
        if (index != none) {
            auto method = type->methods[index];
            if (method->restricted) visible(method->owner, callee->token);
            if (method->getter) return indirect(e);
            e.method = index;
            return arguments(e, *type->methods[index], 1);
        }
        if (type->tag == Tag::array && callee->token.text == "push") {
            if (type->readOnly) fail(callee->token, "cannot push through a readonly array");
            for (std::size_t i = 1; i < e.args.size(); ++i) {
                auto& arg = e.args[i];
                assignable(expr(arg, type->element), type->element, arg->token);
            }
            e.builtin = Builtin::arrayPush;
            return &number;
        }
        if (type->tag == Tag::array && callee->token.text == "pop") {
            if (type->readOnly) fail(callee->token, "cannot pop through a readonly array");
            if (e.args.size() != 1) fail(callee->token, "pop takes no arguments");
            e.builtin = Builtin::pop;
            return program.optional(type->element, hasUndefined);
        }
        if (type->tag == Tag::array) return arrayMethod(e, type);
        if (type->find(callee->token.text)) return indirect(e);
        fail(callee->token, "unknown method '" + callee->token.text + "'");
    }
    if (callee->form != Form::name) return indirect(e);
    auto& token = callee->token;
    if (token.text == "super") {
        if (!fn || !fn->constructor || !fn->owner->type->base || fn->body->list.front()->expr.get() != &e)
            fail(token, "super() must be the first constructor statement");
        callee->binding = fn->receiver.binding;
        callee->type = fn->owner->type->base;
        e.direct = true;
        callingBase = true;
        auto result = arguments(e, *callee->type->declaration->constructor, 1);
        callingBase = false;
        return result;
    }
    if (lookup(token)) return indirect(e);
    if (module.library && token.text == "__tsCanonicalKey") {
        if (e.args.size() != 2) fail(token, "expected one collection key");
        e.builtin = Builtin::canonicalKey;
        return expr(e.args[1]);
    }
    if (Ty target = primitive(token.text); target && target != &unit) {
        if (e.args.size() != 2) fail(token, "expected one conversion argument");
        auto from = expr(e.args[1]);
        if (from == &unit || target->managed() || ((from->managed() || from->missing) && target != &boolean))
            fail(token, "unsupported conversion");
        return target;
    }
    auto found = module.names.find(token.text);
    if (found == module.names.end()) fail(token, "unknown function '" + token.text + "'");
    auto target = found->second;
    if (!target->generics.empty()) {
        Types actual;
        if (e.typeArguments.empty()) {
            actual = program.infer(*target->module, target->generics, target->params, e.args, 1, e.token,
                                   [&](const E& arg) { return expr(arg); });
        } else
            for (auto& explicitType : e.typeArguments)
                actual.push_back(program.resolve(module, explicitType));
        target = &program.instantiate(*target, std::move(actual), e.token);
    }
    return arguments(e, *target, 1);
}

Ty Checker::arguments(Expression& e, Function& target, std::size_t first) {
    while (e.args.size() < target.params.size() + first && target.params[e.args.size() - first].optional) {
        auto at = e.token;
        at.text = "undefined";
        e.args.push_back(std::make_shared<Expression>(Form::missing, at, std::vector<E>{}));
    }
    if (target.params.size() + first != e.args.size()) fail(e.token, "wrong number of arguments");
    for (std::size_t i = 0; i < target.params.size(); ++i) {
        auto type = target.params[i].declared;
        auto arg = e.args[i + first];
        assignable(expr(arg, type), type, arg->token);
    }
    e.callee = &target;
    if (!target.annotation && !target.constructor && target.state != Function::done)
        Checker(program, *target.module, &target, depth + 1).function();
    return target.result;
}

Ty Checker::infer(Expression& e, Ty hint) {
    const auto& op = e.token.text;
    auto& args = e.args;
    if (e.form != Form::conditional) hint = definite(hint);
    switch (e.form) {
    case Form::typeOf:
        expr(args[0]);
        return &stringType;
    case Form::missing:
        e.bits = op == "null" ? ~Word(0) : 0;
        return op == "null" ? &nullType : &undefinedType;
    case Form::optional: {
        auto receiver = expr(args[0]);
        if (receiver->tag == Tag::missing) fail(e.token, "optional chain has no value type");
        args[1]->type = definite(receiver);
        auto t = expr(args[2], hint);
        return t == &unit || !receiver->missing ? t : program.optional(t, hasUndefined);
    }
    case Form::nonnull: {
        auto t = expr(args[0]);
        if (t->tag == Tag::missing) fail(e.token, "non-null assertion has no value type");
        return definite(t);
    }
    case Form::array: {
        if (hint && hint->tag == Tag::tuple) {
            if (args.size() != hint->fields.size()) fail(e.token, "wrong tuple length");
            for (std::size_t i = 0; i < args.size(); ++i) {
                auto field = hint->fields[i].type;
                assignable(expr(args[i], field), field, args[i]->token);
            }
            e.form = Form::object;
            return hint;
        }
        Ty element = hint && hint->tag == Tag::array ? hint->element : nullptr;
        bool infer = !element;
        for (auto& arg : args) {
            auto item = expr(arg, element);
            if (!element)
                element = item;
            else if (infer && !compatible(item, element))
                element = compatible(element, item) ? item : program.combine(element, item, arg->token);
            assignable(item, element, arg->token);
        }
        if (!element || element == &unit) fail(e.token, "array requires an element type");
        return program.arrayOf(element);
    }
    case Form::object: {
        if (hint && hint->tag == Tag::sum) {
            for (auto variant : hint->arms) {
                if (variant->tag != Tag::shape) continue;
                bool matches = true;
                for (auto& field : variant->fields) {
                    auto it = std::ranges::find(e.keys, field.name, &Token::text);
                    if (it == e.keys.end()) {
                        if (!field.optional) matches = false;
                        continue;
                    }
                    auto arg = args[it - e.keys.begin()];
                    if (field.type->tag == Tag::literal &&
                        (arg->form != Form::string || decodeString(arg->token) != field.type->text))
                        matches = false;
                }
                if (matches) {
                    hint = variant;
                    break;
                }
            }
        }
        std::vector<Field> fields;
        std::set<std::string> seen;
        if (hint)
            for (const auto& field : hint->fields) {
                if (!field.optional ||
                    std::ranges::any_of(e.keys, [&](const auto& key) { return key.text == field.name; }))
                    continue;
                auto key = e.token;
                key.text = field.name;
                e.keys.push_back(key);
                key.text = "undefined";
                args.push_back(std::make_shared<Expression>(Form::missing, key, std::vector<E>{}));
            }
        for (std::size_t i = 0; i < e.keys.size(); ++i) {
            const auto& key = e.keys[i];
            if (!seen.insert(key.text).second) fail(key, "duplicate field");
            auto expected = hint ? hint->find(key.text) : nullptr;
            Ty field = expr(args[i], expected ? expected->type : nullptr);
            if (field == &unit) fail(key, "field cannot have type void");
            if (expected) {
                assignable(field, expected->type, key);
                field = expected->type;
            }
            fields.push_back({key.text, field, false, 0});
        }
        return program.literal(std::move(fields));
    }
    case Form::member: {
        if (args[0]->form == Form::name && args[0]->token.text == "Math" && !lookup(args[0]->token)) {
            double constant;
            if (op == "PI")
                constant = std::numbers::pi;
            else if (op == "E")
                constant = std::numbers::e;
            else if (op == "SQRT2")
                constant = std::numbers::sqrt2;
            else
                fail(e.token, "unknown Math property");
            e.form = Form::number;
            e.bits = std::bit_cast<Word>(constant);
            return &number;
        }
        auto type = expr(args[0]);
        if (auto i = type->method(op); i != none && type->methods[i]->getter) {
            auto getter = type->methods[i];
            if (getter->restricted) visible(getter->owner, e.token);
            auto receiver = std::make_shared<Expression>(e);
            e.form = Form::call;
            e.method = i;
            e.args = {receiver};
            return arguments(e, *getter, 1);
        }
        if (type->tag == Tag::tuple && op == "length") {
            e.builtin = Builtin::tupleLength;
            return &number;
        }
        if (type->tag == Tag::sum && std::ranges::all_of(type->arms, [&](Ty part) {
                auto field = part->find(op);
                return field && !field->restricted && field->type->tag == Tag::literal;
            })) {
            e.builtin = Builtin::discriminant;
            return &stringType;
        }
        if ((type->tag == Tag::array || stringLike(type)) && op == "length") {
            e.builtin = Builtin::arrayLength;
            return &number;
        }
        if (type->tag == Tag::sum) {
            for (auto part : type->arms) {
                auto field = part->find(op);
                if (field) visible(field->restricted, e.token);
                if (!field || (e.field && e.field->type != field->type))
                    fail(e.token, "no property '" + op + "' common to all alternatives");
                if (!e.field || field->immutable) e.field = field;
            }
            e.builtin = Builtin::commonField;
            return e.field->type;
        }
        e.field = type->find(op);
        if (!e.field) fail(e.token, "no property '" + op + "' on '" + type->name + "'");
        visible(e.field->restricted, e.token);
        return e.field->type;
    }
    case Form::index: {
        auto type = expr(args[0]);
        if (type->tag == Tag::tuple) {
            if (args[1]->form != Form::number || expr(args[1], &u64) != &u64 ||
                args[1]->bits >= type->fields.size())
                fail(e.token, "expected a valid constant tuple index");
            e.field = &type->fields[args[1]->bits];
            return e.field->type;
        }
        if (type->tag != Tag::array && !stringLike(type)) fail(e.token, "expected array or string");
        if (!numeric(expr(args[1]))) fail(e.token, "expected numeric array index");
        return stringLike(type) ? &stringType : type->element;
    }
    case Form::construct: {
        if (e.annotation.concrete || module.aliases.contains(e.annotation.name.text) ||
            lookup(e.annotation.name))
            fail(e.annotation.name, "expected a class constructor");
        Ty t = nullptr;
        if (auto it = module.types.find(e.annotation.name.text);
            e.annotation.args.empty() && !e.annotation.concrete && it != module.types.end() &&
            !it->second->generics.empty() && it->second->constructor) {
            auto& pattern = *it->second;
            Types actual;
            if (hint && hint->declaration && hint->declaration->origin == &pattern)
                actual = hint->declaration->arguments;
            else if (pattern.module->library && pattern.name.text == "Map" && args.size() == 1 &&
                     args[0]->form == Form::array && !args[0]->args.empty() &&
                     args[0]->args[0]->form == Form::array && args[0]->args[0]->args.size() == 2) {
                auto& pair = args[0]->args[0]->args;
                actual = {expr(pair[0]), expr(pair[1])};
            } else
                actual = program.infer(*pattern.module, pattern.generics, pattern.constructor->params, args,
                                       0, e.token, [&](const E& arg) { return expr(arg); });
            t = program.instantiate(pattern, std::move(actual), e.token);
        } else
            t = program.resolve(module, e.annotation);
        if (t->tag == Tag::record && t->declaration) {
            arguments(e, *t->declaration->constructor, 0);
            return t;
        }
        if (t->tag != Tag::array || args.size() > 1) fail(e.token, "expected new Array<T>(length)");
        if (t->readOnly) fail(e.token, "ReadonlyArray is a view, not a constructor");
        if (!args.empty()) {
            if (!numeric(expr(args[0]))) fail(e.token, "expected array length");
            if (!t->element->zeroable() && !(args[0]->form == Form::number && args[0]->bits == 0))
                fail(e.token, "cannot fabricate non-null elements");
        }
        return t;
    }
    case Form::number:
        return parseNumber(e, hint);
    case Form::string:
        e.characters = decodeString(e.token);
        if (hint && hint->tag == Tag::literal && hint->text == e.characters) return hint;
        if (hint && hint->tag == Tag::sum)
            for (auto t : hint->arms)
                if (t->tag == Tag::literal && t->text == e.characters) return t;
        return &stringType;
    case Form::closure:
        return callable(*e.callee, hint);
    case Form::boolean:
        e.bits = op == "true" ? ~Word(0) : 0;
        return &boolean;
    case Form::name:
        if (callingBase && op == "this") fail(e.token, "cannot use this before calling super()");
        e.binding = lookup(e.token);
        if (!e.binding && op == "undefined") {
            e.form = Form::missing;
            return &undefinedType;
        }
        if (!e.binding) {
            if (auto it = module.names.find(op); it != module.names.end()) {
                if (!it->second->generics.empty()) fail(e.token, "generic function requires a call");
                e.form = Form::closure;
                e.callee = it->second;
                return callable(*e.callee, hint);
            }
        }
        if (!e.binding && (op == "Infinity" || op == "NaN")) {
            e.form = Form::number;
            e.bits = std::bit_cast<Word>(op == "Infinity" ? std::numeric_limits<double>::infinity()
                                                          : std::numeric_limits<double>::quiet_NaN());
            return &number;
        }
        if (!e.binding) fail(e.token, "unknown binding '" + op + "'");
        if (auto it = flow.find(e.binding); it != flow.end()) return it->second;
        return e.binding->type;
    case Form::postfix:
    case Form::unary: {
        Ty t;
        if (op == "-" && args[0]->form == Form::number)
            t = args[0]->type = parseNumber(*args[0], hint, true);
        else if (op == "!")
            t = condition(args[0]);
        else
            t = expr(args[0], hint);
        if (op == "!" && t != &unit) return &boolean;
        if (!numeric(t)) fail(e.token, "expected a number");
        if (op == "++" || op == "--") writable(args[0]);
        if (op == "~" && t == &number) return &i64;
        return t;
    }
    case Form::assign: {
        auto lhs = expr(args[0]);
        writable(args[0]);
        if (op == "=" && args[0]->binding) lhs = args[0]->binding->type;
        auto rhs = expr(args[1], lhs);
        if (op != "=") rhs = arithmetic(e, std::string_view(op).substr(0, op.size() - 1), lhs, rhs);
        assignable(rhs, lhs, e.token);
        if (auto b = args[0]->binding; b && op == "=") assigned(b, rhs);
        return lhs;
    }
    case Form::binary: {
        if (op == "&&" || op == "||") {
            auto left = e.predicate ? condition(args[0]) : expr(args[0], hint);
            auto old = flow;
            assume(args[0], op == "&&");
            auto right = e.predicate ? condition(args[1]) : expr(args[1], left);
            merge(old);
            if (e.predicate) return &boolean;
            if (op == "||" && left->tag == Tag::optional && left->element == right) return right;
            if (left == &unit || left != right)
                fail(e.token, "logical operands must have the same non-void type");
            return left;
        }
        if (op == "??") {
            auto left = expr(args[0], hint);
            auto right = expr(args[1], hint ? hint : definite(left));
            if (left == &unit || right == &unit) fail(e.token, "expected value operands");
            if (right->tag == Tag::missing && left->tag != Tag::missing)
                return program.combine(definite(left), right, e.token);
            return left->tag == Tag::missing ? right : common(definite(left), right, e.token);
        }
        Ty first = literal(args[0]) && !literal(args[1]) ? expr(args[1], hint) : hint;
        auto left = expr(args[0], first);
        auto right = expr(args[1], left);
        return arithmetic(e, op, left, right);
    }
    case Form::conditional: {
        condition(args[0]);
        auto incoming = flow;
        assume(args[0], true);
        auto yes = expr(args[1], hint);
        auto afterYes = std::exchange(flow, incoming);
        assume(args[0], false);
        auto no = expr(args[2], hint ? hint : yes);
        merge(afterYes);
        if (yes == &unit || no == &unit) fail(e.token, "conditional expression requires values");
        if (hint && compatible(yes, hint) && compatible(no, hint)) return hint;
        if (yes->tag == Tag::missing || no->tag == Tag::missing) return program.combine(yes, no, e.token);
        if (!compatible(yes, no) && !compatible(no, yes) && !(numeric(yes) && numeric(no)))
            return program.combine(yes, no, e.token);
        return common(yes, no, e.token);
    }
    case Form::call:
        return invoke(e);
    case Form::cast: {
        auto t = program.resolve(module, e.annotation);
        assignable(expr(args[0], t), t, e.token);
        return t;
    }
    default:
        fail(e.token, "unsupported TS expression");
    }
}

// A break in a conditional branch can bypass an otherwise unconditional
// return at the end of a case. Track the ways to leave each statement;
// only normal completion continues to its successor.
enum Exit : unsigned { normal = 1, breaksLoop = 2, continuesLoop = 4 };
unsigned exits(const S& s) {
    if (!s) return normal;
    auto sequence = [](unsigned first, unsigned then) {
        return first & normal ? (first & ~normal) | then : first;
    };
    switch (s->form) {
    case Stmt::return_:
        return 0;
    case Stmt::break_:
        return breaksLoop;
    case Stmt::continue_:
        return continuesLoop;
    case Stmt::if_:
        return exits(s->body) | exits(s->alternate);
    case Stmt::block: {
        unsigned paths = normal;
        for (auto& item : s->list)
            paths = sequence(paths, exits(item));
        return paths;
    }
    case Stmt::switch_: {
        unsigned result = 0, tail = normal;
        bool otherwise = false;
        for (auto it = s->list.rbegin(); it != s->list.rend(); ++it) {
            otherwise |= !(*it)->expr;
            tail = sequence(exits(*it), tail);
            result |= tail;
        }
        if (!otherwise || result & breaksLoop) result |= normal;
        return result & ~breaksLoop;
    }
    case Stmt::for_:
    case Stmt::while_:
    case Stmt::do_: {
        auto body = exits(s->body);
        if (body & breaksLoop) return normal;
        if (s->form == Stmt::do_ && !body) return 0;
        if (!s->expr || (s->expr->form == Form::boolean && s->expr->bits)) return 0;
        return normal;
    }
    default:
        return normal;
    }
}

bool Checker::block(const S& s) {
    bool returns = false;
    for (auto& item : s->list)
        reserve(item);
    for (auto& item : s->list)
        returns |= statement(item);
    return returns;
}

bool Checker::switchStatement(const S& s) {
    auto subject = expr(s->expr);
    if (subject == &unit) fail(s->token, "switch requires a value");
    auto incoming = flow, remaining = flow;
    bool fallThrough = false;
    ++switches;
    for (auto& arm : s->list) {
        auto previous = flow;
        flow = remaining;
        if (arm->expr) {
            auto at = arm->token;
            at.text = "===";
            auto test = std::make_shared<Expression>(Form::binary, at, std::vector<E>{s->expr, arm->expr});
            auto value = expr(arm->expr, subject);
            test->type = arithmetic(*test, "===", subject, value);
            arm->expr = test;
            auto before = flow;
            assume(test, false);
            remaining = std::exchange(flow, before);
            assume(test, true);
        } else {
            if (arm != s->list.back()) flow = incoming;
        }
        if (fallThrough) merge(previous);
        statement(arm);
        fallThrough = exits(arm) & normal;
    }
    --switches;
    flow.clear();
    return !(exits(s) & normal);
}

bool Checker::statement(const S& s) {
    if (!s) return false;
    switch (s->form) {
    case Stmt::block: {
        scopes.emplace_back();
        auto returns = block(s);
        scopes.pop_back();
        return returns;
    }
    case Stmt::declaration: {
        auto& var = s->var;
        Ty t = var.annotation ? program.resolve(module, var.annotation) : nullptr;
        auto value = expr(var.value, t);
        if (var.name.text == "$for#sequence" && value->declaration && value->declaration->module->library) {
            auto member = var.name;
            member.text = value->declaration->origin->name.text == "Set" ? "values" : "entries";
            auto receiver = std::make_shared<Expression>(Form::member, member, std::vector<E>{var.value});
            var.value = std::make_shared<Expression>(Form::call, var.name, std::vector<E>{receiver});
            value = expr(var.value);
        }
        if (t) assignable(value, t, var.name);
        declare(var, t ? t : value);
        for (auto& item : s->list)
            statement(item);
        if (t && !var.binding->global) assigned(var.binding, value);
        break;
    }
    case Stmt::return_: {
        if (!fn) fail(s->token, "return outside function");
        auto result = s->expr ? expr(s->expr, fn->result) : &unit;
        if (fn->discardResult) return true;
        if (!fn->result) fn->result = result;
        assignable(result, fn->result, s->token);
        return true;
    }
    case Stmt::expression:
        expr(s->expr);
        break;
    case Stmt::if_: {
        condition(s->expr);
        auto incoming = flow;
        assume(s->expr, true);
        bool yes = nested(s->body);
        auto afterYes = std::exchange(flow, incoming);
        assume(s->expr, false);
        bool no = s->alternate && nested(s->alternate);
        if (!yes && no)
            flow = std::move(afterYes);
        else if (!yes)
            merge(afterYes);
        return yes && no;
    }
    case Stmt::switch_:
        return switchStatement(s);
    case Stmt::break_:
        if (switches) break;
        [[fallthrough]];
    case Stmt::continue_:
        if (!loops) fail(s->token, "loop control outside loop");
        break;
    case Stmt::for_:
    case Stmt::while_:
    case Stmt::do_:
        scopes.emplace_back();
        reserve(s->init);
        statement(s->init);
        // A loop header has a second predecessor through its back edge.
        // Facts about mutable bindings from before the loop do not hold there.
        std::erase_if(flow, [](const auto& item) { return !item.first->immutable; });
        if (s->expr) condition(s->expr);
        if (s->step) expr(s->step);
        if (s->expr && s->form != Stmt::do_) assume(s->expr, true);
        ++loops;
        nested(s->body);
        --loops;
        scopes.pop_back();
        flow.clear();
        break;
    case Stmt::empty:
        break;
    }
    return false;
}

void Checker::function() {
    if (fn->state == Function::done) return;
    if (fn->state == Function::active) fail(fn->name, "recursive function requires a return type");
    if (depth > 96) fail(fn->name, "return type inference limit exceeded");
    fn->state = Function::active;
    scopes.emplace_back();
    if (fn->owner) {
        fn->receiver.name = fn->name;
        fn->receiver.name.text = "this";
        fn->receiver.immutable = true;
        declare(fn->receiver, fn->owner->type);
    }
    for (auto& param : fn->params)
        declare(param, param.declared);
    block(fn->body);
    if (fn->result && fn->result != &unit && (exits(fn->body) & normal))
        fail(fn->name, "function may fall through without returning a value");
    if (!fn->result) fn->result = &unit;
    if (fn->getter && fn->result == &unit) fail(fn->name, "getter must return a value");
    fn->state = Function::done;
}
} // namespace

void check(Program& program) {
    for (auto* module : program.order) {
        for (auto& record : module->records) {
            if (!record.isInterface && module->names.contains(record.name.text))
                fail(record.name, "duplicate class or function binding");
            if (!record.generics.empty()) continue;
            Tag tag = record.isInterface ? Tag::shape : Tag::record;
            record.type = &program.types.emplace_back(Type{tag, ir::Type::pointer, record.name.text});
            record.type->declaration = &record;
        }
    }
    for (auto* module : program.order) {
        for (auto& alias : module->typeAliases)
            if (alias.generics.empty()) program.resolve(alias);
        for (std::size_t i = 0; i < module->functions.size(); ++i)
            program.signature(module->functions[i]);
    }
    for (auto* module : program.order)
        for (std::size_t i = 0; i < module->records.size(); ++i)
            if (module->records[i].generics.empty()) program.declare(module->records[i]);
    for (auto* module : program.order)
        Checker(program, *module).globals();
    // A generic imported from a module already visited may add functions
    // back into that module. Drain the per-module queues before lowering.
    std::map<Module*, std::size_t> cursor;
    bool progress;
    do {
        progress = false;
        for (auto* module : program.order) {
            auto& i = cursor[module];
            while (i < module->functions.size()) {
                auto& fn = module->functions[i++];
                if (fn.body && !fn.pattern && !fn.lambda) Checker(program, *module, &fn).function();
                progress = true;
            }
        }
    } while (progress);
    for (auto* module : program.order)
        for (std::size_t i = 0; i < module->records.size(); ++i)
            if (module->records[i].generics.empty()) program.checkContracts(module->records[i]);
}

Object compileObject(Source source, const CompileOptions& options) {
    Program program;
    Loader(program, options).load(source);
    program.loadCollections();
    check(program);
    return lower(program);
}
} // namespace advcc::ts
