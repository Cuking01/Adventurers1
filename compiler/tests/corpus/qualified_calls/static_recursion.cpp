struct Policy {
    template <class T> static constexpr int product(T v) { return v ? v * product(v - 1) : 1; }
};
constexpr int total = Policy::product(5);
int main() {
    return total + Policy::product(4);
}
