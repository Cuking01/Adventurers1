#include "overload.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
std::string guideKey(const std::string& name) {
    return name + "$guide";
}

Token symbol(const Token& at, std::string s) {
    return {TokenKind::symbol, std::move(s), at.location};
}

// Direct C++20 alias deduction, e.g. using Small = Buffer<T, 0, false>.
// Each parameter corresponds to one class argument. Fixed slots must
// participate in conversion ranking, but may not be rededuced from a call.
struct AliasProjection {
    const Pattern& alias;
    const Pattern& target;
    std::vector<std::vector<Token>> slots;
    std::vector<std::size_t> positions;

    AliasProjection(const Pattern& alias, const Pattern& target, std::vector<std::vector<Token>> slots)
        : alias(alias), target(target), slots(std::move(slots)), positions(alias.fixed()) {
        auto invalid = [&] { fail(alias.name, "expected a direct class template alias for deduction"); };
        if (alias.variadic() || target.variadic() || this->slots.size() > target.fixed())
            invalid();
        for (std::size_t i = 0; i < alias.fixed(); ++i) {
            const auto& parameter = alias.parameter(i);
            bool found = false;
            for (std::size_t j = 0; j < this->slots.size(); ++j) {
                const auto& slot = this->slots[j];
                if (std::ranges::find(slot, parameter.name.text, &Token::text) == slot.end()) continue;
                if (slot.size() != 1 || found || !target.parameter(j).sameKind(parameter)) invalid();
                positions[i] = j;
                found = true;
            }
            if (!found) invalid();
        }
    }

    Pattern adapt(const Pattern& source) const {
        // Copy the signature alone. Its instances belong to the original
        // class and their argument lists do not contain our fixed slots.
        Pattern guide;
        static_cast<TemplateEnvironment&>(guide) = source;
        guide.name.text = guideKey(alias.name.text);
        guide.guide = source.guide;
        guide.deductionTarget = source.deductionTarget;
        guide.leadingConstraint = source.leadingConstraint;
        guide.constraints = source.constraints;
        guide.tokens = source.tokens;
        guide.formals = source.formals;
        guide.parameterPack = source.parameterPack;
        guide.required = source.required;
        if (!source.implicitGuide()) return guide;

        // Defaults and fixed arguments are looked up in the alias scope.
        // The signature and any constructor defaults retain their own scope.
        auto defaults = std::make_shared<TemplateEnvironment>(source);
        defaults->space = alias.space;
        defaults->context = alias.context;
        for (auto& parameter : defaults->parameters)
            parameter.fallback.clear();
        for (auto& parameter : defaults->afterPack)
            parameter.fallback.clear();
        for (std::size_t i = 0; i < positions.size(); ++i)
            defaults->parameters[positions[i]] = alias.parameter(i);
        for (std::size_t i = 0; i < target.fixed(); ++i) {
            auto& slot = defaults->parameters[i];
            if (std::ranges::find(positions, i) == positions.end()) {
                slot.name.text = "$fixed" + std::to_string(i);
                if (i < slots.size()) {
                    slot.fallback = slots[i];
                    slot.fallback.push_back({TokenKind::end, {}, alias.name.location});
                } else if (guide.parameters[i].fallback.empty())
                    fail(alias.name, "missing template argument in alias");
                for (auto& formal : guide.formals)
                    for (auto& token : formal)
                        if (token.text == target.parameter(i).name.text) token.text = slot.name.text;
            }
            if (i < slots.size()) guide.parameters[i].fallback = slot.fallback;
        }
        guide.defaults = std::move(defaults);
        return guide;
    }
};
} // namespace

