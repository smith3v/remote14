#!/usr/bin/env bash
# Keep PATH and ESP-IDF activation private to each Make recipe.
set -eo pipefail
action=$1
# Resolve relative bundle paths from the Make invocation, before changing directory.
case "$action" in
    verify-bundle|flash-bundle)
        bundle=${BUNDLE:?Missing bundle directory}
        [[ "$bundle" == /* ]] || bundle="$PWD/$bundle"
        ;;
esac
cd "$(dirname "$0")/.."
root=${REMOTE14_HOME:-"$HOME/esp/remote14-tools"}
qemu="$root/qemu-esp-9.2.2-20261109"
host="$root/build-tools"
node_version=v24.24.0
node_package="node-$node_version-darwin-arm64"
node="$root/$node_package/bin/node"
idf="$root/esp-idf-v5.4.2"
unset IDF_PYTHON_ENV_PATH PYTHONPATH PYTHONHOME VIRTUAL_ENV
export IDF_TOOLS_PATH="$root" PYTHONNOUSERSITE=1 PIP_REQUIRE_VIRTUALENV=true

fail() { echo "$*" >&2; exit 1; }

case "$root" in
    /*) ;;
    *) fail "REMOTE14_HOME must be an absolute path" ;;
esac
case "$root" in
    *" "*|*:*) fail "Choose a REMOTE14_HOME without spaces or colons" ;;
esac

# Verification imports only the standard library and needs no SDK or submodules.
if [[ "$action" == verify-bundle ]]; then
    if [[ -x "$host/bin/python" ]]; then
        exec "$host/bin/python" -I -S bundle.py verify "$bundle"
    fi
    exec python3 -I -S bundle.py verify "$bundle"
fi

# Keep the base interpreter first until export.sh selects the IDF venv.
python_bin="$(brew --prefix python@3.14)/libexec/bin"
[[ -x "$python_bin/python3" ]] || fail "Install Python with brew install python@3.14"
export PATH="$python_bin:$host/bin:$PATH"

# Install just the runtime and license. No global npm or Homebrew changes.
setup_node() (
    [[ $(uname -sm) == "Darwin arm64" ]] || fail "Run make setup on Apple Silicon"
    if [[ -x "$node" && $("$node" --version) == "$node_version" ]]; then
        return
    fi

    local archive checksum
    checksum=a729e07b7a04780eaf657544ab0a6d6c25a64a06f835cbc4caf50d9fe4126e14
    archive=$(mktemp "$root/node.XXXXXX")
    trap 'rm -f "$archive"' EXIT
    curl -fsSL "https://nodejs.org/dist/$node_version/$node_package.tar.gz" -o "$archive"
    echo "$checksum  $archive" | shasum -a 256 -c -
    tar -xzf "$archive" -C "$root" "$node_package/bin/node" "$node_package/LICENSE"
    "$node" --version
)

case "$action" in
    setup)
        git submodule update --init --depth 1 -- vendor/lvgl
        python3 -m venv "$host"
        "$host/bin/python" -m pip install cmake==3.31.6 ninja==1.13.2
        setup_node
        ;;
    setup-device)
        if [[ ! -d "$idf/.git" ]]; then
            git clone --depth 1 --branch v5.4.2 https://github.com/espressif/esp-idf.git "$idf"
        fi
        [[ $(git -C "$idf" rev-parse HEAD) == f5c3654a1c2d2a01f7f67def7a0dc48e691f63c0 ]] ||
            fail "Expected ESP-IDF v5.4.2 in $idf"
        git -C "$idf" submodule update --init --recursive --depth 1 --jobs 8
        "$idf/install.sh" esp32c6
        source "$idf/export.sh"
        python -m pip check
        ;;
    *)
        [[ -x "$host/bin/cmake" && -f vendor/lvgl/CMakeLists.txt ]] || fail "Run make setup first"
        ;;
esac

case "$action" in
    test)
        "$host/bin/python" -B selftest/test_collect.py
        cmake -S host -B build/host -DREMOTE14_SIM=OFF
        cmake --build build/host --parallel
        ctest --test-dir build/host --output-on-failure --no-tests=error
        ;;
    test-sim|sim)
        [[ -x "$node" ]] || fail "Run make setup to install the simulator tools"
        cmake -S host -B build/sim -DREMOTE14_SIM=ON -DREMOTE14_NODE:FILEPATH="$node"
        cmake --build build/sim --target remote14_sim --parallel
        if [[ "$action" == sim ]]; then
            exec build/sim/remote14_sim
        fi
        ctest --test-dir build/sim -R '^simulator$' --output-on-failure --no-tests=error
        ;;
    setup-qemu) bash qemu/setup.sh "$qemu" ;;
    build-selftest|flash-selftest|test-device|test-selftest-qemu|build|probe|backup|flash|monitor|flash-bundle|test-qemu|sim-qemu)
        [[ -f "$idf/export.sh" ]] || fail "Run make setup-device first"
        source "$idf/export.sh"
        export PATH="$(dirname "$node"):$PATH"
        case "$action" in
            build) bash build-c6.sh ;;
            build-selftest) bash build-c6.sh selftest ;;
            flash-selftest)
                bash build-c6.sh selftest
                (cd build/selftest-c6 && python -I -m esptool --chip esp32c6 --port "$PORT" write_flash @flash_args)
                ;;
            test-device) python -I selftest/collect.py "$PORT" ;;
            test-selftest-qemu) bash qemu/test.sh "$qemu" selftest ;;
            test-qemu) bash qemu/test.sh "$qemu" ;;
            sim-qemu) bash qemu/test.sh "$qemu" interactive ;;
            probe) esptool.py --port "$PORT" flash_id ;;
            backup) python -I backup.py "$PORT" ;;
            flash)
                bash build-c6.sh
                idf.py -B build/c6 -p "$PORT" flash
                ;;
            flash-bundle) python -I bundle.py flash "$bundle" "$PORT" ;;
            monitor) python -I -m esp_idf_monitor --target esp32c6 --port "$PORT" --baud 115200 ;;
        esac
        ;;
esac
