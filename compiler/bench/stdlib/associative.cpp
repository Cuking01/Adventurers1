// Compile with -DCONTAINER=0..3. Each decision measures one operation
// over the same 32 keys. The argument rotates the order, not the contents.
#include <new>
#if CONTAINER == 0
#include <set>
using Table = std::set<int>;
#elif CONTAINER == 1
#include <map>
using Table = std::map<int, int>;
#elif CONTAINER == 2
#include <unordered_set>
using Table = std::unordered_set<int>;
#else
#include <unordered_map>
using Table = std::unordered_map<int, int>;
#endif

Table table;
unsigned original;
int phase;
int key(int i, int seed) { return ((13 * i + seed) & 31) * 2; }
bool add(int k) {
#if CONTAINER == 0 || CONTAINER == 2
    return table.insert(k).second;
#else
    return table.try_emplace(k, k + 1).second;
#endif
}

int decide(int seed) {
    int op = phase++;
    if (op == 0) {
        original = __adv_heap::available();
        return 0;
    }
    if (op == 1 || op == 5 || op == 8) {
        int inserted = 0;
        for (int i = 0; i < 32; ++i) inserted += add(key(i, seed));
        return inserted;
    }
    if (op == 2 || op == 10) return int(original - __adv_heap::available());
    if (op == 3 || op == 4) {
        int hits = 0;
        int offset = op - 3;
        for (int i = 0; i < 32; ++i)
            hits += table.find(key(i, seed) + offset) != table.end();
        return hits;
    }
    if (op == 6) {
        int sum = 0;
        for (const auto& item : table) {
#if CONTAINER == 0 || CONTAINER == 2
            sum += item + 1;
#else
            sum += item.second;
#endif
        }
        return sum;
    }
    if (op == 7) {
        int removed = 0;
        for (int i = 0; i < 32; i += 2) removed += table.erase(key(i, seed));
        return removed;
    }
    if (op == 9) {
        table.clear();
        return int(table.size());
    }
    {
        Table fresh;
        table.swap(fresh);
    }
    return int(original - __adv_heap::available());
}
