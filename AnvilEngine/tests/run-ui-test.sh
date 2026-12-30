#!/usr/bin/env bash
# CPU-only regression test; no graphics driver or window is required.
set -euo pipefail
cd "$(dirname "$0")/.."
build_dir="$(mktemp -d)"
trap 'rm -rf "$build_dir"' EXIT
# Select the existing Vulkan declarations on non-Apple POSIX hosts for this
# isolated translation unit. This is not an Anvil Linux runtime build.
"${CXX:-c++}" -std=c++20 -DPLATFORM_WIN64 \
    -I src -I src/Util -I src/Util/Serialize -I src/Render -I src/Core \
    -I vendor/glm -I vendor/imgui -I vendor/SlateUI/include -I vendor/entt/single_include \
    src/Render/UI/UI.cpp src/Render/UI/UISerialization.cpp tests/UIEngineTest.cpp vendor/SlateUI/src/Core/Context.cpp \
    src/Util/Serialize/Serializer.cpp src/Util/FileSys/File.cpp src/Util/AnvLog/log.cpp \
    vendor/imgui/imgui.cpp vendor/imgui/imgui_draw.cpp \
    vendor/imgui/imgui_widgets.cpp vendor/imgui/imgui_tables.cpp \
    -o "$build_dir/ui-test"
"$build_dir/ui-test" "$build_dir/test.scene"
