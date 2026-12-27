struct Gate {
    int calls;
    bool enabled;
    constexpr explicit operator bool() {
        ++calls;
        return enabled;
    }
};
constexpr int count() {
    Gate yes{0, true}, no{0, false};
    if (no && yes) return -1;
    if (!(yes || no)) return -2;
    int chosen = !no ? 5 : 3;
    return 100 * yes.calls + 10 * no.calls + chosen;
}
static_assert(count() == 125);
int main() {
    return count();
}
