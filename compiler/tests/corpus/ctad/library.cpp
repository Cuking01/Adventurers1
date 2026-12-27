#include <array>
#include <optional>
#include <utility>
int main() {
    std::array ids{5, 8, 13, 21};
    std::pair result{ids[1], 2.5};
    std::optional maybe{result};
    std::optional copy = maybe;
    return int(copy->first * copy->second) + ids.size() * 100;
}
