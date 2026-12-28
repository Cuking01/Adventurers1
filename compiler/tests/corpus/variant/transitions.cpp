#include <variant>

struct Ready {};
struct Casting {
    int left;
};
struct Cooling {
    int left;
};
struct Start {
    int duration;
};
struct Tick {
    int elapsed;
};
using State = std::variant<Ready, Casting, Cooling>;
using Event = std::variant<Start, Tick>;

struct Transition {
    State operator()(Ready, Start start) const { return Casting{start.duration}; }
    State operator()(Casting current, Tick tick) const {
        current.left -= tick.elapsed;
        if (current.left <= 0) return Cooling{3};
        return current;
    }
    State operator()(Cooling current, Tick tick) const {
        current.left -= tick.elapsed;
        if (current.left <= 0) return Ready{};
        return current;
    }
    // Starting while busy and ticking while ready have no effect.
    template <class S, class E> State operator()(S current, E) const { return current; }
};

int main() {
    State state;
    Event events[] = {Tick{1}, Start{4}, Start{9}, Tick{1}, Tick{3}, Start{1}, Tick{2}, Tick{1}};
    int result = 0;
    for (const auto& event : events) {
        state = std::visit(Transition{}, state, event);
        result = result * 3 + static_cast<int>(state.index());
    }
    if (!std::holds_alternative<Ready>(state)) return -1;
    return result;
}
