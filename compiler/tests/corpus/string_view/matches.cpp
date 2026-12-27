#include <string_view>

constexpr bool test() {
    using View = std::string_view;
    View text("aaaaab\0aab", 10);
    if (text.find("aab") != 3 || text.rfind("aab") != 7) return false;
    if (text.find("aaab", 3) != View::npos || text.rfind("aab", 6) != 3) return false;
    if (text.find("b\0a", 0, 3) != 5 || text.find('\0') != 6) return false;
    if (text.find("ab", 9) != View::npos || text.rfind("aa", 0) != 0) return false;
    View empty{};
    return text.rfind(empty) == text.size() && empty.find(empty) == 0 && empty.rfind(empty) == 0;
}
static_assert(test());
int main() {
    return test();
}
