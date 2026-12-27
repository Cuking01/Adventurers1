template <class T = int> struct Team {
    T value;
    Team() : value(41) {}
};
int main() {
    Team first;
    Team another{};
    return first.value + another.value;
}
