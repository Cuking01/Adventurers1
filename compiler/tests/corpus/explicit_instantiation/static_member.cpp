template <class Team> struct Policy {
    template <class U> static int score(U n) { return int(n) + 1; }
};
template int Policy<int>::score(double);
int main() {
    int (*callback)(double) = &Policy<int>::score<double>;
    return callback(5.0);
}
