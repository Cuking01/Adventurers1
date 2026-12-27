#include <string_view>

namespace labels {
constexpr std::string_view operator""_label(const char* data, std::size_t size) {
    return {data, size};
}
} // namespace labels

int main() {
    using labels::operator""_label;
    auto text = "ice\0"_label
                "storm";
    auto suffix = text.substr(4);
    return int(text.size() * 100 + suffix.size() * 10 + suffix.find('r')) + ("storm"_label == suffix);
}
