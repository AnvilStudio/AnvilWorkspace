// CPU-side UI adapter regression test. Link with UI.cpp, SlateUI, and ImGui,
// NOT the real renderer or texture implementation (stand-ins below).
#include <Render/UI/UI.h>
#include <Render/Renderer.h>
#include <Render/UI/UIProjection.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <Core/App.h>
#include <fstream>
#include "../../Forge/Editor/Windows/UIEditorMath.h"

#include <cassert>
#include <cmath>
#include <vector>

namespace {
std::vector<anv::UIRectSubmission> submissions;
int atlasUploads = 0;

class TestTexture final : public anv::Texture {
public:
    TestTexture() : Texture(std::string("Test texture")) { m_Uuid.uuid = "test-texture-id"; }
    bool IsGPUReady() const override { return true; }
    void* GetNativeHandle() const override { return nullptr; }
    void* GetImGuiTextureID() override { return nullptr; }
};
}

namespace anv {
// The serializer uses real File I/O, but project-relative paths are not used here.
App* App::GetInstance() { return nullptr; }
FileSystem& App::GetFS() { throw std::logic_error("No app in UI test"); }
std::filesystem::path FileSystem::ResolveKey(const std::string&) { throw std::logic_error("No project in UI test"); }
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

int main(int argc, char** argv)
{
    assert(argc == 2);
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

    // Real TOML round-trip, including hierarchy, sibling order, properties,
    // image asset IDs, deleted elements and legacy scenes with no UI table.
    const std::string path = argv[1];
    { std::ofstream file(path); file << "[Scene]\nName = 'Test'\n"; }
    anv::UIEngine original;
    auto parent = original.CreateElement(ElementType::Panel);
    auto first = original.CreateElement(ElementType::Text, parent);
    auto second = original.CreateElement(ElementType::Image, parent);
    auto sibling = original.CreateElement(ElementType::Container);
    auto resolvedImage = original.CreateElement(ElementType::Image, sibling);
    assert(original.SetImage(resolvedImage, texture));
    assert(original.SetElementName(parent, "HUD"));
    assert(original.SetElementName(first, "Title"));
    original.GetElement(first)->text = "Round trip";
    original.GetElement(first)->font_size = 36.f;
    original.GetElement(first)->style.visible = false;
    original.GetElement(parent)->transform = {Anchor::BOTTOM_RIGHT, {-10, -20}, {100, 50}, {1, 1}};
    original.GetElement(parent)->style.color = {0.2f, 0.4f, 0.6f, 0.8f};
    assert(original.SetImageAsset(second, {"missing-texture-id"}));
    auto save = [&] {
        anv::Serializer ser(path, anv::Serializer::Mode::SER_MODE_TOML, anv::Serializer::Direction::Write);
        original.Serialize(ser);
        ser.Close();
    };
    anv::UIEngine restored;
    auto load = [&] {
        anv::Serializer ser(path, anv::Serializer::Mode::SER_MODE_TOML, anv::Serializer::Direction::Read);
        restored.Deserialize(ser, [&](const anv::uuid::AssetUUID& id) -> anv::Ref<anv::Texture> {
            if (id == texture->GetAssetID()) return texture;
            return nullptr;
        });
    };
    save(); load();
    auto rootChildren = [&](const anv::UIEngine& engine, ElementHandle handle) {
        std::vector<ElementHandle> out;
        TraverseChildren(handle, engine.GetContext(), [&](auto h) { out.push_back(h); });
        return out;
    };
    auto roots = rootChildren(restored, restored.GetRoot());
    assert(roots.size() == 2 && restored.GetElement(roots[1])->type == ElementType::Container);
    auto children = rootChildren(restored, roots[0]);
    assert(children.size() == 2);
    assert(restored.GetElementName(roots[0]) == "HUD");
    assert(restored.GetElementName(children[0]) == "Title");
    assert(restored.GetElementName(children[1]) == "Image");
    assert(restored.GetElement(children[0])->text == "Round trip");
    assert(restored.GetElement(children[0])->font_size == 36.f);
    assert(!restored.GetElement(children[0])->style.visible);
    assert(restored.GetElement(roots[0])->transform.anchor == Anchor::BOTTOM_RIGHT);
    assert(restored.GetElement(roots[0])->transform.offset.y == -20.f);
    assert(restored.GetElement(roots[0])->style.color.a == 0.8f);
    assert(restored.GetImageAsset(children[1]).uuid == "missing-texture-id");
    auto resolvedChildren = rootChildren(restored, roots[1]);
    assert(resolvedChildren.size() == 1);
    assert(restored.GetImageAsset(resolvedChildren[0]) == texture->GetAssetID());
    restored.Render(800, 600);
    assert(submissions.size() == 2 && submissions.back().TextureAsset.Raw() == texture.Raw());
    submissions.clear();
    // Invalid input must not replace the existing tree.
    { std::ofstream file(path); file << "[UI]\nVersion = 999\nCount = 0\n"; }
    bool rejected = false;
    try { load(); } catch (const std::runtime_error&) { rejected = true; }
    assert(rejected && restored.GetElement(roots[0]));

    assert(original.DestroyElement(first));
    assert(original.DestroyElement(sibling));
    save(); load();
    assert(!restored.GetElement(children[0]));
    roots = rootChildren(restored, restored.GetRoot());
    assert(roots.size() == 1 && rootChildren(restored, roots[0]).size() == 1);
    // Phase 3: duplicate hierarchy and image IDs, independent edits, recycled names.
    {
        auto copy = original.DuplicateElement(parent);
        assert(copy != null_handle && original.GetElementName(copy) == "HUD Copy");
        auto copiedChildren = rootChildren(original, copy);
        assert(copiedChildren.size() == 1 && original.GetImageAsset(copiedChildren[0]).uuid == "missing-texture-id");
        assert(original.SetElementName(copiedChildren[0], "Copy image"));
        assert(original.GetElementName(second) == "Image");
        original.GetElement(copy)->transform.offset.x = 55;
        assert(original.GetElement(parent)->transform.offset.x == -10);
        assert(original.DestroyElement(copy));
        auto recycled = original.CreateElement(ElementType::Image);
        assert(original.GetElementName(recycled) == "Image");
        assert(original.GetElementName(copy).empty());
        assert(original.DuplicateElement(original.GetRoot()) == null_handle);
        std::vector<anv::UIRectSubmission> preview;
        original.VisitDrawRects(800, 600, [&](const auto& rect) { preview.push_back(rect); });
        submissions.clear();
        original.Render(800, 600);
        assert(preview.size() == 1 && submissions.size() == preview.size());
        assert(preview[0].Position == submissions[0].Position);
        submissions.clear();
    }
    {
        using namespace forge::ui_editor;
        Rect parentRect{{40,20},{200,100}};
        Transform t{Anchor::BOTTOM_RIGHT, {-10,-20}, {100,50}, {1,0.5f}};
        auto start = ResolvePosition(parentRect, t);
        auto moved = DragRect(start, {17,-9}, false, 8);
        auto result = ResolvePosition(parentRect, TransformForRect(parentRect, t, moved));
        assert(result.position.x == start.position.x + 16 && result.position.y == start.position.y - 8);
        auto resized = DragRect(start, {17,-9}, true, 8);
        result = ResolvePosition(parentRect, TransformForRect(parentRect, t, resized));
        assert(result.position.x == start.position.x && result.position.y == start.position.y);
        assert(result.size.x == 116 && result.size.y == 42);
    }
    // A Retina target must resolve the canvas at framebuffer pixel size.
    // Check bottom-right anchoring and projection through a rotated camera.
    {
        anv::UIEngine screen;
        auto corner = screen.CreateElement(ElementType::Panel);
        screen.GetElement(corner)->transform = {
            Anchor::BOTTOM_RIGHT, {-20,-30}, {200,100}, {1,1}};
        std::vector<anv::UIRectSubmission> uiRects;
        screen.VisitDrawRects(2560, 1440, [&](const auto& rect) { uiRects.push_back(rect); });
        assert(uiRects.size() == 1);
        assert(uiRects[0].Position.x == 2340 && uiRects[0].Position.y == 1310);
        const auto vp = glm::ortho(-16.f, 16.f, -9.f, 9.f, -1.f, 1.f)
            * glm::rotate(glm::mat4(1.f), glm::radians(31.f), glm::vec3(0,0,1))
            * glm::translate(glm::mat4(1.f), glm::vec3(-3,2,0));
        std::vector<anv::QuadSubmission> quads;
        anv::AppendUIQuads(quads, uiRects, vp, 2560, 1440);
        assert(quads.size() == 1);
        const auto& quad = quads[0];
        auto clip = vp * glm::vec4(quad.Position, 0, 1);
        auto px = (clip.x / clip.w + 1.f) * 1280.f;
        auto py = (1.f - clip.y / clip.w) * 720.f;
        assert(std::abs(px - 2440.f) < 0.01f && std::abs(py - 1360.f) < 0.01f);
    }
    // Legacy scene: no UI section. Existing content must be cleared.
    { std::ofstream file(path); file << "[Scene]\nName = 'Legacy'\n"; }
    load();
    assert(rootChildren(restored, restored.GetRoot()).empty());
}
