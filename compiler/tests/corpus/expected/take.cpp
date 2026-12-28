#include "native_noexcept.hpp"
#include <expected>
#include <utility>

int live, released;
struct Payload {
    int key;
    explicit Payload(int n) NATIVE_NOEXCEPT : key(n) { ++live; }
    Payload(const Payload&) = delete;
    Payload(Payload&& other) NATIVE_NOEXCEPT : key(other.key) {
        ++live;
        other.key = 0;
    }
    ~Payload() {
        --live;
        released += key;
    }
};

int main() {
    {
        std::expected<Payload, int> success(std::in_place, 7);
        std::expected<Payload, int> missing(std::unexpect, 2);
        Payload backup(9);
        auto first = std::move(success).value_or(std::move(backup));
        if (!success || success->key || backup.key != 9 || first.key != 7) return -1;
        auto second = std::move(missing).value_or(std::move(backup));
        if (backup.key || second.key != 9 || missing) return -2;
        success.emplace(8);
        auto third = std::move(success).value();
        if (success->key || third.key != 8) return -3;
        success.emplace(6);
        auto fourth = *std::move(success);
        if (success->key || fourth.key != 6 || released) return -4;
    }
    if (live || released != 30) return -5;
    {
        std::unexpected<Payload> reason(std::in_place, 3);
        std::expected<int, Payload> a(std::move(reason));
        std::expected<void, Payload> b(std::unexpect, 8);
        Payload fallback(2);
        auto first = std::move(a).error_or(std::move(fallback));
        if (a || a.error().key || first.key != 3 || fallback.key != 2) return -6;
        auto second = std::move(b).error();
        if (b || b.error().key || second.key != 8) return -7;
        b.emplace();
        auto third = std::move(b).error_or(std::move(fallback));
        if (!b || fallback.key || third.key != 2) return -8;
    }
    return live ? -9 : released;
}
