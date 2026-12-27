#include <string_view>

int main() {
    using View = std::string_view;
    View text = "ababa";
    if (text.find("aba", 1) != 2 || text.rfind("aba", 1) != 0) return -1;
    if (text.find("abax", 1, 3) != 2 || text.rfind("ax", 3, 1) != 2) return -2;
    if (text.find('a', View::npos) != View::npos || text.rfind('a') != 4) return -3;
    if (text.find("", 5) != 5 || text.find("", 6) != View::npos) return -4;
    if (text.rfind("", 12) != 5 || text.rfind("", 3) != 3) return -5;
    if (text.rfind("ababab") != View::npos || text.find("ba", 4) != View::npos) return -6;
    return text.find('b') * 100 + text.rfind('b') * 10 + text.rfind("aba");
}
