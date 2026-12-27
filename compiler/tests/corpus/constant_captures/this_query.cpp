struct State {
    int n;
    constexpr int read() const {
        return [this] {
            auto score = [] { return sizeof(n) == sizeof(int) && sizeof(*this) == sizeof(State); };
            return score() ? n : -1;
        }();
    }
};
static_assert(State{5}.read() == 5);
int main() {
    return State{8}.read();
}
