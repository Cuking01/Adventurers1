#include <typeinfo>

struct Tag {};
constexpr bool isTag(const std::type_info& ref) { return ref == typeid(Tag); }
static_assert(isTag(typeid(const Tag&)));
static_assert(typeid(const int&&) == typeid(3));
constexpr const std::type_info* names[]{&typeid(int), &typeid(Tag)};
int main() {
    if (isTag(typeid(void)) || typeid(unsigned) == typeid(int)) return 1;
    return isTag(*names[1]) && *names[0] == typeid(3) ? 42 : 0;
}
