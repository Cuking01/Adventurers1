#include <deque>
#include <utility>
int main() {
    std::deque<int> d;
    d.emplace_back(99);
    int* old = &d.front();
    for (int i = 0; i < 20; ++i) {
        d.push_back(i);
        d.push_front(i + 20);
    }
    if (old != &d[20] || *old != 99) return -1;
    for (int i = 0; i < 12; ++i) {
        if (d.front() != 39 - i || d.back() != 19 - i) return -2;
        d.pop_back();
        d.pop_front();
    }
    d.shrink_to_fit();
    if (d.size() != 17 || d[8] != 99 || d[9] != 0) return -3;
    int result = 0;
    for (int x : d) result += x;
    return result;
}
