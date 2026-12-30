#include <type_traits>

template<class T> struct Gauge { T value; };
struct GaugeWithLimits : Gauge<int> {};

template<class T> struct Sample {
    T source;
    Sample(T value) : source(value) {}
};
struct Input : Sample<int> {
    Input() : Sample<int>(13) {}
};

int main() {
    GaugeWithLimits value{};
    value.value = 8;
    Gauge plain(value);
    Gauge braced{value};
    static_assert(std::is_same_v<decltype(plain), Gauge<int>>);
    static_assert(std::is_same_v<decltype(braced), Gauge<int>>);

    Input input;
    Sample direct(input);
    Sample list{input};
    static_assert(std::is_same_v<decltype(direct), Sample<Input>>);
    static_assert(std::is_same_v<decltype(list), Sample<Input>>);
    return plain.value + braced.value + direct.source.source + list.source.source;
}
