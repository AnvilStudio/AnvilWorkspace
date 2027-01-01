#!/usr/bin/env bash
# CPU-only renderer ownership regression.
set -euo pipefail
cd "$(dirname "$0")/.."
build_dir="$(mktemp -d)"
trap 'rm -rf "$build_dir"' EXIT
"${CXX:-c++}" -std=c++20 -DPLATFORM_WIN64 -pthread \
    -I src -I src/Util -I src/Util/Serialize -I src/Render -I src/Core \
    -I vendor/glm -I vendor/imgui -I vendor/entt/single_include \
    src/Render/QueueChain.cpp tests/QueueChainTest.cpp src/Util/AnvLog/log.cpp \
    -o "$build_dir/queue-test"
"$build_dir/queue-test"
