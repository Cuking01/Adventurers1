int order = 0;

struct Step {
    int value;
    Step(int v) : value(v) { order = order * 10 + v; }
};

struct Sequence {
    Step start;
    Step middle;
    Step finish{3};
    Sequence() : middle(2), start(1) {
        order = order * 10 + 4;
    }
};

int main() {
    Sequence s;
    return order * 1000 + s.start.value * 100 + s.middle.value * 10 + s.finish.value;
}
