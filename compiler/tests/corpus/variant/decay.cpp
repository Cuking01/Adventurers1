#include <utility>
#include <variant>

int main() {
    std::variant<const char*, int> token = "go";
    if (std::get<const char*>(token)[1] != 'o') return -1;
    int count = 19;
    token = count;
    count = 21;
    auto pair = std::make_pair(3, 7);
    std::variant<int, std::pair<int, int>> selected = pair;
    auto& view = std::get<std::pair<int, int>>(selected);
    view.second = 8;
    return std::get<1>(token) + view.second + pair.second + count;
}
