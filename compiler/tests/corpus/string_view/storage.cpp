#include <string_view>

int main() {
    char data[] = "hp\0mp";
    std::string_view initial = data;
    std::string_view full(data, 5);
    auto left = full.substr(0, 2);
    auto right = full.substr(3, 10);
    data[0] = 'H';
    if (initial != "Hp" || initial != left || right != "mp") return -1;
    if (full.find("\0m", 0, 2) != 2 || full.find('\0') != 2) return -2;
    char copy[] = "---";
    if (full.copy(copy, 3, 3) != 2 || std::string_view(copy) != "mp-") return -3;
    if (right.data() != data + 3 || full.size() != 5) return -4;
    return left.front() + right.back();
}
