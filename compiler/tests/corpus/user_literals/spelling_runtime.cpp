struct Code {
    int leading;
    int length;
};

int calls;
namespace units {
Code operator""_key(const char* text) {
    ++calls;
    int n = 0;
    while (text[n])
        ++n;
    return {text[0], n};
}
template <char First, char... Rest> constexpr Code make() {
    return {First, int(sizeof...(Rest)) + 1};
}
template <char... Digits> Code operator""_tag() {
    ++calls;
    return make<Digits...>();
}
} // namespace units
using units::operator""_key;
using units::operator""_tag;

int main() {
    auto longKey = 564321012345678901234567890_key;
    auto exponent = 1.34e+22_tag;
    auto prefix = (0X5'B_key).leading;
    auto sign = -(.65_tag).length;
    return calls * 10 + longKey.leading + longKey.length + exponent.leading + exponent.length + prefix + sign;
}
