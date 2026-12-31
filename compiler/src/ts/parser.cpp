#include "syntax.hpp"

#include <algorithm>
#include <string_view>

namespace advcc::ts {
namespace {
unsigned precedence(std::string_view op) {
    if (op == "=" || op == "+=" || op == "-=" || op == "*=" || op == "/=" || op == "%=" || op == "&=" ||
        op == "|=" || op == "^=" || op == "<<=" || op == ">>=" || op == ">>>=" || logicalAssignment(op))
        return 1;
    if (op == "?") return 2;
    if (op == "||" || op == "??") return 3;
    if (op == "&&") return 4;
    if (op == "|") return 5;
    if (op == "^") return 6;
    if (op == "&") return 7;
    if (op == "==" || op == "!=" || op == "===" || op == "!==") return 8;
    if (op == "<" || op == ">" || op == "<=" || op == ">=" || op == "as" || op == "satisfies" ||
        op == "instanceof")
        return 9;
    if (op == "<<" || op == ">>" || op == ">>>") return 10;
    if (op == "+" || op == "-") return 11;
    if (op == "*" || op == "/" || op == "%") return 12;
    return 0;
}

class Parser {
    std::vector<Token> tokens;
    Module& module;
    std::size_t pos{};
    unsigned depth{};
    Parameters active;

    struct Guard {
        unsigned& level;
        explicit Guard(Parser& p) : level(p.depth) {
            if (++level > 96) fail(p.peek(), "syntax nesting limit exceeded");
        }
        ~Guard() { --level; }
    };

