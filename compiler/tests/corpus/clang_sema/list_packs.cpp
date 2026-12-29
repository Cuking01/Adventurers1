// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx0x-initializer-stdinitializerlist.cpp,
// ParameterPackNestedInitializerLists_PR23904c3.
#include <initializer_list>
#include <type_traits>
template<class... T>
int score(std::initializer_list<std::initializer_list<T>>... rows) {
    return (0 + ... + (std::is_same_v<T, char> ? 10 : 1)) + (0 + ... + rows.size());
}
int main() {
    return score({{0}}, {{'x'}}) + score({{0}}, {{{}, 'z'}}) + score({{0}, {{}}}) + score({{0, {}}});
}
