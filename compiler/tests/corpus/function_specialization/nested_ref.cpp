template <class T> struct Policy {
    template <class U> U* choose(U* candidates) const& { return candidates; }
};
template <> template <> int* Policy<char>::choose<int>(int* candidates) const& {
    return candidates + 1;
}
int main() {
    int nums[] = {2, 3};
    return *Policy<char>{}.choose(nums);
}
