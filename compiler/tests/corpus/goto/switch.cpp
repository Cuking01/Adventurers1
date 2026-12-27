int trace;
struct Marker {
    int n;
    ~Marker() { trace = trace * 10 + n; }
};
int main() {
    int total = 0;
    for (int n = 0; n < 4; ++n) {
        switch (Marker scope{n + 1}; n) {
        case 0:
            goto score;
        case 1:
        score:
            total += scope.n;
            break;
        case 2: {
            Marker item{7};
            goto done;
        }
        default:
            return -1;
        }
    }
done:
    return trace * 10 + total;
}
