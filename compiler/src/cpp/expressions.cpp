#include "numeric.hpp"
#include "parser.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
int precedence(std::string_view op) {
    if (op == ",") return 1;
    if (op == "=" || op == "+=" || op == "-=" || op == "*=" || op == "/=" || op == "%=" || op == "&=" ||
        op == "|=" || op == "^=" || op == "<<=" || op == ">>=")
        return 2;
    if (op == "?") return 3;
    if (op == "||") return 4;
    if (op == "&&") return 5;
    if (op == "|") return 6;
    if (op == "^") return 7;
    if (op == "&") return 8;
    if (op == "==" || op == "!=") return 9;
    if (op == "<" || op == "<=" || op == ">" || op == ">=") return 10;
    if (op == "<=>") return 11;
    if (op == "<<" || op == ">>") return 12;
    if (op == "+" || op == "-") return 13;
    if (op == "*" || op == "/" || op == "%") return 14;
    if (op == ".*" || op == "->*") return 15;
    return 0;
}

// The generated scopes for initialization, each test and the body can be
// distinct for destruction purposes. They still share this name restriction.
void checkControlScope(S control) {
    if (control->variables.empty() && (!control->init || control->init->variables.empty())) return;
    std::set<std::string_view> header;
    auto inspect = [&](S statement, bool add) {
        auto name = [&](const Token& token) {
            if (add ? !header.insert(token.text).second : header.contains(token.text))
                fail(token, "redeclaration of '" + token.text + "'");
        };
        for (const auto& var : statement->variables) {
            if (var.bindings.empty()) name(var.name);
            for (const auto& binding : var.bindings)
                name(binding);
        }
    };
    if (control->init) inspect(control->init, true);
    inspect(control, true);
    auto immediate = [&](S s) {
        while (s->kind == Stmt::case_ || s->kind == Stmt::label)
            s = s->body.front();
        if (s->kind == Stmt::declarations) inspect(s, false);
    };
    for (auto body : control->body) {
        if (body->kind == Stmt::block) {
            for (auto child : body->body)
                immediate(child);
        } else
            immediate(body);
    }
}

// A jump may leave active initializations but cannot bypass one. Number
// their regions in preorder, so ancestry is an interval test even for a
// function with many consecutive declarations and backward jumps.
class Labels {
    struct Region {
        Index parent;
        S point;
        bool after;
        Index end = none;
    };
    std::vector<Region> regions;
    Index current{};
    std::map<std::string_view, Index> labels;
    std::vector<std::pair<S, Index>> jumps;

    void enter(S point, bool after = false) {
        regions.push_back({current, point, after});
        current = Index(regions.size() - 1);
    }
    void leave(Index outer) {
        while (current != outer) {
            regions[current].end = Index(regions.size());
            current = regions[current].parent;
        }
    }
    static bool protects(S s) {
        if (!s) return false;
        for (auto& var : s->variables) {
            auto type = var.type;
            // Static object addresses are available before initialization.
            // A static reference, however, needs the result of a load.
            if (var.flags.internal && !type->reference() && !type->undeduced() && !type->needsLookup() &&
                var.bindings.empty())
                continue;
            // Accept vacuous scalar declarations, including arrays of
            // scalars. Treat class construction conservatively.
            while (type->tag == Tag::Array)
                type = type->sub;
            if (var.init || !(type->numeric() || type->pointer() || type->tag == Tag::Enum)) return true;
        }
        return false;
    }
    void visit(S s, bool limited) {
        if (s->kind == Stmt::goto_) {
            jumps.emplace_back(s, current);
            return;
        }
        if (s->kind == Stmt::label || s->kind == Stmt::case_) {
            if (s->kind == Stmt::label) {
                if (!labels.emplace(s->token.text, current).second)
                    fail(s->token, "duplicate label '" + s->token.text + "'");
            } else if (limited) {
                fail(s->token, "case label cannot enter a compile-time branch");
            }
            // A label does not introduce a scope. A declaration attached
            // directly to it is still live in the enclosing block.
            visit(s->body.front(), limited);
            return;
        }
        if (s->kind == Stmt::declarations) {
            if (protects(s)) enter(s, true);
            return;
        }
        if (s->body.empty()) return;
        auto outer = current;
        if (s->kind == Stmt::block) {
            for (auto child : s->body)
                visit(child, limited);
        } else {
            // Normal if arms share a header. A range-for body also depends
            // on the hidden range, both iterators and its current binding.
            bool separate = s->compileTime || s->ifConsteval;
            if (!separate && (s->kind == Stmt::range || protects(s->init) || protects(s)))
                enter(s->body.front());
            for (auto child : s->body) {
                auto header = current;
                if (separate) enter(child);
                visit(child, separate || (limited && s->kind != Stmt::switch_));
                leave(header);
            }
        }
        leave(outer);
    }

