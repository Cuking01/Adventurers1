int total;
struct Log {
    int n;
    Log(int v) : n(v) {}
    ~Log() { total += n; }
    void add() { ++n; }
};
int main() {
    int n = 3;
    for (int i = 0; i < n; ++i)
        Log(i + 1);
    if (n)
        Log(n).add();
    else
        Log(5).add();
    int(v) = 4;
    int(&alias) = v;
    int(array)[2] = {2, 5};
    alias += array[1];
    return total * 10 + v;
}
