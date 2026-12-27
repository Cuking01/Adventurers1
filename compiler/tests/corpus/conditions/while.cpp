int* next(int*& first, int* last) {
    if (first == last) return nullptr;
    return first++;
}

int main() {
    int values[] = {2, 3, 5, 7};
    int* cursor = values;
    int result = 0;
    while (auto* p = next(cursor, values + 4)) {
        if (*p == 3) continue;
        result = result * 10 + *p;
    }
    while (int last{result % 10}) {
        if (last == 2) break;
        result /= 10;
    }
    return result * 10 + (cursor - values);
}
