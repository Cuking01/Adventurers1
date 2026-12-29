#include "explicit_object.hpp"
#include "generator.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {

E Parser::lambda() {
    auto result = unit.make(Form::lambda, expect("["));
    // A non-generic body may never be invoked. Free namespace names still
    // have to be visible where the closure is formed.
    result->definitionPoint = unit.history.point;
    auto& lambda = unit.lambdas.emplace_back();
    result->lambda = &lambda;
    std::set<std::string> captured;
    Packs initPacks;
    if (at("=") || (at("&") && (peek(1).text == "," || peek(1).text == "]"))) {
        lambda.captureDefault = take().text.front();
        if (!at("]")) expect(",");
    }
    if (!eat("]")) {
        do {
            bool ref = eat("&");
            if (eat("...")) {
                auto name = identifier();
                if (!captured.insert(name.text).second) fail(name, "duplicate lambda capture");
                if (!at("=") && !at("{") && !at("(")) fail(name, "expected a pack capture initializer");
                auto& items = initPacks[name.text];
                auto capture = [&](Parser& element) {
                    auto key = name;
                    key.text = "$capture" + std::to_string(unit.uniqueName++);
                    items.push_back(key.text);
                    lambda.captures.push_back({key, element.initializer(), ref, false});
                };
                if (!expand(PackUse::capture, capture))
                    fail(name, "init-capture expansion requires a parameter pack");
                continue;
            }
            bool copySelf = !ref && eat("*");
            auto name = copySelf || at("this") ? expect("this") : identifier();
            if (!captured.insert(name.text).second) fail(name, "duplicate lambda capture");
            E init = name.text == "this" ? nullptr : initializer();
            if (ref && name.text == "this") fail(name, "invalid this capture");
            if (!init && name.text != "this" && lambda.captureDefault == (ref ? '&' : '='))
                fail(name, "explicit capture duplicates the capture default");
            // constexpr locals use an internal key also used by references
            // in the body. Keep the spelling for duplicate-name diagnostics.
            if (!init && name.text != "this") {
                auto resolved = resolveName(name.text);
                if (resolved.starts_with("$constant")) name.text = std::move(resolved);
            }
            if (eat("...")) {
                auto items = pack(name.text);
                if (!items || init || copySelf) fail(name, "expected a parameter pack in capture");
                for (auto& item : *items) {
                    name.text = item;
                    lambda.captures.push_back({name, nullptr, ref, false});
                }
            } else
                lambda.captures.push_back({name, init, ref, copySelf});
        } while (eat(","));
        expect("]");
    }
    Scope scope(*this);
    names.back().closureBoundary = true;
    names.back().packs = std::move(initPacks);
    for (auto& capture : lambda.captures)
        declareLocal(capture.name, nullptr);
    if (genericLambda()) {
        lambdaTemplate(lambda);
        return result;
    }
    if (eat("(")) lambda.parameters = parameters();
    if (!lambda.parameters.empty() && lambda.parameters.front().flags.explicit_)
        fail(result->token, "an explicit lambda object must name the closure type");
    for (auto& [name, items] : std::exchange(pendingPacks, {}))
        if (!names.back().packs.emplace(name, std::move(items)).second)
            fail(result->token, "lambda parameter pack conflicts with a capture");
    for (auto& param : lambda.parameters) {
        if (param.name.text.empty()) continue;
        param.local = declareLocal(param.name, param.type);
        if (param.local) param.local->dependent = param.dependent;
        if (captured.contains(param.name.text) || !param.local)
            fail(param.name, "lambda parameter conflicts with another parameter or capture");
    }
    lambdaQualifiers(lambda);
    Flags flags;
    lambda.result = eat("->") ? trailingReturnType(&flags) : types.deduced;
    lambda.placeholder = flags.placeholder;
    lambda.body = functionBody();
    return result;
}

void Parser::lambdaQualifiers(Lambda& lambda) {
    bool isStatic = false;
    bool isConstexpr = false;
    while (at("static") || at("mutable") || at("constexpr")) {
        auto spec = take();
        if (spec.text == "static") {
            if (lambda.captureDefault || !lambda.captures.empty()) fail(spec, "static lambda cannot capture");
            if (isStatic) fail(spec, "repeated static specifier");
            isStatic = true;
        } else if (spec.text == "mutable") {
            if (lambda.mutable_) fail(spec, "repeated mutable specifier");
            lambda.mutable_ = true;
        } else {
            if (isConstexpr) fail(spec, "repeated constexpr specifier");
            isConstexpr = true;
        }
        if (isStatic && lambda.mutable_) fail(spec, "static lambda cannot be mutable");
    }
}

