int access(int*) { return 1; }
int access(const int*) { return 2; }

int main() {
    int values[] = {2, 7, 4};
    auto* first = values;
    const auto* second = first + 1;
    auto* view = second;
    auto* last = &values[2];
    *last += *view;
    return access(first) * 1000 + access(view) * 100 + values[2];
}
