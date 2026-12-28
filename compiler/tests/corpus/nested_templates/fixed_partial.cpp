template <class T> struct Evaluation {};
template <class T> struct Evaluation<T*> {
    template <class Item> struct Access {
        static constexpr int value = 3;
    };
};
template <> template <> struct Evaluation<int*>::Access<char> {
    static constexpr int value = 9;
};
int main() {
    return Evaluation<int*>::Access<char>::value * 10 + Evaluation<double*>::Access<char>::value;
}
