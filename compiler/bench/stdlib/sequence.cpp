// Keep all intermediates in the common scalar range of int and char.
#include <new>
#if CONTAINER == 0
#include <vector>
using Sequence = std::vector<int>;
#elif CONTAINER == 1
#include <inplace_vector>
using Sequence = std::inplace_vector<int, 32>;
#elif CONTAINER == 2
#include <deque>
using Sequence = std::deque<int>;
#else
#include <string>
using Sequence = std::string;
#endif
Sequence values;
unsigned original;
int phase;

int decide(int seed) {
    int op = phase++;
    if (op == 0) {
        original = __adv_heap::available();
        return 0;
    }
    if (op == 1 || op == 6) {
        for (int i = int(values.size()); i < 32; ++i) values.push_back(i + 1);
        return int(values.size());
    }
    if (op == 2 || op == 10) return int(original - __adv_heap::available());
    if (op == 3) {
        int sum = 0;
        for (int i = 0; i < 32; ++i) sum += values[(i * 13 + seed) & 31];
        return sum;
    }
    if (op == 4) {
        int sum = 0;
        for (auto item : values) sum += item;
        return sum;
    }
    if (op == 5) {
        for (int i = 0; i < 16; ++i) values.pop_back();
        return int(values.size());
    }
    if (op == 7) {
        values.erase(values.begin() + 12, values.begin() + 20);
        return int(values.size());
    }
    if (op == 8) {
        values.insert(values.begin() + 12, 8, 5);
        return int(values.size());
    }
    if (op == 9) {
        values.clear();
        return int(values.size());
    }
    {
        Sequence fresh;
        values.swap(fresh);
    }
    return int(original - __adv_heap::available());
}
