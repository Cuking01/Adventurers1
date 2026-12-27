struct Cell {
    int x;
    int y;
};

Cell move(Cell start, int dx) {
    start.x += dx;
    return {start.x, start.y + 1};
}

int main() {
    Cell start{1, 4};
    Cell current = move(move(start, 2), 3);
    return start.x * 1000 + current.x * 100 + start.y * 10 + current.y;
}
