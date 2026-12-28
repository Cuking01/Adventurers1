#include "native_noexcept.hpp"
#include <expected>
#include <utility>

int live;
struct Reason {
    int id;
    explicit Reason(int number) NATIVE_NOEXCEPT : id(number) { ++live; }
    Reason(const Reason&) = delete;
    Reason& operator=(const Reason&) = delete;
    Reason(Reason&& source) NATIVE_NOEXCEPT : id(source.id) {
        ++live;
        source.id = 0;
    }
    Reason& operator=(Reason&& source) NATIVE_NOEXCEPT {
        id = source.id;
        source.id = 0;
        return *this;
    }
    ~Reason() { --live; }
};

int main() {
    {
        std::expected<void, Reason> status;
        std::expected<void, Reason> fail(std::unexpect, 2);
        if (live != 1 || !status || fail) return -1;
        status = std::move(fail);
        if (status || fail || live != 2 || status.error().id != 2 || fail.error().id) return -2;
        auto old = std::move(status);
        if (old || live != 3 || old.error().id != 2) return -3;
        old.emplace();
        if (!old || live != 2) return -4;
        status = std::move(old);
        if (!status || live != 1) return -5;
    }
    return live;
}
