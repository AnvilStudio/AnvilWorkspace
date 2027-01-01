#include "UIEditor.h"
#include "UIEditorMath.h"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstring>

using namespace anv;
using slate::ElementHandle;
using slate::ElementType;

namespace {
const char* type_name(ElementType type)
{
    switch (type) {
    case ElementType::Container: return "Container";
    case ElementType::Panel: return "Panel";
    case ElementType::Text: return "Text";
    case ElementType::Image: return "Image";
    }
    return "Element";
}

bool visible_in_tree(const UIEngine& ui, ElementHandle h)
{
    while (const auto* slot = ui.GetElement(h)) {
        if (!slot->style.visible) return false;
        h = slot->relationship.parent;
    }
    return true;
}

ElementHandle hit_test(const UIEngine& ui, slate::Vec2 point)
{
    ElementHandle hit = slate::null_handle;
    auto visit = [&](auto&& self, ElementHandle h) -> void {
        const auto* slot = ui.GetElement(h);
        if (!slot || !slot->style.visible) return;
        // Match painter order: the last visible, non-container element wins.
        if (slot->type != ElementType::Container && slate::Contains(slot->resolved, point))
            hit = h;
        slate::TraverseChildren(h, ui.GetContext(), [&](auto child) { self(self, child); });
    };
    visit(visit, ui.GetRoot());
    return hit;
}

ImU32 color32(const glm::vec4& color)
{
    return ImGui::ColorConvertFloat4ToU32({color.r, color.g, color.b, color.a});
}
}

void UIEditor::Reset()
{
    m_Scene = nullptr;
    m_Selected = m_Dragged = slate::null_handle;
}

