# Game UI (Phase 3)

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

## Visual authoring in Forge

Open View > Scene > Scene UI and dock or enlarge the window. The workspace
has three resizable panes: Hierarchy, Canvas, and Inspector.

- Select a hierarchy row or click a visible element on the canvas. Add creates
  a child of the selection; select the Canvas root to add a root-level element.
- Right-click a row to add a child, duplicate the subtree, or delete the subtree.
  Drag a row onto a new parent to reparent it while retaining its canvas-space
  rectangle at the current preview resolution. Cycles are rejected.
- Edit the name, visibility, anchor, offset, size, pivot, color, text, font size,
  or image texture in the Inspector.
- Choose a preview resolution (or enter a custom size). Drag the selected
  element to move it; drag its bottom-right handle to resize. Anchor and pivot
  are preserved. The yellow marker indicates the anchor, blue the pivot.
  Snap quantizes movement and resize deltas in canvas pixels (8 px by default).
- The preview uses the same panel, image and glyph geometry as runtime,
  rendered with Forge's ImGui draw list. It does not include the game world.
- Play/Pause disables authoring. Save and reload the scene to verify that
  the authored hierarchy, names, and properties persist.

The initial Phase 3 workspace supports single selection. Undo/redo, sibling
reordering, multi-selection, and runtime input/events are not implemented yet.

Scene files store a versioned UI table containing element type, parent,
sibling order, optional name, transform, color, visibility, text, size and image asset UUID.
The root canvas is implicit. Runtime handles, layout results and GPU resources
are never serialized. Existing scenes without a UI table load an empty tree. Phase 2 scenes without
element names use their element type as a default name.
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
custom font assets and runtime input hit testing are future work. Large text may look soft due to scaling.

## Verification

After initializing the SlateUI, ImGui, GLM, EnTT and tomlplusplus dependencies,
run `bash AnvilEngine/tests/run-ui-test.sh` from the workspace root.
It exercises real layout and ImGui glyph packing against CPU capture stubs
for the renderer and textures, plus real TOML save/reload, naming, duplication,
preview draw parity, deletion, and anchor/pivot-aware drag and resize tests.
This does not verify Vulkan/Metal GPU output or interactive Forge operation.
