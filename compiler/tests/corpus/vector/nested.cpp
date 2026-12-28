#include <vector>

int main() {
    std::vector<std::vector<int>> a;
    a.emplace_back(3, 5);
    a.push_back(a.front());
    a[1][1] = 6;
    a[0].assign(8, a[0].front());
    std::vector<int> b(3);
    if (b[2]) return -1;
    b = {2, 3, 4};
    b.resize(5);
    if (b[3] || b[4]) return -2;
    b.clear();
    b.shrink_to_fit();
    return a[0][1] * 10 + a[1][1];
}
