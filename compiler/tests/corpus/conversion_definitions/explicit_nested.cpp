template <class T> struct Weight {};
template <> struct Weight<int> {
    struct Score {
        using Result = int;
        operator Result() const;
    };
};
Weight<int>::Score::operator Result() const {
    return 5;
}
int main() {
    return Weight<int>::Score{};
}
