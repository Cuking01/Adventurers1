#include <memory>
int live = 0, moved = 0, copied = 0;
struct Task {
    int id;
    explicit Task(int key = 5) : id(key) { ++live; }
    Task(const Task& other) : id(other.id) { ++live; ++copied; }
    Task(Task&& other) : id(other.id) { ++live; ++moved; other.id = -1; }
    Task* operator&() { return nullptr; }
    ~Task() { --live; }
};
int main() {
    auto p = static_cast<Task*>(::operator new(7 * sizeof(Task)));
    if (std::construct_at(p, 11) != p) return -1;
    auto tail = std::uninitialized_fill_n(p + 1, 2, *p);
    if (tail != p + 3 || copied != 2 || live != 3) return -2;
    auto r = std::uninitialized_move_n(p + 1, 2, p + 3);
    if (r.first != p + 3 || r.second != p + 5 || moved != 2 || live != 5) return -3;
    if (p[1].id != -1 || p[3].id != 11) return -4;
    std::uninitialized_default_construct(p + 5, p + 7);
    int n = p[5].id + p[6].id;
    std::destroy_at(p);
    if (std::destroy_n(p + 1, 6) != p + 7 || live) return -5;
    ::operator delete(p);
    return n;
}