  public:
    void check(S body) {
        if (body->body.empty()) return;
        // The first statement sees all parameters and constructor setup.
        enter(body->body.front());
        visit(body, false);
        for (auto [jump, origin] : jumps) {
            auto it = labels.find(jump->token.text);
            if (it == labels.end()) fail(jump->token, "undefined label '" + jump->token.text + "'");
            auto target = it->second;
            auto& region = regions[target];
            if (origin < target || origin >= region.end)
                fail(jump->token, "jump to label '" + jump->token.text +
                                      "' crosses an initialization or enters a protected branch");
            jump->jumpRegion = target;
            if (region.after)
                region.point->jumpRegion = target;
            else
                region.point->entryRegion = target;
        }
    }
};
} // namespace

E Parser::expr(int minimum) {
    Depth guard(*this);
    auto first = pos;
    auto lhs = prefix();
    for (;;) {
        if (angle && (at(">") || at(">>"))) return lhs;
        int level = precedence(peek().text);
        if (level < minimum) return lhs;
        auto op = take();
        if (op.text == "?") {
            auto yes = expr();
            expect(":");
            auto no = expr(2);
            lhs = unit.make(Form::conditional, op, {lhs, yes, no});
        } else {
            auto rhs = expr(level == 2 ? level : level + 1);
            lhs = operatorExpression(Form::binary, op, {lhs, rhs}, first);
        }
    }
}

std::vector<E> Parser::arguments(std::string_view close) {
    std::vector<E> args;
    if (eat(close)) return args;
    do {
        std::string field;
        if (close == "}" && eat(".")) {
            field = identifier().text;
            expect("=");
        }
        if (field.empty() && expand(PackUse::argument, [&](Parser& item) { args.push_back(item.expr(2)); })) {
            if (!eat(",") || (close == "}" && at("}"))) break;
            continue;
        }
        auto arg = expr(2);
        if (!field.empty()) {
            arg = unit.make(Form::list, arg->token, {arg});
            arg->member = std::move(field);
        }
        args.push_back(arg);
        if (!eat(",")) break;
        if (close == "}" && at("}")) break;
    } while (true);
    expect(close);
    if (close == "}") {
        for (auto arg : args) {
            // A designator wraps its initializer for member lookup. The
            // actual conversion applies to the expression inside it.
            if (arg->form == Form::list && !arg->member.empty()) arg = arg->args.front();
            arg->listElement = true;
        }
    }
    return args;
}

E Parser::prefix() {
    Depth guard(*this);
    if (at("::") && (peek(1).text == "new" || peek(1).text == "delete")) take();
    if (at("new")) return allocation();
    if (at("delete")) {
        auto op = take();
        bool array = eat("[");
        if (array) expect("]");
        return unit.make(array ? Form::deleteArray : Form::deleteObject, op, {prefix()});
    }
    if (at("!") || at("~") || at("-") || at("+") || at("++") || at("--") || at("*") || at("&")) {
        auto first = pos;
        auto op = take();
        return operatorExpression(Form::unary, op, {prefix()}, first);
    }
    if (at("sizeof") && peek(1).text == "...") return packLength();
    if (at("sizeof") || at("alignof")) {
        auto op = take();
        auto form = op.text == "sizeof" ? Form::size : Form::align;
        if (at("(") && startsType(1, TypeUse::typeId)) {
            take();
            auto type = typeId();
            expect(")");
            unit.requireDefinition(type->reference() ? type->sub : type, op);
            return unit.make(form, op, {}, type);
        }
        if (form == Form::align) fail(op, "alignof expects a type");
        auto operand = prefix();
        requireOperand(operand, op);
        return unit.make(form, op, {operand});
    }
    if (at("(") && hasPacks())
        if (auto value = fold()) return postfix(value);
    if (at("(") && startsType(1, TypeUse::typeId)) {
        auto op = take();
        auto type = typeId();
        expect(")");
        unit.requireDefinition(type, op);
        return unit.make(type->tag == Tag::Record ? Form::construct : Form::convert, op, {prefix()}, type);
    }
    return postfix(nullptr);
}

