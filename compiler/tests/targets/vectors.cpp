#include <vector>
#include <inplace_vector>

std::vector<int> history{2, 4};

int decide(int x) {
    history.push_back(history.back() + x);
    std::inplace_vector<int, 5> recent(history.begin(), history.end());
    recent.erase(recent.begin());
    return recent.size() * 100 + recent.back();
}
