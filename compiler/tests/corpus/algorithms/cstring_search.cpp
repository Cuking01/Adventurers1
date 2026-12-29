#include <cstring>
#include <type_traits>

int main() {
    char data[] = "alp:alpha";
    const char* s = data;
    static_assert(std::is_same_v<decltype(std::strchr(s, 'a')), const char*>);
    static_assert(std::is_same_v<decltype(std::strchr(data, 'a')), char*>);
    if (std::strchr(s, 'a') != s || std::strrchr(s, 'a') != s + 8) return -1;
    if (std::strchr(data, 0) != data + 9 || std::strrchr(data, 0) != data + 9) return -2;
    if (std::strstr(s, "alpha") != s + 4 || std::strstr(data, "") != data) return -3;
    if (std::strstr(s, "alphabet") || std::strrchr(s, 'z')) return -4;
    if (std::strspn(s, "pal") != 3 || std::strcspn(data, "h:") != 3) return -5;
    if (std::strpbrk(s, "hi") != s + 7 || std::strpbrk(data, "")) return -6;
    *std::strchr(data, ':') = '/';
    if (std::strcmp(data, "alp/alpha")) return -7;
#ifdef __ADVCC__
    const char* name = "冰棍";
    if (std::strlen(name) != 2 || std::strchr(name, '棍') != name + 1) return -8;
#endif
    return std::strlen(data) + std::strspn(data, "alp");
}
