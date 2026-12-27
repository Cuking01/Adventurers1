int order = 0;

struct Counter {
    int value = 0;
    Counter& operator=(const Counter& source) {
        order = order * 10 + source.value;
        value = source.value + 1;
        return *this;
    }
    Counter& operator=(Counter&& source) {
        order = order * 10 + source.value;
        value = source.value + 2;
        source.value = 0;
        return *this;
    }
};

struct Row {
    Counter cells[2];
};

struct Board {
    Row row;
};

int main() {
    Board source;
    Board copy;
    Board active;
    source.row.cells[0].value = 2;
    source.row.cells[1].value = 4;
    copy = source;
    active = static_cast<Board&&>(source);
    if (copy.row.cells[0].value != 3 || copy.row.cells[1].value != 5) return -1;
    if (active.row.cells[0].value != 4 || active.row.cells[1].value != 6) return -2;
    if (source.row.cells[0].value != 0 || source.row.cells[1].value != 0) return -3;
    return order;
}
