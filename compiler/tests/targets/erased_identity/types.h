#pragma once
#include <any>
#include <functional>

struct Record {
    int n;
    int operator()(int arg) const { return n + arg; }
};

std::any store(int value);
std::function<int(int)> callback(int value);
