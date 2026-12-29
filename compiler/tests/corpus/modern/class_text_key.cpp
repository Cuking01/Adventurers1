#include <type_traits>

template<unsigned N> struct Text {
    char data[N];
    constexpr Text(const char (&value)[N]) {
        for (unsigned i = 0; i < N; ++i) data[i] = value[i];
    }
    constexpr unsigned size() const { return N - 1; }
};
template<Text Name> struct Word {
    static constexpr int length() { return Name.size(); }
    static constexpr char first() { return Name.data[0]; }
};
template<Text Name> constexpr int length() { return Name.size(); }
template<Text Name> constexpr int width = Name.size();

static_assert(std::is_same_v<Word<"abc">, Word<Text{"abc"}>>);
static_assert(!std::is_same_v<Word<"ab">, Word<"abc">>);
static_assert(Word<"abc">::length() == 3);
static_assert(length<"">() == 0 && width<"abcd"> == 4);
int main() {
    return length<"value">() * Word<"name">::length() * 2 +
           Word<"c">::first() - Word<"a">::first();
}
