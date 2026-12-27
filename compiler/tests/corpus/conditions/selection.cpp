int probe(int& calls, int value) {
    ++calls;
    return value;
}

int main() {
    int calls = 0, result = 0, x = 8;
    if (int x = probe(calls, 3)) result += x;
    if (int x{probe(calls, 0)})
        return -1;
    else
        result += 4 + x;
    if (int seed = probe(calls, 2); auto x = probe(calls, seed + 1)) result += seed * x;
    if (++result; int* p = &x) result += *p;
    if (; int& value = x) ++value;
    return result * 100 + calls * 10 + x;
}
