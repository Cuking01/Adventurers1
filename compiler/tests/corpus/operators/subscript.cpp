struct Weights {
    int values[3];
    int& operator[](int index) { return values[index]; }
    int operator[](int index) const { return values[index] * 2; }
};

int sum(const Weights& w) { return w[0] + w[1] + w[2]; }

int main() {
    Weights w{{4, 6, 3}};
    w[1] += w[0];
    return sum(w) * 100 + w[1];
}