// Lower a placeholder declaration to the equivalent construction expression.
// This keeps automatic, static, global and constexpr variables on the same path.
void Parser::deducedInitializer(Variable& var) {
    auto token = symbol(var.name, "(");
    std::vector<E> args;
    bool copy = false;
    if (auto init = var.init) {
        if (init->form == Form::list) {
            token = init->token;
            args = init->args;
            copy = init->copyList;
        } else {
            args.push_back(init);
            copy = true;
        }
    }
    var.init = unit.make(Form::construct, token, std::move(args), types.plain(var.type));
    var.init->copyList = copy;
    var.init->definitionPoint = functionPoint();
    var.type = types.qualified(types.deduced, var.type->readOnly);
}

bool Parser::guideStart() const {
    std::size_t i = at("static") || at("inline") || at("constexpr");
    if (peek(i).kind != TokenKind::identifier) return false;
    if (peek(i + 1).text == "(") return unit.classTemplates.contains(space + peek(i).text);
    if (peek(i + 1).text != "::") return false;
    auto name = peek(i);
    while (peek(i + 1).text == "::" && peek(i + 2).kind == TokenKind::identifier) {
        name.text += "::" + peek(i + 2).text;
        i += 2;
    }
    return peek(i + 1).text == "(" && findClassTemplate(name);
}

void Parser::guideDeclaration(Pattern guide) {
    if (at("static") || at("inline") || at("constexpr"))
        fail(peek(), "invalid specifier on a deduction guide");
    guide.guide = Pattern::Guide::written;
    guide.name = identifier();
    if (at("::")) fail(guide.name, "a deduction guide must be declared unqualified in the template's scope");
    guide.deductionTarget = space + guide.name.text;
    if (!unit.classTemplates.at(guide.deductionTarget).record)
        fail(guide.name, "deduction guide requires a class template");
    guide.context = names;
    guide.context.front().definitionPoint = ++unit.history.point;
    guide.space = space;
    auto first = pos;
    templateFormals(guide);
    constrain(guide, {});
    expect("->");
    if (!at(guide.name.text) || peek(1).text != "<")
        fail(peek(), "deduction guide must return its own class template");
    take();
    expect("<");
    TemplateNesting result{1};
    do {
        if (end() || at(";")) fail(peek(), "incomplete deduction guide result");
        result.accept(take().text);
        if (!result.valid()) fail(peek(), "invalid deduction guide result");
    } while (!result.at(0));
    if (at("{")) fail(peek(), "a deduction guide cannot have a body");
    if (!at(";")) fail(peek(), "unexpected deduction guide suffix");
    guide.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
    guide.tokens.push_back({TokenKind::end, {}, take().location});
    auto key = guide.name.text = guideKey(guide.deductionTarget);
    unit.functionTemplates[key].push_back(std::move(guide));
}

// A deduction guide has a signature for overload resolution but no body,
// no IR declaration, no VM slot and no exported symbol. Parameter types
// are substituted by the same parser as a normal function template.
void Parser::instantiateGuide() {
    expect("(");
    std::vector<Variable> args;
    bool written = pattern->guide == Pattern::Guide::written;
    Ty result;
    if (written) {
        args = parameters();
        expect("->");
        result = typeId();
    } else {
        // Constructor templates contribute trailing guide parameters, but
        // only the class parameters identify the deduced specialization.
        auto& primary = unit.classTemplates.at(pattern->deductionTarget);
        auto arguments = instance->arguments;
        if (!primary.variadic()) arguments.resize(primary.parameters.size());
        // A losing guide must not instantiate its result's definition.
        // Enter the specialization's scope, but only complete the shell
        // on demand, e.g. when a parameter actually uses a private alias.
        result = instantiate(unit, primary, std::move(arguments), substituting, true).type;
        if (pattern->guide == Pattern::Guide::copy) {
            // The single parameter is the result itself. Its synthetic
            // pattern is for deduction only, not a fresh lookup in X.
            args.push_back({pattern->name, result});
            pos = tokens.size() - 1;
        } else {
            Scope owner(*this, result);
            args = parameters();
        }
    }
    if (!result || result->tag != Tag::Record || unit.declaration(result).primary != pattern->deductionTarget)
        fail(pattern->name, "invalid deduction guide result");
    std::vector<Ty> signature;
    for (auto& arg : args)
        signature.push_back(arg.type);
    Token token = pattern->name;
    token.text = instance->name;
    auto& fn = unit.guides.emplace_back(token, types.function(result, signature), std::move(args));
    fn.templateInstance = !pattern->parameters.empty();
    instance->function = &fn;
}

