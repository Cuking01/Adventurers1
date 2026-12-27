#include <optional>
#include <utility>

int created, destroyed;
struct Pinned {
    int n;
    explicit Pinned(int v) : n(v) { ++created; }
    Pinned(const Pinned&) = delete;
    Pinned(Pinned&&) = delete;
    ~Pinned() { ++destroyed; }
};

struct Handle {
    int id;
    explicit Handle(int n) : id(n) {}
    Handle(const Handle&) = delete;
    Handle(Handle&& x) : id(x.id) { x.id = 0; }
};

int main() {
    {
        std::optional<int> a(5), b;
        auto convert = [](int i) { return Pinned(i); };
        auto x = a.transform(convert);
        auto y = b.transform(convert);
        if (x->n != 5 || y || created != 1 || destroyed != 0) return -1;
    }
    if (created != 1 || destroyed != 1) return -2;
    std::optional<Handle> handle(std::in_place, 19);
    int calls = 0;
    auto result = std::move(handle).or_else([&] {
        ++calls;
        return std::optional<Handle>(std::in_place, 5);
    });
    if (calls || !handle || handle->id || result->id != 19) return -3;
    auto n = std::move(result).and_then([](Handle h) { return std::optional<int>(h.id); });
    return *n + result->id;
}
