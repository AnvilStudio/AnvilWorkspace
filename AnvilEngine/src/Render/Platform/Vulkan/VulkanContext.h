#pragma once

#include "Render/Context.h"
#include "Util/UMacros.h"
#include "VulkanUtil.h"

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include "VulkanSwapChain.h"
#include <string>
#include <sstream>
#include <stdexcept>
#include <iostream>
#include <optional>



namespace anv {

    class VulkanSwapChain;

    class VulkanContext
        : public Context, public std::enable_shared_from_this<VulkanContext>
    {
    public:
        // Core negative viewport height (VK_KHR_maintenance1 promotion).
        static constexpr uint32_t RequiredApiVersion = VK_API_VERSION_1_1;
        VulkanContext(Window* _win);
        ~VulkanContext() override;

        void CreateSwapchain() override;

        using ImmediateSubmitFn =
            std::function<void(VkCommandBuffer)>;

        void ImmediateSubmit(
            const ImmediateSubmitFn& fn
        );

    public:
        VkInstance           GetInstance()            { return m_Instance;            } 
        VkSurfaceKHR      GetSurface()              { return m_Surface;             }
        VkDevice              GetDevice()               { return m_Device;              }
        VkPhysicalDevice  GetPhysicalDevice()   { return m_PhysicalDevice;  }
        VkQueue              GetGraphicsQueue()  { return m_GraphicsQueue; }
        VkQueue              GetPresentQueue()    { return m_PresentQueue;   }
        VkCommandPool  GetCommandPool()   { return m_CmdPool;          }
        GLFWwindow*       GetWinHandle()         { return m_WinHandle;       }
        const vk_util::QueueFamilyIndices&
            GetQueueFamilies() const
        {
            return m_QueueFamilies;
        }
        void                      IdleDevice();
        void                      WaitIdle() override;

        /**
         * @brief Returns the context swapchain as its Vulkan implementation.
         * @return The Vulkan swapchain, or a null Ref if the stored swapchain is
         *         not a VulkanSwapchain.
         */
        Ref<VulkanSwapchain> GetSwapchain()
        {
            return m_Swapchain.Cast<VulkanSwapchain>();
        }

    private:
        void vkc_instance(); // instance creation
        void vkc_surface (); // rendering surface
        void vkc_physical(); // select gpu
        void vkc_logical (); // create logical device
        void vkc_cmd_pool();
        void create_immediate_submit_objects();
        void destroy_immediate_submit_objects();

    private:
        VkDevice                 m_Device;
        VkInstance              m_Instance;
        VkSurfaceKHR         m_Surface;
        VkCommandPool    m_CmdPool;
        VkPhysicalDevice    m_PhysicalDevice;
        VkQueue                m_GraphicsQueue;
        VkQueue                m_PresentQueue;

        VkCommandPool m_ImmediateCommandPool = VK_NULL_HANDLE;
        VkFence m_ImmediateFence = VK_NULL_HANDLE;

        vk_util::QueueFamilyIndices m_QueueFamilies;
        
        _vec<const char*> m_DeviceExtensions = {
            VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        };

    #ifdef DEBUG
        vk_util::VKDebugInfo m_DebugInfo;
    #endif // DEBUG
    };
}
