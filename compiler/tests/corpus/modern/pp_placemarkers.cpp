#include <string_view>

#define RAW(...) #__VA_ARGS__
#define SPELL(...) RAW(__VA_ARGS__)
#define TAIL(x, ...) __VA_OPT__(int x) ## count
#define HEAD(x, ...) int ## __VA_OPT__(x rank)
#define PAIR(x, y, ...) left ## __VA_OPT__(x middle y) ## right
#define VANISH()

int main() {
    TAIL(, enabled) = 3;
    TAIL(old_, enabled) = 8;
    HEAD(, enabled) = 4;
    if (std::string_view(SPELL(PAIR(,,yes))) != "left middle right") return -1;
    if (std::string_view(SPELL(PAIR(X,Y,yes))) != "leftX middle Yright") return -2;
    if (std::string_view(SPELL(PAIR(X,Y,VANISH()))) != "leftright") return -3;
    return count * 100 + old_count * 10 + rank;
}