// Filter the visible declarations before overload resolution. An integer
// cannot silently convert to a floating literal operator, and a later
// declaration cannot extend a using-declaration's saved overload set.
E Parser::userLiteral(Token value, std::string suffix) {
    value.text.resize(value.text.size() - suffix.size());
    const bool numeric = value.kind == TokenKind::number;
    auto category = value.kind == TokenKind::string ? LiteralKind::string : LiteralKind::character;
    if (numeric) {
        if (std::string_view("uUlL").contains(value.text.back()))
            fail(value, "cannot combine built-in and user-defined numeric suffixes");
        category = floatingSpelling(types, value) ? LiteralKind::floating : LiteralKind::integer;
    }
    LookupSet paths;
    auto name = resolveName("operator\"\"" + suffix, &paths);
    if (paths.empty()) paths.emplace(name, nullptr);
    auto matching = [&](LiteralKind kind) {
        LookupSet found;
        for (const auto& [path, window] : paths) {
            if (!unit.literalOperators.contains({path, kind})) continue;
            if (window) {
                if (kind == LiteralKind::digits) {
                    if (window->templates.empty()) continue;
                } else if (std::ranges::none_of(window->ordinary, [&](auto fn) {
                               return literalKind(fn->name, fn->parameters) == kind;
                           }))
                    continue;
            }
            found.emplace(path, window);
        }
        return found;
    };
    auto candidates = matching(category);
    if (numeric && candidates.empty()) {
        auto raw = matching(LiteralKind::raw);
        auto digits = matching(LiteralKind::digits);
        if (!raw.empty() && !digits.empty())
            fail(value, "raw literal operator conflicts with literal operator template");
        category = raw.empty() ? LiteralKind::digits : LiteralKind::raw;
        candidates = raw.empty() ? std::move(digits) : std::move(raw);
    }
    if (candidates.empty()) fail(value, "no matching literal operator '" + name + "'");
    const auto where = value.location;
    auto op = unit.make(Form::name, {TokenKind::identifier, candidates.begin()->first, where});
    op->lookup = &unit.lookups.emplace_back(std::move(candidates), std::string{});
    auto call = unit.make(Form::call, {TokenKind::symbol, "(", where}, {op});
    if (category == LiteralKind::digits) {
        if (value.text.size() > maxPackSize) fail(value, "parameter pack size limit exceeded");
        op->explicitTemplate = true;
        for (unsigned char c : value.text)
            op->arguments.emplace_back(types.character, Word(c));
        return call;
    }
    if (category == LiteralKind::raw) {
        value.kind = TokenKind::string;
        value.text = "\"" + value.text + "\"";
    } else if (category == LiteralKind::integer)
        value.text += 'U';
    auto arg = unit.make(Form::literal, std::move(value));
    call->args.push_back(arg);
    if (category == LiteralKind::string) {
        auto size = std::to_string(decodeLiteral(arg->token).size()) + "U";
        call->args.push_back(unit.make(Form::literal, {TokenKind::number, std::move(size), where}));
    }
    return call;
}

