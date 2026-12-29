#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#ifdef __ADVCC__
// The linker must be able to leave libnew.a unused. A linear pool and
// per-block live flag distinguish leaks, double frees, and wrong node size.
unsigned pool[640]{};
unsigned next = 0;
unsigned calls = 0;
unsigned live = 0;
unsigned width = 0;
void* operator new(unsigned n) {
    if (n >= 640 - next) return nullptr;
    auto p = pool + next;
    next += n + 1;
    *p = 1;
    ++calls;
    ++live;
    width = n;
    return p + 1;
}
void* operator new[](unsigned n) { return ::operator new(n); }
void operator delete(void* p) {
    if (p) {
        auto marker = static_cast<unsigned*>(p) - 1;
        if (*marker != 1 || !live) __adv_trap(53);
        *marker = 0;
        --live;
    }
}
void operator delete[](void* p) { ::operator delete(p); }
#endif

struct Large {
    int items[6]{};
    int operator()() const { return items[0]; }
};
int main() {
    {
        std::set<int> ids;
        std::map<int, int> scores;
        ids.insert(4);
#ifdef __ADVCC__
        if (calls != 1 || live != 1 || width != 2) return -1;
#endif
        ids.insert(4);
        scores.try_emplace(3, 7);
        scores.try_emplace(3, 8);
#ifdef __ADVCC__
        if (calls != 2 || live != 2 || width != 3) return -2;
#endif
        if (ids.erase(4) != 1 || scores[3] != 7) return -3;
        scores.clear();
#ifdef __ADVCC__
        if (calls != 2 || live != 0) return -4;
#endif
        int x = 11;
        std::function<int()> small([x] { return x; });
#ifdef __ADVCC__
        if (calls != 2) return -5;
#endif
        std::function<int()> large(Large{});
        if (small() != 11 || large() != 0) return -6;
#ifdef __ADVCC__
        if (live != 1) return -7;
#endif
        std::unordered_set<int> keys{1, 3, 3};
        std::vector<int> numbers{4, 6};
        std::deque<int> q(numbers.begin(), numbers.end());
        std::string name("ice");
        if (keys.size() != 2 || q.back() != 6 || name.size() != 3) return -8;
    }
#ifdef __ADVCC__
    if (live) return -9;
#endif
    return 42;
}
