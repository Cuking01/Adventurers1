int events = 0;
int record(int n) {
    events = events * 10 + n;
    return n;
}

struct Tracker {
    int phase;
    int target;
    int changes = 0;

    Tracker(int stage) : target(record(2)), phase(record(stage)) {}

    void observe(int id) {
        if (target != id) {
            target = id;
            ++changes;
        }
    }
    int value() const { return phase + changes * 10 + target * 100; }
};

Tracker tracker(1);
int after = record(3);

int main() {
    tracker.observe(2);
    tracker.observe(5);
    return events * 1000 + tracker.value() + after;
}
