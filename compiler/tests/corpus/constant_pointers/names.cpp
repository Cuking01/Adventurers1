#include <string_view>
constexpr int search(std::string_view target) {
    const char* names[] = {"mp", "hp", "speed", "armor"};
    const char* const* p = names;
    for (int i = 0; i < 4; ++i) {
        if (target == std::string_view(p[i])) return i;
    }
    return -1;
}
static_assert(search("armor") == 3 && search("attack") == -1);
int main() {
    return search("speed");
}
