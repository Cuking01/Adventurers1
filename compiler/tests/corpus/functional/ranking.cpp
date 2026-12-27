#include <algorithm>
#include <functional>

struct Lower {
    int calls;
    bool operator()(int x, int y) {
        ++calls;
        return x < y;
    }
};

int main() {
    int scores[] = {3, 9, 2, 5, 4};
    Lower less{0};
    int lowest = *std::min_element(scores, scores + 5, std::ref(less));
    std::sort(scores, scores + 5, std::greater<>{});
    return less.calls * 100 + scores[0] * 10 + lowest;
}
