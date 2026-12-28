namespace rules {
template <class T> struct Weight {};
template <> struct Weight<int> {
    using Count = int;
    Count points;
    operator Count() const;
};
} // namespace rules
::rules::Weight<int>::operator Count() const {
    return points * 3;
}
int main() {
    return rules::Weight<int>{4};
}
