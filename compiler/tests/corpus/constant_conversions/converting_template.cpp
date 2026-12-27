struct Length {
    int size;
    template <class T> constexpr Length(const T& x) : size(x.length()) {}
};
struct Word {
    int n;
    constexpr int length() const { return n; }
};
constexpr int length(const Length& result) {
    return result.size;
}
constexpr Word word{13};
static_assert(length(word) == 13);
int main() {
    return length(word);
}
