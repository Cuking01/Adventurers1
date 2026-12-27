#include <string_view>

int main() {
    using View = std::string_view;
    View input = "000310000";
    View key = "0";
    for (unsigned pos = 0; pos <= 10; ++pos) {
        if (input.find(key, pos) != input.find('0', pos) || input.rfind(key, pos) != input.rfind('0', pos))
            return -1;
        if (input.find_first_of(key, pos) != input.find('0', pos)) return -2;
        if (input.find_last_of(key, pos) != input.rfind('0', pos)) return -3;
        if (input.find_first_not_of(key, pos) != input.find_first_not_of('0', pos)) return -4;
        if (input.find_last_not_of(key, pos) != input.find_last_not_of('0', pos)) return -5;
        if (input.find_first_not_of("", pos) != (pos < input.size() ? pos : input.npos)) return -6;
        if (input.find_last_not_of("", pos) != (pos < input.size() ? pos : input.size() - 1)) return -7;
    }
    View zeros = "0000";
    if (zeros.find_last_not_of('0') != zeros.npos || zeros.find_first_not_of("0") != zeros.npos) return -8;
    if (input.find_first_of(key, input.npos) != input.npos || input.find_last_of(key, input.npos) != 8)
        return -9;
    return input.find_first_not_of(key) * 10 + input.find_last_not_of(key);
}
