#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
idf.py --version | grep -Fx 'ESP-IDF v5.4.2'
riscv32-esp-elf-gcc --version | grep -F 'esp-14.2.0_20241119'
# The Linux IDF container has no Node runtime for the shared font generator.
if [[ $(uname -sm) == "Linux x86_64" ]]; then
    package=node-v24.24.0-linux-x64
    mkdir -p build/tools
    archive="build/tools/$package.tar.gz"
    curl -fsSL "https://nodejs.org/dist/v24.24.0/$package.tar.gz" -o "$archive"
    echo "dde10a3a9dc4b3a942ecd0aef322dd9ed3ad869eebe7988cfba8101efd6ea937  $archive" | sha256sum -c -
    tar -xzf "$archive" -C build/tools "$package/bin/node" "$package/LICENSE"
    export PATH="$PWD/build/tools/$package/bin:$PATH"
fi
out=build/c6
mode=OFF
if [[ ${1:-} == selftest ]]; then
    out=build/selftest-c6
    mode=ON
    export REMOTE14_COMMIT="${REMOTE14_COMMIT:-$(git rev-parse HEAD)}"
    mkdir -p "$out"
    # Separate cache and SDK configuration from the normal flash target.
    idf.py -B "$out" -DIDF_TARGET=esp32c6 -DSDKCONFIG="$PWD/$out/sdkconfig" \
        -DREMOTE14_SELFTEST=ON reconfigure build
else
    idf.py -B "$out" set-target esp32c6
    idf.py -B "$out" -DREMOTE14_SELFTEST=OFF -DREMOTE14_TOUCH_TRACE="${TOUCH_TRACE:-0}" build
fi
idf.py -B "$out" size | tee "$out/size.txt"
python -m esp_idf_size.ng --format json2 "$out/remote14.map" > "$out/size.json"
python check_build.py "$out" | tee -a "$out/size.txt"
if [[ $mode == ON ]]; then
    grep -aq 'R14ST BEGIN' "$out/remote14.bin"
elif grep -aq 'R14ST' "$out/remote14.bin"; then
    echo "Unexpected self-test code in production image" >&2
    exit 1
elif [[ -n "${REMOTE14_COMMIT:-}" ]]; then
    python bundle.py package "$REMOTE14_COMMIT"
    python -B test_bundle.py
    python -B test_backup.py
fi