// Collect only direct constructors and simple aggregate members. This is
// performed lazily, so an ordinary specialization never needs to scan its
// uninstantiated body looking for possible deduction candidates.
void Parser::implicitGuides(Pattern& primary) {
    auto& guides = unit.functionTemplates[guideKey(primary.name.text)];
    // Resolve chains of simple aliases. Empty entries hide outer names
    // that need full class lookup, e.g. using X = typename T::type.
    std::map<std::string, std::string> aliases;
    auto remember = [&](const Token& name, const Token& type) {
        auto found = aliases.find(type.text);
        aliases[name.text] = found == aliases.end() ? type.text : found->second;
    };
    auto add = [&](std::vector<Token> params, Tokens head = {}) {
        Pattern guide;
        guide.name = primary.name;
        guide.name.text = guideKey(primary.name.text);
        guide.deductionTarget = primary.name.text;
        guide.context = primary.context;
        guide.space = primary.space;
        guide.parameters = primary.parameters;
        guide.leadingConstraint = primary.leadingConstraint;
        guide.constraints = primary.constraints;
        guide.guide = Pattern::Guide::constructor;
        if (!head.empty()) {
            // The deduction engine supports one trailing parameter pack.
            // A class pack followed by a second head needs distinct packs.
            if (primary.variadic()) return;
            std::vector<Token> tokens(head.begin(), head.end());
            tokens.push_back({TokenKind::end, {}, primary.name.location});
            Parser ctor(unit, std::move(tokens));
            ctor.names = guide.context;
            ctor.space = guide.space;
            ctor.expect("template");
            ctor.expect("<");
            ctor.templateHead(guide);
            ctor.closeAngle();
        }
        params.push_back({TokenKind::end, {}, primary.name.location});
        Parser sub(unit, std::move(params));
        sub.space = guide.space;
        sub.names = guide.context;
        guide.context.emplace_back();
        sub.templateFormals(guide, aliases);
        guide.tokens = std::move(sub.tokens);
        guides.push_back(std::move(guide));
    };

    pos = 1; // class-key
    attributes();
    auto classToken = identifier();
    const auto& className = classToken.text;
    // A user guide declared later cannot suppress aggregate deduction
    // at an earlier point of use. Filter it during overload resolution.
    bool aggregate = true;
    while (!at("{")) {
        if (at(":")) aggregate = false;
        take();
    }
    take();
    std::vector<Token> fields{symbol(primary.name, "(")};
    while (!at("}")) {
        if (eat(";")) continue;
        if ((at("public") || at("private") || at("protected")) && peek(1).text == ":") {
            if (!at("public")) aggregate = false;
            pos += 2;
            continue;
        }
        if (at("using") && peek(1).kind == TokenKind::identifier && peek(2).text == "=") {
            if (peek(3).kind == TokenKind::identifier && peek(4).text == ";")
                remember(peek(1), peek(3));
            else
                aliases[peek(1).text] = {};
        }
        if (at("typedef") && peek(1).kind == TokenKind::identifier &&
            peek(2).kind == TokenKind::identifier && peek(3).text == ";") {
            remember(peek(2), peek(1));
        }
        if ((at("class") || at("struct") || at("enum")) && peek(1).kind == TokenKind::identifier)
            aliases[peek(1).text] = {};
        auto first = pos;
        Tokens head;
        if (at("template") && peek(1).text == "<") {
            // Scan the template-head first. Parse it only for a direct
            // constructor, never for unrelated methods or nested classes.
            TemplateNesting nesting;
            take();
            do {
                nesting.accept(take().text);
                if (!nesting.valid()) fail(peek(), "invalid constructor template-head");
            } while (!nesting.at(0));
            head = Tokens(tokens).subspan(first, pos - first);
        }
        while (at("constexpr") || at("inline") || at("explicit") || at("consteval")) {
            auto spec = take();
            if (spec.text == "explicit" && at("(")) skipParentheses();
        }
        bool constructor = at(className) && peek(1).text == "(";
        auto indexOfConstructor = pos + 1;
        if (constructor) aggregate = false;
        bool field = aggregate && head.empty() && (!primary.union_ || fields.size() == 1) && !at("static") &&
                     !at("using") && !at("friend") && !at("typedef") && !at("struct") && !at("class") &&
                     !at("union") && !at("enum") && !at("static_assert") && !at("template");
        unsigned parens = 0, braces = 0;
        auto stop = tokens.size();
        bool signature = false;
        while (!end()) {
            auto index = pos;
            const auto& op = tokens[pos].text;
            if (!braces && !parens) {
                if (op == "}") break;
                if (op == ";") {
                    stop = std::min(stop, index);
                    take();
                    break;
                }
                if (op == "=" || op == "{") stop = std::min(stop, index);
                if (op == "(" && index < stop) field = false;
            }
            ++pos;
            if (op == "(") ++parens;
            if (op == ")" && parens && !--parens && !braces && constructor && !signature) {
                signature = true;
                add({tokens.begin() + indexOfConstructor, tokens.begin() + pos}, head);
            }
            if (op == "{") ++braces;
            if (op == "}" && braces && !--braces && !parens) break;
        }
        if (pos == first) fail(peek(), "invalid class member in deduction");
        if (!field || first >= stop || stop == tokens.size()) continue;
        // The declarator is also a valid function formal. Repeat a common
        // type specifier for a simple comma-separated group of fields.
        auto begin = first;
        unsigned angle = 0;
        for (auto i = first; i < stop; ++i) {
            auto& op = tokens[i].text;
            if (op == "<") ++angle;
            if (op == ">" && angle) --angle;
            if (op == ">>" && angle) angle -= std::min(2u, angle);
            if (op != "," || angle) continue;
            if (i != begin + 2 || tokens[begin + 1].kind != TokenKind::identifier) {
                aggregate = false;
                break;
            }
            if (fields.size() > 1) fields.push_back(symbol(primary.name, ","));
            fields.push_back(tokens[first]);
            fields.push_back(tokens[i - 1]);
            begin = i + 1;
        }
        if (!aggregate || begin == stop) continue;
        if (fields.size() > 1) fields.push_back(symbol(primary.name, ","));
        if (begin != first) fields.push_back(tokens[first]);
        fields.insert(fields.end(), tokens.begin() + begin, tokens.begin() + stop);
    }
    if (aggregate && fields.size() > 1) {
        fields.push_back(symbol(primary.name, ")"));
        add(std::move(fields));
        guides.back().guide = Pattern::Guide::aggregate;
    }

    // The hypothetical X(X) participates in ordinary deduction. A more
    // specialized written guide can beat it, and X<T> can match a base
    // class of the actual argument, subject to normal overload ranking.
    std::vector<Token> copy{symbol(classToken, "("), classToken, symbol(classToken, "<")};
    for (const auto& param : primary.parameters) {
        if (copy.size() > 3) copy.push_back(symbol(classToken, ","));
        copy.push_back(param.name);
        if (param.pack) copy.push_back(symbol(classToken, "..."));
    }
    copy.push_back(symbol(classToken, ">"));
    copy.push_back(symbol(classToken, ")"));
    add(std::move(copy));
    guides.back().guide = Pattern::Guide::copy;
}

