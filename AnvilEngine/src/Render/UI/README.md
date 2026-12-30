# Game UI (Phase 1)

UIEngine starts with an empty root container; no sample panel or label is
created automatically. Use its handle-based API to build a tree. For example,
after constructing a UIEngine:

```cpp
using slate::Anchor;
using slate::ElementType;

auto panel = ui.CreateElement(ElementType::Panel);
ui.GetElement(panel)->transform = {Anchor::TOP_LEFT, {24, 24}, {300, 120}, {0, 0}};
ui.GetElement(panel)->style.color = {0.14f, 0.22f, 0.34f, 0.94f};

auto label = ui.CreateElement(ElementType::Text, panel);
ui.GetElement(label)->transform.anchor = Anchor::TOP_LEFT;
ui.GetElement(label)->transform.offset = {12, 12};
ui.GetElement(label)->text = "Hello, Anvil!";
ui.GetElement(label)->font_size = 24.f;
```

Call `ui.Render(width, height)` before the corresponding Renderer2D scene
submission. Forge and SceneLayer already call Render for their own UIEngine
instances. Phase 2 will replace those separate trees with scene-owned UI.

- Container is invisible and groups children.
- Panel draws a solid colored quad; Text draws tinted ASCII glyphs.
- Image draws an Anvil Texture assigned through `ui.SetImage(handle, texture)`.
- Set `style.visible = false` to hide an element and all its descendants.
- CreateElement attaches to the root by default; DestroyElement recursively
  destroys children; Reparent moves an existing subtree.
- Keep handles, not element pointers, across creation/destruction. Use the
  UIEngine methods for relationships and lifetime; do not edit pool internals.

Font rendering uses one dedicated, immutable atlas per UIEngine, baked at
32 pixels using ImGui's embedded default font. All printable ASCII glyphs
are packed up front and scaled to each label size. Unicode, wrapping, clipping,
custom font assets, hit testing, serialization and visual editing are future
work. Large text may look soft due to scaling.

## Verification

After initializing the SlateUI, ImGui, GLM and tomlplusplus dependencies,
run `bash AnvilEngine/tests/run-ui-test.sh` from the workspace root.
It exercises real layout and ImGui glyph packing against CPU capture stubs
for the renderer and textures. This does not verify Vulkan/Metal GPU output.
