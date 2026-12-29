#include <typeindex>

struct First {};
struct Second {};
int main() {
    std::type_index a(typeid(First)), b(typeid(Second)), c(typeid(const First&));
    if (a == b || a != c) return 1;
    if ((a < b) == (a > b) || a < c || a > c) return 2;
    if (!(a <= c) || !(a >= c) || (a <= b) != (a < b)) return 3;
    if (typeid(First).before(typeid(Second)) != (a < b)) return 4;
    if (a.hash_code() != typeid(First).hash_code()) return 5;
    std::hash<std::type_index> hash;
    if (hash(a) != hash(c)) return 6;
    b = c;
    return a == b ? 42 : 7;
}