E Parser::primary() {
    if (at("typeid")) {
        auto op = take();
        expect("(");
        // Prefer a function type-id in typeid(int()) or typeid(int(T)).
        // A functional cast such as int(value) remains an expression.
        bool function =
            peek(1).text == "(" && startsType() && (peek(2).text == ")" || startsType(2, TypeUse::typeId));
        if (function || startsType(0, TypeUse::typeId)) {
            auto type = typeId();
            expect(")");
            // A member body is a complete-class context even though
            // the declaring class is still being laid out by the parser.
            if (!pattern && !discarded && !enclosingClass() && !type->needsLookup()) unit.typeInfo(type, op);
            return unit.make(Form::typeInfo, op, {}, type);
        }
        bool previous = std::exchange(angle, false);
        auto operand = expr();
        angle = previous;
        expect(")");
        requireOperand(operand, op);
        return unit.make(Form::typeInfo, op, {operand});
    }
    if (at("requires")) return requiresExpression();
    if (peek().text.starts_with("__"))
        if (auto query = typeTrait()) return query;
    if (at("[")) return lambda();
    if (eat("(")) {
        bool previous = std::exchange(angle, false);
        auto value = expr();
        angle = previous;
        expect(")");
        value->parenthesized = true;
        return value;
    }
    auto token = peek();
    if (at("static_cast") || at("reinterpret_cast") || at("const_cast")) {
        take();
        expect("<");
        Ty type = typeId();
        expect(">");
        expect("(");
        auto value = expr();
        expect(")");
        // Casting to a class value creates a prvalue. A reference cast
        // instead preserves the source object and changes its category.
        unit.requireDefinition(type, token);
        auto form = token.text == "static_cast" && type->tag == Tag::Record ? Form::construct : Form::convert;
        return unit.make(form, token, {value}, type);
    }
    if (at("{")) {
        take();
        return unit.make(Form::list, token, arguments("}"));
    }
    if (startsType(0, TypeUse::expression)) {
        auto type = specifier(true);
        if (discarded && eat("::")) {
            eat("template");
            auto member = unit.make(Form::name, qualifiedName());
            if (at("<") && memberArguments()) {
                member->explicitTemplate = true;
                member->arguments = templateArguments();
            }
            return member;
        }
        if (type->tag == Tag::Query && eat("::")) {
            eat("template");
            auto member = unit.make(Form::name, qualifiedName(), {}, type);
            if (at("<") && memberArguments()) {
                member->explicitTemplate = true;
                member->arguments = templateArguments();
            }
            return member;
        }
        if (at("::") && type->tag != Tag::Record && type->tag != Tag::Enum)
            rejectOperand(substituting, peek(), "expected a class or enum before '::'");
        if (eat("::")) {
            bool templateKeyword = eat("template");
            Ty conversion{};
            auto member = qualifiedName(&templateKeyword, &conversion);
            member.text = resolveName(type->name + "::" + member.text);
            auto expr = nameExpression(member, false, templateKeyword);
            if (conversion) expr->type = conversion;
            return expr;
        }
        // A typedef or a template parameter can name a reference.
        // The single-expression functional cast has C-style cast semantics.
        if (type->reference() && at("(")) {
            auto open = take();
            auto values = arguments(")");
            if (values.size() != 1) fail(open, "reference cast requires one expression");
            unit.requireDefinition(type, open);
            return unit.make(Form::convert, open, std::move(values), type);
        }
        if ((type->undeduced() && !type->deducedClass()) || type->tag == Tag::Function || type->reference())
            fail(token, "invalid construction type");
        auto open = take();
        if (open.text != "(" && open.text != "{") fail(open, "expected initializer after type");
        unit.requireDefinition(type, open);
        auto value = unit.make(Form::construct, open, arguments(open.text == "(" ? ")" : "}"), type);
        if (type->deducedClass()) value->definitionPoint = functionPoint();
        return value;
    }
    if (auto suffix = literalSuffix(token); !suffix.empty()) return userLiteral(take(), std::string(suffix));
    if (token.kind == TokenKind::number || token.kind == TokenKind::character ||
        token.kind == TokenKind::string || at("true") || at("false") || at("nullptr"))
        return unit.make(Form::literal, take());
    if (at("this")) return unit.make(Form::name, take());
    if (token.kind == TokenKind::identifier || at("::")) return identifierExpression();
    fail(token, "expected an expression, got '" + token.text + "'");
}

