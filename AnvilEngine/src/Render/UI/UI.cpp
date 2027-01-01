#include "UI.h"
#include <Render/Renderer.h>
#include <imgui.h>

#include <cmath>
#include <utility>

namespace anv {

UIEngine::UIEngine()
    : m_Root(slate::CreateElement(m_Context, slate::ElementType::Container))
{
}

slate::ElementHandle UIEngine::CreateElement(slate::ElementType type, slate::ElementHandle parent)
{
    if (parent == slate::null_handle)
        parent = m_Root;
    if (!slate::IsValid(parent, m_Context))
        return slate::null_handle;

    auto handle = slate::CreateElement(m_Context, type);
    if (!slate::AddChild(parent, handle, m_Context))
    {
        slate::DestroyElement(handle, m_Context);
        return slate::null_handle;
    }
    return handle;
}

bool UIEngine::DestroyElement(slate::ElementHandle handle)
{
    if (handle == m_Root || !slate::DestroyElement(handle, m_Context))
        return false;

    // Destruction also recycles descendants. Release all their texture refs.
    std::erase_if(m_Images, [&](const auto& entry) {
        return !slate::IsValid(entry.second.handle, m_Context);
    });
    std::erase_if(m_Names, [&](const auto& entry) {
        return entry.first >= m_Context.pool.slots.size() || !m_Context.pool.slots[entry.first].alive;
    });
    return true;
}

bool UIEngine::Reparent(slate::ElementHandle handle, slate::ElementHandle parent)
{
    if (handle == m_Root)
        return false;
    return slate::Reparent(parent == slate::null_handle ? m_Root : parent,
                           handle, m_Context);
}

std::string UIEngine::GetElementName(slate::ElementHandle handle) const
{
    const auto* slot = GetElement(handle);
    if (!slot) return {};
    if (auto it = m_Names.find(handle.index); it != m_Names.end()) return it->second;
    if (handle == m_Root) return "Canvas";
    switch (slot->type) {
    case slate::ElementType::Container: return "Container";
    case slate::ElementType::Panel: return "Panel";
    case slate::ElementType::Text: return "Text";
    case slate::ElementType::Image: return "Image";
    }
    return "Element";
}

bool UIEngine::SetElementName(slate::ElementHandle handle, std::string name)
{
    if (handle == m_Root || !GetElement(handle)) return false;
    if (name.empty()) m_Names.erase(handle.index);
    else m_Names.insert_or_assign(handle.index, std::move(name));
    return true;
}

slate::ElementHandle UIEngine::DuplicateElement(slate::ElementHandle handle)
{
    const auto* original = GetElement(handle);
    if (!original || handle == m_Root) return slate::null_handle;
    const auto parent = original->relationship.parent;
    auto clone = [&](auto&& self, slate::ElementHandle source, slate::ElementHandle destination,
                     bool top) -> slate::ElementHandle {
        // Copy source data before allocating slots, which can invalidate pointers.
        const auto old = *GetElement(source);
        const auto name = GetElementName(source);
        const auto image = m_Images.find(source.index);
        auto binding = image != m_Images.end() && image->second.handle == source
            ? image->second : ImageBinding{};
        const auto copy = CreateElement(old.type, destination);
        auto* slot = GetElement(copy);
        if (!slot) return slate::null_handle;
        slot->transform = old.transform;
        slot->style = old.style;
        slot->text = old.text;
        slot->font_size = old.font_size;
        SetElementName(copy, top ? name + " Copy" : name);
        if (old.type == slate::ElementType::Image)
            SetImageAsset(copy, binding.asset, binding.texture);
        slate::TraverseChildren(source, m_Context, [&](auto child) { self(self, child, copy, false); });
        return copy;
    };
    return clone(clone, handle, parent, true);
}

slate::ElementSlot* UIEngine::GetElement(slate::ElementHandle handle)
{
    return slate::GetElement(handle, m_Context);
}

const slate::ElementSlot* UIEngine::GetElement(slate::ElementHandle handle) const
{
    return slate::GetElement(handle, m_Context);
}

bool UIEngine::SetImage(slate::ElementHandle handle, Ref<Texture> texture)
{
    auto asset = texture ? texture->GetAssetID() : uuid::AssetUUID{};
    return SetImageAsset(handle, std::move(asset), std::move(texture));
}

bool UIEngine::SetImageAsset(slate::ElementHandle handle, uuid::AssetUUID asset, Ref<Texture> texture)
{
    const auto* slot = GetElement(handle);
    if (!slot || slot->type != slate::ElementType::Image)
        return false;
    if (texture && texture->GetAssetID() != asset)
        return false;
    if (!texture && asset.uuid.empty())
        m_Images.erase(handle.index);
    else
        m_Images.insert_or_assign(handle.index, ImageBinding{handle, std::move(texture), std::move(asset)});
    return true;
}

uuid::AssetUUID UIEngine::GetImageAsset(slate::ElementHandle handle) const
{
    const auto* slot = GetElement(handle);
    auto it = m_Images.find(handle.index);
    if (slot && slot->type == slate::ElementType::Image &&
        it != m_Images.end() && it->second.handle == handle)
        return it->second.asset;
    return {};
}

void UIEngine::Clear()
{
    // Destroy directly, then clear bindings once (avoid scanning all images
    // for every top-level subtree).
    while (const auto* root = GetElement(m_Root))
    {
        auto child = root->relationship.first_child;
        if (!slate::IsValid(child, m_Context) || !slate::DestroyElement(child, m_Context.pool))
            break;
    }
    m_Images.clear();
    m_Names.clear();
}

void UIEngine::ReleaseRenderResources()
{
    m_FontAtlas = nullptr;
    for (auto& [index, binding] : m_Images)
        binding.texture = nullptr;
}

bool UIEngine::EnsureFontAtlas()
{
    if (m_FontAtlas)
        return m_FontAtlas->IsGPUReady();

    // Own a separate atlas, rather than aliasing Forge's mutable ImGui atlas.
    // Rasterize the entire printable ASCII range once at a reference size.
    // Copy glyph metrics only after packing, so every UV refers to this texture.
    constexpr float referenceSize = 32.f;
    static const ImWchar ranges[] = {32, 126, 0};
    ImFontAtlas atlas;
    atlas.Flags = ImFontAtlasFlags_NoMouseCursors | ImFontAtlasFlags_NoBakedLines;
    ImFontConfig config;
    config.SizePixels = referenceSize;
    config.GlyphRanges = ranges;
    ImFont* font = atlas.AddFontDefault(&config);
    if (!font)
        return false;

    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    atlas.GetTexDataAsRGBA32(&pixels, &width, &height);
    auto* baked = font->GetFontBaked(referenceSize);
    if (!baked)
        return false;
    for (unsigned int c = 32; c <= 126; ++c)
        baked->FindGlyph(static_cast<ImWchar>(c));

    // Dynamic ImGui builds may pack new glyphs on demand.
    atlas.GetTexDataAsRGBA32(&pixels, &width, &height);
    baked = font->GetFontBaked(referenceSize);
    if (!baked || !pixels || width <= 0 || height <= 0)
        return false;

    for (unsigned int c = 32; c <= 126; ++c)
    {
        const auto* glyph = baked->FindGlyph(static_cast<ImWchar>(c));
        if (!glyph)
            return false;
        m_Glyphs[c - 32] = {glyph->AdvanceX, glyph->X0, glyph->Y0,
                           glyph->X1, glyph->Y1, glyph->U0, glyph->V0,
                           glyph->U1, glyph->V1, glyph->Visible != 0};
    }
    m_BakedFontSize = baked->Size;
    m_FontAtlas = Texture::CreateRGBA(pixels, width, height, "SlateUI ASCII Atlas");
    return m_FontAtlas && m_FontAtlas->IsGPUReady();
}

void UIEngine::DrawText(const slate::ElementSlot& slot, const DrawSink& submit)
{
    if (slot.text.empty() || !std::isfinite(slot.font_size) ||
        slot.font_size <= 0.f || !EnsureFontAtlas())
        return;

    const float scale = slot.font_size / m_BakedFontSize;
    const auto& rect = slot.resolved;
    const auto& color = slot.style.color;
    float penX = rect.position.x;
    float penY = rect.position.y;

    for (unsigned char c : slot.text)
    {
        if (c == '\r')
            continue;
        if (c == '\n')
        {
            penX = rect.position.x;
            penY += slot.font_size;
            continue;
        }
        if (c < 32 || c > 126)
            c = '?'; // ASCII only; UTF-8 decoding is a later milestone.
        const auto& glyph = m_Glyphs[c - 32];
        if (glyph.visible)
        {
            submit({
                {penX + glyph.x0 * scale, penY + glyph.y0 * scale},
                {(glyph.x1 - glyph.x0) * scale, (glyph.y1 - glyph.y0) * scale},
                {color.r, color.g, color.b, color.a},
                m_FontAtlas,
                // The sprite quad uses upward local Y; keep glyph V flipped.
                {glyph.u0, glyph.v1},
                {glyph.u1, glyph.v0}
            });
        }
        penX += glyph.advance * scale;
    }
}

bool UIEngine::ResolveLayout(float width, float height)
{
    if (!std::isfinite(width) || !std::isfinite(height) ||
        width <= 0.f || height <= 0.f || !slate::IsValid(m_Root, m_Context))
        return false;
    slate::ResolveTree(m_Root, {{0.f, 0.f}, {width, height}}, m_Context);
    return true;
}

void UIEngine::VisitDrawRects(float width, float height, const DrawSink& submit)
{
    if (!submit || !ResolveLayout(width, height)) return;

    const auto visit = [&](auto&& self, slate::ElementHandle handle) -> void
    {
        const auto& slot = m_Context.pool.slots[handle.index];
        if (!slot.style.visible)
            return;

        const auto& rect = slot.resolved;
        const auto& color = slot.style.color;
        const auto drawRect = [&](Ref<Texture> texture = nullptr)
        {
            if (rect.size.x > 0.f && rect.size.y > 0.f)
                submit({
                    {rect.position.x, rect.position.y}, {rect.size.x, rect.size.y},
                    {color.r, color.g, color.b, color.a}, std::move(texture)
                });
        };

        switch (slot.type)
        {
        case slate::ElementType::Container:
            break;
        case slate::ElementType::Panel:
            drawRect();
            break;
        case slate::ElementType::Text:
            DrawText(slot, submit);
            break;
        case slate::ElementType::Image:
            if (const auto it = m_Images.find(handle.index);
                it != m_Images.end() && it->second.handle == handle &&
                it->second.texture && it->second.texture->IsGPUReady())
                drawRect(it->second.texture);
            break;
        }

        // Parent first, then children in insertion order.
        slate::TraverseChildren(handle, m_Context, [&](auto child) { self(self, child); });
    };
    visit(visit, m_Root);
}
void UIEngine::Render(float width, float height)
{
    VisitDrawRects(width, height, [](const UIRectSubmission& rect) {
        Renderer2D::DrawUIRect(rect);
    });
}
} // namespace anv