// All generic lambdas share the function-template deduction engine.
// The other closures are parsed immediately, including parameters that
// expand a pack from an enclosing specialization.
bool Parser::genericLambda() const {
    if (at("<")) return true;
    if (!at("(")) return false;
    unsigned nesting = 0;
    bool defaulted = false;
    for (std::size_t i = 1; peek(i).kind != TokenKind::end; ++i) {
        auto& op = peek(i).text;
        if (op == "(" || op == "[" || op == "{") ++nesting;
        if (op == ")" || op == "]" || op == "}") {
            if (!nesting) break;
            --nesting;
        }
        if (nesting) continue;
        if (op == "=") defaulted = true;
        if (op == ",") defaulted = false;
        if (!defaulted && op == "auto") return true;
    }
    return false;
}

void Parser::lambdaTemplate(Lambda& lambda) {
    auto& decl = unit.lambdaTemplates.emplace_back();
    lambda.generic = &decl;
    decl.name = peek();
    decl.name.text = "operator()";
    decl.context = names;
    decl.context.front().definitionPoint = functionPoint();
    decl.space = space;
    if (eat("<")) {
        if (at(">")) fail(peek(), "empty lambda template parameter list");
        templateHead(decl);
        closeAngle();
        if (at("requires")) addRequirement(decl, constraintClause());
    }
    auto first = pos;
    templateFormals(decl);
    bool explicitObject = tokens[first + 1].text == "this";
    if (explicitObject && (at("static") || at("mutable")))
        fail(peek(), "an explicit object lambda cannot be static or mutable");
    lambdaQualifiers(lambda);
    if (eat("->")) {
        while (!at("{") && !at("requires")) {
            if (at(";")) fail(peek(), "expected lambda body");
            take();
        }
    }
    auto trailing = at("requires") ? constraintClause() : std::vector<Token>{};
    constrain(decl, trailing);
    lambda.bodyStart = pos - first;
    expect("{");
    unsigned nesting = 1;
    while (nesting) {
        auto token = take();
        if (token.text == "{") ++nesting;
        if (token.text == "}") --nesting;
    }
    decl.tokens.assign(tokens.begin() + first, tokens.begin() + pos);
    decl.tokens.push_back({TokenKind::end, {}, peek().location});
}

void Parser::instantiateLambda(Record& closure) {
    expect("(");
    auto params = parameters();
    Scope scope(*this);
    names.back().closureBoundary = true;
    names.back().packs = std::exchange(pendingPacks, {});
    for (auto& param : params) {
        auto& name = param.name.text;
        if (name.empty()) continue;
        param.local = declareLocal(param.name, param.type);
        if (param.local) param.local->dependent = param.dependent;
        if (!param.local ||
            std::ranges::any_of(closure.lambda->captures, [&](auto& c) { return c.name.text == name; }))
            fail(param.name, "lambda parameter conflicts with another parameter or capture");
    }
    Flags flags;
    flags.internal = closure.fields.empty();
    // The source qualifiers were checked before creating the closure.
    while (at("static") || at("mutable") || at("constexpr"))
        if (take().text == "constexpr") flags.constant = true;
    bool mutable_ = closure.lambda->mutable_;
    if (!params.empty() && params.front().flags.explicit_) {
        auto self = params.front().type;
        if (self->reference()) self = self->sub;
        if (self->tag != Tag::Record || !unit.base(self, closure.type))
            rejectOperand(substituting, pattern->name, "invalid explicit lambda object parameter type");
        // A capture is accessed through the same receiver as the named
        // parameter, including its deduced const qualification.
        mutable_ = !readOnly(self);
    }
    auto result = eat("->") ? trailingReturnType(&flags) : types.deduced;
    if (at("requires") && !constraint(constraintClause(), true))
        rejectOperand(substituting, pattern->name, "lambda constraints not satisfied");
    auto token = pattern->name;
    token.text = instance->name;
    if (!flags.internal) {
        Token self = token;
        self.text = "this";
        params.insert(params.begin(), {self, types.pointer(types.qualified(closure.type, !mutable_))});
    }
    std::vector<Ty> signature;
    for (auto& p : params)
        signature.push_back(types.plain(p.type));
    auto& fn = unit.functions.emplace_back(token, types.function(result, signature), std::move(params),
                                           nullptr, flags, closure.type);
    fn.templateInstance = true;
    instance->function = &fn;
    substituting = false;
    fn.body = functionBody();
}

