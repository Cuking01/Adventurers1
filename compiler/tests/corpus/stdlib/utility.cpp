#include <utility>

int main() {
    std::pair<int, int> position{3, 5};
    auto score = std::make_pair(position.first + 4, 2.25);
    std::swap(position.second, score.first);
    return position.first * 1000 + position.second * 100
         + score.first * 10 + static_cast<int>(score.second * 4);
}
