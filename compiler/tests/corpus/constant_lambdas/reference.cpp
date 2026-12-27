constexpr int raise() {
    int scores[3] = {4, 1, 2};
    auto best = [&slot = scores[0]]() -> int& { return slot; };
    int& first = best();
    first += 2;
    best() *= 5;
    return scores[0];
}
static_assert(raise() == 30);
int main() {
    return raise();
}