namespace {
// Collect free names before laying out the closure. Nested capture initializers
// belong to the enclosing scope, but the new bindings belong to the nested body.
// Type queries and references across a [] boundary need lexical name lookup,
// never an extra copy of the object.
struct Uses {
    Unit& unit;
    std::vector<const Token*> evaluated;
    std::deque<Token> generated;
    std::map<std::string_view, const Token*> other;
    std::set<std::string_view> bound;
    std::vector<std::string_view> stack;
    std::size_t depth = 0;
    explicit Uses(Unit& unit) : unit(unit) {}

    void leave(std::size_t mark) {
        while (stack.size() > mark) {
            bound.erase(stack.back());
            stack.pop_back();
        }
    }
    struct Scope {
        Uses& uses;
        std::size_t mark = uses.stack.size();
        ~Scope() { uses.leave(mark); }
    };
    void bind(const Token& name) {
        if (bound.insert(name.text).second) stack.push_back(name.text);
    }
    void use(const Token& name, bool needed) {
        if (bound.contains(name.text)) return;
        auto& pending = other.try_emplace(name.text, &name).first->second;
        if (needed && pending) {
            evaluated.push_back(&name);
            pending = nullptr;
        }
    }
    void type(Ty t) {
        for (; t; t = t->sub) {
            if (t->tag == Tag::Query) expression(unit.queries.at(t->count), false);
            for (auto param : t->parameters)
                type(param);
        }
    }
    void expression(E e, bool needed) {
        if (!e) return;
        if (++depth > 512) fail(e->token, "expression nesting limit exceeded");
        type(e->type);
        for (auto arg : e->arguments)
            type(arg.type);
        if (e->form == Form::size || e->form == Form::align) needed = false;
        if (e->form == Form::name) use(e->token, needed);
        if (e->form == Form::lambda) {
            for (auto& capture : e->lambda->captures) {
                if (capture.init)
                    expression(capture.init, needed);
                else
                    use(capture.name, needed);
            }
            body(*e->lambda, needed);
        }
        for (auto a : e->args)
            expression(a, needed);
        --depth;
    }
    void statement(S s, bool needed) {
        if (!s) return;
        type(s->aliasType);
        if (s->kind == Stmt::declarations) {
            variables(s->variables, needed);
            return;
        }
        if (s->kind == Stmt::case_ || s->kind == Stmt::label) {
            statement(s->body.front(), needed);
            return;
        }
        Scope scope{*this};
        statement(s->init, needed);
        if (s->kind == Stmt::range) expression(s->expr, needed);
        variables(s->variables, needed);
        if (s->kind != Stmt::range) expression(s->expr, needed);
        expression(s->update, needed);
        for (auto child : s->body) {
            if (s->kind == Stmt::block)
                statement(child, needed);
            else {
                Scope branch{*this};
                statement(child, needed);
            }
        }
    }
    void variables(const std::vector<Variable>& vars, bool needed) {
        for (auto& var : vars) {
            type(var.type);
            if (var.bindings.empty()) bind(var.name);
            expression(var.init, needed);
            for (auto& item : var.bindings)
                bind(item);
        }
    }
    // The closure is initialized before any particular specialization
    // exists. Collect candidate names in lexical order. observe() then
    // filters them to actual locals, enclosing fields and this.
    void deferred(const Lambda& lambda, bool needed) {
        auto& decl = *lambda.generic;
        for (auto& parameter : decl.parameters)
            bind(parameter.name);
        for (auto& formal : decl.formals) {
            if (formal.size() > 1 && formal.back().kind == TokenKind::identifier) bind(formal.back());
        }
        auto& tokens = decl.tokens;
        std::vector<std::pair<std::size_t, std::size_t>> blocks;
        std::size_t questions = 0;
        auto introduces = [&](std::size_t i) {
            while (i > 0 && (tokens[i - 1].text == "*" || tokens[i - 1].text == "&" ||
                             tokens[i - 1].text == "&&" || tokens[i - 1].text == "const"))
                --i;
            if (!i) return false;
            const auto& prev = tokens[i - 1].text;
            if (prev == "auto" || prev == "bool" || prev == "char" || prev == "int" || prev == "double" ||
                prev == "unsigned" || prev == "signed" || prev == "long")
                return true;
            if (std::ranges::any_of(decl.parameters,
                                    [&](auto& p) { return !p.valueType && p.name.text == prev; }))
                return true;
            if (unit.aliases.contains(prev) || unit.aliases.contains(decl.space + prev)) return true;
            for (auto& scope : decl.context)
                if (scope.aliases.contains(prev)) return true;
            return false;
        };
        std::vector<std::size_t> hidden;
        for (std::size_t i = lambda.bodyStart + 1; i + 1 < tokens.size(); ++i) {
            auto& item = tokens[i];
            auto& previous = tokens[i - 1].text;
            // In x ? (int)bonus : n the colon belongs to the conditional,
            // not a label. Nested lambda bodies have their own labels.
            if (item.text == "{") blocks.emplace_back(stack.size(), std::exchange(questions, 0));
            if (item.text == "}" && !blocks.empty()) {
                leave(blocks.back().first);
                questions = blocks.back().second;
                blocks.pop_back();
            }
            if (item.text == "?") ++questions;
            if (item.text == ":" && questions) --questions;
            if (item.text == "(" && (previous == "sizeof" || previous == "decltype" || previous == "alignof"))
                hidden.push_back(1);
            else if (!hidden.empty()) {
                if (item.text == "(") ++hidden.back();
                if (item.text == ")" && !--hidden.back()) hidden.pop_back();
            }
            if (item.kind != TokenKind::identifier || previous == "." || previous == "->" ||
                previous == "goto" ||
                (!questions && tokens[i + 1].text == ":" &&
                 (previous == "{" || previous == ";" || previous == "}" || previous == ")" ||
                  previous == "else" || previous == "do" || previous == ":")) ||
                previous == "::" || tokens[i + 1].text == "::")
                continue;
            if (bound.contains(item.text)) continue;
            if (introduces(i)) {
                bind(item);
                continue;
            }
            bool evaluated = needed && hidden.empty() && previous != "sizeof";
            // An enclosing pack is represented by individual parameter names
            // in the defining frame. Only evaluated uses require storage.
            bool expanded = false;
            for (auto scope = decl.context.rbegin(); scope != decl.context.rend(); ++scope) {
                auto found = scope->packs.find(item.text);
                if (found == scope->packs.end()) continue;
                if (scope->typePack != item.text && previous != "...") {
                    for (const auto& member : found->second) {
                        auto& name = generated.emplace_back(item);
                        name.text = member;
                        use(name, evaluated);
                    }
                }
                expanded = true;
                break;
            }
            if (!expanded) use(item, evaluated);
        }
    }
    void body(const Lambda& lambda, bool needed) {
        Scope scope{*this};
        for (auto& capture : lambda.captures)
            bind(capture.name);
        if (lambda.generic) {
            deferred(lambda, needed && lambda.captureDefault);
            return;
        }
        variables(lambda.parameters, false);
        type(lambda.result);
        statement(lambda.body, needed && lambda.captureDefault);
    }
};

} // namespace

