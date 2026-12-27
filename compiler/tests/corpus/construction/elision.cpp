int calls = 0;

struct Decision {
    int target;
    explicit Decision(int t) : target(t) { ++calls; }
    Decision(const Decision&) = delete;
};

Decision pick(int t) { return Decision(t + 1); }

int main() {
    Decision d = pick(5);
    return calls * 100 + d.target;
}
