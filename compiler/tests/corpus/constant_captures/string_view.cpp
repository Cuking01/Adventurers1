#include <string_view>

constexpr int rank(std::string_view input) {
    auto marker = input.find(':');
    if (marker == std::string_view::npos) return -1;
    auto suffix = input.substr(marker + 1);
    return suffix.starts_with('m') ? int(suffix.size()) : 0;
}
static_assert(rank(std::string_view("cast:magic")) == 5);
int main() {
    return rank(std::string_view("role:mage"));
}