    const Token& peek() const { return tokens[pos]; }
    bool at(std::string_view s) const { return peek().text == s; }
    bool newline() const { return pos && tokens[pos - 1].location.line < peek().location.line; }
    bool eof() const { return peek().kind == TokenKind::end; }
    Token take() {
        if (eof()) fail(peek(), "unexpected end of source");
        return tokens[pos++];
    }
    bool accept(std::string_view s) {
        if (!at(s)) return false;
        take();
        return true;
    }
    void require(std::string_view s) {
        if (!accept(s)) fail(peek(), "expected '" + std::string(s) + "', got '" + peek().text + "'");
    }
    // Static member names may come from escaped strings in bracket access.
    // Ask for the standard library after decoding them, not by source text.
    void noteName(std::string_view key) {
        if (key == "Map" || key == "Set" || key == "sort" || key == "toSorted")
            module.needsCollections = true;
    }
    Token name() {
        if (peek().kind != TokenKind::identifier) fail(peek(), "expected identifier");
        noteName(peek().text);
        return take();
    }
    Visibility memberVisibility() {
        // A keyword followed by a colon or opening parenthesis can be
        // the property name itself (e.g. protected(): number).
        if (at("private") || at("protected") || at("public")) {
            auto kind = tokens[pos + 1].kind;
            if (kind == TokenKind::identifier || kind == TokenKind::string) {
                if (accept("private")) return Visibility::private_;
                if (accept("protected")) return Visibility::protected_;
                take();
            }
        }
        return Visibility::public_;
    }
    Token property() {
        if (peek().kind != TokenKind::string) return name();
        auto key = take();
        key.text = propertyText(decodeString(key));
        return key;
    }
    Token bindingName() {
        auto id = name();
        // Property names may use keywords, binding identifiers may not.
        static constexpr std::string_view reserved[] = {
            "break",  "case",     "catch",  "class",      "const",   "continue",  "debugger",   "default",
            "delete", "do",       "else",   "enum",       "export",  "extends",   "false",      "finally",
            "for",    "function", "if",     "implements", "import",  "in",        "instanceof", "interface",
            "let",    "new",      "null",   "package",    "private", "protected", "public",     "return",
            "static", "super",    "switch", "this",       "throw",   "true",      "try",        "typeof",
            "var",    "void",     "while",  "with",       "yield"};
        if (std::ranges::find(reserved, id.text) != std::end(reserved))
            fail(id, "reserved binding name '" + id.text + "'");
        return id;
    }
    void endStatement() {
        if (!accept(";") && !at("}") && !eof() && !newline()) fail(peek(), "expected ';' or line break");
    }
    void closeAngle() {
        if (!at(">") && peek().text.starts_with('>')) {
            tokens[pos].text.erase(0, 1);
            ++tokens[pos].location.column;
        } else
            require(">");
    }
    void generics() {
        if (!accept("<")) return;
        do {
            auto id = bindingName();
            if (std::ranges::any_of(active, [&](const auto& p) { return p.name.text == id.text; }))
                fail(id, "duplicate type parameter");
            TypeName bound, fallback;
            if (accept("extends")) bound = type();
            if (accept("=")) fallback = type();
            if (!fallback && !active.empty() && active.back().fallback)
                fail(id, "a required type parameter cannot follow one with a default");
            active.push_back({id, std::move(bound), std::move(fallback)});
        } while (accept(",") && !peek().text.starts_with('>'));
        closeAngle();
    }
    std::vector<TypeName> arguments() {
        require("<");
        std::vector<TypeName> args;
        do
            args.push_back(type());
        while (accept(",") && !peek().text.starts_with('>'));
        closeAngle();
        return args;
    }
    TypeName type() {
        auto first = typeAtom();
        if (!at("|")) return first;
        TypeName sum{peek(), {}};
        sum.args.push_back(std::move(first));
        while (accept("|"))
            sum.args.push_back(typeAtom());
        return sum;
    }
    TypeName typeAtom() {
        Guard guard(*this);
        auto readOnly = accept("readonly");
        TypeName t;
        if (at("keyof")) {
            t.name = take();
            t.name.text = "$keyof";
            t.args.push_back(typeAtom());
        } else if (at("[")) {
            t.name = take();
            t.name.text = "$tuple";
            if (!at("]")) {
                do
                    t.args.push_back(type());
                while (accept(",") && !at("]"));
            }
            require("]");
        } else if (at("{")) {
            t.name = peek();
            t.name.text = "$shape#" + std::to_string(module.records.size());
            record(false, true, t.name);
            for (auto& param : active)
                t.args.push_back(TypeName{param.name});
        } else if (accept("(")) {
            if (at(")") || at("...") ||
                (peek().kind == TokenKind::identifier &&
                 (tokens[pos + 1].text == ":" || tokens[pos + 1].text == "?"))) {
                if (!at(")")) {
                    do {
                        t.variadic = accept("...");
                        auto id = bindingName();
                        if (accept("?")) {
                            if (t.variadic) fail(id, "rest parameter cannot be optional");
                            if (t.minimum == none) t.minimum = Id(t.args.size());
                        } else if (t.minimum != none && !t.variadic)
                            fail(id, "required parameter after an optional parameter");
                        require(":");
                        t.args.push_back(type());
                        if (t.variadic && !at(")")) fail(id, "rest parameter must be last");
                    } while (accept(",") && !at(")"));
                }
                require(")");
                t.name = peek();
                require("=>");
                t.args.push_back(type());
            } else {
                t = type();
                require(")");
            }
        } else
            t.name = peek().kind == TokenKind::string ? take() : name();
        if (t.args.empty() && at("<")) t.args = arguments();
        for (unsigned n = 0; at("["); ++n) {
            if (n > 96) fail(peek(), "array nesting limit exceeded");
            Token array = take();
            array.text = "Array";
            TypeName nested{array, {}};
            nested.args.push_back(std::move(t));
            if (!accept("]")) {
                nested.name.text = "$index";
                if (peek().kind == TokenKind::number)
                    nested.args.push_back(TypeName{take()});
                else
                    nested.args.push_back(type());
                require("]");
            }
            t = std::move(nested);
        }
        if (readOnly) {
            if (t.name.text == "Array")
                t.name.text = "ReadonlyArray";
            else if (t.name.text == "$tuple")
                t.name.text = "$readonlyTuple";
            else
                fail(t.name, "readonly type modifier requires an array or tuple");
        }
        return t;
    }
    TypeName annotation() { return accept(":") ? type() : TypeName{}; }
    void returnType(Function& fn) {
        if (!accept(":")) return;
        if (peek().kind == TokenKind::identifier && tokens[pos + 1].text == "is") {
            auto subject = name();
            take();
            auto it = std::ranges::find_if(fn.params, [&](const auto& p) { return p.name.text == subject.text; });
            if (it == fn.params.end() || it->rest || it->optional || it->setup)
                fail(subject, "type predicate requires a named, required parameter");
            fn.guardIndex = Id(it - fn.params.begin());
            fn.predicateType = type();
        } else
            fn.annotation = type();
    }

    E expression(unsigned minimum = 1);
    bool startsArrow() const;
    bool genericCall() const;
    E closure(bool ordinary);
    E primary();
    void callArguments(const E& call) {
        if (!at(")")) {
            do {
                bool spread = accept("...");
                auto argument = expression();
                argument->spread = spread;
                call->args.push_back(std::move(argument));
            } while (accept(",") && !at(")"));
        }
        require(")");
    }
    E postfix();
    E postfixTail(E left);
    S declarations(bool forHeader = false);
    Token pattern(const S& owner, bool immutable);
    S forOf(S loop);
    S block();
    S statement();
    S single() {
        if (at("let") || at("const")) fail(peek(), "lexical declaration requires a block");
        return statement();
    }
    void function(bool exported, Token implicit = {});
    void exportDefault();
    void record(bool exported, bool shape, Token id = {});
    void parameters(Function& function);
    void constructor(Record& owner);
    void imports(bool forward = false);