std::vector<std::pair<Token, bool>> lambdaUses(Unit& unit, const Lambda& lambda) {
    Uses uses(unit);
    uses.body(lambda, true);
    std::vector<std::pair<Token, bool>> result;
    result.reserve(uses.other.size());
    for (auto token : uses.evaluated)
        result.emplace_back(*token, true);
    for (auto& [name, token] : uses.other)
        if (token) result.emplace_back(*token, false);
    return result;
}

Ty registerClosure(Unit& unit, E expr, const Function* context, std::vector<Field> fields) {
    auto& lambda = *expr->lambda;
    // A local constexpr declaration may have been evaluated by the parser,
    // before the enclosing function was available. Keep that exact type.
    if (context && !lambda.types.contains(context))
        if (auto parsed = lambda.types.find(nullptr); parsed != lambda.types.end())
            lambda.types.emplace(context, parsed->second);
    if (auto it = lambda.types.find(context); it != lambda.types.end()) {
        const auto& previous = unit.record(it->second).fields;
        auto same = [](const Field& a, const Field& b) {
            return a.var.type == b.var.type && a.var.name.text == b.var.name.text;
        };
        if (!std::ranges::equal(previous, fields, same)) fail(expr->token, "inconsistent lambda captures");
        return it->second;
    }
    Token className = expr->token;
    className.text = "$lambda" + std::to_string(unit.records.size());
    auto type = unit.types.get({Tag::Record, nullptr, false, 0, className.text});
    auto& rec = unit.records.try_emplace(type->name, className, type).first->second;
    rec.lambda = &lambda;
    rec.lexicalFunction = context;
    rec.fields = std::move(fields);
    unit.layout(rec);
    if (lambda.generic) {
        // Each concrete closure has its own receiver layout and instance cache.
        auto name = type->name + "::operator()";
        auto& call = unit.functionTemplates[name].emplace_back(*lambda.generic);
        call.name.text = name;
        call.owner = type;
    }
    lambda.types.emplace(context, type);
    return type;
}

