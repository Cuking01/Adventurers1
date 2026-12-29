#include <deque>
#include <queue>
#include <stack>
int live;
struct Item {
    int values[9];
    explicit Item(int v) : values{v} { ++live; }
    Item(const Item&) = delete;
    Item(Item&&) = delete;
    ~Item() { --live; }
};
int main() {
    int sum = 0;
    {
        std::queue<Item> q;
        q.emplace(3);
        Item* first = &q.front();
        for (int i = 0; i < 10; ++i) q.emplace(i);
        if (&q.front() != first || live != 11) return -1;
        for (int i = 0; i < 8; ++i) {
            sum += q.front().values[0];
            q.pop();
        }
        if (live != 3 || q.back().values[0] != 9) return -2;
    }
    return live ? -3 : sum;
}
