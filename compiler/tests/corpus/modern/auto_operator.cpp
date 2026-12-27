struct Total {
    int n;
    constexpr int operator+(auto amount) const { return n + amount; }
    Total& operator=(auto amount) {
        n = amount;
        return *this;
    }
};
static_assert(Total{5} + 2 == 7);
int main() {
    Total t{0};
    t = 4;
    return t + 9;
}