Value Generator::captureThis(const Token& at) {
    if (!self.type || !unit.record(self.type).lambda) return self;
    auto name = at;
    name.text = "$this";
    auto captured = field(self, name);
    if (!captured) return {};
    if (!captured->type->pointer()) return *captured;
    return {captured->type->sub, read(*captured, at).id, true};
}

const Translation::LexicalBinding* Generator::lexicalBinding(const std::string& name) const {
    auto owner = inDefaultMember ? self.type : active ? active->owner : nullptr;
    if (!owner) return nullptr;
    auto closure = tx.closureBindings.find(owner);
    if (closure == tx.closureBindings.end()) return nullptr;
    auto found = closure->second.find(name);
    return found == closure->second.end() ? nullptr : &found->second;
}

bool Generator::localName(const std::string& name) const {
    if (!inDefaultMember && std::ranges::any_of(scopes, [&](auto& scope) { return scope.contains(name); }))
        return true;
    if (lexicalBinding(name)) return true;
    if (!self.type || name.contains("::")) return false;
    // An implicit data member, including a callable field, hides a free
    // overload set. Inspect the capture type without emitting a load.
    auto data = [&](Ty type) {
        return unit.memberPath(type, name, false, active, staticContext).has_value();
    };
    if (data(self.type)) return true;
    const auto& rec = unit.record(self.type);
    if (rec.lambda)
        for (const auto& field : rec.fields)
            if (field.var.name.text == "$this") {
                auto type = field.var.type;
                return data(type->pointer() ? type->sub : type);
            }
    return false;
}

