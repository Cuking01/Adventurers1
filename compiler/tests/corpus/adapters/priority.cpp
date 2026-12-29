#include <queue>
#include <deque>
struct Job {
    int rank;
    int id;
    Job(int r, int n) : rank(r), id(n) {}
};
struct Earlier {
    bool reverse;
    bool operator()(const Job& a, const Job& b) const {
        return reverse ? a.rank < b.rank : a.rank > b.rank;
    }
};
int main() {
    std::priority_queue<Job, std::deque<Job>, Earlier> early(Earlier{false});
    std::priority_queue<Job, std::deque<Job>, Earlier> late(Earlier{true});
    early.emplace(3, 10);
    early.emplace(5, 11);
    early.emplace(2, 12);
    late.emplace(6, 20);
    early.swap(late);
    if (early.top().rank != 6 || late.top().rank != 2) return -1;
    early.emplace(7, 21);
    late.pop();
    return early.top().id + late.top().id;
}
