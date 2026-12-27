#include <string_view>
constexpr int portion(std::string_view name) {
    auto slash = name.find('/');
    return slash == name.npos ? -1 : int(name.size() - slash - 1);
}
static_assert(portion("slot/2") == 1 && portion("slot") == -1);
int main() {
    return portion("slot/123");
}
