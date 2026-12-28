using Ref = int&;
template<class T> constexpr T alias(const int& n) {
    return T(n);
}
constexpr int update(int start) {
    const int& read = start;
    int& a = Ref(read);
    ++a;
    alias<Ref>(read) += 4;
    return start;
}
static_assert(update(5) == 10);
int main() {
    return update(7);
}
