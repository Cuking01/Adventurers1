#include "native_noexcept.hpp"
#include <expected>
#include <utility>

int calls, released, live;
struct Token {
    int id;
    explicit Token(int n) NATIVE_NOEXCEPT : id(n) { ++live; }
    Token(const Token&) = delete;
    Token(Token&& t) NATIVE_NOEXCEPT : id(t.id) {
        t.id = 0;
        ++live;
    }
    ~Token() {
        --live;
        released += id;
    }
};

int main() {
    {
        std::expected<Token, int> item(std::in_place, 7);
        auto kept = std::move(item).or_else([](int n) {
            ++calls;
            return std::expected<Token, bool>(std::in_place, n);
        });
        auto mapped = std::move(kept).transform_error([](bool) {
            ++calls;
            return 1;
        });
        if (calls || item->id || kept->id || mapped->id != 7) return -1;
        auto take = std::move(mapped).transform([](Token t) { return t.id; });
        if (mapped->id || *take != 7 || released != 7) return -2;
    }
    if (live) return -3;
    {
        std::expected<int, Token> failed(std::unexpect, 4);
        auto skipped = std::move(failed).and_then([](int) {
            ++calls;
            return std::expected<void, Token>();
        });
        auto mapped = std::move(skipped).transform([] {
            ++calls;
            return 3;
        });
        if (calls || failed.error().id || skipped.error().id || mapped.error().id != 4) return -4;
        auto score = std::move(mapped).or_else([](Token t) {
            ++calls;
            return std::expected<int, bool>(t.id * 2);
        });
        if (calls != 1 || *score != 8 || mapped.error().id) return -5;
    }
    return live ? -6 : released;
}
