#include <deque>
#include <algorithm>
int main() {
    int items[] = {8, 2, 0};
    std::deque<int> d{7, 3};
    d.insert(d.begin() + 1, items, items + 3);
    d.insert(d.end(), 2, 7);
    d.insert(d.begin(), {4, 1});
    if (std::erase(d, 7) != 3) return -1;
    std::sort(d.begin(), d.end());
    int result = 0;
    for (int x : d) result = 10 * result + x;
    return result;
}