Ty Generator::closureType(E e) {
    auto& cache = active ? closures : tx.globalClosures;
    if (auto it = cache.find(e); it != cache.end()) return it->second;

    auto& lambda = *e->lambda;
    auto captured = lambda.captures;
    bool hasThis = std::ranges::any_of(captured, [](auto& c) { return c.name.text == "this"; });
    auto parent = captureThis(e->token);
    auto local = [&](const Token& token) -> std::optional<Value> {
        if (!inDefaultMember)
            for (auto i = scopes.rbegin(); i != scopes.rend(); ++i)
                if (auto it = i->find(token.text); it != i->end()) return it->second;
        if (self.type && unit.record(self.type).lambda) return field(self, token);
        return {};
    };

    std::map<std::string, Translation::LexicalBinding> bindings;
    auto observe = [&](const Token& token, bool needed) {
        auto& name = token.text;
        if (!needed && name.starts_with("$constant") && unit.constants.contains(name)) return;
        if (auto v = local(token)) {
            useLocal(*v, token);
            if (needed && v->staticStorage == none)
                captured.push_back({token, nullptr, lambda.captureDefault == '&'});
            else {
                // For decltype((x)), a non-mutable copy default gives the
                // type of a hypothetical const member even without odr-use.
                // An unparenthesized id still uses the original declaration.
                bool asConst = v->staticStorage == none && lambda.captureDefault == '=' && !lambda.mutable_;
                auto type = asConst ? t.qualified(v->type) : v->type;
                bindings.emplace(name, Translation::LexicalBinding{type, v->declared ? v->declared : v->type,
                                                                   v->staticStorage});
            }
        } else if (auto binding = lexicalBinding(name)) {
            bindings.emplace(name, *binding);
        } else if (!parent.type && !lambda.generic) {
            unit.checkEnumerator(token, e->definitionPoint);
        } else if (parent.type && !hasThis && !unit.staticUse(parent.type, name)) {
            if (needed &&
                (name == "this" || hasMethod(parent.type, name) || memberOwner(parent.type, name, false))) {
                auto receiver = token;
                receiver.text = "this";
                captured.push_back({receiver});
                hasThis = true;
            } else if (name == "this") {
                bindings.emplace(name, Translation::LexicalBinding{t.pointer(parent.type), nullptr, none});
            } else if (auto member = field(parent, token)) {
                bindings.emplace(name, Translation::LexicalBinding{member->type, member->declared, none});
            }
        }
    };
    for (auto& [token, needed] : lambdaUses(unit, lambda))
        observe(token, needed);

    std::vector<Field> fields;
    for (auto& item : captured) {
        auto name = item.name;
        Ty fieldType;
        if (name.text == "this") {
            if (!parent.type) fail(name, "this capture outside a member function");
            fieldType = item.copySelf ? parent.type : t.pointer(parent.type);
            name.text = "$this";
        } else if (item.init) {
            if (item.byRef) {
                auto value = inspect(item.init);
                if (value.bitField()) fail(name, "cannot capture bit-field by reference");
                if (!value.lvalue()) fail(name, "reference capture requires an lvalue");
                fieldType = t.reference(value.type);
            } else {
                fieldType = storageType({name, t.deduced, item.init}, t.deduced);
                if (fieldType == t.unit) fail(name, "cannot capture a void expression");
            }
        } else {
            auto value = local(name);
            if (!value || value->staticStorage != none)
                fail(name, "expected an automatic variable for lambda capture");
            if (item.byRef && value->bitField()) fail(name, "cannot capture bit-field by reference");
            fieldType =
                item.byRef || value->type->tag == Tag::Function ? t.reference(value->type) : value->type;
        }
        fields.push_back({{name, fieldType, item.init}, 0});
    }
    auto type = registerClosure(unit, e, active, std::move(fields));
    for (auto& [name, binding] : bindings)
        if (binding.staticStorage == none)
            unit.record(type).uncaptured.emplace(name, LexicalType{binding.type, binding.declared});
    if (!bindings.empty()) tx.closureBindings.emplace(type, std::move(bindings));
    cache.emplace(e, type);
    return type;
}

Value Generator::lambda(E e, Value destination) {
    auto type = closureType(e);
    if (unevaluated) return {type, constant(0, t.pointer(type))};
    bool direct = destination.type && t.plain(destination.type) == type;
    auto dest = direct ? destination.id : temporary(type, e->token);
    // Finish each field before evaluating the next initializer. In particular,
    // a later initializer may modify an object already captured by value.
    for (auto& [var, position] : unit.record(type).fields) {
        auto addr = offset(dest, position);
        if (var.init) {
            initialize(addr, var.type, var.init, var.name);
            continue;
        }
        auto value = var.name.text == "$this" ? captureThis(var.name) : lookup(var.name);
        if (var.type->object())
            copy(addr, var.type, value, var.name, false, true);
        else if (var.type->reference() || var.name.text == "$this")
            store(addr, value.id);
        else
            store(addr, convert(value, var.type, var.name).id);
    }
    if (!direct) schedule({type, dest}, e->token);
    return {type, dest};
}

