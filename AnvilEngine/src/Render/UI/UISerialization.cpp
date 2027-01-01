#include "UI.h"

#include <cmath>
#include <stdexcept>
#include <vector>

namespace anv {
namespace {
using slate::ElementType;
using slate::Anchor;

// File IDs are preorder indices, never pool indices or generations.
// Parents precede children; order is independent of TOML table iteration.
constexpr size_t maxElements = 100000;
constexpr size_t maxDepth = 256;

struct UIRecord {
    int64_t parent = -1;
    slate::ElementSlot slot{};
    uuid::AssetUUID image{};
    std::string name;
};

void fields(Serializer& ser, UIRecord& record)
{
    auto& slot = record.slot;
    auto& t = slot.transform;
    auto& c = slot.style.color;
    int type = static_cast<int>(slot.type);
    int anchor = static_cast<int>(t.anchor);

    auto required = [&](const char* key, auto& value) {
        if (!ser.TryField(key, value))
            throw std::runtime_error(std::string("Invalid UI field: ") + key);
    };
    required("Parent", record.parent);
    required("Type", type);
    required("Anchor", anchor);
    if (type < 0 || type > static_cast<int>(ElementType::Image) ||
        anchor < 0 || anchor > static_cast<int>(Anchor::BOTTOM_RIGHT))
        throw std::runtime_error("Invalid UI element type or anchor");
    slot.type = static_cast<ElementType>(type);
    t.anchor = static_cast<Anchor>(anchor);

    required("OffsetX", t.offset.x);
    required("OffsetY", t.offset.y);
    required("Width", t.size.x);
    required("Height", t.size.y);
    required("PivotX", t.pivot.x);
    required("PivotY", t.pivot.y);
    required("Red", c.r);
    required("Green", c.g);
    required("Blue", c.b);
    required("Alpha", c.a);
    required("Visible", slot.style.visible);
    required("Text", slot.text);
    required("FontSize", slot.font_size);
    required("ImageAsset", record.image.uuid);
    ser.FieldOr("Name", record.name, std::string{});

    if (ser.IsReading()) {
        for (float value : {t.offset.x, t.offset.y, t.size.x, t.size.y,
                            t.pivot.x, t.pivot.y, c.r, c.g, c.b, c.a, slot.font_size})
            if (!std::isfinite(value))
                throw std::runtime_error("Non-finite UI property");
    }
}
}

void UIEngine::Serialize(Serializer& ser) const
{
    std::vector<UIRecord> records;
    auto visit = [&](auto&& self, slate::ElementHandle handle, int64_t parent, size_t depth) -> void {
        if (records.size() >= maxElements || depth > maxDepth)
            throw std::runtime_error("UI hierarchy exceeds scene format limits");
        const auto& slot = *GetElement(handle);
        const auto id = static_cast<int64_t>(records.size());
        records.push_back({parent, slot, GetImageAsset(handle), GetElementName(handle)});
        slate::TraverseChildren(handle, m_Context, [&](auto child) { self(self, child, id, depth + 1); });
    };
    slate::TraverseChildren(m_Root, m_Context, [&](auto child) { visit(visit, child, -1, 1); });

    // Serializer retains old TOML fields when writing an existing file.
    // Replace the entire UI section so deleted elements cannot reappear.
    ser.RemoveObject("UI");
    ser.Object("UI", [&] {
        int version = 1;
        int64_t count = static_cast<int64_t>(records.size());
        ser.Field("Version", version);
        ser.Field("Count", count);
        for (size_t i = 0; i < records.size(); ++i)
            ser.ObjectKeyed("Elements", std::to_string(i), [&] { fields(ser, records[i]); });
    });
}

void UIEngine::Deserialize(Serializer& ser, const ImageResolver& resolveImage)
{
    std::vector<UIRecord> records;
    ser.ObjectIf("UI", [&] {
        int version = 0;
        int64_t count = 0;
        if (!ser.TryField("Version", version) || version != 1 ||
            !ser.TryField("Count", count) || count < 0 || count > static_cast<int64_t>(maxElements))
            throw std::runtime_error("Invalid or unsupported UI scene data");

        records.reserve(static_cast<size_t>(count));
        std::vector<size_t> depths;
        depths.reserve(static_cast<size_t>(count));
        for (int64_t i = 0; i < count; ++i) {
            UIRecord record;
            if (!ser.ObjectKeyedIf("Elements", std::to_string(i), [&] { fields(ser, record); }) ||
                record.parent < -1 || record.parent >= i)
                throw std::runtime_error("Invalid UI element or parent");
            const size_t depth = record.parent < 0 ? 1 : depths[static_cast<size_t>(record.parent)] + 1;
            if (depth > maxDepth)
                throw std::runtime_error("UI hierarchy exceeds maximum load depth");
            depths.push_back(depth);
            records.push_back(std::move(record));
        }
    });

    // Validate before replacing the previous tree. Keep the existing pool
    // generations so stale edit/runtime handles cannot alias new elements.
    Clear();
    std::vector<slate::ElementHandle> handles;
    handles.reserve(records.size());
    for (auto& record : records) {
        auto handle = CreateElement(record.slot.type,
            record.parent < 0 ? m_Root : handles[static_cast<size_t>(record.parent)]);
        auto* slot = GetElement(handle);
        slot->transform = record.slot.transform;
        slot->style = record.slot.style;
        slot->text = std::move(record.slot.text);
        slot->font_size = record.slot.font_size;
        SetElementName(handle, std::move(record.name));
        if (slot->type == ElementType::Image && !record.image.uuid.empty())
            SetImageAsset(handle, record.image, resolveImage ? resolveImage(record.image) : nullptr);
        handles.push_back(handle);
    }
}
}
