struct Selection {
    const int* value;
    int fallback;
    constexpr int get() const { return value ? *value : fallback; }
};
constexpr Selection completed() {
    int local = 4;
    Selection choice{&local, 0};
    choice.fallback = choice.get() + 2;
    choice.value = nullptr;
    return choice;
}
constexpr Selection saved{nullptr, 6};
static_assert(completed().get() == 6);
static_assert(saved.get() == 6);
int main() {
    return saved.get();
}