Callable Generator::closureFunction(Record& rec, const std::vector<Value>& args, const Token& at,
                                    const std::vector<TemplateArgument>* explicitArgs) {
    auto& lambda = *rec.lambda;
    // A global constexpr closure can reach code generation without the
    // defining function ever being emitted.
    if (!rec.uncaptured.empty() && !tx.closureBindings.contains(rec.type)) {
        auto& bindings = tx.closureBindings[rec.type];
        for (auto& [name, binding] : rec.uncaptured)
            bindings.emplace(name, Translation::LexicalBinding{binding.type, binding.declared, none});
    }
    if (lambda.generic) {
        auto key = at;
        key.text = rec.type->name + "::operator()";
        auto choices = explicitArgs ? specialize(key, args, *explicitArgs, true) : specialize(key, args);
        return select(at, args, choices, {rec.type, none, true});
    }
    if (explicitArgs) fail(at, "expected a template lambda");
    if (args.size() != lambda.parameters.size()) fail(at, "wrong number of lambda arguments");
    auto& fn = ordinaryClosureCall(unit, rec, at);
    tx.synchronize();
    return tx.require(tx.functions.at(fn.name.text).front());
}

Function& ordinaryClosureCall(Unit& unit, Record& rec, const Token& at) {
    if (!rec.callOperators.empty()) return *rec.callOperators.front();
    auto& t = unit.types;
    auto& lambda = *rec.lambda;
    std::vector<Variable> params;
    std::vector<Ty> signature;
    if (!rec.fields.empty()) {
        Token name = at;
        name.text = "this";
        auto receiver = t.pointer(t.qualified(rec.type, !lambda.mutable_));
        params.push_back({name, receiver});
        signature.push_back(receiver);
    }
    for (auto& param : lambda.parameters) {
        signature.push_back(t.plain(param.type));
        params.push_back(param);
    }
    auto token = at;
    token.text = rec.type->name + "::operator()$" + std::to_string(rec.callOperators.size());
    Flags flags;
    flags.internal = rec.fields.empty();
    flags.placeholder = lambda.placeholder;
    auto& fn = unit.functions.emplace_back(token, t.function(lambda.result, signature), std::move(params),
                                           lambda.body, flags, rec.type);
    // As for generic lambdas, a constexpr-only invocation must not emit a VM function.
    fn.templateInstance = true;
    rec.callOperators.push_back(&fn);
    return fn;
}

Value Generator::callClosure(Value closure, E call, Value destination) {
    auto& rec = unit.record(closure.type);
    if (closure.type->readOnly && rec.lambda->mutable_)
        fail(call->token, "mutable lambda requires a non-const closure");
    bool explicitObject = explicitObjectLambda(*rec.lambda);
    std::vector<Value> args;
    if (explicitObject) args.push_back(closure);
    for (std::size_t i = 1; i < call->args.size(); ++i)
        args.push_back(callShape(call->args[i]));
    auto target = closureFunction(rec, args, call->token, call->args.front()->templateId());
    args.clear();
    if (explicitObject) {
        auto type = target.syntax->parameters[std::size_t(target.syntax->method())].type;
        if (type->tag == Tag::Record && closure.place) {
            auto dest = temporary(type, call->token);
            copy(dest, type, closure, call->token);
            closure = {type, dest};
        }
    }
    if (target.syntax->method()) args.push_back({t.pointer(closure.type), closure.id});
    if (explicitObject) args.push_back(closure);
    arguments(args, std::span(call->args).subspan(1), target.syntax->type);
    return invokeSelected(target, call->token, std::move(args), destination, false);
}

Value Generator::closurePointer(Value closure, Ty target, const Token& at) {
    auto& rec = unit.record(closure.type);
    if (explicitObjectLambda(*rec.lambda))
        fail(at, "cannot convert an explicit object lambda to a function pointer");
    if (!rec.fields.empty() || rec.lambda->captureDefault)
        fail(at, "cannot convert a capturing lambda to a function pointer");
    std::vector<Value> args;
    if (target) {
        for (auto param : target->sub->parameters)
            args.push_back(param->reference() ? Value{param->sub, none, true, param->tag == Tag::RReference}
                                              : Value{param, none});
    } else {
        if (rec.lambda->generic) fail(at, "generic lambda requires a target signature");
        args.resize(rec.lambda->parameters.size());
    }
    auto fn = tx.require(closureFunction(rec, args, at));
    if (fn.syntax->type->sub->undeduced()) tx.define(fn);
    if (!target) target = t.pointer(fn.syntax->type);
    if (fn.syntax->type != target->sub) fail(at, "lambda signature does not match function pointer");
    return {target, f.emit(block, {ir::Kind::function, ir::Type::pointer, fn.id})};
}

} // namespace advcc::cpp
