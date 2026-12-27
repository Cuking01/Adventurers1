struct Pair { int a; int b; };

int main() {
    Pair p{5, 2};
    auto [old, count] = p;
    auto& [ref, times] = p;
    ref += 3;
    times *= 2;
    return old * 1000 + count * 100 + p.a * 10 + p.b;
}
