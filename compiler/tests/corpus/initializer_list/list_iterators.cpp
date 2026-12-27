#include <initializer_list>
#include <iterator>

int main() {
    auto levels = {4, 2, 8};
    if (std::size(levels) != 3) return -1;
    if (std::begin(levels) != levels.begin() || std::end(levels) != levels.end()) return -2;
    return *std::begin(levels) * 10 + *(std::end(levels) - 1);
}
