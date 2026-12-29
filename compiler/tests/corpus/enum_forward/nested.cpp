struct Plan {
    enum class State;
    State state;
    enum class State { ready = 2, done };
    State advance() { return state == State::ready ? State::done : state; }
};

struct Queue {
    enum class Action : unsigned;
    Action next;
};
enum class Queue::Action : unsigned { attack = 14 };

int main() {
    Queue q{Queue::Action::attack};
    Plan p{Plan::State::ready};
    return int(q.next) * int(p.advance());
}
