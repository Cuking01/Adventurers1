#include <initializer_list>
#include <variant>

struct Orders {
    int leader;
    std::initializer_list<int> slots;
};
constexpr Orders opening{1, {2, 4}};
struct Board {
    template <class T> struct Entry;
};
template <class T> struct Board::Entry {
    int id;
    T value;
};
using Slot = Board::Entry<int>;

struct Ready {
    int boost;
};
struct Waiting {};
struct Open {
    int bonus;
};
struct Guarded {};
struct Weight {
    int operator()(Ready actor, Open target) const { return actor.boost + target.bonus; }
    int operator()(Ready actor, Guarded) const { return actor.boost; }
    template <class T> int operator()(Waiting, T) const { return 0; }
};

int active = 0;
struct Scan {
    Slot slots[3];
    Scan(int n)
        : slots{{opening.leader, n}, {*opening.slots.begin(), n + 1}, {opening.slots.begin()[1], n + 2}} {
        ++active;
    }
    ~Scan() { --active; }
};
using Slots = Slot[3];
const Slots& read(const Scan& scan) {
    return scan.slots;
}

int decide(int n) {
    static int last = -1;
    static int turn = 0;
    if (active) return -1;
    int best = -1;
    int score = -1;
    for (const auto& slot : read(Scan(n))) {
        if (active != 1) return -2;
        std::variant<Waiting, Ready> actor;
        if (slot.id != last) actor = Ready{slot.value};
        std::variant<Guarded, Open> target;
        if (slot.id == (turn + 1)) target = Open{4};
        const int current = std::visit<int>(Weight{}, actor, target);
        if (current > score) {
            best = slot.id;
            score = current;
        }
    }
    ++turn;
    last = best;
    return best * 100 + score;
}
