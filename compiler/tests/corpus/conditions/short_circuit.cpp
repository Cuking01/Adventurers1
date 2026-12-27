bool probe(int& calls, int value) {
    ++calls;
    return value != 0;
}

int main() {
    int values[] = {3, 4, 5};
    int i = 0, calls = 0;
    while (bool ready = i < 3 && probe(calls, values[i])) {
        if (ready) ++i;
    }
    if (int* p = nullptr; bool done = !p || probe(calls, *p)) {
        if (done) ++i;
    }
    return calls * 10 + i;
}
