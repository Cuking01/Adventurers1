template <class... Tags> struct Event {
    template <class... Values> struct Score;
};
template <class... Labels> template <class... Args> struct Event<Labels...>::Score {
    static constexpr int value = int(sizeof...(Labels)) * 10 + int(sizeof...(Args));
};
static_assert(Event<>::Score<>::value == 0);
static_assert(Event<int, char>::Score<double, int, bool>::value == 23);
int main() {
    return Event<bool>::Score<>::value + Event<>::Score<char, char>::value;
}
