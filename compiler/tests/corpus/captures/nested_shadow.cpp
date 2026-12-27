struct Locked {
    Locked() {}
    Locked(const Locked&) = delete;
};

int main() {
    Locked local, start;
    int base = 7;
    auto run = [=](int n) {
        int sum = 0;
        {
            int base = n;
            auto local = [=](int start) { return base + start; };
            sum += local(2);
        }
        auto local = [=, start = base + 1](int n) { return n + start; };
        return local(sum) * base;
    };
    base = 1;
    return run(3);
}
