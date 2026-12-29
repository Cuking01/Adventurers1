#include <ranges>
#include <string>
#include <string_view>

int main() {
    char bytes[] = {'a', '\0', 'b'};
    std::string_view suffix("xy");
    const char* text = "123";
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    std::string s(std::from_range, bytes);
    s.append_range(suffix);
    auto pos = s.insert_range(s.cbegin() + 1, std::string_view(text));
#else
    std::string s(bytes, 3);
    s.append(suffix);
    auto pos = s.insert(s.cbegin() + 1, text, text + 3);
#endif
    if (pos != s.begin() + 1 || s.size() != 8 || s[4] || s[7] != 'y') return -1;
    auto rev = bytes | std::views::reverse;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    s.replace_with_range(s.cbegin(), s.cend() - 2, rev);
    if (s.size() != 5 || s[0] != 'b' || s[1] || s[2] != 'a') return -2;
    s.assign_range("xyz");
#else
    s.replace(s.cbegin(), s.cend() - 2, rev.begin(), rev.end());
    if (s.size() != 5 || s[0] != 'b' || s[1] || s[2] != 'a') return -2;
    s.assign("xyz", 4);
#endif
    if (s.size() != 4 || s[3] || s.c_str()[4]) return -3;
    auto input = s | std::views::filter([](char c) { return c != 'y'; });
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_ranges_to_container)
    auto result = input | std::ranges::to<std::string>();
#else
    std::string result;
    for (char c : input) result += c;
#endif
    return result.size() == 3 && result[1] == 'z' && !result[2] ? 42 : -4;
}
