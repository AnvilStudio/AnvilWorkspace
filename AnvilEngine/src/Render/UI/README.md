# Game UI (Phase 2)

UIEngine starts with an empty root container; no sample panel or label is
created automatically. Use its handle-based API to build a tree. For example,
using the active scene:

`auto& ui = scene->GetUI();`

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
submission. Forge Game Viewport and SceneLayer now render the active scene's
UIEngine rather than creating independent instances.

In Forge, open View > Scene > Scene UI. Add elements at the root or inside
a parent, edit their properties, or delete a subtree. Use File > Save Scene
then File > Reload Scene to verify persistence. This basic authoring window
is edit-mode only; the visual canvas editor and drag/drop editing are Phase 3.

Scene files store a versioned UI table containing element type, parent,
sibling order, transform, color, visibility, text, size and image asset UUID.
The root canvas is implicit. Runtime handles, layout results and GPU resources
are never serialized. Existing scenes without a UI table load an empty tree.
The existing Play snapshot/restore path now includes UI automatically.
Do not retain handles across scene replacement. File limits are 100,000
elements and 256 levels of hierarchy; malformed parent links are rejected.

Image textures are restored via the asset manager. Use registered, file-backed
textures for persistence. Missing texture IDs are retained, but the image
will not draw until the asset can be resolved (for example, on scene reload).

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
custom font assets, hit testing and visual editing are future
work. Large text may look soft due to scaling.

## Verification

After initializing the SlateUI, ImGui, GLM, EnTT and tomlplusplus dependencies,
run `bash AnvilEngine/tests/run-ui-test.sh` from the workspace root.
It exercises real layout and ImGui glyph packing against CPU capture stubs
for the renderer and textures, plus real TOML save/reload and deletion tests.
This does not verify Vulkan/Metal GPU output or interactive Forge operation.
