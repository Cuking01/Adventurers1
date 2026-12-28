template <class T> struct Row {
    template <class> struct Data;
    auto read() const {
        Data<T> x{amount};
        return x.n;
    }
    T amount;
};
Row<int> row{7};
template <class T> template <class V> struct Row<T>::Data {
    V n;
};
int main() {
    return row.read();
}
