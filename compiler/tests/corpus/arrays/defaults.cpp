struct Entry {
    int n = 3;
    int sum[8] = {5, 8};
};

int main() {
    Entry entries[4][18] = {};
    int sum = 0;
    for (auto& row : entries)
        for (const auto& x : row)
            sum += x.n + x.sum[0] + x.sum[1] + x.sum[7];
    return sum;
}
