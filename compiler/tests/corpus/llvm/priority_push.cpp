// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/containers/container.adaptors/priority.queue/priqueue.members/push.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <queue>

int main() {
    std::priority_queue<int> pending;
    int input[] = {1, 3, 2};
    int maximum[] = {1, 3, 3};
    for (int i = 0; i < 3; ++i) {
        pending.push(input[i]);
        if (pending.top() != maximum[i]) return __LINE__;
    }
    pending.pop();
    return pending.top() == 2 ? 0 : __LINE__;
}
