#include <type_traits>
struct Wallet {
    using coin = int;
    int amount;
};
template <class T> int available(T value) {
    if constexpr (const bool simple = std::is_same_v<T, int>)
        return value;
    else {
        using Coin = typename T::coin;
        Coin amount = value.amount;
        return amount * 2;
    }
}
template <int N> constexpr int average() {
    if constexpr (N == 0)
        return 0;
    else {
        constexpr int per = 60 / N;
        return per;
    }
}
int main() {
    return available(7) + available(Wallet{5}) + average<0>() + average<3>();
}
