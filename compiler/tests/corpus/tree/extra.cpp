#include <map>
#include <set>
int main() {
    std::set<int> a, b;
    a.insert({3, 7, 1, 6});
    b = a;
    if (!(a == b)) return -1;
    auto n = std::erase_if(a, [](int i){ return (i & 1) != 0; });
    if (n != 3 || a == b || *a.begin() != 6) return -2;
    std::map<int, int> m;
    m[1] = 33;
    m[4] = 9;
    auto t = m;
    if (t != m) return -3;
    return t[1] + t[4];
}
