#include <expected>

int made, destroyed;
struct Pinned {
    int n;
    explicit Pinned(int k) : n(k) { ++made; }
    Pinned(const Pinned&) = delete;
    Pinned(Pinned&&) = delete;
    ~Pinned() { ++destroyed; }
};

int main() {
    {
        std::expected<int, int> a(3), b(std::unexpect, 9);
        std::expected<void, int> c(std::unexpect, 5);
        auto convert = [](int n) { return Pinned(n + 1); };
        auto x = a.transform(convert);
        auto y = b.transform_error(convert);
        auto z = c.transform_error(convert);
        if (!x || y || z || x->n != 4 || y.error().n != 10 || z.error().n != 6) return -1;
        if (made != 3 || destroyed) return -2;
    }
    return made * 10 + destroyed;
}
