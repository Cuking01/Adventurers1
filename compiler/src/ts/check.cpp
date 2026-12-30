#include "checker.hpp"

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

    static void expose(Module& module, const Import& imp, Export binding) {
        if (imp.typeOnly) {
            binding.function = nullptr;
            binding.value = nullptr;
            binding.typeOnly = true;
        }
        if (!binding) fail(imp.name, "no export named '" + imp.name.text + "'");
        auto& name = imp.local.text;
        if (imp.forward) {
            if (!module.published.emplace(name, binding).second)
                fail(imp.local, "duplicate export '" + name + "'");
            return;
        }
        if (binding.alias &&
            (module.types.contains(name) || !module.aliases.emplace(name, binding.alias).second))
            fail(imp.local, "duplicate imported type");
        if (binding.type) {
            if (module.aliases.contains(name) || !module.types.emplace(name, binding.type).second)
                fail(imp.local, "duplicate imported type");
            if (binding.typeOnly && !binding.type->isInterface) module.typeOnlyClasses.insert(name);
        }
        if (binding.function &&
            (module.importedValues.contains(name) || !module.names.emplace(name, binding.function).second))
            fail(imp.local, "duplicate import binding");
        if (binding.value &&
            (module.names.contains(name) || !module.importedValues.emplace(name, binding.value).second))
            fail(imp.local, "duplicate import binding");
    }

    static Export local(Module& module, const std::string& name) {
        Export result;
        if (auto it = module.aliases.find(name); it != module.aliases.end()) result.alias = it->second;
        if (auto it = module.types.find(name); it != module.types.end()) result.type = it->second;
        if (auto it = module.names.find(name); it != module.names.end()) result.function = it->second;
        if (auto it = module.declaredValues.find(name); it != module.declaredValues.end())
            result.value = it->second;
        if (auto it = module.importedValues.find(name); it != module.importedValues.end())
            result.value = it->second;
        result.typeOnly = module.typeOnlyClasses.contains(name);
        return result;
    }

    // For 'export default Name' the parser initially records a value
    // snapshot. A class or type behind Name is known only after imports
    // have been bound. Forward that symbol without reading a VM cell.
    static void defaultIdentifier(Module& module) {
        auto found = module.exportedValues.find("default");
        if (found == module.exportedValues.end()) return;
        const auto& expr = found->second->value;
        if (expr->form != Form::name) return;
        auto binding = local(module, expr->token.text);
        if (!binding.type && !binding.alias) return;
        auto& published = module.published.at("default");
        if (binding.value || binding.function) {
            // A separate interface and a mutable value can share a name.
            // Forward the type, retaining the evaluated default value.
            published.type = binding.type;
            published.alias = binding.alias;
            return;
        }
        if (auto* type = binding.type; type && !type->isInterface && type->module == &module) {
            auto& use = expr->token.location;
            auto& declaration = type->name.location;
            if (std::pair(use.line, use.column) < std::pair(declaration.line, declaration.column))
                fail(expr->token, "class used before its declaration");
        }
        published = binding;
        auto statement =
            std::ranges::find(module.statements, found->second, [](const S& s) { return &s->var; });
        module.exportedValues.erase(found);
        module.statements.erase(statement);
    }

  public:
    Loader(Program& p, const CompileOptions& opts) : program(p), options(opts) {}
    // A module first reached through a type edge can later be imported as
    // a value. Walk actual value edges separately to keep initialization
    // order independent of any erased path that mentioned its types.
    void activate(Module& module) {
        if (module.runtime) return;
        module.runtime = true;
        for (auto* dependency : module.dependencies)
            activate(*dependency);
        program.initialization.push_back(&module);
    }
    Module& load(const Source& source) {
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
        for (auto& [name, type] : module.types)
            if (type->exported) module.published[name].type = type;
        for (auto& [name, alias] : module.aliases)
            if (alias->exported) module.published[name].alias = alias;
        for (auto& [name, fn] : module.names)
            if (fn->exported) module.published[name].function = fn;
        for (auto& [name, var] : module.exportedValues)
            module.published[name].value = var;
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
            if (!imp.typeOnly) module.dependencies.push_back(dependency);
            if (imp.name.text.empty()) continue;
            auto it = dependency->published.find(imp.name.text);
            if (it == dependency->published.end()) fail(imp.name, "no export named '" + imp.name.text + "'");
            expose(module, imp, it->second);
        }
        defaultIdentifier(module);
        for (auto& imp : module.forwards)
            expose(module, imp, local(module, imp.name.text));
        for (auto& [name, type] : module.types) {
            if (!type->isInterface && (module.names.contains(name) || module.importedValues.contains(name)))
                fail(type->name, "duplicate class or value binding");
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

bool discriminant(Ty type, std::string_view key) {
    return type->tag == Tag::sum && std::ranges::all_of(type->arms, [&](Ty part) {
               auto field = part->find(key);
               return field && !field->restricted() && field->type->tag == Tag::literal;
           });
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

} // namespace
void Checker::visible(Visibility access, Record* owner, Ty receiver, const Token& at) const {
    if (access == Visibility::public_) return;
    // The embedded collection helpers share access within their own
    // module. No source module can import those private helpers.
    if (module.library && owner->module == &module) return;
    auto origin = [](Record* r) { return r->origin ? r->origin : r; };
    auto derives = [&](Ty type, Record* from) {
        for (; type; type = type->base)
            if (type->declaration && origin(type->declaration) == origin(from)) return true;
        return false;
    };
    for (auto checker = this; checker; checker = checker->enclosing) {
        auto scope = checker->fn ? checker->fn->owner : nullptr;
        if (!scope) continue;
        if (origin(scope) == origin(owner)) return;
        // A subclass may use a protected member through its own type or
        // a descendant, never through a sibling or a base-typed variable.
        // super and constructor references do not have such a receiver.
        if (access == Visibility::protected_ && derives(scope->type, owner) &&
            (!receiver || derives(receiver, scope)))
            return;
    }
    auto prefix = access == Visibility::private_ ? "private member of '" : "protected member of '";
    fail(at, prefix + owner->name.text + "'");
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

Ty Checker::inspect(const E& e, Ty hint, Test mode) {
    auto storage = [&](const E& receiver) -> Ty {
        auto key = access(*receiver);
        if (!observable(key) || receiver->type == key.declared() || receiver->type->tag == Tag::missing)
            return nullptr;
        return definite(key.declared());
    };
    auto tagged = [&](const E& receiver, const E& member) -> Ty {
        if (member->field && member->field->restricted()) return nullptr;
        auto type = storage(receiver);
        return type && discriminant(type, member->token.text) ? type : nullptr;
    };
    // Type the receiver before the optional access. expr() caches the
    // result, so neither the receiver nor the arguments are duplicated.
    if (!e->type && e->form == Form::optional) {
        auto& args = e->args;
        auto receiver = inspect(args[0], nullptr, Test::receiver);
        if (args[2]->form == Form::member && args[2]->args[0] == args[1])
            if (auto actual = tagged(args[0], args[2]))
                args[0]->type = program.optional(actual, receiver->missing);
    }
    if (!e->type && !e->predicate && e->form == Form::binary && e->token.text == "&&")
        inspect(e->args[0], hint, Test::fallback);
    auto type = expr(e, hint);
    if (e->form == Form::member &&
        (e->builtin == Builtin::discriminant || (e->field && type->tag == Tag::literal))) {
        if (auto actual = tagged(e->args[0], e)) {
            // The discriminator is common to every arm. Use its live tag,
            // not the offset of the previously selected object layout.
            e->args[0]->type = actual;
            e->field = nullptr;
            e->builtin = Builtin::discriminant;
            return e->type = &stringType;
        }
    }
    // An explicit read of a common data field can use the declared
    // receiver layout. Keep the original field as the flow key. Do not
    // redirect a getter, a private field or a field needing conversion.
    auto shared = [&](const E& receiver, const E& member) {
        if (member->form != Form::member || !member->field || member->field->restricted()) return;
        auto base = storage(receiver);
        if (!base || base == definite(receiver->type)) return;
        auto matches = [&](Ty part) {
            auto field = part->find(member->token.text);
            return field && !field->restricted() && field->type == member->field->type;
        };
        auto common = base->tag == Tag::sum ? std::ranges::all_of(base->arms, matches) : matches(base);
        if (!common) return;
        receiver->type = program.optional(base, receiver->type->missing);
        if (receiver != member->args[0]) member->args[0]->type = base;
    };
    if (e->form == Form::member) shared(e->args[0], e);
    if (e->form == Form::optional && e->args[2]->form == Form::member && e->args[2]->args[0] == e->args[1])
        shared(e->args[0], e->args[2]);
    auto key = access(*e);
    if (!observable(key) || type == key.declared()) return type;
    if (mode == Test::any || (mode == Test::fallback && type->tag == Tag::missing))
        return e->type = key.declared();
    // Optional access and value-producing fallbacks still rely on the
    // selected arm's layout. Restore nullability only, never reinterpret
    // an incompatible arm or nominal downcast as its old type.
    if (type->tag == Tag::missing) return type;
    return e->type = program.optional(type, key.declared()->missing);
}

// A copy to a destination accepting the entire storage type must
// preserve the actual value (e.g. a call to isPresent(x)). Keep the
// static refinement for checking subsequent direct uses.
Ty Checker::transfer(const E& e, Ty expected) {
    auto actual = expr(e, expected);
    if (expected && actual != expected) {
        auto key = access(*e);
        if (observable(key) && key.declared() == expected) e->type = expected;
    }
    return actual;
}

Ty Checker::infer(Expression& e, Ty hint) {
    const auto& op = e.token.text;
    auto& args = e.args;
    if (e.form != Form::conditional && e.form != Form::optional) hint = definite(hint);
    switch (e.form) {
    case Form::typeOf:
        inspect(args[0]);
        return &stringType;
    case Form::missing:
        e.bits = op == "null" ? ~Word(0) : 0;
        return op == "null" ? &nullType : &undefinedType;
    case Form::optional: {
        auto receiver = hint && (hint->missing & hasUndefined) ? inspect(args[0], nullptr, Test::receiver)
                                                               : expr(args[0]);
        if (receiver->tag == Tag::missing) fail(e.token, "optional chain has no value type");
        args[1]->type = definite(receiver);
        if (!receiver->missing) return expr(args[2], hint);
        auto skipped = flow;
        present(completed(*args[0]).key());
        auto t = expr(args[2], hint);
        merge(skipped, e.token);
        return t == &unit ? t : program.optional(t, hasUndefined);
    }
    case Form::nonnull: {
        auto t = expr(args[0]);
        if (t->tag == Tag::missing) fail(e.token, "non-null assertion has no value type");
        return definite(t);
    }
    case Form::array: {
        if (e.frozen) {
            Types members;
            for (auto& item : args) {
                if (item->spread) fail(item->token, "cannot infer a const tuple from a spread");
                item->frozen = true;
                members.push_back(expr(item));
            }
            e.form = Form::object;
            return program.tupleOf(std::move(members), true, e.token);
        }
        if (hint && hint->tag == Tag::tuple) {
            if (args.size() != hint->fields.size()) fail(e.token, "wrong tuple length");
            for (std::size_t i = 0; i < args.size(); ++i) {
                if (args[i]->spread) fail(args[i]->token, "cannot spread into a fixed tuple");
                auto field = hint->fields[i].type;
                assignable(expr(args[i], field), field, args[i]->token);
            }
            e.form = Form::object;
            return hint;
        }
        Ty element = hint && hint->tag == Tag::array ? hint->element : nullptr;
        bool infer = !element;
        auto add = [&](Ty item, const Token& at) {
            if (!element)
                element = item;
            else if (infer && !compatible(item, element))
                element = compatible(element, item) ? item : program.combine(element, item, at);
            assignable(item, element, at);
        };
        for (auto& arg : args) {
            if (!arg->spread) {
                add(expr(arg, element), arg->token);
                continue;
            }
            auto source = iterable(arg, element ? program.arrayOf(element) : nullptr);
            if (source->tag == Tag::array)
                add(source->element, arg->token);
            else if (source->tag == Tag::tuple) {
                auto first = e.skip < source->fields.size() ? e.skip : 0;
                for (std::size_t i = first; i < source->fields.size(); ++i)
                    add(source->fields[i].type, arg->token);
            } else if (stringLike(source))
                add(&stringType, arg->token);
            else
                fail(arg->token, "spread requires an array, tuple or string");
        }
        if (!element || element == &unit) fail(e.token, "array requires an element type");
        return program.arrayOf(element);
    }
    case Form::object:
        return object(e, hint);
    case Form::member: {
        if (args[0]->form == Form::name && args[0]->token.text == "Number" && !lookup(args[0]->token)) {
            double constant;
            if (op == "MAX_SAFE_INTEGER")
                constant = 9007199254740991.;
            else if (op == "MIN_SAFE_INTEGER")
                constant = -9007199254740991.;
            else if (op == "MAX_VALUE")
                constant = std::numeric_limits<double>::max();
            else if (op == "MIN_VALUE")
                constant = std::numeric_limits<double>::denorm_min();
            else if (op == "EPSILON")
                constant = std::numeric_limits<double>::epsilon();
            else if (op == "POSITIVE_INFINITY")
                constant = std::numeric_limits<double>::infinity();
            else if (op == "NEGATIVE_INFINITY")
                constant = -std::numeric_limits<double>::infinity();
            else if (op == "NaN")
                constant = std::numeric_limits<double>::quiet_NaN();
            else
                fail(e.token, "unknown Number property");
            e.form = Form::number;
            e.bits = std::bit_cast<Word>(constant);
            return &number;
        }
        if (args[0]->form == Form::name && args[0]->token.text == "Math" && !lookup(args[0]->token)) {
            double constant;
            if (op == "PI")
                constant = std::numbers::pi;
            else if (op == "E")
                constant = std::numbers::e;
            else if (op == "SQRT2")
                constant = std::numbers::sqrt2;
            else if (op == "SQRT1_2")
                constant = std::numbers::sqrt2 / 2;
            else if (op == "LN2")
                constant = std::numbers::ln2;
            else if (op == "LN10")
                constant = std::numbers::ln10;
            else if (op == "LOG2E")
                constant = std::numbers::log2e;
            else if (op == "LOG10E")
                constant = std::numbers::log10e;
            else
                fail(e.token, "unknown Math property");
            e.form = Form::number;
            e.bits = std::bit_cast<Word>(constant);
            return &number;
        }
        bool base = args[0]->form == Form::name && args[0]->token.text == "super";
        auto type = base ? superReceiver(args[0]) : expr(args[0]);
        if (auto i = type->method(op); i != none && type->methods[i]->getter) {
            auto getter = type->methods[i];
            visible(getter->visibility, getter->owner, base ? nullptr : type, e.token);
            auto receiver = std::make_shared<Expression>(e);
            e.form = Form::call;
            e.method = i;
            e.direct = base;
            e.args = {receiver};
            return arguments(e, *getter, 1);
        }
        if (base) fail(e.token, "super cannot access an instance field");
        if (type->tag == Tag::tuple && op == "length") {
            e.builtin = Builtin::tupleLength;
            return &number;
        }
        if (discriminant(type, op)) {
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
                if (field) visible(field->visibility, field->owner, part, e.token);
                if (!field || (e.field && e.field->type != field->type))
                    fail(e.token, "no property '" + op + "' common to all alternatives");
                if (!e.field || field->immutable) e.field = field;
            }
            e.builtin = Builtin::commonField;
            return e.field->type;
        }
        e.field = type->find(op);
        if (!e.field) fail(e.token, "no property '" + op + "' on '" + type->name + "'");
        visible(e.field->visibility, e.field->owner, type, e.token);
        if (auto ref = access(e)) return current(ref);
        return e.field->type;
    }
    case Form::index: {
        auto type = expr(args[0]);
        if (type->tag == Tag::tuple) {
            if (args[1]->form != Form::number || expr(args[1], &u64) != &u64 ||
                args[1]->bits >= type->fields.size())
                fail(e.token, "expected a valid constant tuple index");
            e.field = &type->fields[args[1]->bits];
            if (auto ref = access(e)) return current(ref);
            return e.field->type;
        }
        if (type->tag != Tag::array && !stringLike(type)) fail(e.token, "expected array or string");
        if (type->tag == Tag::array && e.defaulted) {
            // A missing tail element in a binding pattern has an explicit
            // fallback. Use the checked optional access in this case.
            auto at = e.token;
            at.text = "at";
            args[0] = std::make_shared<Expression>(Form::member, at, std::vector<E>{args[0]});
            e.form = Form::call;
            return arrayMethod(e, type);
        }
        if (!numeric(expr(args[1]))) fail(e.token, "expected numeric array index");
        return stringLike(type) ? &stringType : type->element;
    }
    case Form::construct: {
        if (module.typeOnlyClasses.contains(e.annotation.name.text))
            fail(e.annotation.name, "type-only import has no constructor");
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
            } else {
                pack(e, *pattern.constructor, 0);
                actual = program.infer(*pattern.module, pattern.generics, pattern.constructor->params, args,
                                       0, e.token, [&](const E& arg) { return expr(arg); });
            }
            t = program.instantiate(pattern, std::move(actual), e.token);
        } else
            t = program.resolve(module, e.annotation);
        if (t->tag == Tag::record && t->declaration) {
            visible(t->declaration->constructor->visibility, t->declaration, nullptr, e.token);
            arguments(e, *t->declaration->constructor, 0);
            return t;
        }
        if (t->tag != Tag::array || args.size() > 1) fail(e.token, "expected new Array<T>(length)");
        if (t->readOnly) fail(e.token, "ReadonlyArray is a view, not a constructor");
        if (!args.empty()) {
            if (args[0]->spread) fail(args[0]->token, "spread requires a rest parameter");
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
        if (e.frozen) return program.stringLiteral(e.token);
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
        return current(e.binding);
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
        auto target = access(*args[0]);
        if (logicalAssignment(op)) {
            auto declared = target ? target.declared() : lhs;
            auto before = flow;
            if (op != coalesceAssign) assume(args[0], op == "&&=");
            auto rhs = expr(args[1], declared);
            assignable(rhs, declared, e.token);
            merge(before, e.token);
            // The kept arm of ||= and ??= always holds a present value.
            auto result = op != "&&=" && !rhs->missing ? definite(declared) : declared;
            if (target) assigned(target, result);
            return result;
        }
        if (op == "=" && target) lhs = target.declared();
        auto rhs = op == "=" ? transfer(args[1], lhs) : expr(args[1], lhs);
        if (op != "=") rhs = arithmetic(e, std::string_view(op).substr(0, op.size() - 1), lhs, rhs);
        assignable(rhs, lhs, e.token);
        if (target && op == "=") {
            if (target.fields.empty() && rhs != args[1]->type)
                snapshots.try_emplace(target.root, target.declared());
            assigned(target, rhs);
        }
        return lhs;
    }
    case Form::binary: {
        if (op == "instanceof") {
            auto lhs = definite(inspect(args[0]));
            if (!objectCondition(lhs) &&
                (lhs->tag != Tag::sum || !std::ranges::any_of(lhs->arms, objectCondition)))
                fail(e.token, "instanceof requires an object operand");
            auto& target = args[1]->token;
            if (module.typeOnlyClasses.contains(target.text))
                fail(target, "type-only import has no constructor");
            if (args[1]->form != Form::name || lookup(target) || module.names.contains(target.text))
                fail(target, "instanceof requires a class constructor");
            auto found = module.types.find(target.text);
            if (found != module.types.end() && !found->second->isInterface)
                e.classTest = found->second;
            else if (target.text != "Array")
                fail(target, "instanceof requires a class constructor");
            e.builtin = Builtin::instance;
            return &boolean;
        }
        if (op == "&&" || op == "||") {
            auto left = e.predicate  ? condition(args[0])
                        : op == "||" ? inspect(args[0], hint, Test::fallback)
                                     : expr(args[0], hint);
            auto old = flow;
            assume(args[0], op == "&&");
            auto right = e.predicate ? condition(args[1])
                                     : expr(args[1], hint         ? hint
                                                     : op == "||" ? definite(left)
                                                                  : nullptr);
            merge(old, e.token);
            if (e.predicate) return &boolean;
            if (left == &unit) fail(e.token, "logical operand cannot be void");
            if (right == &unit) return &unit;
            if (left->tag == Tag::missing) return op == "||" ? right : left;
            if (op == "&&" && objectCondition(left)) return program.optional(right, left->missing);
            if (op == "||") left = definite(left);
            if (hint && compatible(left, hint) && compatible(right, hint)) return hint;
            return program.combine(left, right, e.token);
        }
        if (op == "??") {
            auto left = inspect(args[0], hint, Test::fallback);
            auto before = flow;
            auto right = expr(args[1], hint ? hint : definite(left));
            if (left->tag != Tag::missing) merge(before, e.token);
            if (left == &unit || right == &unit) fail(e.token, "expected value operands");
            if (left->tag == Tag::missing) return right;
            left = definite(left);
            if (hint && compatible(left, hint) && compatible(right, hint)) return hint;
            if (compatible(left, right) || compatible(right, left) || (numeric(left) && numeric(right)))
                return common(left, right, e.token);
            return program.combine(left, right, e.token);
        }
        bool equality = op == "==" || op == "!=" || op == "===" || op == "!==";
        auto operand = [&](const E& term, Ty expected) {
            return equality ? inspect(term, expected) : expr(term, expected);
        };
        Ty first = literal(args[0]) && !literal(args[1]) ? operand(args[1], hint) : hint;
        auto left = operand(args[0], first);
        auto right = operand(args[1], left);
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
        merge(afterYes, e.token);
        if (yes == &unit || no == &unit) fail(e.token, "conditional expression requires values");
        if (hint && compatible(yes, hint) && compatible(no, hint)) return hint;
        if (yes->tag == Tag::missing || no->tag == Tag::missing) return program.combine(yes, no, e.token);
        if (!compatible(yes, no) && !compatible(no, yes) && !(numeric(yes) && numeric(no)))
            return program.combine(yes, no, e.token);
        return common(yes, no, e.token);
    }
    case Form::call: {
        auto result = invoke(e);
        if (e.form == Form::call)
            for (auto& arg : e.args)
                if (arg->spread) fail(arg->token, "spread requires a rest parameter");
        return result;
    }
    case Form::cast:
        return assertion(e);
    default:
        fail(e.token, "unsupported TS expression");
    }
}

void check(Program& program) {
    for (auto* module : program.order) {
        for (auto& record : module->records) {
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
    Loader loader(program, options);
    loader.activate(loader.load(source));
    program.loadCollections();
    check(program);
    return lower(program);
}
} // namespace advcc::ts
