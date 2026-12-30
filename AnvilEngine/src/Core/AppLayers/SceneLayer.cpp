#include "SceneLayer.h"
#include "../App.h"
#include <Render/Renderer.h>

namespace anv
{
    SceneLayer::SceneLayer(_shared<SceneManager> _manager)
        : Layer("Scene Layer"),
          m_ScnMgr(std::move(_manager))
    {
    }

    void SceneLayer::OnAttach()
    {
        ANV_ASSERT(m_ScnMgr, "Scene manager null!")
        refresh_active_scene();
        ANV_ASSERT(m_Active, "Active scene null!")
    }

    void SceneLayer::OnDetach()
    {
        if (m_Active)
            m_Active->Shutdown();
    }

    void SceneLayer::OnRender()
    {
        refresh_active_scene();

        if (m_Active)
        {
            m_Active->Render();
            if (App::GetInstance()->RendersToMainWindow())
            {
                auto camera = m_Active->GetActiveCamera();
                if (camera) {
                    const auto extent = App::GetInstance()->GetMainWindow()->GetExtent();
                    m_Active->GetUI().Render(float(extent.width), float(extent.height));
                    Renderer2D::DrawMainScene(camera);
                }
            }
        }
    }

    void SceneLayer::OnUpdate(float _dt)
    {
        refresh_active_scene();

        if (m_Active)
            m_Active->OnUpdate(_dt);
    }

    void SceneLayer::refresh_active_scene()
    {
        Ref<Scene> active = m_ScnMgr ? m_ScnMgr->GetActive() : nullptr;
        if (!active)
            return;

        m_Active = active;

        // Renderer2D::BeginScene() also begins the ImGui frame. Keep a valid
        // renderer camera even while a scene has no active Camera2D entity.
        // The Game Viewport still renders only from Scene::GetActiveCamera().
        _shared<Camera2D> camera = m_Active->GetActiveCamera();
        Renderer2D::SetCamera(camera ? camera : m_FallbackCamera);
    }
}
