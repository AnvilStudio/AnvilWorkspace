// CPU-side UI adapter regression test. Link with UI.cpp, SlateUI, and ImGui,
// NOT the real renderer or texture implementation (stand-ins below).
#include <Render/UI/UI.h>
#include <Render/Renderer.h>
#include <imgui.h>

#include <cassert>
#include <cmath>
#include <vector>

namespace {
std::vector<anv::UIRectSubmission> submissions;
int atlasUploads = 0;

class TestTexture final : public anv::Texture {
public:
    TestTexture() : Texture(std::string("Test texture")) {}
    bool IsGPUReady() const override { return true; }
    void* GetNativeHandle() const override { return nullptr; }
    void* GetImGuiTextureID() override { return nullptr; }
};
}

namespace anv {
// GPU/asset operations are isolated; layout, glyph packing and UI code are real.
Asset::Asset(const std::string& name) : m_Name(name) {}
Texture::Texture(const std::string& name) : Asset(name) {}
Texture::~Texture() = default;
void Texture::OnSave(Serializer&) {}
Ref<Texture> Texture::CreateRGBA(const unsigned char* pixels, int width, int height, const std::string&)
{
    assert(pixels && width > 0 && height > 0);
    ++atlasUploads;
    return Ref<TestTexture>::Create();
}
void Renderer2D::DrawUIRect(const UIRectSubmission& rect) { submissions.push_back(rect); }
}

int main()
{
    using namespace slate;
    anv::UIEngine ui;
    assert(ImGui::GetCurrentContext() == nullptr);
    ui.Render(800, 600);
    assert(submissions.empty());

    auto panel = ui.CreateElement(ElementType::Panel);
    auto other = ui.CreateElement(ElementType::Panel);
    auto label = ui.CreateElement(ElementType::Text, panel);
    auto label2 = ui.CreateElement(ElementType::Text, other);
    auto image = ui.CreateElement(ElementType::Image, panel);
    assert(ui.CreateElement(ElementType::Panel, {999, 1}) == null_handle);
    assert(!ui.DestroyElement(ui.GetRoot()));
    assert(!ui.Reparent(panel, label));

    ui.GetElement(panel)->transform = {Anchor::TOP_LEFT, {20, 30}, {200, 100}, {0, 0}};
    ui.GetElement(panel)->style.color = {0.1f, 0.2f, 0.3f, 1.f};
    ui.GetElement(label)->transform.anchor = Anchor::TOP_LEFT;
    ui.GetElement(label)->text = "A";
    ui.GetElement(label)->font_size = 16;
    ui.GetElement(label2)->text = "A";
    ui.GetElement(label2)->font_size = 32;
    ui.GetElement(label2)->style.color = {1, 0, 0, 1};
    auto texture = anv::Ref<TestTexture>::Create();
    assert(ui.SetImage(image, texture));
    assert(!ui.SetImage(panel, texture));

    ui.Render(800, 600);
    assert(atlasUploads == 1 && submissions.size() == 5);
    assert(submissions[0].Position.x == 20 && submissions[0].Position.y == 30);
    assert(submissions[0].Color.g == 0.2f);
    assert(submissions[1].TextureAsset && submissions[1].UVMin.y > submissions[1].UVMax.y);
    assert(submissions[2].TextureAsset.Raw() == texture.Raw());
    assert(submissions[4].Color.g == 0);
    assert(std::abs(submissions[4].Size.y - 2 * submissions[1].Size.y) < 0.001f);

    // Previously unseen characters must work without a new texture upload.
    submissions.clear();
    ui.GetElement(label2)->text = "Z9";
    ui.GetElement(panel)->style.visible = false;
    ui.Render(800, 600);
    assert(atlasUploads == 1 && submissions.size() == 3);
    submissions.clear();
    assert(ui.DestroyElement(panel));
    assert(!ui.GetElement(image));
    assert(texture->GetRefCount() == 1);
    assert(!ui.SetImage(image, texture));

    auto replacement = ui.CreateElement(ElementType::Image);
    ui.Render(800, 600);
    assert(submissions.size() == 3); // No stale texture on a recycled slot.
    submissions.clear();
    assert(ui.SetImage(replacement, texture));
    ui.Render(800, 600);
    assert(submissions.size() == 4);
    submissions.clear();
}