E Parser::nameExpression(Token name, bool global, bool templateKeyword) {
    auto value = unit.make(Form::name, std::move(name));
    for (auto scope = names.rbegin(); !global && scope != names.rend(); ++scope) {
        if (auto it = scope->locals.find(value->token.text); it != scope->locals.end()) {
            value->local = it->second;
            break;
        }
    }
    // Parse the explicitly disambiguated template-id even if this
    // substitution finds a non-template. The operand can then fail
    // substitution instead of parsing '<' as a comparison.
    if (!value->local && at("<") &&
        ((templateKeyword && !unit.variableTemplates.contains(value->token.text)) ||
         unit.hasFunctionTemplate(value->token.text) ||
         ((unit.memberTemplateNames.contains(value->token.text) ||
           unit.adlNames.contains(value->token.text)) &&
          memberArguments()))) {
        value->explicitTemplate = true;
        // For a unique declaration the target of an explicit non-type
        // argument is already known. An overload set still needs the
        // argument's own type before trying any candidate.
        auto found = unit.functionTemplates.find(value->token.text);
        const auto* expected = found != unit.functionTemplates.end() && found->second.size() == 1
                                   ? &found->second.front() : nullptr;
        value->arguments = templateArguments(expected);
    } else if (at("<") && unit.variableTemplates.contains(value->token.text)) {
        auto& pattern = unit.variableTemplates.at(value->token.text);
        auto args = templateArguments(&pattern);
        if (discarded) return value;
        value->pendingTemplate = &pattern;
        value->arguments = std::move(args);
        if (!pendingTypes(value->arguments)) resolveValueTemplate(unit, *value, substituting);
    }
    return value;
}

// The receiver may not have a concrete type until generation. Avoid
// treating ordinary comparisons on a data member as a template argument list.
bool Parser::memberArguments() {
    if (!at("<")) return false;
    int level = 1;
    for (std::size_t i = 1; peek(i).kind != TokenKind::end; ++i) {
        auto& op = peek(i).text;
        if (op == ";" || op == "}") break;
        if (op == "<")
            ++level;
        else if (op == ">")
            --level;
        else if (op == ">>")
            level -= 2;
        if (level < 0) return false;
        if (level == 0) {
            // A static member template can name a function value without
            // a call. None of these delimiters can begin the RHS of >.
            const auto& next = peek(i + 1).text;
            return next == "(" || next == ";" || next == ")" || next == "]" || next == "}" || next == "," ||
                   next == "?" || next == ":" || next == "==" || next == "!=" || next == "||" || next == "&&";
        }
    }
    return false;
}

// For a named object or pointer the declaration already tells us whether
// member access or sizeof needs a class body here. Waiting for lowering
// would incorrectly let a later definition or specialization affect it.
void Parser::requireOperand(E operand, const Token& op) {
    if (pattern || discarded) return; // dependent expressions are checked at instantiation
    bool indirect = op.text == "->";
    if (!indirect && operand->form == Form::unary && operand->token.text == "*") {
        indirect = true;
        operand = operand->args.front();
    }
    if (operand->form != Form::name) return;
    Ty type = nullptr;
    if (operand->local)
        type = operand->local->type;
    else if (!enclosingClass()) {
        for (auto it = unit.globals.rbegin(); it != unit.globals.rend(); ++it)
            if (it->name.text == operand->token.text) {
                type = it->type;
                break;
            }
    }
    if (!type) return;
    if (type->reference()) type = type->sub;
    if (indirect && type->pointer()) type = type->sub;
    if (op.text == "typeid" && !enclosingClass() && !type->undeduced() && !type->needsLookup())
        unit.typeInfo(type, op);
    unit.requireDefinition(type, op);
}

E Parser::postfix(E expanded) {
    // Keep the entire operand for dependent lookup. The token preceding
    // ++ may be merely a closing parenthesis or a member name.
    auto operand = pos;
    auto value = expanded ? expanded : primary();
    for (;;) {
        if (at("(")) {
            auto op = take();
            auto first = pos;
            auto args = arguments(")");
            if (value->form == Form::name && value->definitionPoint != value->adlPoint &&
                !dependent(first, pos))
                value->adlPoint = value->definitionPoint;
            args.insert(args.begin(), value);
            value = unit.make(Form::call, op, std::move(args));
        } else if (at("[")) {
            auto op = take();
            auto indices = arguments("]");
            indices.insert(indices.begin(), value);
            value = unit.make(Form::index, op, std::move(indices));
        } else if (at(".") || at("->")) {
            auto op = take();
            requireOperand(value, op);
            value = unit.make(Form::member, op, {value});
            if (eat("~")) {
                auto type = identifier();
                value->member = "~" + type.text;
                value->type = findType(type.text);
            } else {
                bool dependent = eat("template");
                value->member = qualifiedName(nullptr, &value->type).text;
                if (dependent || memberArguments()) {
                    value->explicitTemplate = true;
                    value->arguments = templateArguments();
                }
            }
        } else if (at("++") || at("--")) {
            value = operatorExpression(Form::postfix, take(), {value}, operand);
            if (expanded) value->adlPoint = unit.history.point;
        } else
            return value;
    }
}

