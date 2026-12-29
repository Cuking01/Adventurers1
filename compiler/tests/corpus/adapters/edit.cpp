#include <deque>
int main() {
    std::deque<int> d{1,2,3,4,5};
    auto p = d.insert(d.begin() + 1, 8);
    if (*p != 8 || d[2] != 2) return -1;
    auto e = d.erase(d.begin() + 2, d.begin() + 4);
    if (*e != 4 || d.at(1) != 8) return -2;
    d.emplace(d.end() - 1, 9);
    if (*d.rbegin() != 5 || d[3] != 9) return -3;
    auto copy(d);
    d.clear();
    d = copy;
    if (d != copy || d.end() - d.begin() != 5) return -4;
    return d[0] * 10 + d[1] + d[2] + d[3] + d[4];
}
