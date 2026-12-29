#include <queue>
#include <stack>
#include <vector>
int main() {
    std::queue<int> q;
    std::stack<int> s;
    for (int i = 1; i <= 8; ++i) {
        q.emplace(i);
        s.push(i);
    }
    if (q.back() != 8 || s.top() != 8) return -1;
    std::queue<int> copy(q);
    q.pop();
    if (copy.front() != 1 || q.front() != 2) return -2;
    q.swap(copy);
    std::stack<int, std::vector<int>> numbers;
    int sum = 0;
    while (!q.empty()) {
        sum += q.front() * s.top();
        numbers.emplace(s.top());
        q.pop();
        s.pop();
    }
    if (!s.empty() || numbers.top() != 1 || numbers.size() != 8) return -3;
    return sum;
}
