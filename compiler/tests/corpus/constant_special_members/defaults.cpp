struct Event {
    int code;
    constexpr Event(int x) : code(x) {}
    constexpr Event(const Event& other, int bias = 3) : Event(other.code + bias) {}
};
constexpr int run() {
    Event first{2};
    Event copy(first);
    Event direct(copy, 5);
    return copy.code * 10 + direct.code;
}
static_assert(run() == 60);
int main() {
    return run();
}
