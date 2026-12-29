#include <any>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#ifdef __ADVCC__
// The linker must be able to leave libnew.a unused. A linear pool and
// per-block tags distinguish leaks, double frees, and mismatched delete forms.
unsigned pool[640]{};
unsigned next = 0;
unsigned calls = 0;
unsigned arrays = 0;
unsigned live = 0;
unsigned width = 0;
void* block(unsigned n, unsigned tag) {
    if (n >= 640 - next) return nullptr;
    auto p = pool + next;
    next += n + 1;
    *p = tag;
    ++calls;
    ++live;
    width = n;
    return p + 1;
}
void* operator new(unsigned n) { return block(n, 1); }
void* operator new[](unsigned n) { ++arrays; return block(n, 2); }
void release_block(void* p, unsigned tag) {
    if (p) {
        auto marker = static_cast<unsigned*>(p) - 1;
        if (*marker != tag || !live) __adv_trap(53);
        *marker = 0;
        --live;
    }
}
void operator delete(void* p) { release_block(p, 1); }
void operator delete[](void* p) { release_block(p, 2); }
#endif

struct Large {
    int items[6]{};
    int operator()() const { return items[0]; }
};
int check_ownership() {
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
    if (!arrays || arrays >= calls) return -17;
#endif
    return 0;
}

int check_merge() {
    {
        std::set<int> dst{1, 2}, src{2, 3};
        std::unordered_set<int> keys{2, 6}, more{4, 6, 8};
        keys.reserve(12);
#ifdef __ADVCC__
        const unsigned count = calls, outstanding = live;
#endif
        dst.merge(src);
        keys.merge(more);
        if (src.size() != 1 || dst.size() != 3 || keys.size() != 4 || more.size() != 1)
            return -10;
#ifdef __ADVCC__
        if (calls != count || live != outstanding) return -11;
#endif
    }
#ifdef __ADVCC__
    if (live) return -12;
#endif
    return 0;
}

int check_any() {
#ifdef __ADVCC__
    const unsigned count = calls;
    static_assert(sizeof(std::any) == 4);
#endif
    {
        std::any small = 6;
        std::any copy = small;
#ifdef __ADVCC__
        if (calls != count) return -13;
#endif
        copy.emplace<Large>();
        std::any more = copy;
        auto moved = std::move(copy);
        std::any_cast<Large&>(more).items[0] = 20;
        if (std::any_cast<int>(small) != 6 || std::any_cast<Large&>(moved).items[0] != 0) return -14;
#ifdef __ADVCC__
        if (calls != count + 2 || live != 2) return -15;
#endif
    }
#ifdef __ADVCC__
    if (live) return -16;
#endif
    return 0;
}

int main() {
    int code = check_ownership();
    if (!code) code = check_merge();
    if (!code) code = check_any();
    return code ? code : 42;
}
