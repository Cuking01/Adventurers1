struct Base {
    int current = 7;
};

struct Extended : Base {
    int extra = 4;
};

int main() {
    Extended actor;
    Base snapshot = actor;
    Base& part = actor;
    part.current = 3;
    int mid = actor.current;
    part = snapshot;
    return snapshot.current * 1000 + mid * 100 + actor.current * 10 + actor.extra;
}
