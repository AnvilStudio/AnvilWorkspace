#pragma once
#include <Anvil.h>

class UIEditor
{
public:
    void Draw(anv::Ref<anv::Scene> scene, bool* open, bool editable);
    void Reset();

private:
    void DrawHierarchy(anv::UIEngine& ui, bool editable);
    void DrawInspector(anv::UIEngine& ui, bool editable);
    void DrawCanvas(anv::UIEngine& ui, bool editable);

    // Selection is scoped to the current scene instance, not just its UUID.
    const anv::Scene* m_Scene = nullptr;
    slate::ElementHandle m_Selected = slate::null_handle;
    slate::ElementHandle m_Dragged = slate::null_handle;
    slate::Rect m_DragRect{{0, 0}, {0, 0}};
    slate::Rect m_DragParent{{0, 0}, {0, 0}};
    slate::Transform m_DragTransform{};
    ImVec2 m_DragStart{};
    float m_DragScale = 1.f;
    bool m_Resizing = false;
    int m_Width = 1920;
    int m_Height = 1080;
    int m_Preset = 0;
    bool m_Snap = true;
    float m_SnapStep = 8.f;
};
