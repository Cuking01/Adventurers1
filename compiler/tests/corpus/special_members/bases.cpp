int order = 0;

struct Mark {
    int id;
    Mark(int n) : id(n) {}
    Mark(const Mark& source) : id(source.id) { order = order * 10 + id; }
};

struct Position {
    Mark x{1};
};

struct Timing {
    Mark tick{2};
};

struct Step : Position, Timing {
    Mark slots[2]{{3}, {4}};
    Step() = default;
    Step(const Step&) = default;
};

int main() {
    Step start;
    Step copy(start);
    if (copy.x.id != 1 || copy.tick.id != 2 || copy.slots[1].id != 4) return -1;
    return order;
}
