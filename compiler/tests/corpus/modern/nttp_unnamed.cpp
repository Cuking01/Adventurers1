// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaTemplate/temp_arg_nontype_cxx20.cpp, UnnamedBitfield.
#include <type_traits>
struct Marker {
    unsigned : 16;
};
template<Marker M> struct Tag {
    static constexpr const Marker* get() { return &M; }
};
constexpr Marker marker;
static_assert(std::is_same_v<Tag<marker>, Tag<Marker{}>>);
static_assert(std::is_same_v<Tag<marker>, Tag<(Marker())>>);
int main() { return Tag<marker>::get() == Tag<Marker{}>::get() ? 42 : 1; }
