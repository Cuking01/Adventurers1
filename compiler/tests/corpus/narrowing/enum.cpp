enum class Slot : unsigned { idle, ready };
enum class Result { zero };
enum Cost : int { empty };
constexpr Slot selected{1};
constexpr Result tag{13};
static_assert(selected == Slot::ready);
int main() {
    Slot saved{2};
    Result value{3};
    Cost price{5};
    return int(saved) * 100 + int(value) * 10 + int(price) + int(tag);
}
