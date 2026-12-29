#include <set>
int main() {
    int added[] = {16, 6, 14, 11, 3, 4, 8, 15, 13, 5, 2, 10, 9, 7, 1, 12};
    int removed[] = {6, 9, 3, 2, 16, 10, 8, 1, 12, 5, 13, 14, 7, 11, 4, 15};
    std::set<int> s;
    for (int x : added) s.insert(x);
    int result = 0;
    for (int x : removed) {
        if (s.erase(x) != 1) return -1;
        if (!s.empty()) result = (result * 17 + *s.begin() + *s.rbegin()) % 123457;
    }
    if (!s.empty() || s.begin() != s.end()) return -2;
    return result;
}
