#include <string_view>

int main() {
    std::string_view name = "冰棍/寒冰箭";
    if (!name.contains("寒冰") || !name.contains('/') || name.contains("冰寒")) return -1;
    std::string_view input("hp\0mp", 5);
    if (!input.contains('\0') || !input.contains(std::string_view("p\0m", 3))) return -2;
    std::string_view empty{};
    if (!empty.contains("") || empty.contains('a') || empty.contains("x")) return -3;
    return input.contains("mp") && !input.contains("pm");
}
