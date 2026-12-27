#include <utility>
#include <variant>

struct Handle {
    int id;
    explicit Handle(int n) : id(n) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) : id(other.id) { other.id = 0; }
    Handle& operator=(Handle&& other) {
        id = other.id;
        other.id = 0;
        return *this;
    }
};

int main() {
    using Command = std::variant<Handle, int>;
    Command a(std::in_place_index<0>, 27);
    Command b(std::in_place_index<1>);
    if (std::get<1>(b) != 0) return -1;
    b = std::move(a);
    if (std::get<Handle>(a).id != 0) return -2;
    Command c = std::move(b);
    if (std::get<0>(b).id != 0) return -3;
    a = Handle(8);
    return std::get<0>(c).id + std::get<Handle>(a).id;
}
