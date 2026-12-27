int trace;
struct Marker {
    int n;
    ~Marker() { trace = trace * 10 + n; }
};
int main() {
    {
        Marker turn{1};
        {
            Marker effect{3};
            goto restore;
        }
        trace = 4;
    restore:
    }
    return trace;
}
