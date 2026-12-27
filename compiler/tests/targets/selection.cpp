#include <utility>

struct Rules {
protected:
    static constexpr int encode(int oldSlot, int newSlot) { return oldSlot * 10 + newSlot; }
};
struct Selector : private Rules {
    using Rules::encode;
};
constexpr auto encode = &Selector::encode;

struct Cursor {
    int slot = -1;
    int turn = 0;
};

int decide(int count) {
    if (count <= 0) return -1;
    static Cursor cursor;
    int next = count - 1 - cursor.turn++ % count;
    int old = std::exchange(cursor.slot, next);
    if (!std::in_range<unsigned>(old) || std::cmp_greater_equal(old, unsigned(count))) return -1;
    return encode(old, std::as_const(cursor).slot);
}
