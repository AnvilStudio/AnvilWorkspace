#pragma once
#include "../../../vendor/SlateUI/include/SlateUI/Core/Context.h"
#include "../../Asset/AssetTypes/Texture.h"
#include "../RenderData.h"

#include <array>
#include <functional>
#include <unordered_map>

namespace anv {
class UIEngine {
public:
    UIEngine();
    slate::ElementHandle GetRoot() const { return m_Root; }
    const slate::Context& GetContext() const { return m_Context; }

    // A null parent attaches to the root; an invalid parent fails.
    slate::ElementHandle CreateElement(slate::ElementType type,
                                       slate::ElementHandle parent = slate::null_handle);
    bool DestroyElement(slate::ElementHandle handle);
    bool Reparent(slate::ElementHandle handle, slate::ElementHandle parent);
    slate::ElementHandle DuplicateElement(slate::ElementHandle handle);
    std::string GetElementName(slate::ElementHandle handle) const;
    bool SetElementName(slate::ElementHandle handle, std::string name);

    // Returned pointers are invalidated by element creation (pool growth)
    // or destruction. Keep handles, not pointers, across structural changes.
    slate::ElementSlot* GetElement(slate::ElementHandle handle);
    const slate::ElementSlot* GetElement(slate::ElementHandle handle) const;

    // Textures belong to Anvil, never to the renderer-independent SlateUI.
    bool SetImage(slate::ElementHandle handle, Ref<Texture> texture);
    bool SetImageAsset(slate::ElementHandle handle, uuid::AssetUUID asset, Ref<Texture> texture = nullptr);
    uuid::AssetUUID GetImageAsset(slate::ElementHandle handle) const;
    using ImageResolver = std::function<Ref<Texture>(const uuid::AssetUUID&)>;
    void Serialize(Serializer& ser) const;
    void Deserialize(Serializer& ser, const ImageResolver& resolveImage = {});
    void Clear();
    void ReleaseRenderResources();
    // Editor preview and runtime share the same geometry and glyph submissions.
    using DrawSink = std::function<void(const UIRectSubmission&)>;
    bool ResolveLayout(float width, float height);
    void VisitDrawRects(float width, float height, const DrawSink& submit);
    void Render(float width, float height);

private:
    struct ImageBinding {
        slate::ElementHandle handle;
        Ref<Texture> texture;
        uuid::AssetUUID asset;
    };
    struct Glyph {
        float advance = 0.f;
        float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
        float u0 = 0.f, v0 = 0.f, u1 = 0.f, v1 = 0.f;
        bool visible = false;
    };

    bool EnsureFontAtlas();
    void DrawText(const slate::ElementSlot& slot, const DrawSink& submit);
    slate::Context m_Context{};
    slate::ElementHandle m_Root = slate::null_handle;
    std::unordered_map<size_t, ImageBinding> m_Images;
    std::unordered_map<size_t, std::string> m_Names;
    Ref<Texture> m_FontAtlas = nullptr;
    std::array<Glyph, 95> m_Glyphs{}; // Printable ASCII (32-126).
    float m_BakedFontSize = 0.f;
};
}
