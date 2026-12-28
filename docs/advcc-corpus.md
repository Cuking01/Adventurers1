# advcc 固定语料的并行差分测试

compiler/tests/differential.py 将同一份小程序交给原生编译器和 advcc，核对完整的有符号十进制返回值。原生一端直接运行可执行文件，只应使用可信语料。跨多次决策的策略测试另见 docs/advcc-differential.md。

## 常用命令

在仓库根目录运行全量语料，同时检查原生标准库与脚本头。

```sh
python3 -B compiler/tests/differential.py \
    --advcc build/advcc/advcc --suite all --cxx g++ --check-headers --jobs 4
```

定位一组差异时，可以关闭并发，指定种子，让 GCC 和 Clang 各自检查一次。下面的命令还会逐字节核对两份 advcc 构建生成的映像。

```sh
python3 -B compiler/tests/differential.py \
    --advcc build/advcc/advcc --peer-advcc build/adv-clang/advcc \
    --cxx g++ --cxx clang++ --suite basic --seed 0x38d --generated 12 \
    --jobs 1 --verbose --ubsan --keep-going
```

- `--suite` 可重复。默认检查 basic。选择 all 时按目录名排序，各目录内按文件名排序。basic 的固定用例之后附加生成用例，默认从种子 0xadcc 开始连续生成 8 个。用 `--generated 0` 可以关闭生成。
- 原生编译器使用 `-O2`，按语料选择 C++17、20 或 23。每个不同的 `--cxx` 命令只编译一次公共驱动，所有用例共享只读目标文件。`--ubsan` 对原生用例开启未定义行为检查。
- `--check-headers` 会对含尖括号包含指令的用例再用脚本头编译一次。依赖原生分配函数的 allocation 和 allocator 除外。若原生库没有可用的 std::expected，该编译器对 expected 组只检查脚本头。
- advcc 分别执行 O0、O1、O2。`--peer-advcc` 和 `--compare-advcc` 是同一选项。提供第二个编译器时，两端都从 compiler/stdlib 取脚本头，按优化级别比较 ADVM 文件。主编译器负责执行，第二个编译器只生成映像。`--native-only` 会跳过 advcc，不能同时指定第二个编译器。

## 并发与失败处理

`--jobs N` 按用例并行。默认根据进程可使用的 CPU 数选择 1 到 4 个线程。内存紧张时可用 `--jobs 1` 串行运行。每个线程在一份用例内依次编译和执行各个版本，各用例有独立的临时目录。主线程最多提前提交 4 × N 个尚未报告的用例，始终按输入顺序汇总结果。

`--timeout` 单位为秒，默认值 20 分别作用于每次编译和每次执行。队列等待不计入超时。默认报告到输入顺序中的首个失败，取消尚未启动的任务，等待已启动的用例退出后清理临时目录。已提前运行的后续用例不会计入这次汇总。加 `--keep-going` 可保留全部结果。生成用例失败时输出完整源码，映像不同时输出首个差异字节的位置和两个文件长度。

## 验证

compiler/tests/differential_test.py 使用模拟编译命令检查调度、临时文件隔离、超时、头文件回退与映像比对，可独立运行。

```sh
python3 -B compiler/tests/differential_test.py
```

在 916ac36 的独立 Linux x86-64 快照上，以 Python 3.12、GCC 13.3 和同一份 advcc 运行 `--suite all --check-headers --verbose`。676 项均通过，其中 238 项也使用脚本头编译。三次输出逐字节相同。下列数字各取一次墙钟时间，仅用于说明这次改动的效果。

| 运行方式 | 耗时 |
|---|---:|
| 改动前串行 | 41.93 秒 |
| --jobs 1 | 45.10 秒 |
| --jobs 4 | 12.57 秒 |

## 对照两个 Release 构建

建议使用两个空构建目录，避免 CMake 继续使用旧缓存中的编译器。以下命令假设 GCC 13 和 Clang 18 已在搜索路径中。

```sh
cmake -S compiler -B build/advcc-gcc-release -G Ninja -DBUILD_TESTING=OFF \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake -S compiler -B build/advcc-clang-release -G Ninja -DBUILD_TESTING=OFF \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++-18
cmake --build build/advcc-gcc-release --parallel 6 --target advcc
cmake --build build/advcc-clang-release --parallel 6 --target advcc
python3 -B compiler/tests/differential.py --suite all \
    --advcc build/advcc-gcc-release/advcc --peer-advcc build/advcc-clang-release/advcc \
    --cxx g++ --cxx clang++-18 --ubsan --check-headers --jobs 7 --timeout 45 \
    --seed 771238 --generated 256 --keep-going
```

2026-12-28 在 Linux x86-64 上用 5bd3e44 的编译器代码复核。1,709 个固定程序和 256 个生成程序全部通过，两个 Release 构建在三个优化档生成的 5,895 对 ADVM 逐字节相同。653 个程序另用脚本头对照。测试环境的 Clang 18 与 libstdc++ 组合未提供原生 std::expected，Clang 对该组使用脚本头，GCC 13 仍检查原生实现。UBSan 检查的是原生参考程序。另在 Clang 18 Debug 下对工具链本身开启 ASan、UBSan 和 float-cast-overflow，独立工程的 35 项测试全部通过。
