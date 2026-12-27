int centered(int index) {
    int costs[3] = {9, 17, 42};
    const int* center = costs + 1;
    return center[index % 2];
}

int main() {
    return centered(-3) + 100 * centered(-4) + 10000 * centered(5);
}