  public:
    Parser(std::vector<Token> input, Module& target) : tokens(std::move(input)), module(target) {}
    void run() {
        while (!eof()) {
            if (accept("import")) {
                imports();
                continue;
            }
            bool exported = accept("export");
            if (exported && at("default")) {
                exportDefault();
                continue;
            }
            if (exported && (at("{") || (at("type") && tokens[pos + 1].text == "{"))) {
                imports(true);
                continue;
            }
            if (accept("function"))
                function(exported);
            else if (accept("interface"))
                record(exported, true);
            else if (accept("class"))
                record(exported, false);
            else if (accept("type")) {
                auto id = bindingName();
                generics();
                require("=");
                auto& alias = module.typeAliases.emplace_back(Alias{id, type(), &module, exported});
                alias.generics = std::exchange(active, {});
                if (module.types.contains(id.text) || !module.aliases.emplace(id.text, &alias).second)
                    fail(id, "duplicate type alias");
                endStatement();
            } else {
                if (exported && !at("const") && !at("let")) fail(peek(), "expected exported declaration");
                auto stmt = statement();
                stmt->forEachBinding([&](Variable& value) {
                    if (value.name.text.contains('#')) return;
                    module.declaredValues.emplace(value.name.text, &value);
                    if (exported && !module.exportedValues.emplace(value.name.text, &value).second)
                        fail(value.name, "duplicate exported value");
                });
                module.statements.push_back(std::move(stmt));
            }
        }
    }
};

E node(Form form, Token token, std::vector<E> args = {}) {
    auto e = std::make_shared<Expression>(form, std::move(token), std::move(args));
    for (const auto& arg : e->args)
        e->height = std::max(e->height, arg->height + 1);
    if (e->height > 128) fail(e->token, "expression nesting limit exceeded");
    return e;
}

void Parser::record(bool exported, bool shape, Token id) {
    auto& r = module.records.emplace_back();
    bool anonymous = !id.text.empty();
    r.name = !anonymous ? bindingName() : std::move(id);
    if (!anonymous) generics();
    r.generics = active;
    r.module = &module;
    r.exported = exported;
    r.isInterface = shape;
    if (module.aliases.contains(r.name.text) || !module.types.emplace(r.name.text, &r).second)
        fail(r.name, "duplicate type");
    if (accept("extends")) {
        do
            r.bases.push_back(typeAtom());
        while (shape && accept(","));
    }
    if (!shape && accept("implements")) {
        do
            r.contracts.push_back(typeAtom());
        while (accept(","));
    }
    require("{");
    while (!accept("}")) {
        if (accept(";")) continue;
        auto visibility = shape ? Visibility::public_ : memberVisibility();
        bool override_ = !shape && accept("override");
        bool readonly = accept("readonly");
        bool getter = at("get") && tokens[pos + 1].kind == TokenKind::identifier && accept("get");
        auto id = property();
        if (at("(")) {
            if (readonly) fail(id, "readonly is a field modifier");
            auto& fn = module.functions.emplace_back();
            fn.name = id;
            fn.module = &module;
            fn.pattern = !active.empty();
            fn.owner = &r;
            fn.override_ = override_;
            fn.visibility = visibility;
            fn.getter = getter;
            if (!shape && id.text == "constructor") {
                if (r.constructor || override_ || getter) fail(id, "invalid constructor");
                r.constructor = &fn;
                fn.constructor = true;
            } else {
                for (auto method : r.methods)
                    if (method->name.text == id.text) fail(id, "duplicate method");
                r.methods.push_back(&fn);
            }
            parameters(fn);
            if (getter && !fn.params.empty()) fail(id, "getter takes no parameters");
            if (!fn.constructor) returnType(fn);
            if (shape) {
                if (!fn.annotation && !fn.predicateType) fail(id, "interface method requires a return type");
                if (!accept(",")) endStatement();
            } else
                fn.body = block();
            continue;
        }
        if (override_ || getter) fail(id, "expected a method");
        bool optional = accept("?");
        auto t = annotation();
        E init;
        if (!shape && accept("=")) init = expression();
        if (!t && !init) fail(id, "field requires a type or initializer");
        if (std::ranges::any_of(r.fields, [&](const auto& field) { return field.name.text == id.text; }))
            fail(id, "duplicate field");
        r.fields.push_back({id, std::move(t), init, readonly});
        r.fields.back().optional = optional;
        r.fields.back().visibility = visibility;
        if (!shape || !accept(",")) endStatement();
    }
    if (!shape) constructor(r);
    if (!anonymous) active.clear();
}

E defaultValue(const Token& source, E fallback) {
    auto absent = source, equal = source, branch = source;
    absent.text = "undefined";
    equal.text = "===";
    branch.text = "?";
    auto test = node(Form::binary, equal, {node(Form::name, source), node(Form::missing, absent)});
    return node(Form::conditional, branch, {test, std::move(fallback), node(Form::name, source)});
}

void Parser::parameters(Function& fn) {
    require("(");
    bool optionalSeen = false;
    if (!at(")")) {
        do {
            auto start = pos;
            auto visibility = fn.constructor ? memberVisibility() : Visibility::public_;
            bool promoted = pos != start;
            bool readonly = fn.constructor && accept("readonly");
            bool rest = accept("...");
            if (rest && (promoted || readonly)) fail(peek(), "rest parameter cannot be a property");
            S unpack;
            if (at("[") || at("{")) {
                if (promoted || readonly || (fn.owner && fn.owner->isInterface))
                    fail(peek(), "parameter binding pattern requires a plain implementation parameter");
                unpack = std::make_shared<Statement>(Stmt::declaration, peek());
            }
            auto id = unpack ? pattern(unpack, false) : bindingName();
            bool optional = accept("?");
            if (rest && optional) fail(id, "rest parameter cannot be optional");
            if (optional && unpack) fail(id, "a parameter binding pattern cannot be optional");
            auto type = annotation();
            E fallback;
            if (accept("=")) {
                if (rest) fail(id, "rest parameter cannot have a default");
                if (optional) fail(id, "cannot combine an optional marker and a default");
                if (fn.owner && fn.owner->isInterface) fail(id, "an interface cannot initialize a parameter");
                fallback = expression();
                if (!type) {
                    type.name = id;
                    if (fallback->form == Form::string)
                        type.name.text = "string";
                    else if (fallback->form == Form::boolean)
                        type.name.text = "boolean";
                    else if (fallback->form == Form::number ||
                             (fallback->form == Form::unary && fallback->token.text == "-" &&
                              fallback->args[0]->form == Form::number))
                        type.name.text = "number";
                    else
                        fail(id, "nonliteral parameter default requires a type");
                }
            }
            if (!type && !fn.lambda) fail(id, "parameter requires a type");
            if (!type && optional) fail(id, "optional parameter requires a type");
            if (rest && !at(")")) fail(id, "rest parameter must be last");
            if (!optional && !fallback && optionalSeen && !rest)
                fail(id, "required parameter after an optional parameter");
            optionalSeen |= optional;
            fn.params.push_back({id, std::move(type), nullptr});
            fn.params.back().optional = optional;
            fn.params.back().rest = rest;
            if (promoted || readonly) {
                auto member = fn.params.back();
                member.promoted = true;
                member.immutable = readonly;
                member.visibility = visibility;
                member.value = node(Form::name, id);
                fn.owner->fields.push_back(std::move(member));
            }
            if (fallback || unpack) {
                // Keep one ABI input for a binding pattern. Its extracted
                // names become ordinary locals before the next parameter.
                auto& param = fn.params.back();
                param.name.text = "$parameter#" + std::to_string(fn.params.size());
                param.optional = bool(fallback);
                param.setup = unpack ? unpack : std::make_shared<Statement>(Stmt::declaration, id);
                auto value = fallback ? defaultValue(param.name, fallback) : node(Form::name, param.name);
                param.setup->var = {id, param.annotation, value};
            }
        } while (accept(",") && !at(")"));
    }
    require(")");
}

// Insert field initializers after super() in a derived class, before the
// user body in a base class. All right-hand sides use the normal checker.
void Parser::constructor(Record& r) {
    if (!r.constructor) {
        auto& fn = module.functions.emplace_back();
        r.constructor = &fn;
        fn.module = &module;
        fn.pattern = !active.empty();
        fn.owner = &r;
        fn.constructor = true;
        fn.name = r.name;
        fn.name.text = "constructor";
        fn.body = std::make_shared<Statement>(Stmt::block, r.name);
        if (!r.bases.empty()) {
            r.inheritConstructor = true;
            auto super = r.name;
            super.text = "super";
            auto call = std::make_shared<Statement>(Stmt::expression, super);
            call->expr = node(Form::call, super, {node(Form::name, super)});
            fn.body->list.push_back(call);
        }
    }
    auto& body = r.constructor->body->list;
    auto it = body.begin();
    if (!r.bases.empty()) {
        if (it == body.end() || (*it)->form != Stmt::expression || (*it)->expr->form != Form::call ||
            (*it)->expr->args.front()->form != Form::name || (*it)->expr->args.front()->token.text != "super")
            fail(r.constructor->name, "derived constructor must start with super()");
        ++it;
    }
    std::vector<S> initializers;
    // Match the TS ES2020 lowering: parameter properties are available
    // to every field initializer, regardless of constructor placement.
    for (bool promoted : {true, false}) {
        for (const auto& field : r.fields) {
            if (!field.value || field.promoted != promoted) continue;
            auto self = field.name;
            self.text = "this";
            auto equal = field.name;
            equal.text = "=";
            auto init = std::make_shared<Statement>(Stmt::expression, field.name);
            init->fieldInitializer = !promoted;
            auto target = node(Form::member, field.name, {node(Form::name, self)});
            init->expr = node(Form::assign, equal, {target, field.value});
            initializers.push_back(init);
        }
    }
    body.insert(it, initializers.begin(), initializers.end());
}

bool Parser::startsArrow() const {
    if (peek().kind == TokenKind::identifier) return tokens[pos + 1].text == "=>";
    if (!at("(")) return false;
    unsigned level = 1;
    bool parameters = tokens[pos + 1].text == ")";
    if (tokens[pos + 1].kind == TokenKind::identifier) {
        // Contextual callbacks can annotate only their result. A comma
        // separates parameters here (the language has no comma operator).
        // Avoid consuming the colon of a conditional like c ? (f) : g.
        auto& next = tokens[pos + 2].text;
        if (next == ",") parameters = true;
        if (next == ")" && pos) {
            auto& before = tokens[pos - 1].text;
            parameters = before == "(" || before == "," || before == "[" || before == "=" || before == "return";
        }
    }
    for (auto i = pos + 1; i + 1 < tokens.size(); ++i) {
        auto& token = tokens[i].text;
        if (token == "(")
            ++level;
        else if (token == ")" && --level == 0)
            return tokens[i + 1].text == "=>" ||
                   (tokens[i + 1].text == ":" &&
                    (parameters || (i + 3 < tokens.size() && tokens[i + 2].kind == TokenKind::identifier &&
                                    tokens[i + 3].text == "is")));
        else if (level == 1 && token == ":" && i >= 2 &&
                 (tokens[i - 2].text == "(" || tokens[i - 2].text == "," || tokens[i - 1].text == "}" ||
                  tokens[i - 1].text == "]" || tokens[i - 2].text == "..."))
            parameters = true;
    }
    return false;
}

E Parser::closure(bool ordinary) {
    auto atArrow = ordinary ? take() : peek();
    auto& fn = module.functions.emplace_back();
    fn.name = atArrow;
    fn.name.text = (ordinary ? "$function#" : "$arrow#") + std::to_string(module.functions.size());
    fn.module = &module;
    fn.lambda = true;
    fn.ordinary = ordinary;
    fn.pattern = !active.empty();
    if (ordinary && !at("(")) {
        fn.self.name = bindingName();
        fn.name.text += "." + fn.self.name.text;
    }
    if (ordinary || at("(")) {
        parameters(fn);
        returnType(fn);
    } else
        fn.params.push_back({bindingName(), {}, nullptr});
    if (!ordinary) {
        if (newline()) fail(peek(), "line break before arrow");
        require("=>");
    }
    if (ordinary || at("{"))
        fn.body = block();
    else {
        fn.body = std::make_shared<Statement>(Stmt::block, atArrow);
        auto result = std::make_shared<Statement>(Stmt::return_, atArrow);
        result->expr = expression();
        fn.body->list.push_back(std::move(result));
    }
    auto closure = node(Form::closure, atArrow);
    closure->callee = &fn;
    return closure;
}

E Parser::primary() {
    if (at("function")) return closure(true);
    if (startsArrow()) return closure(false);
    if (at("new")) {
        auto e = node(Form::construct, take());
        e->annotation.name = name();
        if (at("<")) e->annotation.args = arguments();
        require("(");
        callArguments(e);
        return e;
    }
    if (accept("(")) {
        E inner = expression();
        require(")");
        inner->grouped = true;
        return inner;
    }
    if (at("[")) {
        auto array = node(Form::array, take());
        if (!at("]")) {
            do {
                bool spread = accept("...");
                auto value = expression();
                value->spread = spread;
                array->args.push_back(std::move(value));
            } while (accept(",") && !at("]"));
        }
        require("]");
        return array;
    }
    if (at("{")) {
        auto object = node(Form::object, take());
        if (!at("}")) {
            do {
                if (at("...")) {
                    object->keys.push_back(take());
                    auto value = expression();
                    value->spread = true;
                    object->args.push_back(std::move(value));
                    continue;
                }
                auto key = property();
                object->keys.push_back(key);
                if (key.kind == TokenKind::string) {
                    require(":");
                    object->args.push_back(expression());
                } else
                    object->args.push_back(accept(":") ? expression() : node(Form::name, key));
            } while (accept(",") && !at("}"));
        }
        require("}");
        return object;
    }
    if (at("true") || at("false")) return node(Form::boolean, take());
    if (at("null")) return node(Form::missing, take());
    if (peek().kind == TokenKind::number) return node(Form::number, take());
    if (peek().kind == TokenKind::string) return node(Form::string, take());
    if (peek().kind == TokenKind::identifier) return node(Form::name, take());
    fail(peek(), "expected expression");
}

E Parser::postfix() {
    if (at("typeof")) {
        auto op = take();
        return node(Form::typeOf, op, {expression(13)});
    }
    if (at("+") || at("-") || at("!") || at("~") || at("++") || at("--")) {
        auto op = take();
        return node(Form::unary, op, {expression(13)});
    }
    return postfixTail(primary());
}

bool Parser::genericCall() const {
    if (!at("<")) return false;
    unsigned angle = 1, round = 0, brace = 0;
    for (auto i = pos + 1; i + 1 < tokens.size(); ++i) {
        auto text = std::string_view(tokens[i].text);
        if (text == "(") ++round;
        if (text == ")") {
            if (!round) return false;
            --round;
        }
        if (text == "{") ++brace;
        if (text == "}") {
            if (!brace) return false;
            --brace;
        }
        if ((text == ";" && !brace) || text == "&&" || text == "||" || text == "+" || text == "-" ||
            text == "==" || text == "===")
            return false;
        if (text == "<") ++angle;
        if (text == ">" || text == ">>" || text == ">>>") {
            if (angle <= text.size())
                return angle == text.size() && !round && !brace && tokens[i + 1].text == "(";
            angle -= unsigned(text.size());
        }
    }
    return false;
}

E Parser::postfixTail(E left) {
    for (unsigned i = 0;; ++i) {
        if (i > 96) fail(peek(), "postfix nesting limit exceeded");
        if (at("?.")) {
            Guard guard(*this);
            auto token = take();
            auto temp = node(Form::placeholder, token);
            auto body = at("(") || at("[") ? temp : node(Form::member, name(), {temp});
            return node(Form::optional, token, {left, temp, postfixTail(body)});
        } else if (!newline() && at("!")) {
            left = node(Form::nonnull, take(), {left});
        } else if (at("(") || genericCall()) {
            auto parameters = at("<") ? arguments() : std::vector<TypeName>{};
            auto call = node(Form::call, take(), {left});
            call->typeArguments = std::move(parameters);
            callArguments(call);
            left = std::move(call);
        } else if (accept(".")) {
            left = node(Form::member, name(), {left});
        } else if (at("[")) {
            auto token = take();
            auto key = expression();
            if (key->form == Form::string) {
                token.text = propertyText(decodeString(key->token));
                noteName(token.text);
                left = node(Form::member, token, {left});
            } else
                left = node(Form::index, token, {left, key});
            require("]");
        } else if (!newline() && (at("++") || at("--"))) {
            return node(Form::postfix, take(), {left});
        } else
            return left;
    }
}

E Parser::expression(unsigned minimum) {
    Guard guard(*this);
    E left = postfix();
    for (unsigned i = 0;; ++i) {
        auto prec = precedence(peek().text);
        if (prec < minimum) return left;
        if (i > 96) fail(peek(), "expression chain limit exceeded");
        Token op = take();
        if (op.text == "?") {
            auto yes = expression();
            require(":");
            left = node(Form::conditional, op, {left, yes, expression()});
        } else if (op.text == "as" || op.text == "satisfies") {
            left = node(Form::cast, op, {left});
            left->annotation = type();
        } else {
            auto right = expression(prec == 1 ? prec : prec + 1);
            auto mixed = [&](const E& child) {
                if (child->grouped || child->form != Form::binary) return false;
                auto logical = [](std::string_view name) { return name == "&&" || name == "||"; };
                return (op.text == "??" && logical(child->token.text)) ||
                       (logical(op.text) && child->token.text == "??");
            };
            if (mixed(left) || mixed(right)) fail(op, "parenthesize mixed nullish and logical operators");
            left = node(prec == 1 ? Form::assign : Form::binary, op, {left, right});
        }
    }
}

// Lower a binding pattern to ordinary declarations. A default value needs a
// separate hidden binding so a getter or indexed read is never repeated.
Token Parser::pattern(const S& owner, bool immutable) {
    if (!at("[") && !at("{")) return bindingName();
    Guard guard(*this);
    bool object = at("{");
    auto id = take();
    id.text = "$destructure#" + std::to_string(pos);
    owner->temporary = Statement::pattern;
    auto end = object ? "}" : "]";
    std::vector<std::string> extracted;
    for (unsigned i = 0; !at(end); ++i) {
        if (!object && accept(",")) continue;
        auto item = std::make_shared<Statement>(Stmt::declaration, peek());
        E access;
        Token target;
        if (object && at("...")) {
            auto key = take();
            target = bindingName();
            if (!at("}")) fail(peek(), "rest binding must be last");
            auto source = node(Form::name, id);
            source->spread = true;
            access = node(Form::object, key, {source});
            access->keys.push_back(key);
            access->excluded = std::move(extracted);
        } else if (object) {
            auto key = (peek().kind == TokenKind::identifier || peek().kind == TokenKind::string) &&
                               tokens[pos + 1].text == ":"
                           ? property()
                           : bindingName();
            extracted.push_back(key.text);
            target = accept(":") ? pattern(item, immutable) : key;
            access = node(Form::member, key, {node(Form::name, id)});
        } else {
            auto index = peek();
            index.kind = TokenKind::number;
            index.text = std::to_string(i);
            if (accept("...")) {
                target = bindingName();
                if (!at("]")) fail(peek(), "rest binding must be last");
                auto value = node(Form::name, id);
                value->spread = true;
                access = node(Form::array, target, {value});
                access->skip = i;
            } else {
                target = pattern(item, immutable);
                access = node(Form::index, target, {node(Form::name, id), node(Form::number, index)});
            }
        }
        if (accept("=")) {
            access->defaulted = true;
            auto temporary = target;
            temporary.text = "$default#" + std::to_string(pos);
            auto saved = std::make_shared<Statement>(Stmt::declaration, target);
            saved->temporary = Statement::savedDefault;
            saved->var = {temporary, {}, access, true};
            owner->list.push_back(std::move(saved));
            access = defaultValue(temporary, expression());
        }
        item->var = {target, {}, access, immutable};
        owner->list.push_back(std::move(item));
        if (!accept(",")) break;
    }
    require(end);
    return id;
}

S Parser::declarations(bool forHeader) {
    auto keyword = take();
    bool immutable = keyword.text == "const";
    std::vector<S> items;
    do {
        auto item = std::make_shared<Statement>(Stmt::declaration, items.empty() ? keyword : peek());
        auto id = pattern(item, immutable);
        item->var = {id, annotation(), nullptr, immutable};
        if (accept("=")) item->var.value = expression();
        items.push_back(std::move(item));
    } while (accept(","));
    if (forHeader && at("of")) {
        if (items.size() != 1) fail(peek(), "for-of requires a single binding or pattern");
        if (items.front()->var.value) fail(peek(), "for-of binding cannot have an initializer");
    } else {
        for (auto& item : items)
            if (!item->var.value) fail(item->var.name, "binding requires an initializer");
    }
    if (items.size() == 1) return std::move(items.front());
    auto group = std::make_shared<Statement>(Stmt::declarationList, keyword);
    group->list = std::move(items);
    return group;
}

// Translate for-of over an array or string into the ordinary checked indexing
// and loop paths. The handle is evaluated once, its length at each iteration.
S Parser::forOf(S loop) {
    auto token = [&](std::string text) {
        auto id = loop->token;
        id.text = std::move(text);
        return id;
    };
    auto iterator = loop->init;
    auto iterable = std::make_shared<Statement>(Stmt::declaration, loop->token);
    auto sequence = token("$for#sequence"), index = token("$for#index");
    iterable->var = {sequence, {}, expression(), true};
    require(")");
    loop->init = std::make_shared<Statement>(Stmt::declaration, loop->token);
    loop->init->var = {index, {}, node(Form::number, token("0"))};
    auto seq = node(Form::name, sequence);
    auto i = node(Form::name, index);
    auto len = node(Form::member, token("length"), {seq});
    loop->expr = node(Form::binary, token("<"), {i, len});
    loop->steps.push_back(node(Form::unary, token("++"), {i}));
    iterator->var.value = node(Form::index, token("["), {seq, i});
    loop->body = std::make_shared<Statement>(Stmt::block, loop->token);
    loop->body->list = {iterator, single()};
    auto result = std::make_shared<Statement>(Stmt::block, loop->token);
    result->forOfWrapper = true;
    result->list = {iterable, loop};
    return result;
}

S Parser::block() {
    auto s = std::make_shared<Statement>(Stmt::block, peek());
    require("{");
    while (!accept("}"))
        s->list.push_back(statement());
    return s;
}

S Parser::statement() {
    Guard guard(*this);
    if (peek().kind == TokenKind::identifier && tokens[pos + 1].text == ":") {
        auto label = bindingName();
        take();
        auto body = single();
        // A for-of becomes a cached iterable followed by a checked loop.
        // Continue targets the loop; it must not reevaluate the iterable.
        auto& target = body->forOfWrapper ? body->list.back() : body;
        if (std::ranges::find(target->labels, label.text, &Token::text) != target->labels.end())
            fail(label, "duplicate label");
        target->labels.push_back(std::move(label));
        return body;
    }
    if (at("function")) fail(peek(), "local function declarations require a const binding");
    if (at("{")) return block();
    if (at("let") || at("const")) {
        auto group = declarations();
        endStatement();
        return group;
    }
    auto s = std::make_shared<Statement>(Stmt::empty, peek());
    if (accept(";")) return s;
    if (accept("switch")) {
        s->form = Stmt::switch_;
        require("(");
        s->expr = expression();
        require(")");
        require("{");
        bool seenDefault = false;
        while (!accept("}")) {
            auto arm = std::make_shared<Statement>(Stmt::block, peek());
            if (accept("case"))
                arm->expr = expression();
            else {
                require("default");
                if (seenDefault) fail(arm->token, "duplicate default clause");
                seenDefault = true;
            }
            require(":");
            while (!at("case") && !at("default") && !at("}"))
                arm->list.push_back(statement());
            s->list.push_back(std::move(arm));
        }
        return s;
    } else if (accept("if") || accept("while")) {
        bool isIf = s->token.text == "if";
        s->form = isIf ? Stmt::if_ : Stmt::while_;
        require("(");
        s->expr = expression();
        require(")");
        s->body = single();
        if (isIf && accept("else")) s->alternate = single();
        return s;
    } else if (accept("do")) {
        s->form = Stmt::do_;
        s->body = single();
        require("while");
        require("(");
        s->expr = expression();
        require(")");
    } else if (accept("for")) {
        s->form = Stmt::for_;
        require("(");
        if (at("let") || at("const")) {
            s->init = declarations(true);
            if (accept("of")) return forOf(s);
        } else if (!at(";")) {
            s->init = std::make_shared<Statement>(Stmt::expression, peek());
            s->init->expr = expression();
        }
        require(";");
        if (!at(";")) s->expr = expression();
        require(";");
        if (!at(")")) {
            do {
                s->steps.push_back(expression());
            } while (accept(","));
        }
        require(")");
        s->body = single();
        return s;
    } else if (accept("return")) {
        s->form = Stmt::return_;
        if (!eof() && !at("}") && !at(";") && !newline()) s->expr = expression();
    } else if (accept("break") || accept("continue")) {
        s->form = s->token.text == "break" ? Stmt::break_ : Stmt::continue_;
        if (!newline() && peek().kind == TokenKind::identifier) s->destination = bindingName();
    } else {
        s->form = Stmt::expression;
        s->expr = expression();
    }
    endStatement();
    return s;
}

void Parser::function(bool exported, Token implicit) {
    auto& fn = module.functions.emplace_back();
    fn.module = &module;
    fn.exported = exported;
    fn.name = implicit.text.empty() ? bindingName() : implicit;
    if (!module.names.emplace(fn.name.text, &fn).second) fail(fn.name, "duplicate function");
    generics();
    fn.generics = active;
    fn.pattern = !active.empty();
    parameters(fn);
    returnType(fn);
    fn.body = block();
    active.clear();
}

void Parser::exportDefault() {
    auto key = take();
    auto local = key;
    local.text = "$default#";
    if (accept("function")) {
        auto index = module.functions.size();
        function(false, at("(") || at("<") ? local : Token{});
        local = module.functions[index].name;
    } else if (at("class") || at("interface")) {
        bool shape = take().text == "interface";
        auto index = module.records.size();
        bool unnamed = !shape && (at("{") || at("extends") || at("implements"));
        record(false, shape, unnamed ? local : Token{});
        local = module.records[index].name;
    } else {
        // A default expression captures its current result. In contrast
        // export {x as default} preserves the live binding.
        auto stmt = std::make_shared<Statement>(Stmt::declaration, key);
        stmt->var = {local, {}, expression(), true};
        endStatement();
        if (!module.exportedValues.emplace(key.text, &stmt->var).second)
            fail(key, "duplicate export 'default'");
        module.statements.push_back(std::move(stmt));
        return;
    }
    module.forwards.push_back({local, key, {}, false, true});
}

void Parser::imports(bool forward) {
    auto start = module.imports.size();
    bool typeOnly = accept("type");
    if (!forward && peek().kind == TokenKind::identifier) {
        auto alias = bindingName();
        auto id = alias;
        id.text = "default";
        module.imports.push_back({id, alias, {}, typeOnly, false});
        if (accept(",")) {
            if (typeOnly) fail(alias, "type-only default import cannot have named bindings");
            if (!at("{")) fail(peek(), "expected named import bindings");
        } else
            require("from");
    } else if (typeOnly && !at("{"))
        fail(peek(), "type-only import requires named bindings");
    if (accept("{")) {
        if (!at("}")) {
            do {
                bool marked = at("type") && tokens[pos + 1].kind == TokenKind::identifier &&
                              tokens[pos + 1].text != "as" && accept("type");
                if (marked && typeOnly) fail(peek(), "redundant type-only specifier");
                Token id = at("default") ? take() : bindingName();
                auto alias = accept("as") ? (forward && at("default") ? take() : bindingName()) : id;
                if (!forward && alias.text == "default") fail(alias, "default import requires a local name");
                module.imports.push_back({id, alias, {}, typeOnly || marked, forward});
            } while (accept(",") && !at("}"));
        }
        require("}");
        if (forward && !at("from")) {
            module.forwards.insert(module.forwards.end(), module.imports.begin() + start,
                                   module.imports.end());
            module.imports.resize(start);
            endStatement();
            return;
        }
        require("from");
    }
    if (peek().kind != TokenKind::string) fail(peek(), "expected module specifier");
    auto path = take();
    path.text = path.text.substr(1, path.text.size() - 2);
    if (path.text.empty()) fail(path, "empty module specifier");
    if (module.imports.size() == start) module.imports.push_back({{}, {}, {}, typeOnly, forward});
    for (auto i = start; i < module.imports.size(); ++i)
        module.imports[i].path = path;
    endStatement();
}

} // namespace

void parse(Module& module, const Source& source, const SourceLimits& limits) {
    Parser(lex(source, limits), module).run();
}
} // namespace advcc::ts
