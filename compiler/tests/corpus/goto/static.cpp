int read(bool skip) {
    if (skip) goto stored;
    static int previous = 4;
    ++previous;
stored:
    return previous;
}
int main() {
    int a = read(false);
    return a + read(true);
}
