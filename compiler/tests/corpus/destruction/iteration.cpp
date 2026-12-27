int events = 0;

struct Scope {
    int id;
    Scope(int n) : id(n) {}
    ~Scope() { events = events * 10 + id; }
};

int main() {
    for (int i = 1; i <= 3; ++i) {
        Scope outer(i);
        {
            Scope inner(i + 4);
            if (i == 1) continue;
            if (i == 2) break;
        }
        events = -1;
    }
    return events;
}
