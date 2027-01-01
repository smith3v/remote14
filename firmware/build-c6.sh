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
idf.py -B build/c6 set-target esp32c6
idf.py -B build/c6 -DREMOTE14_DASH14_ORIGIN="${DASH14_ORIGIN:-}" -DREMOTE14_TOUCH_TRACE="${TOUCH_TRACE:-0}" build
idf.py -B build/c6 size | tee build/c6/size.txt
python -m esp_idf_size.ng --format json2 build/c6/remote14.map > build/c6/size.json
python check_build.py | tee -a build/c6/size.txt
if [[ -n "${REMOTE14_COMMIT:-}" ]]; then
    python bundle.py package "$REMOTE14_COMMIT"
    python -B test_bundle.py
    python -B test_backup.py
fi
