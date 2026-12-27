template <typename T> struct Model;
template <class T> struct Model<T*>;
template <class V> struct Model {
    V number;
};
using View = Model<int*>;
View* active;

template <typename Item> struct Model<Item*> {
    Item* item;
    int read() const { return *item; }
};

int main() {
    Model<int> number{5};
    View view{&number.number};
    active = &view;
    number.number += 4;
    return active->read();
}
