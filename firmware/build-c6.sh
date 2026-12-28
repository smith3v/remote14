#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
idf.py --version | grep -Fx 'ESP-IDF v5.4.2'
riscv32-esp-elf-gcc --version | grep -F 'esp-14.2.0_20241119'
idf.py -B build/c6 set-target esp32c6
idf.py -B build/c6 build
idf.py -B build/c6 size | tee build/c6/size.txt
python -m esp_idf_size.ng --format json2 build/c6/remote14.map > build/c6/size.json
python check_build.py | tee -a build/c6/size.txt
