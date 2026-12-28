#!/usr/bin/env bash
# Apple Silicon only. Keep the emulator separate from IDF's C3-only tool.
set -euo pipefail
dest=$1
[[ $(uname -sm) == "Darwin arm64" ]] || { echo "Expected Apple Silicon" >&2; exit 1; }

check_machine() {
    DYLD_LIBRARY_PATH="$1/lib" "$1/qemu/bin/qemu-system-riscv32" --version |
        grep -F 'esp_develop_9.2.2_20261109' || return 1
    DYLD_LIBRARY_PATH="$1/lib" "$1/qemu/bin/qemu-system-riscv32" -machine help |
        grep -E '^esp32c6[[:space:]]'
}

if [[ -x "$dest/qemu/bin/qemu-system-riscv32" ]] && check_machine "$dest"; then
    exit 0
fi

stage=$(mktemp -d "$dest.XXXXXX")
trap 'rm -rf "$stage"' EXIT
base=https://github.com/espressif/qemu/releases/download/esp-develop-9.2.2-20261109
archive=qemu-riscv32-softmmu-esp_develop_9.2.2_20261109-aarch64-apple-darwin.tar.xz
checksum=18b6b9dc75463abce3a2f4c41feb93cc3c400938ced7d60e2cd7634622e250d7
curl -fsSL "$base/$archive" -o "$stage/emulator.tar.xz"
echo "$checksum  $stage/emulator.tar.xz" | shasum -a 256 -c -
mkdir "$stage/tools" "$stage/tools/lib" "$stage/tools/bottles"
tar -xf "$stage/emulator.tar.xz" -C "$stage/tools"

# The macOS binary dynamically links Homebrew libraries even in headless mode.
# Fetch bottles without installing or linking anything into the Homebrew prefix.
deps=(glib gettext pcre2 libgcrypt libgpg-error pixman sdl2-compat sdl3)
export HOMEBREW_NO_AUTO_UPDATE=1
brew fetch --force-bottle "${deps[@]}"
brew --cache --force-bottle "${deps[@]}" | while IFS= read -r bottle; do
    tar -xf "$bottle" -C "$stage/tools/bottles"
done
(
    cd "$stage/tools/lib"
    for file in ../bottles/*/*/lib/*.dylib; do
        ln -s "$file" .
    done
)
check_machine "$stage/tools"
if [[ -e "$dest" ]]; then
    echo "Existing QEMU installation failed validation: $dest" >&2
    exit 1
fi
mv "$stage/tools" "$dest"
