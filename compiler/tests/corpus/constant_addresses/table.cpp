struct View {
    const int* pos;
    int n;
};
constexpr int data[]{1, 3, 5, 7};
constexpr View list[] = {{data, 4}, {data + 1, 3}};
constexpr View get() {
    View copy = list[1];
    ++copy.pos;
    --copy.n;
    return copy;
}
constexpr View view = get();
static_assert(view.pos[0] == 5 && view.pos[1] == 7 && view.pos == list[0].pos + 2);
int main() {
    return *view.pos + view.n + list[1].pos[1];
}
