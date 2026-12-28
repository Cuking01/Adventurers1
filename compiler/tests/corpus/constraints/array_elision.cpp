template <class Row>
concept Full = requires { new Row[1]{1, 2}; };

template <class T>
concept Mixed = requires { new T[2][2]{1, 2, {3}}; };

static_assert(Full<int[2]> && !Full<int[1]> && !Full<int* [2]>);
static_assert(Mixed<int> && !Mixed<int*>);

int main() {
    return Full<int[2]> + 2 * Mixed<int>;
}
