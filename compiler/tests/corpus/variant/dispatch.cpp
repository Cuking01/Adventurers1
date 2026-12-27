#include <variant>

struct Wait {
    int ticks;
};
struct Use {
    int ability;
    int target;
};
using Plan = std::variant<std::monostate, Wait, Use>;
#ifdef __ADVCC__
static_assert(sizeof(Plan) == 3);
#endif

struct Evaluate {
    int operator()(std::monostate) const { return 0; }
    int operator()(const Wait& w) const { return w.ticks; }
    int operator()(const Use& action) const { return action.ability * 10 + action.target; }
};

int evaluate(int slot) {
    Plan plan;
    if (slot < 0)
        plan = Wait{2};
    else if (slot < 5)
        plan = Use{3, slot};
    return std::visit(Evaluate{}, plan);
}

int main() {
    return evaluate(-1) + evaluate(3) + evaluate(6);
}