void UIEditor::Draw(Ref<Scene> scene, bool* open, bool editable)
{
    if (m_Scene != scene.Raw()) {
        Reset();
        m_Scene = scene.Raw();
    }
    if (!open || !*open) {
        m_Dragged = slate::null_handle;
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(1100, 650), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Scene UI", open)) {
        m_Dragged = slate::null_handle;
        ImGui::End();
        return;
    }
    if (!scene) {
        ImGui::TextDisabled("No active scene");
        ImGui::End();
        return;
    }

    auto& ui = scene->GetUI();
    if (!ui.GetElement(m_Selected)) m_Selected = slate::null_handle;
    if (!editable || !ui.GetElement(m_Dragged) || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        m_Dragged = slate::null_handle;
    if (!editable) ImGui::TextDisabled("Preview only during Play/Pause");

    ImGui::PushID(scene.Raw());
    if (ImGui::BeginTable("UIWorkspace", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV |
                                           ImGuiTableFlags_SizingStretchProp, ImGui::GetContentRegionAvail())) {
        ImGui::TableSetupColumn("Hierarchy", ImGuiTableColumnFlags_WidthFixed, 200.f);
        ImGui::TableSetupColumn("Canvas", ImGuiTableColumnFlags_WidthStretch, 1.f);
        ImGui::TableSetupColumn("Inspector", ImGuiTableColumnFlags_WidthFixed, 265.f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::BeginChild("HierarchyPane", ImVec2(0, 0))) DrawHierarchy(ui, editable);
        ImGui::EndChild();
        ImGui::TableNextColumn();
        if (ImGui::BeginChild("CanvasPane", ImVec2(0, 0))) DrawCanvas(ui, editable);
        else m_Dragged = slate::null_handle;
        ImGui::EndChild();
        ImGui::TableNextColumn();
        if (ImGui::BeginChild("InspectorPane", ImVec2(0, 0))) DrawInspector(ui, editable);
        ImGui::EndChild();
        ImGui::EndTable();
    }
    ImGui::PopID();
    ImGui::End();
}

void UIEditor::DrawHierarchy(UIEngine& ui, bool editable)
{
    ImGui::TextUnformatted("Hierarchy");
    ImGui::Separator();
    ImGui::BeginDisabled(!editable);
    ElementHandle addParent = slate::null_handle;
    ElementHandle deleteHandle = slate::null_handle;
    ElementHandle duplicate = slate::null_handle;
    ElementHandle reparentSource = slate::null_handle;
    ElementHandle reparentTarget = slate::null_handle;
    ElementType addType = ElementType::Container;

    auto add_options = [&](ElementHandle parent) {
        for (auto type : {ElementType::Container, ElementType::Panel, ElementType::Text, ElementType::Image})
            if (ImGui::MenuItem(type_name(type))) { addParent = parent; addType = type; }
    };
    if (ImGui::Button("Add")) ImGui::OpenPopup("AddElement");
    if (ImGui::BeginPopup("AddElement")) {
        add_options(m_Selected == slate::null_handle ? ui.GetRoot() : m_Selected);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(m_Selected == slate::null_handle);
    if (ImGui::Button("Duplicate")) duplicate = m_Selected;
    ImGui::EndDisabled();

    struct DragPayload { const Scene* scene; ElementHandle handle; };
    auto drop_target = [&](ElementHandle target) {
        if (editable && ImGui::BeginDragDropTarget()) {
            if (const auto* payload = ImGui::AcceptDragDropPayload("FORGE_SCENE_UI_ELEMENT")) {
                if (payload->DataSize == sizeof(DragPayload)) {
                    DragPayload data{};
                    std::memcpy(&data, payload->Data, sizeof(data));
                    if (data.scene == m_Scene) {
                        reparentSource = data.handle;
                        reparentTarget = target;
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }
    };

    const auto root = ui.GetRoot();
    const bool rootOpen = ImGui::TreeNodeEx("CanvasRoot", ImGuiTreeNodeFlags_DefaultOpen |
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth, "Canvas");
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) m_Selected = slate::null_handle;
    drop_target(root);
    if (ImGui::BeginPopupContextItem("RootMenu")) {
        if (ImGui::BeginMenu("Add element")) { add_options(root); ImGui::EndMenu(); }
        ImGui::EndPopup();
    }
    auto visit = [&](auto&& self, ElementHandle handle) -> void {
        const auto* slot = ui.GetElement(handle);
        const auto id = std::to_string(handle.index) + ":" + std::to_string(handle.generation);
        ImGui::PushID(id.c_str());
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                                  ImGuiTreeNodeFlags_DefaultOpen;
        if (handle == m_Selected) flags |= ImGuiTreeNodeFlags_Selected;
        if (slot->relationship.first_child == slate::null_handle)
            flags |= ImGuiTreeNodeFlags_Leaf;
        if (!slot->style.visible) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        const bool expanded = ImGui::TreeNodeEx("Node", flags, "%s", ui.GetElementName(handle).c_str());
        if (!slot->style.visible) ImGui::PopStyleColor();
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) m_Selected = handle;
        if (editable && ImGui::BeginDragDropSource()) {
            const DragPayload data{m_Scene, handle};
            ImGui::SetDragDropPayload("FORGE_SCENE_UI_ELEMENT", &data, sizeof(data));
            ImGui::TextUnformatted(ui.GetElementName(handle).c_str());
            ImGui::EndDragDropSource();
        }
        drop_target(handle);
        if (ImGui::BeginPopupContextItem("NodeMenu")) {
            m_Selected = handle;
            if (ImGui::BeginMenu("Add child")) { add_options(handle); ImGui::EndMenu(); }
            if (ImGui::MenuItem("Duplicate subtree")) duplicate = handle;
            if (ImGui::MenuItem("Delete subtree")) deleteHandle = handle;
            ImGui::EndPopup();
        }
        if (expanded) {
            slate::TraverseChildren(handle, ui.GetContext(), [&](auto child) { self(self, child); });
            ImGui::TreePop();
        }
        ImGui::PopID();
    };
    if (rootOpen) {
        slate::TraverseChildren(root, ui.GetContext(), [&](auto child) { visit(visit, child); });
        ImGui::TreePop();
    }
    ImGui::EndDisabled();

    // Mutations are deferred until traversal is complete.
    if (!editable) return;
    if (deleteHandle != slate::null_handle) {
        ui.DestroyElement(deleteHandle);
        if (!ui.GetElement(m_Selected)) m_Selected = slate::null_handle;
    } else if (duplicate != slate::null_handle) {
        m_Selected = ui.DuplicateElement(duplicate);
    } else if (addParent != slate::null_handle) {
        m_Selected = ui.CreateElement(addType, addParent);
        if (auto* slot = ui.GetElement(m_Selected)) {
            slot->transform.anchor = slate::Anchor::TOP_LEFT;
            slot->transform.size = addType == ElementType::Text ? slate::Vec2{180, 28} : slate::Vec2{200, 100};
            if (addType == ElementType::Text) slot->text = "Text";
            if (addType == ElementType::Panel) slot->style.color = {0.16f, 0.20f, 0.27f, 1.f};
        }
    } else if (reparentSource != slate::null_handle && reparentTarget != slate::null_handle) {
        if (ui.ResolveLayout(float(m_Width), float(m_Height))) {
            const auto* source = ui.GetElement(reparentSource);
            const auto* target = ui.GetElement(reparentTarget);
            if (source && target) {
                const auto old = source->resolved;
                const auto transform = source->transform;
                const auto parentRect = target->resolved;
                if (ui.Reparent(reparentSource, reparentTarget)) {
                    ui.GetElement(reparentSource)->transform =
                        forge::ui_editor::TransformForRect(parentRect, transform, old);
                    m_Selected = reparentSource;
                }
            }
        }
    }
}

void UIEditor::DrawInspector(UIEngine& ui, bool editable)
{
    ImGui::TextUnformatted("Inspector");
    ImGui::Separator();
    auto* slot = ui.GetElement(m_Selected);
    if (!slot) {
        ImGui::TextDisabled("Select an element");
        return;
    }
    const auto id = std::to_string(m_Selected.index) + ":" + std::to_string(m_Selected.generation);
    ImGui::PushID(id.c_str());
    ImGui::BeginDisabled(!editable);
    std::string name = ui.GetElementName(m_Selected);
    if (ImGui::InputText("Name", &name)) ui.SetElementName(m_Selected, name);
    ImGui::TextDisabled("%s", type_name(slot->type));
    ImGui::Checkbox("Visible", &slot->style.visible);
    ImGui::SeparatorText("Transform");
    auto& t = slot->transform;
    int anchor = static_cast<int>(t.anchor);
    const char* anchors[] = {"Top left", "Center left", "Bottom left", "Top center",
        "Center", "Bottom center", "Top right", "Center right", "Bottom right"};
    if (ImGui::Combo("Anchor", &anchor, anchors, 9)) t.anchor = static_cast<slate::Anchor>(anchor);
    float offset[] = {t.offset.x, t.offset.y}, size[] = {t.size.x, t.size.y}, pivot[] = {t.pivot.x, t.pivot.y};
    if (ImGui::DragFloat2("Offset", offset, 1.f)) t.offset = {offset[0], offset[1]};
    if (ImGui::DragFloat2("Size", size, 1.f, 1.f, 100000.f)) t.size = {size[0], size[1]};
    if (ImGui::DragFloat2("Pivot", pivot, 0.01f, 0.f, 1.f)) t.pivot = {pivot[0], pivot[1]};
    if (slot->type != ElementType::Container) {
        ImGui::SeparatorText("Appearance");
        auto& c = slot->style.color;
        float color[] = {c.r, c.g, c.b, c.a};
        if (ImGui::ColorEdit4("Color", color)) c = {color[0], color[1], color[2], color[3]};
    }
    if (slot->type == ElementType::Text) {
        ImGui::InputTextMultiline("Text", &slot->text, ImVec2(-FLT_MIN, 80));
        ImGui::DragFloat("Font size", &slot->font_size, 1.f, 1.f, 512.f);
    }
    if (slot->type == ElementType::Image) {
        auto assets = App::GetInstance()->GetAssetManager();
        const auto id = ui.GetImageAsset(m_Selected);
        auto texture = assets ? assets->GetAs<Texture>(id) : nullptr;
        std::string label = texture ? texture->GetName() : (id.uuid.empty() ? "None" : "Missing texture");
        if (ImGui::BeginCombo("Texture", label.c_str())) {
            if (ImGui::Selectable("None", id.uuid.empty())) ui.SetImage(m_Selected, nullptr);
            if (assets) {
                for (const auto& entry : assets->GetRegistrySnapshot()) {
                    if (entry.type != "Texture" || !entry.hasResource) continue;
                    ImGui::PushID(entry.uuid.uuid.c_str());
                    if (ImGui::Selectable(entry.name.c_str(), id == entry.uuid))
                        ui.SetImageAsset(m_Selected, entry.uuid, assets->GetAs<Texture>(entry.uuid));
                    ImGui::PopID();
                }
            }
            ImGui::EndCombo();
        }
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

void UIEditor::DrawCanvas(UIEngine& ui, bool editable)
{
    ImGui::TextUnformatted("Canvas");
    ImGui::SetNextItemWidth(150);
    const char* presets[] = {"1920 x 1080", "1280 x 720", "2560 x 1440", "1080 x 1920", "Custom"};
    if (ImGui::Combo("##Resolution", &m_Preset, presets, 5)) {
        const int dims[][2] = {{1920, 1080}, {1280, 720}, {2560, 1440}, {1080, 1920}};
        if (m_Preset < 4) { m_Width = dims[m_Preset][0]; m_Height = dims[m_Preset][1]; }
        m_Dragged = slate::null_handle;
    }
    if (m_Preset == 4) {
        int dims[] = {m_Width, m_Height};
        ImGui::SetNextItemWidth(180);
        if (ImGui::InputInt2("Resolution", dims)) {
            m_Width = std::clamp(dims[0], 1, 8192);
            m_Height = std::clamp(dims[1], 1, 8192);
            m_Dragged = slate::null_handle;
        }
    }
    ImGui::Checkbox("Snap", &m_Snap);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(75);
    ImGui::DragFloat("px##Snap", &m_SnapStep, 1.f, 1.f, 128.f, "%.0f");
    ImGui::Separator();
    const auto avail = ImGui::GetContentRegionAvail();
    if (avail.x < 10.f || avail.y < 10.f) { m_Dragged = slate::null_handle; return; }
    const float scale = std::min(avail.x / m_Width, avail.y / m_Height);
    const auto cursor = ImGui::GetCursorScreenPos();
    const ImVec2 extent{m_Width * scale, m_Height * scale};
    const ImVec2 origin{cursor.x + (avail.x - extent.x) * 0.5f, cursor.y + (avail.y - extent.y) * 0.5f};
    const ImVec2 end{origin.x + extent.x, origin.y + extent.y};
    auto screen = [&](slate::Vec2 p) { return ImVec2(origin.x + p.x * scale, origin.y + p.y * scale); };
    auto canvas = [&](ImVec2 p) { return slate::Vec2{(p.x - origin.x) / scale, (p.y - origin.y) / scale}; };

    ImGui::InvisibleButton("CanvasInput", avail);
    const bool hovered = ImGui::IsItemHovered();
    const auto mouse = ImGui::GetIO().MousePos;
    const bool inside = mouse.x >= origin.x && mouse.y >= origin.y && mouse.x < end.x && mouse.y < end.y;
    if (!ui.ResolveLayout(float(m_Width), float(m_Height))) return;

    if (editable && hovered && inside && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        bool resize = false;
        if (const auto* slot = ui.GetElement(m_Selected); slot && visible_in_tree(ui, m_Selected)) {
            const auto corner = screen({slot->resolved.position.x + slot->resolved.size.x,
                                        slot->resolved.position.y + slot->resolved.size.y});
            resize = std::abs(mouse.x - corner.x) <= 7 && std::abs(mouse.y - corner.y) <= 7;
        }
        if (!resize) {
            auto hit = hit_test(ui, canvas(mouse));
            // A selected container is draggable through its empty area.
            if (hit == slate::null_handle) {
                const auto* selected = ui.GetElement(m_Selected);
                if (selected && visible_in_tree(ui, m_Selected) && slate::Contains(selected->resolved, canvas(mouse)))
                    hit = m_Selected;
            }
            m_Selected = hit;
        }
        if (const auto* slot = ui.GetElement(m_Selected)) {
            if (const auto* parent = ui.GetElement(slot->relationship.parent)) {
                m_Dragged = m_Selected;
                m_DragRect = slot->resolved;
                m_DragParent = parent->resolved;
                m_DragTransform = slot->transform;
                m_DragStart = mouse;
                m_DragScale = scale;
                m_Resizing = resize;
            }
        }
    }
    if (editable && ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsMouseDragging(ImGuiMouseButton_Left) &&
        m_Dragged != slate::null_handle) {
        if (auto* slot = ui.GetElement(m_Dragged)) {
            const slate::Vec2 delta{(mouse.x - m_DragStart.x) / m_DragScale,
                                    (mouse.y - m_DragStart.y) / m_DragScale};
            const auto rect = forge::ui_editor::DragRect(m_DragRect, delta, m_Resizing, m_Snap ? m_SnapStep : 0.f);
            slot->transform = forge::ui_editor::TransformForRect(m_DragParent, m_DragTransform, rect);
        }
    }

    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(cursor, ImVec2(cursor.x + avail.x, cursor.y + avail.y), IM_COL32(23, 24, 27, 255));
    draw->AddRectFilled(origin, end, IM_COL32(40, 43, 48, 255));
    draw->PushClipRect(origin, end, true);
    ui.VisitDrawRects(float(m_Width), float(m_Height), [&](const UIRectSubmission& rect) {
        const auto a = screen({rect.Position.x, rect.Position.y});
        const auto b = screen({rect.Position.x + rect.Size.x, rect.Position.y + rect.Size.y});
        if (!rect.TextureAsset) draw->AddRectFilled(a, b, color32(rect.Color));
        else {
            auto texture = rect.TextureAsset;
            if (void* id = texture->GetImGuiTextureID()) {
                // Sprite local Y points up; ImGui image coordinates point down.
                draw->AddImage(id, a, b, ImVec2(rect.UVMin.x, rect.UVMax.y),
                               ImVec2(rect.UVMax.x, rect.UVMin.y), color32(rect.Color));
            }
        }
    });
    if (const auto* slot = ui.GetElement(m_Selected)) {
        const auto& r = slot->resolved;
        const auto a = screen(r.position);
        const auto b = screen({r.position.x + r.size.x, r.position.y + r.size.y});
        const ImU32 highlight = IM_COL32(110, 177, 255, 255);
        draw->AddRect(a, b, highlight, 0.f, 0, 1.5f);
        if (editable && visible_in_tree(ui, m_Selected))
            draw->AddRectFilled({b.x - 5, b.y - 5}, {b.x + 5, b.y + 5}, highlight);
        if (const auto* parent = ui.GetElement(slot->relationship.parent)) {
            const auto scale = slate::GetAnchorScale(slot->transform);
            auto anchor = screen({parent->resolved.position.x + parent->resolved.size.x * scale.x,
                                  parent->resolved.position.y + parent->resolved.size.y * scale.y});
            auto pivot = screen({r.position.x + r.size.x * slot->transform.pivot.x,
                                 r.position.y + r.size.y * slot->transform.pivot.y});
            draw->AddLine(anchor, pivot, IM_COL32(239, 190, 96, 170));
            draw->AddCircle(anchor, 4.f, IM_COL32(239, 190, 96, 255), 12, 1.5f);
            draw->AddCircleFilled(pivot, 3.f, highlight);
        }
    }
    draw->PopClipRect();
    draw->AddRect(origin, end, IM_COL32(93, 98, 106, 255));
}
