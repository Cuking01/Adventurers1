int trace;
struct Mark {
    int id;
    ~Mark() { trace = trace * 10 + id; }
};
int main() {
    int step = 0;
    {
        Mark outer{8};
    restart:
        const Mark& current = Mark{++step};
        Mark tail[]{{4}, {5}};
        if (current.id < 2) goto restart;
        trace += outer.id;
    }
    return trace;
}
