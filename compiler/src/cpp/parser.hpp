#pragma once
#include "ast.hpp"

#include <functional>
#include <span>

namespace advcc::cpp {

// Bare auto strips top-level cv and decays arrays. References and pointer
// patterns retain the qualifications of their matched components.
Ty deduceAutoType(Types& types, Ty pattern, Ty actual, bool lvalue, const Token& at);

// Template argument matching is shared. Each execution context supplies
// its own unevaluated expression typing and optional declaration hook.
struct TypeContext {
    Unit& unit;
    std::function<Ty(E)> expressionType;
    std::function<void()> synchronize{};
    bool substituting{};
    Ty resolve(Ty type, const Token& at) const;
    void resolve(Expr& expression) const;
    void checkPlaceholder(const Flags& flags, Ty pattern, Ty result) const;
};

// Only invalid dependent types in an immediate substitution context
// remove a candidate. Parse errors and errors in the body remain fatal.
struct SubstitutionFailure : Error {
    using Error::Error;
};

[[noreturn]] inline void rejectOperand(bool substituting, const Token& token, std::string message) {
    if (substituting) throw SubstitutionFailure(token.location, std::move(message));
    fail(token, std::move(message));
}

// Scanners retain a template-id for later parsing. Inside ( ), [ ] and
// { }, commas, shifts and comparisons belong to the enclosed expression.
struct TemplateNesting {
    int angles{}, groups{};
    bool at(int level) const { return !groups && angles == level; }
    bool valid() const { return groups >= 0 && angles >= 0; }
    void accept(std::string_view op) {
        if (op == "(" || op == "[" || op == "{")
            ++groups;
        else if (op == ")" || op == "]" || op == "}")
            --groups;
        else if (!groups) {
            if (op == "<") ++angles;
            if (op == ">") --angles;
            if (op == ">>") angles -= 2;
        }
    }
};

class Parser {
    Unit& unit;
    Types& types;
    std::vector<Token> tokens;
    std::size_t pos{};
    std::size_t depth{};
    std::size_t labelCount{};
    Pattern* pattern{};
    Instance* instance{};
    bool angle{};
    bool substituting{};
    bool discarded{}; // parsing a discarded statement in a template specialization
    std::string space;
    std::vector<Names> names{1};
    struct Scope {
        Parser& parser;
        explicit Scope(Parser& p, Ty owner = nullptr) : parser(p) { p.names.emplace_back().owner = owner; }
        ~Scope() { parser.names.pop_back(); }
    };
    bool known(const std::string& name) const;
    std::size_t functionPoint() const {
        return !names.empty() && names.front().definitionPoint ? names.front().definitionPoint
                                                               : unit.history.point;
    }
    bool dependent(std::size_t first, std::size_t last) const;
    void completeNames(Record& owner);
    E operatorExpression(Form kind, Token op, std::vector<E> args, std::size_t first);
    std::string lexicalName(const std::string& name, LookupSet* functions, bool absolute) const;
    std::string resolveName(const std::string& name, LookupSet* functions = nullptr,
                            bool absolute = false) const;
    Ty findType(const std::string& name) const;
    Ty namedType(const Token& name) const;
    LocalBinding* declareLocal(const Token& name, Ty type);
    Ty declaredType(E expression);
    Ty resolveDeclaredType(Ty type, const Token& at) const;
    Literal templateValue(E expression) const;
    Ty enclosingClass() const;
    const Function* enclosingFunction() const;
    std::string templateName(const std::string& name) const;
    Token referenceName(LookupSet* functions = nullptr);
    E identifierExpression();
    Ty enumDefinition(bool local, Access typeAccess, bool inTypedef);
    bool enumeration(bool local = false, Access typeAccess = Access::public_);
    void usingEnum(bool local);
    void lambdaQualifiers(Lambda& lambda);
    bool abbreviatedTemplate() const;
    void templateHead(Pattern& decl);
    std::vector<Token> typeConstraint();
    void addRequirement(Pattern& decl, std::vector<Token> part);
    void constrainParameter(Pattern& decl, std::vector<Token> prefix);
    std::vector<Token> dependentValueType(const Pattern& decl);
    Token specializationName();
    enum class ExplicitForm { specialization, nestedSpecialization, instantiation, declaration };
    void explicitFunction(const Token& start, ExplicitForm form);
    void explicitInstantiation(const Token& start, bool declaration = false);
    struct Deduction;
    struct FunctionArguments {
        std::vector<TemplateArgument> arguments, afterPack;
    };
    static std::optional<FunctionArguments> deduceFunction(Unit& unit, const Pattern& pattern,
                                                           const std::vector<TemplateArgument>& arguments,
                                                           const std::vector<ArgumentType>& actual);
    static Instance bindings(Unit& unit, const Pattern& decl, const std::vector<TemplateArgument>& arguments,
                             bool substituting = false, std::span<const TemplateArgument> afterPack = {});
    static Instance& instantiateDeduced(Unit& unit, Pattern& decl, FunctionArguments args, bool substituting,
                                        bool deferRecord = false);
    bool guideStart() const;
    void guideDeclaration(Pattern guide);
    void instantiateGuide();
    void implicitGuides(Pattern& primary);
    void deducedInitializer(Variable& var);
    const Pattern& qualifiedClassTemplate(Pattern& decl, const Token& local, bool explicitOwner);
    void memberTemplateDefinition(Pattern outer, const Token& start);
    void replayMemberTemplate(const MemberTemplateDefinition& decl, Record& owner);
    void templateBody(const Token& start, bool record);
    void classTemplate(Pattern decl, const Token& start, bool explicitSpecialization,
                       std::vector<TemplateArgument> arguments);
    void templateFormals(Pattern& decl);
    void templateFormals(Pattern& decl, const std::map<std::string, std::string>& guideAliases);
    std::size_t memberQualifier(std::size_t first, std::size_t member) const;
    Record& functionTemplateOwner(Pattern& decl, std::size_t qualifier, std::size_t member);
    void functionTemplate(Pattern decl, bool outOfClass, const TemplateEnvironment* outer);
    std::optional<std::size_t> functionTemplateName();
    std::optional<std::size_t> constructorInitializers();
    bool genericLambda() const;
    void lambdaTemplate(Lambda& lambda);
    void instantiateLambda(Record& closure);
    void templateDeclaration(Record* owner = nullptr, Access visibility = Access::public_,
                             bool abbreviated = false, const MemberTemplateDefinition* outer = nullptr);
    bool memberArguments();
    void closeAngle();
    std::vector<TemplateArgument> templateArguments(const Pattern* expected = nullptr);
    TemplateArgument templateArgument(bool expectsTemplate = false, Ty expectedType = nullptr);
    const Pattern* templateReference(bool expectsTemplate);
    std::vector<TemplateArgument> boundArguments(const Token& name, std::vector<TemplateArgument> args);
    void bindParameters(const TemplateEnvironment& decl, const Instance& args);
    void chargeExpansion(const Token& at, std::size_t count);
    Packs pendingPacks; // named parameters become visible in the function scope
    enum class PackUse { argument, templateArgument, parameter, capture, base };
    const std::vector<std::string>* pack(std::string_view name) const;
    bool hasPacks() const;
    using Tokens = std::span<const Token>;
    bool templateOpen(Tokens sequence, std::size_t i) const;
    std::vector<std::size_t> unexpanded(Tokens pattern) const;
    std::optional<std::size_t> packSize(Tokens pattern) const;
    Parser substitute(Tokens pattern, std::size_t item, const Token* suffix = nullptr);
    bool expand(PackUse use, const std::function<void(Parser&)>& parse);
    E fold();
    E packLength();
    Pattern* findClassTemplate(const Token& name) const;
    Ty specializeClass(const Token& name);
    void valueTemplate(Pattern decl, std::size_t first);
    std::vector<std::vector<Token>> specializationArguments();
    static std::optional<Instance> partialMatch(Unit& unit, const Pattern& pattern, const Instance& args);
    void namespaceBlock();
    void checkNamespaces() const;
    struct Depth {
        Parser& parser;
        explicit Depth(Parser& p) : parser(p) {
            if (++p.depth > 256) fail(p.peek(), "excessive nesting");
        }
        ~Depth() { --parser.depth; }
    };

