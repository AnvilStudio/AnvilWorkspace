// CPU-only regression for render-task resource ownership; no GPU required.
#include <Render/CommandBuffer.h>
#include <Render/QueueChain.h>
#include <cassert>
#include <atomic>
#include <memory>

namespace anv {
CommandBuffer::CommandBuffer(_shared<Context> ctx) : m_Context(std::move(ctx)) {}
}

namespace {
class TestCommandBuffer final : public anv::CommandBuffer {
public:
    TestCommandBuffer() : CommandBuffer(nullptr) {}
    void Begin() override { ++begins; }
    void End() override { ++ends; }
    void Submit() override { ++submits; }
    void Reset() override {}
    std::atomic<int> begins{0}, ends{0}, submits{0};
};
}

int main()
{
    anv::QueueChain chain;
    auto command = anv::Ref<TestCommandBuffer>::Create();
    chain.Start();
    chain.SetActiveCommandBuffer(command);
    chain.SetSubmitFn([](auto cmd) { cmd->Submit(); });

    // Model multiple independent frame slots whose GPU fences are still pending.
    auto pipeline = std::make_shared<int>(42);
    std::weak_ptr<int> resource = pipeline;
    int executions = 0;
    chain.WriteToBack([pipeline, &executions](auto, const auto&) {
        assert(*pipeline == 42);
        ++executions;
    });
    pipeline.reset();
    chain.Swap();
    chain.WaitForProcessComplete();
    assert(executions == 1 && command->submits == 1);
    assert(!resource.expired()); // CPU submission isn't GPU completion.
    auto inFlight0 = chain.TakeSubmittedTasks();
    assert(inFlight0.size() == 1 && !resource.expired());

    auto next = std::make_shared<int>(7);
    std::weak_ptr<int> resource1 = next;
    chain.WriteToBack([next](auto, const auto&) { assert(*next == 7); });
    next.reset();
    chain.Swap();
    chain.WaitForProcessComplete();
    auto inFlight1 = chain.TakeSubmittedTasks();
    assert(!resource.expired() && !resource1.expired());
    assert(command->begins == 2 && command->ends == 2 && command->submits == 2);

    auto discarded = std::make_shared<int>(9);
    std::weak_ptr<int> unsent = discarded;
    chain.WriteToBack([discarded](auto, const auto&) { assert(false); });
    discarded.reset();
    chain.Flush(); // resize: drop unsubmitted work, not GPU-owned captures.
    assert(unsent.expired());
    assert(!resource.expired() && !resource1.expired());

    inFlight0.clear(); // simulate fence 0 completion
    assert(resource.expired() && !resource1.expired());
    chain.Stop();
    inFlight1.clear(); // simulate device idle on shutdown
    assert(resource1.expired());
}
