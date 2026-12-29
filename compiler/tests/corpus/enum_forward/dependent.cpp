enum class Choice;

template <class E> constexpr int value() {
    return int(E::hit);
}
enum class Choice { hit = 20 };

struct Plan {
    enum class Cost;
    constexpr int read() const { return int(Cost::extra); }
    enum class Cost { extra = 2 };
};

static_assert(value<Choice>() == 20 && Plan{}.read() == 2);
int main() {
    return 2 * value<Choice>() + Plan{}.read();
}
