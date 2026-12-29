// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/function.objects/func.wrap/func.wrap.func/func.wrap.func.targ/target.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <functional>
#include <typeinfo>

int live;
struct Offset {
    int data[6];
    Offset(int n) { data[0] = n; ++live; }
    Offset(const Offset& other) { data[0] = other.data[0]; ++live; }
    ~Offset() { --live; }
    int operator()(int x) const { return x + data[0]; }
};
int twice(int x) { return 2 * x; }
int main() {
    using F = std::function<int(int)>;
    using Ptr = int(*)(int);
    {
        F fn = Offset(2);
        const F& view = fn;
        if (live != 1 || !fn.target<Offset>() || fn.target<int>()) return __LINE__;
        if (fn.target<Ptr>() || view.target<Ptr>() || view.target<int>()) return __LINE__;
        fn.target<Offset>()->data[0] = 4;
        if (view.target<Offset>()->data[0] != 4 || view(3) != 7) return __LINE__;
        fn = &twice;
        if (live || fn.target<Offset>() || view.target<Offset>()) return __LINE__;
        if (!fn.target<Ptr>() || !view.target<Ptr>() || *view.target<Ptr>() != &twice) return __LINE__;
    }
    return live ? __LINE__ : 0;
}
