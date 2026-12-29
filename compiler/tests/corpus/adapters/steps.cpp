#include <deque>
#ifndef DEQUE_STEPS
#define DEQUE_STEPS 17
#endif
int main() {
    std::deque<int> q;
    int model[65]{};
    int n = 0;
    unsigned seed = 5;
    for (int i = 0; i < DEQUE_STEPS; ++i) {
        seed = (seed * 659 + 354) % 65521;
        if (i % 19 == 3) q.shrink_to_fit();
        if (!n || ((seed % 11) < 6 && n < 64)) {
            if (seed & 1u) {
                q.push_front(i);
                for (int j = n; j > 0; --j) model[j] = model[j - 1];
                model[0] = i;
            } else {
                q.push_back(i);
                model[n] = i;
            }
            ++n;
        } else {
            --n;
            if (seed & 1u) {
                q.pop_front();
                for (int j = 0; j < n; ++j) model[j] = model[j + 1];
            } else q.pop_back();
        }
        if (int(q.size()) != n) return 1;
        for (int j = 0; j < n; ++j)
            if (q[j] != model[j]) return 2;
    }
    return 0;
}
