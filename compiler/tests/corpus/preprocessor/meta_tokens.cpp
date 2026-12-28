#include <string_view>

#define ANNOTATE(value, tag) value
#define CAPTION(text) #text
#define SHOW(text) CAPTION(text)
#define TARGET scout@north

#if 0
@other_syntax
#endif

int main() {
    constexpr std::string_view name = SHOW(TARGET);
    constexpr std::string_view tab = CAPTION(\t);
    static_assert(name == "scout@north");
    static_assert(tab.size() == 1 && tab[0] == '\t');
    return ANNOTATE(4, @tag) * 10 + name.size();
}
