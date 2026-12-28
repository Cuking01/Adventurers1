struct Score {
    template <class T> operator T() const { return T(3.5); }
};

int main() {
    double (Score::*read)() const = &Score::operator double;
    return int((Score{}.*read)() * 2);
}
