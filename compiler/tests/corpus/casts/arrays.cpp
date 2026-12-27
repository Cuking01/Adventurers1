int sum(const int (*p)[3]) {
    return (*p)[0] + (*p)[1] + (*p)[2];
}
int main() {
    int row[3] = {3, 5, 7};
    const int(&view)[3] = row;
    auto& ref = const_cast<int(&)[3]>(view);
    ref[1] += 1;
    auto ptr = const_cast<int(*)[3]>(&view);
    (*ptr)[0] += 1;
    return sum(&row);
}
