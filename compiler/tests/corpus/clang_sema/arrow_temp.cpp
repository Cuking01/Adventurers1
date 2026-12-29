// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/operator-arrow-temporary.cpp, PR9615.
int live, calls;
struct Data { int get() const { return 20 + live; } };
template<int N> struct Proxy {
    Data* item;
    Proxy(Data* data) : item(data) { live += N; }
    Proxy(const Proxy&) = delete;
    ~Proxy() { live -= N; ++calls; }
    Data* operator->() const { return item; }
};
struct Handle {
    Data data;
    Proxy<3> operator->() { return &data; }
};
int main() {
    Handle handle;
    int n = handle->get();
    return n + live + calls * 10;
}
