#include <algorithm>
#include <functional>

struct Eligible {
    int calls;
    bool operator()(int mp) {
        ++calls;
        return mp >= 4;
    }
};

bool positive(int n) { return n > 0; }

int main() {
    int mana[] = {3, 0, 4, 2, 6};
    Eligible test{0};
    auto unable = std::not_fn(std::ref(test));
    int count = int(std::count_if(mana, mana + 5, unable));
    const auto empty = std::not_fn(positive);
    return test.calls * 100 + count * 10 + int(std::count_if(mana, mana + 5, empty));
}
