constexpr int count(int ticks) {
    auto next = [remaining = ticks + 1]() mutable { return --remaining; };
    auto another = next;
    int first = next();
    int second = next();
    return first * 100 + second * 10 + another();
}
static_assert(count(4) == 434);
int main() {
    return count(5);
}
