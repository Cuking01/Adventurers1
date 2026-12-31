#include <expected>
#include <optional>
#include <type_traits>

struct Info { int status; double hp; };
enum class Code { dead, hidden };
int destroyed;
struct Token {
    int id;
    explicit Token(int n) : id(n) {}
    ~Token() { destroyed = 10 * destroyed + id; }
};
using Row = std::expected<Info, Code>;
using Watch = std::expected<Info, Token>;
using Maybe = std::optional<Row>;
static_assert(std::is_trivially_destructible_v<Row>);
static_assert(std::is_trivially_destructible_v<Maybe>);
static_assert(std::is_trivially_destructible_v<std::expected<void, Code>>);
static_assert(!std::is_trivially_destructible_v<std::optional<Token>>);
static_assert(!std::is_trivially_destructible_v<Watch>);
static_assert(!std::is_trivially_destructible_v<std::expected<Token, Code>>);
static_assert(!std::is_trivially_destructible_v<std::expected<void, Token>>);
static_assert(!std::is_trivially_destructible_v<std::optional<Watch>>);
#ifdef __ADVCC__
static_assert(sizeof(Row) == 3 && sizeof(Maybe) == 4);
#endif

int main() {
    {
        std::optional<Watch> old(std::in_place, std::unexpect, 1);
        old.reset();
        if (destroyed != 1) return -1;
        old.emplace(std::unexpect, 2);
        if (!old || *old || old->error().id != 2) return -2;
        std::expected<void, Token> denied(std::unexpect, 3);
        std::expected<Token, Code> tracked(std::in_place, 4);
        std::optional<int> n(5);
        n.reset();
        if (n || destroyed != 1) return -3;
    }
    if (destroyed != 1432) return -4;
    Maybe row(std::in_place, Info{1, 50});
    return (*row)->status == 1 ? destroyed : -5;
}
