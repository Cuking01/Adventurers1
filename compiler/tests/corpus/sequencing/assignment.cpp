int order = 0;

struct Stock {
    int values[2] = {2, 5};
    int& operator[](int index) {
        order = order * 10 + 4;
        return values[index];
    }
};

Stock items;

Stock& stock() {
    order = order * 10 + 2;
    return items;
}

int slot() {
    order = order * 10 + 3;
    return 1;
}

int amount() {
    order = order * 10 + 1;
    return 3;
}

int main() {
    stock()[slot()] += amount();
    return order * 10 + items.values[1];
}
