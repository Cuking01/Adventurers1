int trace;
struct Skill {
    int cost;
    ~Skill() { trace = trace * 10 + cost; }
};
int run() {
    Skill all[]{{1}, {3}, {7}};
    for (auto item : all) {
        if (item.cost >= 3) goto enough;
    }
    return -1;
enough:
    return trace;
}
int main() {
    int early = run();
    return early * 100000 + trace;
}
