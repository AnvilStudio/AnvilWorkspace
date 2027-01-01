#pragma once
#include <SlateUI/Core/Layout/Layout.h>
#include <algorithm>
#include <cmath>

namespace forge::ui_editor {

inline float Snap(float value, float step)
{
    return step > 0.f ? std::round(value / step) * step : value;
}

// Convert a canvas-space rectangle back into a parent-relative transform.
// Anchor and pivot are retained, including nonzero pivots while resizing.
inline slate::Transform TransformForRect(const slate::Rect& parent,
                                         slate::Transform transform,
                                         const slate::Rect& rect)
{
    const auto anchor = slate::GetAnchorScale(transform);
    transform.size = rect.size;
    transform.offset = {
        rect.position.x - parent.position.x - parent.size.x * anchor.x + rect.size.x * transform.pivot.x,
        rect.position.y - parent.position.y - parent.size.y * anchor.y + rect.size.y * transform.pivot.y
    };
    return transform;
}

inline slate::Rect DragRect(slate::Rect start, slate::Vec2 delta, bool resize, float snap)
{
    delta = {Snap(delta.x, snap), Snap(delta.y, snap)};
    if (resize)
        start.size = {std::max(1.f, start.size.x + delta.x), std::max(1.f, start.size.y + delta.y)};
    else
        start.position = {start.position.x + delta.x, start.position.y + delta.y};
    return start;
}
}
