#include <algorithm>
#include <iterator>
#include <deque>
#include <vector>
#include <set>
int main() {
    int a[] = {4, 7, 4};
    std::vector<int> sums{3, 2};
    auto pos = std::copy(a, a + 3, std::inserter(sums, sums.begin() + 1));
    *pos++ = 6;
    std::deque<int> q;
    std::copy(sums.begin(), sums.end(), std::front_inserter(q));
    std::set<int> uniq;
    std::copy(q.begin(), q.end(), std::inserter(uniq, uniq.end()));
    if (q.front() != 2 || q.back() != 3 || q[1] != 6) return -1;
    return static_cast<int>(uniq.size());
}
