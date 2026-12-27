struct Base {
  protected:
    static constexpr int apply(int n) { return 2 * n + 1; }
};
struct Builder : Base {
    constexpr auto make() const { return &this->apply; }
};
// Access is checked when the pointer is formed. The caller can retain
// this function after the temporary builder has been destroyed.
constexpr auto action = Builder{}.make();
static_assert(action(2) == 5);
int main() {
    auto rule = Builder{}.make();
    return action(rule(2));
}
