#include <functional>

struct Filter {
    int lower;
    bool operator()(int score) { return score >= lower++; }
};

int main() {
    Filter original{4};
    auto saved = std::not_fn(original);
    auto live = std::not_fn(std::ref(original));
    int first = saved(4);
    int second = saved(4);
    int third = live(3);
    return first * 1000 + second * 100 + third * 10 + original.lower;
}
