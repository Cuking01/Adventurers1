int peek();
int initial = peek();

struct Counter {
    int value;
    constexpr explicit Counter(int start) : value(start + 1) {}
};
constinit Counter next{11};
constinit Counter slots[] = {Counter(1), Counter(2)};
constinit int table[3] = {8, 9};
constinit int* cursor = table + 1;
constinit int& counter = next.value;
int peek() {
    return counter + slots[1].value + *cursor;
}
int main() {
    ++counter;
    *cursor += slots[0].value;
    return 100 * initial + peek();
}