    const Token& peek(std::size_t n = 0) const {
        return pos + n < tokens.size() ? tokens[pos + n] : tokens.back();
    }
    bool at(std::string_view text) const { return peek().text == text; }
    bool end() const { return peek().kind == TokenKind::end; }
    Token take();
    bool eat(std::string_view text);
    Token expect(std::string_view text);
    Token identifier();
    Token qualifiedName(bool* templateKeyword = nullptr, Ty* conversion = nullptr);
    Token operatorName(Ty* conversion = nullptr);
    Token templateOperatorName();
    Ty conversionType();
    Access access(Access fallback);
    bool recordStart() const;
    bool enumStart() const;
    void record(Ty enclosing = nullptr, Access typeAccess = Access::public_);
    bool qualifiedSpecial(Flags spec);
    void specialMember(Record& owner, Flags spec);
    void friendDeclaration(Record& owner);
    Ty memberScope(const Token& name, std::optional<Scope>& scope);
    void member(Record& owner, Access visibility, std::vector<Variable*>* delayed = nullptr);
    void memberUsing(Record& owner, Access visibility);
    static Function* inheritConstructor(Unit& unit, Record& owner, Function* source, bool specialization);
    static void inheritConstructors(Unit& unit, Record& owner);

    struct Decl {
        Token name;
        Ty type = nullptr;
        std::vector<Variable> parameters;
        bool dependentResult{};
    };
    static Function* memberDeclaration(const Record& owner, const Decl& d, Special special, bool constant,
                                       RefQualifier ref);
    void specializeMember(Function& member, Decl d, Flags spec);
    LiteralKind literalKind(const Token& name, std::span<const Variable> parameters) const;
    void registerLiteral(const Token& name, LiteralKind kind);
    RefQualifier refQualifier();
    bool function(Decl d, Flags spec, Record* owner = nullptr, Special special = Special::ordinary);
    struct Layer {
        Tag tag;
        Token token;
        bool constant = false;
        Index count = 0;
        std::vector<Variable> parameters{};
        Ty owner{};
        RefQualifier ref = RefQualifier::none;
    };
    bool memberPointerStart(std::size_t offset = 0) const;

