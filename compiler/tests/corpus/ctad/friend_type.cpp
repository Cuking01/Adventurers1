template<class T> struct Reader;
template<class T> struct Writer;

template<class T> class Inventory {
    using Amount = T;
    T extra = 5;
    friend Reader<T>;
    friend struct Writer<T>;
};

template<class T> struct Reader {
    using Count = typename Inventory<T>::Amount;
    Count sum;
    Reader(T first, Count second) : sum(first + second + Inventory<T>{}.extra) {}
};

template<class T> struct Writer {
    static T read() { return Inventory<T>{}.extra; }
};

template<class Access> class Index {
    int item = 12;
    friend Access;
};

struct Admin {
    int get() { return Index<Admin>{}.item; }
};

int main() {
    Reader count(8, 12);
    Index<int> anonymous;
    return count.sum + Writer<int>::read() + Admin{}.get();
}