// Leave the delimiter in place inside a control header. The same declaration
// can be an init-statement, a condition, or a range binding depending on it.
S Parser::simple(bool terminate) {
    if (startsDeclaration(!terminate)) return declarations(false, terminate);
    auto s = unit.make(Stmt::expression, peek());
    if (!at(";")) s->expr = expr();
    if (terminate) expect(";");
    return s;
}

void Parser::condition(S control, S clause) {
    if (clause->kind == Stmt::expression) {
        if (!clause->expr && control->token.text != "for") fail(clause->token, "expected condition");
        control->expr = clause->expr;
        return;
    }
    if (clause->variables.size() != 1) fail(clause->token, "expected a single condition variable");
    const auto& var = clause->variables.front();
    if (!var.init || (var.init->form == Form::list && var.init->token.text == "("))
        fail(var.name, "condition variable requires '=' or a braced initializer");
    if (!var.bindings.empty() || var.type->tag == Tag::Array || var.flags.internal || var.flags.external ||
        var.flags.inlined)
        fail(var.name, "invalid condition declaration");
    control->expr = unit.make(Form::name, var.name);
    control->variables = std::move(clause->variables);
}

S Parser::compound() {
    Scope scope(*this);
    auto s = unit.make(Stmt::block, expect("{"));
    while (!eat("}")) {
        if (end()) fail(s->token, "unterminated block");
        s->body.push_back(statement(true));
    }
    return s;
}

S Parser::functionBody() {
    auto before = labelCount;
    auto body = compound();
    if (labelCount != before) Labels{}.check(body);
    return body;
}

S Parser::assertion() {
    auto s = unit.make(Stmt::assertion, expect("static_assert"));
    expect("(");
    s->expr = expr(2);
    if (eat(",")) {
        if (peek().kind != TokenKind::string || !literalSuffix(peek()).empty())
            fail(peek(), "static_assert expects a string message");
        s->update = unit.make(Form::literal, take());
    }
    expect(")");
    expect(";");
    return s;
}

