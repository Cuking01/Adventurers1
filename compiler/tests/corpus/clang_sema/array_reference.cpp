// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for execution from Clang 18.1.8 SemaCXX/overload-call.cpp, rdar9173984.
template<class T, unsigned long N>
int measure(const T (&array)[N]) { return N + array[0]; }
template<class T>
int measure(const T* data) { return *data; }
int main() {
    int values[]{19, 11, 7, 5};
    int* first = values;
    return measure(values) + measure(first);
}
