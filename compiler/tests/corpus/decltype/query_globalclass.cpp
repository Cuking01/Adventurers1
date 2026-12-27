#include <utility>
int x = 7;
std::pair<decltype(x), int> y{x, 2};
int main() {
    return y.first + y.second;
}
