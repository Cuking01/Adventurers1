#include <typeinfo>
int main() {
    return sizeof(true ? typeid(int) : typeid(double)) == sizeof(std::type_info) ? 42 : 0;
}
