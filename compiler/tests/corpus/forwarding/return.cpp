#include <utility>

template<class T>
T&& relay(T&& value) {
    return std::forward<T>(value);
}

int main() {
    int points = 7;
    relay(points) -= 2;
    int&& slot = relay(std::move(points));
    slot += 4;
    return points * 10 + slot;
}
