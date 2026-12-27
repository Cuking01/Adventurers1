namespace actor {
class Key {
    int code;
public:
    constexpr explicit Key(int x) : code(x) {}
    friend constexpr int read(const Key& k);
    friend int operator+(const Key& k, int bonus) { return k.code + bonus; }
    friend int operator+(int bonus, const Key& k) { return k.code + bonus * 2; }
};
constexpr int read(const Key& k) { return k.code; }
}
namespace unrelated {
int read(const actor::Key& k) { return -1; }
}
constexpr actor::Key k(6);
static_assert(read(k) == 6);
int main() {
    actor::Key other(5);
    return read(other) * 100 + (other + 1) * 10 + (2 + k);
}
