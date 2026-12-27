struct Span {
    int* p;
    operator int*() const;
};
Span::operator int*() const { return p; }
int read(const int* p) { return p[1]; }
int main() {
    int items[] = {3, 5, 9};
    Span s{items};
    Span empty{nullptr};
    int* raw = s;
    s[1] += 2;
    return !empty && s ? read(s) + *s + *(s+2) + raw[1] : 0;
}
