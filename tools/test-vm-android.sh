#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
abi=${1:-arm64-v8a}
mode=${2:-device}
sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
ndk=${ANDROID_NDK_HOME:-$sdk/ndk/29.0.14206865}
adb=${ADB:-$sdk/platform-tools/adb}
case $abi in arm64-v8a|x86_64) ;; *) echo "Unsupported ABI: $abi" >&2; exit 2 ;; esac
dir=build/android/$abi
flags=()
runner=()
case $mode in
    build|device) ;;
    static)
        dir=build/android-static/$abi
        flags=(-DCMAKE_EXE_LINKER_FLAGS=-static)
        if [[ $abi == arm64-v8a && $(uname -m) != aarch64 ]]; then
            runner=("${QEMU_AARCH64:-qemu-aarch64}")
        fi ;;
    *) echo "Usage: $0 [arm64-v8a|x86_64] [device|build|static]" >&2; exit 2 ;;
esac
cmake -S . -B "$dir" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_static \
    -DADVENTURERS_CLIENT=OFF -DCMAKE_BUILD_TYPE=Release "${flags[@]}"
cmake --build "$dir" --parallel 6 --target vm_test vm_float_test vm_replay_test vm_bench vm_cache_bench
if [[ $mode == build ]]; then exit 0; fi

ref=build/vm-release
cmake -S . -B "$ref" -G Ninja -DADVENTURERS_CLIENT=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build "$ref" --target vm_float_test
"$ref/vm/vm_float_test" --dump > "$ref/linux-float.txt"
if [[ $mode == device ]]; then
    remote=$("$adb" shell -T 'mktemp -d /data/local/tmp/adventurers.XXXXXXXX')
    [[ $remote =~ ^/data/local/tmp/adventurers\.[[:alnum:]]+$ ]]
    trap '"$adb" shell -T rm -rf "$remote"' EXIT
    "$adb" push "$dir"/vm/{vm_test,vm_float_test,vm_bench,vm_cache_bench} "$dir/vm_replay_test" "$remote/"
    "$adb" shell -T "chmod 700 $remote/*"
fi

run_test() {
    if [[ $mode == device ]]; then
        "$adb" shell -T "$remote/${1##*/}" "${@:2}"
    else
        "${runner[@]}" "$dir/$1" "${@:2}"
    fi
}

{
    run_test vm/vm_test
    run_test vm_replay_test
    run_test vm/vm_float_test
    run_test vm/vm_float_test --dump > "$dir/float.txt"
    cmp "$ref/linux-float.txt" "$dir/float.txt"
    echo "$abi ($mode) float dump matches Linux"
    if [[ $mode == device ]]; then
        run_test vm/vm_bench
        run_test vm/vm_cache_bench --limit-only
    fi
    echo 'All VM checks passed'
} | tee "$dir/vm-results.txt"
