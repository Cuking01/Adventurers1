#include "native_noexcept.hpp"
#include <expected>

int values, errors, constructions, destructions;

struct Value {
    int id;
    explicit Value(int code) NATIVE_NOEXCEPT : id(code) {
        ++values;
        ++constructions;
    }
    Value(const Value& other) NATIVE_NOEXCEPT : id(other.id) {
        ++values;
        ++constructions;
    }
    Value& operator=(const Value& other) NATIVE_NOEXCEPT {
        id = other.id;
        return *this;
    }
    ~Value() {
        --values;
        ++destructions;
    }
};

struct Error {
    int id;
    explicit Error(int code) NATIVE_NOEXCEPT : id(code) {
        ++errors;
        ++constructions;
    }
    Error(const Error& other) NATIVE_NOEXCEPT : id(other.id) {
        ++errors;
        ++constructions;
    }
    Error& operator=(const Error& other) NATIVE_NOEXCEPT {
        id = other.id;
        return *this;
    }
    ~Error() {
        --errors;
        ++destructions;
    }
};

int main() {
    {
        using Result = std::expected<Value, Error>;
        const Result good(std::in_place, 7);
        const Result bad(std::unexpect, 4);
        if (values != 1 || errors != 1) return -1;
        Result active(good);
        if (values != 2 || errors != 1 || active->id != 7) return -2;
        active = bad;
        if (values != 1 || errors != 2 || active.error().id != 4) return -3;
        active = bad;
        if (errors != 2 || constructions != 4 || destructions != 1) return -4;
        active = good;
        if (values != 2 || errors != 1 || !active) return -5;
        active.emplace(6).id += 2;
        if (active->id != 8 || good->id != 7 || values != 2) return -6;
    }
    if (values || errors || constructions != destructions) return -7;
    return constructions;
}
