#include <string_view>

constexpr char passive[] = "frost";
const std::string_view special = "ice storm";

int action(std::string_view skill = "wait") {
    if (skill == "wait") return 0;
    if (skill == passive) return 1;
    if (special == skill) return 2;
    return 3;
}

int main() {
    std::string_view current = passive;
    int sum = action() + action(current);
    current = "ice storm";
    if (current.data() == nullptr || current.length() != 9) return -1;
    return sum * 100 + action(current) * 10 + action("attack");
}
