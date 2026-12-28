struct Score {
    int value;
    operator int*() { return &value; }
};

int main() {
    auto read = &Score::operator int*;
    Score base{3};
    *(base.*read)() += 2;
    return base.value;
}
