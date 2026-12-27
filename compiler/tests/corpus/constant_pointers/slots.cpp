constexpr int*& slot(int** slots, int i) {
    return slots[i];
}
constexpr int run() {
    int units[] = {1, 2, 7};
    int* table[4] = {units, units + 1, units + 2};
    slot(table, 3) = table[1];
    *slot(table, 1) += *table[2];
    *table[3] += 4;
    return *table[0] + *table[1] + *table[2] + int(table[1] == table[3]);
}
static_assert(run() == 22);
int main() {
    return run();
}