    enum class TypeUse { ordinary, expression, statement, controlHeader, typeId };
    bool startsType(std::size_t offset = 0, TypeUse use = TypeUse::ordinary) const;
    bool startsDeclaration(bool header) const;
    Ty specifier(bool deduction = false, Flags* declaration = nullptr);
    Ty typeId();
    Ty trailingReturnType(Flags* declaration = nullptr);
    bool attributeStart() const { return at("[") && peek(1).text == "["; }
    const Attributes* attributes(bool statement = false, bool member = false);
    Flags flags(bool* explicitSpecifier = nullptr);
    void skipParentheses();
    // Keep read<> distinct from read, even when both lists deduce all arguments.
    using ExplicitArguments = std::optional<std::vector<TemplateArgument>>;
    Decl declarator(Ty base, bool allowUnnamed = false, bool abstract = false,
                    ExplicitArguments* explicitArgs = nullptr);
    std::vector<Layer> layers(Token& name, bool allowUnnamed, bool abstract, ExplicitArguments* explicitArgs);
    Variable parameter();
    std::vector<Variable> parameters();
    E lambda();
    Ty alias(bool local = false, Access typeAccess = Access::public_);
    S declarations(bool global, bool terminate = true);
    void global();
    E initializer();

    E expr(int minPrecedence = 1);
    E prefix();
    E allocation();
    E primary();
    E typeTrait();
    struct ConstraintSplit {
        std::vector<std::size_t> joins;
        bool wrapped{}, disjunction{};
    };
    ConstraintSplit splitConstraint(Tokens sequence) const;
    std::vector<Token> constraintClause();
    bool trailingConstraint(const std::vector<Variable>& params);
    bool skipInactiveMember(Special special);
    Constraints normalize(const Pattern& decl, Tokens sequence);
    Constraints mapConcept(const Pattern& decl, const Pattern& target, Tokens sequence);
    void constrain(Pattern& decl, Tokens trailing);
    Parser constraintContext(Tokens sequence, bool dependent);
    bool constraint(Tokens sequence, bool dependent);
    bool returnConstraint(Ty type);
    E requiresExpression();
    bool requirements();
    E userLiteral(Token value, std::string suffix);
    void requireOperand(E operand, const Token& op);
    E nameExpression(Token name, bool global = false, bool templateKeyword = false);
    E postfix(E value);
    std::vector<E> arguments(std::string_view close);
    S statement(bool blockItem = false);
    S compound();
    S functionBody();
    S deferBody();
    S simple(bool terminate = true);
    void condition(S control, S clause);
    S assertion();

  public:
    Parser(Unit& unit, std::vector<Token> tokens)
        : unit(unit), types(unit.types), tokens(std::move(tokens)) {}
    void run();
    static bool completeBody(Unit& unit, const Function& fn);
    static void resolveValueTemplate(Unit& unit, Expr& expression, bool substituting);
    static Instance& instantiate(Unit& unit, Pattern& decl, std::vector<TemplateArgument> arguments,
                                 bool substituting = false, bool deferRecord = false);
    static std::string memberKey(Unit& unit, Ty owner, const Token& name);
    static Ty deduceClass(Unit& unit, E e, const std::vector<ArgumentType>& args);
    static Ty listType(Unit& unit, Ty element, const Token& at);
    static std::string patternName(Unit& unit, const Pattern& decl, const std::string& name);
    static Tokens listPattern(Unit& unit, const Pattern& decl, Tokens pattern, bool allowAlias = true);
    static std::vector<Function*> specialize(Unit& unit, const Token& name,
                                             const std::vector<TemplateArgument>& arguments,
                                             const std::vector<ArgumentType>& actual,
                                             const ImportedFunctions* visible = nullptr);
};

} // namespace advcc::cpp
