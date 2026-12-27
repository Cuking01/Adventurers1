#include <string_view>
constexpr std::string_view id = "score/bonus";
constexpr auto name = id.substr(6);
static_assert(name == std::string_view("bonus"));
int main() {
    return name[1] + int(name.size());
}
