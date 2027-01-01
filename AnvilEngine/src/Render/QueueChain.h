#pragma once
#include <queue>
#include <vector>
#include <functional>
#include <thread>
#include <atomic>
#include <memory>
#include <mutex>
#include <condition_variable>
#include "../Core/Reference.h"
#include "RenderFrameCtx.h"

namespace anv
{
    class CommandBuffer;

    class QueueChain {
    public:
        using Task = std::function<void(Ref<CommandBuffer>, const RenderFrameContext&)>;
        using CmdQueue = std::queue<Task>;
        // Called AFTER End() when the batch is done (submit/present sync handled outside tasks)
        using SubmitFn = std::function<void(Ref<CommandBuffer>)>;

        QueueChain();
        ~QueueChain();

        void Start();                  // starts thread
        void Stop();

        void WriteToBack(Task _task);
        void Swap();
        void WaitForProcessComplete();
        // Transfer submitted task captures to the owning GPU frame slot.
        std::vector<Task> TakeSubmittedTasks();
        struct WorkerTimings
        {
            float begin = 0.0f;
            float tasks = 0.0f;
            float end = 0.0f;
            float submit = 0.0f;
            float total = 0.0f;
        };
        WorkerTimings GetWorkerTimings() const;
        struct SpriteTaskTimings { float sort=0, build=0, upload=0, commands=0; };
        void AccumulateSpriteTaskTimings(const SpriteTaskTimings& timings);
        SpriteTaskTimings GetSpriteTaskTimings() const;

        // New: clear both queues (or just back) safely
        void ClearBack();
        void ClearAll();

        // New: hard stop for swapchain recreation:
        // - Wait for any in-flight processing
        // - Clear any queued work that might reference old swapchain
        void Flush();

        // Provide the active command buffer used by the processing thread
        void SetActiveCommandBuffer(Ref<CommandBuffer> _cmd);
        void SetActiveFrame(const RenderFrameContext & _f);
        void SetActiveFrameSyncIndex(uint32_t _idx);

        // Submit hook (VulkanRenderAPI sets this each frame)
        void SetSubmitFn(SubmitFn _fn);

    private:
        std::unique_ptr<CmdQueue> m_Front;
        std::unique_ptr<CmdQueue> m_Back;

        std::thread m_ProcThread;

        std::mutex m_Mutex;
        std::condition_variable m_CV;
        std::condition_variable m_CompleteCV;
        WorkerTimings m_WorkerTimings{};
        SpriteTaskTimings m_SpriteTaskTimings{};

        std::atomic<bool> m_StopProc{ false };
        std::atomic<bool> m_ThreadRunning{ false };

        std::atomic<bool> m_WorkAvailable{ false };
        std::atomic<bool> m_ProcComplete{ true };

        Ref<CommandBuffer> m_ActiveCmd = nullptr; // owned elsewhere, used on render thread
        RenderFrameContext m_ActiveFrame{};
        
        uint32_t m_ActiveFrameSyncIndex = 0;

        SubmitFn m_SubmitFn;
        std::vector<Task> m_SubmittedTasks;


        void ProcessFrontQueue();
    };
}
