#include <optional>
#include <utility>

int released, moved;

struct Handle {
    int id;
    explicit Handle(int key) : id(key) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) : id(other.id) {
        other.id = 0;
        ++moved;
    }
    Handle& operator=(Handle&& other) {
        released += id;
        id = other.id;
        other.id = 0;
        ++moved;
        return *this;
    }
    ~Handle() { released += id; }
};

int main() {
    {
        std::optional<Handle> a(std::in_place, 7);
        std::optional<Handle> b(std::move(a));
        if (!a || a->id || b->id != 7 || moved != 1) return -1;
        a.emplace(4);
        a = std::move(b);
        if (released != 4 || !b || b->id || a->id != 7 || moved != 2) return -2;
        std::optional<Handle> c;
        c = std::move(a);
        if (!a || a->id || c->id != 7 || moved != 3) return -3;
        c.reset();
        if (released != 11) return -4;
        c = Handle(8);
        if (released != 11 || c->id != 8) return -5;
    }
    return released;
}
