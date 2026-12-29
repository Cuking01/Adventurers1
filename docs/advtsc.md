# advtsc 开发记录

## 2026-12-29　标量程序与模块

advtsc 是单独的 TS 风格前端。独立词法、语法和类型检查器把模块图降到公共 IR，沿用 ADVO 对象格式、整程序优化、链接器、VM 后端和映像执行器。以一个根模块及其依赖为编译单元。用户代码暂不提供与 C++ 的混合链接。

在仓库根目录使用独立工具链的构建目录运行以下命令。

```sh
cmake --build build/advcc --target advtsc
build/advcc/advtsc -c compiler/examples/ts/lineup.ts -o build/advcc/team.o
build/advcc/advtsc -O2 build/advcc/team.o -o build/advcc/team.advm
build/advcc/advtsc --run --arg 25 --repeat 3 build/advcc/team.advm
```

示例连续输出 17、18、19。默认入口优先选择 decide，其次 main。顶层代码按依赖顺序执行一次，然后调用无参数的 void init()。导入使用具名导出和可选别名，先按当前文件的相对路径查找，再搜索 -I。拒绝循环导入。--emit-ir 查看 IR，-S 查看 VM 指令，--stats 查看实际费用。构建工具链时分别安装 advcc 和 advtsc 组件。

### 初始支持边界

- let 与 const 必须带初值。支持块作用域、函数、递归、if、for、while、do、break、continue、短路逻辑和条件表达式。函数参数要求类型标注，递归返回值需显式标注。
- number 是 binary64。未指定整数上下文时数字字面量默认为 number，整数上下文允许直接写整数常量。i64 和 u64 的运算遵循 VM 整数规则。混用有符号与无符号时显式转换，整数可提升为 number。整数与浮点转换可用 i64(x)、u64(x)、number(x)，位运算按 64 位执行。
- boolean 内部以全零或全一表示。数值条件中 ±0 与 NaN 为假。逻辑表达式保留所选操作数，当前要求左右类型相同。相等运算不提供 JavaScript 的宽松字符串转换。
- compiler/tests/ts/check.py 覆盖 O0/O1/O2 的结果、导入、一次初始化、重复执行、预算、诊断和从对象文件重载后生成等价映像。公共子集还可与 tsc 对照。
