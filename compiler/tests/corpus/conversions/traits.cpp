#include <type_traits>
int main() {
    std::is_same<int, int> same;
    std::integral_constant<int, 23> value;
    bool matches = same;
    return same && !std::is_same<int, double>{} ? value + matches : -1;
}
