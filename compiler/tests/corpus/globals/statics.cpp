int seed = 9;
int& first() { return seed; }
auto increment() {
    static decltype(auto) alias = first();
    static auto* p = &alias;
    return ++*p;
}
int main() {
    int n = increment();
    return n * 100 + increment();
}
