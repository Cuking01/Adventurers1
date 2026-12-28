struct Policy {
    template <class T> static constexpr int score(T v) { return v + 1; }
    static constexpr int threshold = false ? score(3) : 8;
};
int main() {
    return Policy::threshold + Policy::score(2);
}
