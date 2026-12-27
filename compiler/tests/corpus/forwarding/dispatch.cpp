#include <utility>

int select(int&) { return 1; }
int select(const int&) { return 2; }
int select(int&&) { return 3; }

template<class T>
int route(T&& input) {
    return select(std::forward<T>(input));
}

int main() {
    int value = 5;
    const int limit = 8;
    return route(value) * 1000 + route(limit) * 100 + route(3) * 10 + route(std::move(value));
}
