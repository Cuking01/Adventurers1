#include <type_traits>
struct Token {
    explicit Token(int);
    Token(int, double, int = 0);
    Token(double*) = delete;
    Token(const Token&) = delete;
    Token(Token&&);
};
struct Hide {
  private:
    Hide();
    explicit Hide(int);
};
struct Sealed {
    Sealed();

  private:
    ~Sealed();
};
struct Contract {
    virtual int get() const = 0;
};
struct Concrete : Contract {
    int get() const override { return 7; }
};
struct Ref {
    int& value;
};
struct Default {
    int number = 8;
};
struct Accept {
    template <class T> explicit Accept(T*);
};
struct Convert {
    explicit operator int() const;
};
static_assert(std::is_constructible_v<Token, int>);
static_assert(!std::is_convertible_v<int, Token>);
static_assert(std::is_constructible_v<Token, int, int>);
static_assert(std::is_constructible_v<Token, int, int, int>);
static_assert(!std::is_constructible_v<Token, int, double, int, int>);
static_assert(!std::is_constructible_v<Token, double*>);
static_assert(!std::is_copy_constructible_v<Token>);
static_assert(std::is_move_constructible_v<Token>);
static_assert(!std::is_default_constructible_v<Token>);
static_assert(!std::is_constructible_v<Hide, int>);
static_assert(!std::is_default_constructible_v<Hide>);
static_assert(!std::is_default_constructible_v<Sealed>);
static_assert(!std::is_default_constructible_v<Contract>);
static_assert(std::is_default_constructible_v<Concrete>);
static_assert(std::is_constructible_v<Contract&, Concrete&>);
static_assert(!std::is_default_constructible_v<Ref>);
static_assert(std::is_default_constructible_v<Default>);
static_assert(std::is_constructible_v<Accept, int*>);
static_assert(!std::is_constructible_v<Accept, int>);
static_assert(std::is_constructible_v<int, Convert>);
int main() {
    return Default{}.number;
}
