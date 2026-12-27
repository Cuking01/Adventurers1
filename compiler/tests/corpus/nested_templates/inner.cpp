struct Registry {
  private:
    template <class T> struct Item {
        T value;
    };
    template <class T> using Row = Item<T>;

  public:
    template <class T> static T copy(T v) {
        Row<T> item{v};
        return item.value;
    }
};
int main() {
    return Registry::copy(15);
}