Ty Parser::deduceClass(Unit& unit, E e, const std::vector<ArgumentType>& args) {
    auto& primary = unit.classTemplates.at(e->type->name);
    if (primary.tokens.empty()) fail(e->token, "cannot deduce an incomplete class template");
    Pattern* target = &primary;
    std::optional<AliasProjection> projection;
    if (primary.alias) {
        Parser rhs(unit, primary.tokens);
        rhs.space = primary.space;
        rhs.names = primary.context;
        target = rhs.findClassTemplate(rhs.qualifiedName());
        if (!target || !target->record || !rhs.at("<"))
            fail(primary.name, "expected a direct class template alias for deduction");
        projection.emplace(primary, *target, rhs.specializationArguments());
        if (!rhs.end()) fail(primary.name, "expected a direct class template alias for deduction");
        if (target->tokens.empty()) fail(e->token, "cannot deduce an incomplete class template");
    }
    auto matches = [&](Ty type) {
        const auto& record = unit.declaration(type);
        if (record.primary != target->name.text) return false;
        if (!projection) return true;
        // For copy deduction and written guides, the resulting class must
        // actually be an instance of the alias, including every fixed slot.
        std::vector<TemplateArgument> params;
        for (auto index : projection->positions)
            params.push_back(record.arguments.at(index));
        try {
            return instantiate(unit, primary, std::move(params), true, true).type == unit.types.plain(type);
        } catch (const SubstitutionFailure&) {
            return false;
        }
    };
    if (!target->guidesReady) {
        target->guidesReady = true;
        Parser parser(unit, target->tokens);
        parser.implicitGuides(*target);
    }
    Token key = e->token;
    key.text = guideKey(primary.name.text);
    using Guide = Pattern::Guide;
    auto& guides = unit.functionTemplates[key.text];
    if (projection) {
        const auto& original = unit.functionTemplates.at(guideKey(target->name.text));
        while (guides.size() < original.size())
            guides.push_back(projection->adapt(original[guides.size()]));
    }
    auto writtenHere = [&](const Pattern& p) {
        return p.guide == Guide::written && p.context.front().definitionPoint <= e->definitionPoint;
    };
    const bool useAggregate = std::ranges::none_of(guides, writtenHere);
    auto visible = [&](const Pattern& p) {
        if (p.guide == Guide::aggregate) return useAggregate;
        return p.guide != Guide::written || writtenHere(p);
    };
    // Initializers can be lowered after the entire file has been read.
    // A later written guide does not affect an earlier declaration.
    ImportedFunctions window;
    const ImportedFunctions* filter = nullptr;
    if (!std::ranges::all_of(guides, visible)) {
        for (const auto& guide : guides)
            if (visible(guide)) window.templates.insert(&guide);
        filter = &window;
    }
    bool singleRecord = args.size() == 1 && args[0].type && args[0].type->tag == Tag::Record;
    std::vector<Function*> candidates;
    if (singleRecord) candidates = specialize(unit, key, {}, args, filter);
    const bool copying =
        std::ranges::any_of(candidates, [](const auto* fn) { return fn->origin->guide == Guide::copy; });
    if (!copying && e->token.text == "{" && !args.empty()) {
        auto sequence = [&] { return std::make_shared<const std::vector<ArgumentType>>(args); };
        if (auto guide = listOverload(unit, key, sequence, nullptr, false, matches, filter))
            return guide->type->sub;
    }
    if (!singleRecord) candidates = specialize(unit, key, {}, args, filter);
    if (copying)
        std::erase_if(candidates, [](const auto* fn) { return fn->origin->guide == Guide::aggregate; });
    if (projection)
        std::erase_if(candidates, [&](auto fn) { return !matches(fn->type->sub); });
    if (candidates.empty() && args.empty() &&
        std::ranges::all_of(primary.parameters, [](auto& p) { return p.pack || !p.fallback.empty(); }))
        return instantiate(unit, primary, {}).type;
    if (candidates.empty()) fail(e->token, "cannot deduce class template '" + primary.name.text + "'");
    key.text = primary.name.text;
    return chooseOverload(unit, key, candidates, args).type->sub;
}
} // namespace advcc::cpp
