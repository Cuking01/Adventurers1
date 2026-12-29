# 位操作与浮点舍入

脚本中的整数和 `double` 都占一个 64 位单元。需要与原生编译器对照时，建议显式写 `std::uint64_t` 或 `std::int64_t`。宿主的普通 `int` 往往只有 32 位。

```cpp
#include <bit>
#include <cmath>
#include <cstdint>

using U = std::uint64_t;
static_assert(std::bit_cast<U>(-0.0) == 0x8000000000000000ULL);
static_assert(std::bit_ceil(U(9)) == 16);

int main() {
    double signedValue = std::copysign(2.5, -0.0);
    return int(std::round(signedValue));
}
```

## 位模式

`std::bit_cast<To>(value)` 只接受有符号和无符号 64 位整数、`double` 之间的转换，支持常量求值。它保留全部 64 位，包括负零、无穷、NaN 的符号和载荷。浮点运算本身的 NaN 处理仍遵循 VM 规则。指针、布尔、字符、枚举和记录不能用作源类型或目标类型，即使它们恰好占用同样多的单元。

`compiler/stdlib/__adv_bit_cast` 由 `<bit>` 和 `<cmath>` 共用。内建调用 `__adv_bit_cast(To{}, value)` 用空构造标记目标类型，编译器只对第二个实参求值一次。常量求值与代码生成共用参数检查，运行期在需要重新标注 IR 类型时使用 `MOV`。

## 整数位操作

`<bit>` 中的以下接口按 64 位无符号整数处理。

| 函数 | 行为 |
| --- | --- |
| `has_single_bit`、`popcount` | 是否只有一位为 1，以及为 1 的位数 |
| `countl_zero`、`countl_one`、`countr_zero`、`countr_one` | 从高位或低位数连续相同的位，最多 64 位 |
| `bit_width` | 表示该值所需的最少位数，零返回 0 |
| `bit_floor`、`bit_ceil` | 分别取不大于或不小于输入的最近 2 的幂。输入为零时分别返回 0 和 1 |
| `rotl`、`rotr` | 循环移位，负数表示反向，距离按 64 取模 |

`bit_ceil(x)` 在 x 大于 2 的 63 次方时没有可表示的结果。脚本库约定返回 0。此扩展不能用原生 C++ 标准库作对照，对照程序应先判断范围。

## 浮点分类与舍入

`<cmath>` 只处理 `double`。`signbit` 读取符号位，能区分正负零。`copysign` 只替换符号位。`isnormal` 对零、次正规数、无穷和 NaN 返回假。

`trunc` 向零取整，`floor` 向负无穷取整，`ceil` 向正无穷取整，`round` 取最近整数并在距离相同时远离零。结果仍为 `double`，保留零的符号。它们按 binary64 指数和尾数处理分数部分，能区分 0.5 和略小于它的相邻浮点数，不依赖宿主舍入模式。脚本库对无穷和 NaN 原样返回，不提供浮点异常标志。

常量表达式使用头文件的指数和掩码实现。运行时四个入口分别生成 FRINT 的模式 0、1、2、3。TS 的 Math.round 使用另一个中点规则，生成模式 4。Number.isInteger 与 Number.isSafeInteger 使用模式 0 再进行范围和相等性判断。旧 TS 对象需要的 __ts_round 入口仍保留在库中。

## 验证

`compiler/tests/corpus/bit` 覆盖整数边界、随机位模式、舍入边界与编译期求值。对照时按位比较零的符号，分别验证 NaN 的分类和位模式往返。

```sh
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite bit --cxx g++ --cxx clang++ --check-headers --ubsan
```
