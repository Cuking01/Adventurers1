int main() {
    int cells[2048] = {7, 11, 13};
    for (int i = 3; i < 2048; ++i)
        if (cells[i] != 0) return -1;
    cells[1999] = 37;
    return cells[0] * 1000 + cells[1] + cells[2] + cells[1999];
}
