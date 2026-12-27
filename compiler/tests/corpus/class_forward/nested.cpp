struct Table {
    template <class T> struct Row;
    using Item = Row<int>;
    Item* first;
    template <class Value> struct Row {
        Value value;
        Row* next;
    };
};

int main() {
    Table::Item tail{2, nullptr};
    Table::Item head{4, &tail};
    Table table{&head};
    return table.first->value * 10 + table.first->next->value;
}