S Parser::statement(bool blockItem) {
    Depth guard(*this);
    auto token = peek();
    auto substatement = [&](bool discard = false) {
        Scope scope(*this);
        auto saved = std::exchange(discarded, discarded || discard);
        auto result = statement();
        discarded = saved;
        return result;
    };
    if (at("{")) return compound();
    if (attributeStart() && peek(2).text == "fallthrough") {
        auto s = unit.make(Stmt::expression, token);
        s->fallthrough = attributes(true)->fallthrough;
        expect(";");
        if (!at("case") && !at("default")) fail(token, "fallthrough must precede a case or default label");
        return s;
    }
    if (at("static_assert")) return assertion();
    if (recordStart()) {
        auto name = pos + 1;
        auto outer = std::exchange(instance, nullptr);
        record();
        instance = outer;
        // Skip attributes between the class-key and its identifier.
        for (TemplateNesting attributes; name < pos && (attributes.groups || tokens[name].text == "[");
             ++name)
            attributes.accept(tokens[name].text);
        auto type = tokens[name + 1].text == ";" ? nullptr : findType(tokens[name].text);
        // A trailing declarator follows a replayed type name. Otherwise
        // record() already consumed the terminating semicolon.
        auto result = tokens[pos - 1].text == "}" ? declarations(false) : unit.make(Stmt::expression, token);
        result->classContext = type;
        return result;
    }
    if (enumStart() || at("using") || at("typedef")) {
        auto statement = unit.make(Stmt::expression, token);
        if (at("enum")) {
            if (enumeration(true)) return declarations(false);
        } else {
            // A typedef can also introduce a local class. A mere alias
            // of a forward declaration must not bind its static locals.
            bool definesClass = false;
            if (eat("typedef")) {
                definesClass = recordStart() || ((at("class") || at("struct")) && peek(1).text == "{");
                --pos;
            }
            statement->aliasType = alias(true);
            if (definesClass) statement->classContext = statement->aliasType;
        }
        return statement;
    }
    if (eat("return")) {
        auto s = unit.make(Stmt::ret, token);
        if (!at(";")) s->expr = expr();
        expect(";");
        return s;
    }
    if (eat("continue") || eat("break")) {
        expect(";");
        return unit.make(token.text == "break" ? Stmt::stop : Stmt::next, token);
    }
    auto labeledStatement = [&] {
        // Since C++23 a label just before '}' names a null statement.
        if (blockItem && at("}")) return unit.make(Stmt::expression, token);
        return statement(blockItem);
    };
    if (eat("case") || eat("default")) {
        ++labelCount;
        auto s = unit.make(Stmt::case_, token);
        if (token.text == "case") s->expr = expr(2);
        expect(":");
        s->body.push_back(labeledStatement());
        return s;
    }
    if (eat("goto")) {
        ++labelCount;
        auto s = unit.make(Stmt::goto_, identifier());
        expect(";");
        return s;
    }
    if (token.kind == TokenKind::identifier && peek(1).text == ":") {
        ++labelCount;
        auto s = unit.make(Stmt::label, identifier());
        expect(":");
        s->body.push_back(labeledStatement());
        return s;
    }
    if (eat("if") || eat("switch")) {
        Scope scope(*this);
        auto s = unit.make(token.text == "if" ? Stmt::test : Stmt::switch_, token);
        if (s->kind == Stmt::test && (at("consteval") || (at("!") && peek(1).text == "consteval"))) {
            bool inverted = eat("!");
            expect("consteval");
            s->ifConsteval = true;
            s->body.push_back(compound());
            if (eat("else"))
                s->body.push_back(statement());
            else
                s->body.push_back(unit.make(Stmt::block, token));
            if (inverted) std::swap(s->body[0], s->body[1]);
            return s;
        }
        if (s->kind == Stmt::test) s->compileTime = eat("constexpr");
        expect("(");
        auto clause = simple(false);
        if (eat(";")) {
            s->init = clause;
            clause = simple(false);
        }
        condition(s, clause);
        expect(")");
        // Template arguments are already bound here. Decide before
        // resolving aliases and array bounds in the two arms. Conditions
        // that still need local auto types are handled during lowering.
        if (!discarded && pattern && s->compileTime) {
            try {
                if (s->variables.empty()) {
                    auto value =
                        evaluateConstant(unit, s->expr, enclosingClass(), nullptr, types.boolean, true);
                    s->selectedBranch = castConstant(types, token, value, types.boolean).bits != 0;
                } else {
                    const auto& var = s->variables.front();
                    if (var.type->readOnly && var.type->integral()) {
                        auto value = evaluateConstant(unit, var.init, enclosingClass(), nullptr, var.type);
                        s->selectedBranch = castConstant(types, var.name, value, var.type).bits != 0;
                    }
                }
            } catch (const Error&) {
                // Retry with the enclosing function's type context during
                // lowering. That path must diagnose any remaining error.
            }
        }
        s->body.push_back(substatement(s->selectedBranch == false));
        if (s->kind == Stmt::test && eat("else")) s->body.push_back(substatement(s->selectedBranch == true));
        checkControlScope(s);
        return s;
    }
    if (eat("while") || eat("for")) {
        Scope scope(*this);
        auto s = unit.make(Stmt::loop, token);
        expect("(");
        auto clause = simple(false);
        if (token.text == "for" && eat(";")) {
            s->init = clause;
            clause = simple(false);
        }
        if (token.text == "for" && eat(":")) {
            if (clause->variables.size() != 1 || clause->variables.front().init)
                fail(token, "expected a range declaration");
            s->kind = Stmt::range;
            s->variables = std::move(clause->variables);
            s->expr = expr();
        } else {
            condition(s, clause);
            if (token.text == "for") {
                if (!s->init) fail(peek(), "expected ';' after for initializer");
                expect(";");
                if (!at(")")) s->update = expr();
            }
        }
        expect(")");
        s->body.push_back(substatement());
        checkControlScope(s);
        return s;
    }
    if (eat("do")) {
        auto s = unit.make(Stmt::doWhile, token);
        s->body.push_back(statement());
        expect("while");
        expect("(");
        s->expr = expr();
        expect(")");
        expect(";");
        return s;
    }
    return simple();
}
} // namespace advcc::cpp
