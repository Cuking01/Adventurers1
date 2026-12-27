# advcc 跨平台回归

tools/test-advcc-targets.py 在 Linux 主机上运行预先构建的程序。默认同时测试 Linux、Wine 下的 Windows x64 程序和通过 adb 连接的 Android arm64 真机。测试脚本需要 Python 3.9 或更高版本，不会启动构建或下载依赖。

## 准备构建

已有相应构建目录时，只需确保三套程序来自同一版源码。以下命令用于从仓库根目录首次配置，示例选择 MinGW-w64 静态链接和 Android NDK 29。交叉构建时关闭游戏客户端可省去 raylib。

```bash
cmake -S compiler -B build/advcc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake -S . -B build/win -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DADVENTURERS_CLIENT=OFF -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ -DCMAKE_EXE_LINKER_FLAGS=-static
sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
ndk=${ANDROID_NDK_HOME:-$sdk/ndk/29.0.14206865}
cmake -S . -B build/android/arm64-v8a -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DADVENTURERS_CLIENT=OFF -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_static

for dir in build/advcc build/win build/android/arm64-v8a; do
    cmake --build "$dir" --parallel 6 --target advcc \
        advcc_{source,cpp,diagnostics,ir,simplify,image,backend,promote,inline,runtime}_test \
        advcc_{combine,cfg,scalarize,licm,memory,ranges,link,object,prune}_test advcc_host advcc_bench
done
```

## 运行

```bash
python3 tools/test-advcc-targets.py
python3 tools/test-advcc-targets.py --skip-android
python3 tools/test-advcc-targets.py --skip-windows --tests cpp runtime
python3 tools/test-advcc-targets.py --host-dir build/adv-clang --skip-android --skip-windows
```

- 用 `--host-dir`、`--win-dir`、`--android-dir` 覆盖构建目录。支持从 compiler 单独构建，也会查找根工程的 compiler 子目录。
- Windows 默认按环境变量 WINE、wine64、wine 的顺序查找。单独解包 Debian 或 Ubuntu 的 Wine 时可传 `--wine-tools DIR`，目录下需有 root/usr/lib/wine/wine64、root/usr/lib/wine/wineserver64、root/usr/lib/x86_64-linux-gnu/wine 和已初始化的 wine 前缀。
- Android 可用 ADB 指定 adb 路径，多台设备时用 ANDROID_SERIAL 选定目标。脚本会固定设备序列号，在 /data/local/tmp 下新建随机目录，推送所选测试、程序和用例，结束时只清理本次创建的目录。请等脚本退出再断开设备。
- 默认运行脚本 TESTS 清单内的独立测试及 CLI 验证。`--tests cpp runtime` 只选两组独立测试，仍会验证 CLI。单写 `--tests` 只验证 CLI，`--skip-cli` 可单独跳过 CLI。缺少所选目标或命令失败时脚本以非零状态退出。

## 验证范围

三个平台各自用 -O0、-O1、-O2 编译四组带头文件的用例。第一组覆盖动态全局初始化、init、数组引用转发、模板、闭包、范围循环、非虚多继承、虚分派、整数位运算和浮点换算。每个实例连续调用三次 decide，要求输出依次为 -222、-217、-212。第二组取自 compiler/tests/targets/library.cpp。它使用同一份脚本标准库，覆盖 std::array、std::span、模板成员、类型判断、Lambda 和固定池的普通及数组分配，要求三次决策依次返回 9、17、25，并且每次都归还完整的池容量。第三组使用 compiler/examples/team/team.advlink，重复链接同一策略两次，由团队入口仲裁，三次输出为 10802、10904、21106。第四组取自 compiler/tests/targets/templates.cpp，使用模板构造、下标序列、折叠表达式、显式模板 Lambda、optional 和 expected。三次输出为 4、1、-1，最后一次选择走错误分支。四组都关闭隐式头文件搜索，防止误用本地不同版本的脚本库。

每个目标还要执行 Linux 生成的映像，Linux 也执行目标生成的映像。同档位直接逐字节比较 ADVM，另打印 SHA256 便于核对日志。

这里的映像一致性检查只覆盖这三组回归用例。其他有定义行为程序与 GCC、Clang 的差分测试由宿主构建中的 advcc_differential 负责。Wine 覆盖 Windows 二进制及其运行库，原生 Windows 环境仍可单独运行测试程序。

## 比较两份本地编译器

还可以对全部差分程序逐档检查两个宿主构建的 ADVM。给两份编译器指定同一份脚本头，排除安装目录内容不同带来的影响。

```sh
python3 compiler/tests/differential.py --suite all --check-headers \
    --advcc build/advcc/advcc --compare-advcc build/adv-clang/advcc --cxx g++
```

这个检查曾定位到结构体复制时 GCC 和 Clang 对宿主 C++ 函数实参采用不同求值顺序。生成 IR 的调用会改变指令序列，需要显式规定先后。跨编译器比较是回归手段，回放契约仍以同一份 ADVM 为准。
