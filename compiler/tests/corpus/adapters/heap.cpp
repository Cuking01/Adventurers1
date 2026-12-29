#include <queue>
#include <functional>
#include <vector>
int main() {
    int input[] = {4, 2, 7, 1};
    std::priority_queue<int> q(input, input + 4);
    q.emplace(9);
    if (q.top() != 9) return -1;
    q.pop();
    if (q.top() != 7) return -2;
    std::priority_queue<int, std::vector<int>, std::greater<int>> r;
    while (!q.empty()) {
        r.push(q.top());
        q.pop();
    }
    int result = 0;
    while (!r.empty()) {
        result = result * 10 + r.top();
        r.pop();
    }
    return result;
}
