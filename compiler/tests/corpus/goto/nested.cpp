int trace;
struct Trace {
    int id;
    ~Trace() { trace = trace * 10 + id; }
};
int main() {
    {
        Trace session{1};
        for (int i = 0; i < 3; ++i) {
            Trace turn{2 + i};
            for (int j = 0; j < 2; ++j) {
                Trace action{6 + j};
                if (i == 1 && j == 0) goto complete;
            }
        }
    }
complete:
    return trace;
}
