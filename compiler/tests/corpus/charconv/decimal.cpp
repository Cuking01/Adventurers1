#include <charconv>
#include <string_view>

int main() {
    std::string_view text = "-042,300,-0";
    int score = 0;
    auto result = std::from_chars(text.begin(), text.end(), score);
    if (result.ec != std::errc{} || score != -42 || result.ptr != text.begin() + 4) return -1;
    unsigned cost = 0;
    auto [after, code] = std::from_chars(result.ptr + 1, text.end(), cost);
    if (code != std::errc{} || cost != 300 || after != text.begin() + 8) return -2;
    int zero = 77;
    auto tail = std::from_chars(after + 1, text.end(), zero);
    if (tail.ec != std::errc{} || tail.ptr != text.end() || zero != 0) return -3;
    return score + int(cost);
}
