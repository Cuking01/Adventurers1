#ifndef __ADVCC__
#define __adv_addressof __builtin_addressof
#endif

struct Cell {
    int n;
    constexpr Cell* operator&() { return nullptr; }
};
constexpr int sample() {
    Cell a{2};
    Cell* p = __adv_addressof(a);
    if (&a != nullptr) return -1;
    p->n = 7;
    const Cell& b = a;
    const Cell* q = __adv_addressof(b);
    return q->n + a.n;
}
static_assert(sample() == 14);

int main() {
    Cell cells[] = {{5}, {7}};
    int i = 0;
    Cell* p = __adv_addressof(cells[i++]);
    Cell (*array)[2] = __adv_addressof(cells);
    (*array)[1].n = 3;
    return 100 * i + p->n * 10 + cells[1].n + sample();
}
