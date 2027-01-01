#pragma once
#include "Render/RenderAPI.h"
#include "Render/Renderer.h"
#include "Render/QueueChain.h"
#include "Render/PipelineLibrary.h"
#include "Render/Buffer.h"
#include "VulkanFrameResources.h"
#include "VulkanSwapChainTarget.h"
#include "VulkanTexture.h"
#include "Layer/ImGuiLayer.h"

#include <Scene/SceneData.h>
#include <Render/RenderData.h>

namespace anv
{
	class AssetManager;

	class VulkanRenderAPI
		: public RenderAPI
	{
	public:
		VulkanRenderAPI(Render2DCreateInfo _info);
		~VulkanRenderAPI() override {}

		virtual void DrawFrame() override;
		virtual void OnShutdown() override;

		virtual void BeginScene(Ref<RenderTarget> _renderTarget) override;
		virtual void BeginScene() override;
		virtual void DrawScene(Ref<RenderTarget> _renderTarget, _shared<Camera2D> camera) override;
        void DrawScene(Ref<RenderTarget> target, _shared<Camera2D> camera, const RenderOverlays& overlays) override;
        virtual void DrawMainScene(_shared<Camera2D> camera) override;

		virtual void DrawQuad(
            const glm::vec2 &position,
            float rotation,
            const glm::vec2 &size,
            glm::vec4 color,
            Ref<Texture> texture = nullptr,
            int layer = 0,
            glm::vec2 uvMin = {0.0f, 0.0f},
            glm::vec2 uvMax = {1.0f, 1.0f}) override;

		void DrawUIRect(const UIRectSubmission& rect) override;
		virtual void EndScene() override;

		virtual void SetMainCamera(_shared<Camera2D> camera) override;
		virtual RendererStats GetStats() override;

	private:
		void load_shader_lib();
		void build_2D_pipelines();
		void create_frames();
		void destroy_frames();
        void create_present_semaphores();
        void destroy_present_semaphores();
		void recreate_swap();

		void create_quad_buffers();
		void create_descriptor_set_layout();
		void create_white_texture();
		void destroy_descriptor_resources();

		void begin_batch();
		void end_batch();

		Ref<GraphicsPipeline> build_sprite_pipeline(Ref<RenderPass> renderPass);

	private:
		Render2DCreateInfo m_CreateInfo{};
		_vec<QuadSubmission> m_QuadQueue{};
        std::vector<UIRectSubmission> m_UIQueue;
		Ref<GraphicsPipeline> m_Pipeline = nullptr;

		PipelineLibrary m_PipelineLibrary;

		Ref<Shader> m_SpriteShader = nullptr;
		_shared<QueueChain> m_RenderCmdChain = nullptr;
		_shared<AssetManager> m_AssetManager = nullptr;

		//Ref<Buffer> m_QuadVB;
		Ref<Buffer> m_QuadIB;
		Ref<VulkanTexture> m_WhiteTexture = nullptr;

		Ref<VulkanSwapchainRenderTarget> m_SwapchainTarget = nullptr;

		// Descriptor set 0 is intentionally empty/reserved. Sprite textures stay
		// at set 1 so the Vulkan renderer can add per-pass data later without
		// reindexing all texture descriptors.
		VkDescriptorSetLayout m_ReservedDescriptorSetLayout = VK_NULL_HANDLE;
		VkDescriptorSetLayout m_TextureDescriptorSetLayout = VK_NULL_HANDLE;

		std::unique_ptr<ImGuiLayer> m_ImGuiLayer;

		// sync //
		std::vector<VulkanFrameResources> m_Frames;
        // Present waits are tied to swapchain images, not CPU frame slots.
        std::vector<VkSemaphore> m_RenderFinishedByImage;
		uint32_t m_FrameIndex = 0;

		// Window Resize //
		std::atomic<bool> m_RecreatingSwapchain{false};
		bool m_SwapRecreateFlag = false;
        bool m_MainSceneSubmitted = false;

		RendererStats m_RenderStats;

		static constexpr uint32_t MaxBatchQuads = 50000;

		std::vector<Ref<Buffer>> m_FrameQuadVBs;
		std::vector<VkDeviceSize> m_FrameVertexOffsets;
	};
}
