#include <array>
#include <iterator>
#include <algorithm>
#include <string_view>

int main() {
    std::array<std::string_view, 4> skills{"wind", "ice bolt", "ice", "arrow"};
    std::sort(skills.begin(), skills.end());
    if (skills[0] != "arrow" || skills[1] != "ice" || skills[2] != "ice bolt") return -1;
    auto key = skills[2];
    auto split = std::find(std::begin(key), std::end(key), ' ');
    if (std::size(key) != 8 || std::data(key) != key.data()) return -2;
    if (split == std::end(key)) return -3;
    if (std::cbegin(key) != key.begin() || std::cend(key) != key.end()) return -4;
    if (std::empty(key) || std::ssize(key) != 8) return -5;
    std::string_view suffix(&*split + 1, 4);
    if (suffix != "bolt") return -6;
    int sum = 0;
    for (char c : suffix) sum += c;
    return sum;
}
