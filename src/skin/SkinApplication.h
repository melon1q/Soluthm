#pragma once
#include "SkinRenderer.h"
#include <windows.h>
#include <utility>

namespace soluthm::skin {
enum class SkinDrawPass { All, BeforeNotes, AfterNotes };
// UI-thread host for one externally selected package. Existing game UI stays active.
class SkinApplication {
public:
    SkinApplication();
    ~SkinApplication();
    // Validate/prepare all declared screens before replacing the old selection.
    // beatorajaTarget picks the screen a Beatoraja skin file is converted for (Play or Result).
    std::optional<SkinError> load(const std::filesystem::path& file,int width,int height,ScreenKind beatorajaTarget=ScreenKind::Play) noexcept;
    void clear() noexcept;
    bool active() const noexcept;
    bool animating() const noexcept;
    bool scrolling() const noexcept;
    // The CPU overlays keep their pixels until the skin's data changes; this draws them again regardless.
    void redrawOverlays() noexcept;
    void setJudgementOffset(double offset) noexcept;
    void setJudgementRainbow(bool enabled) noexcept;
    void setJudgementAnchor(double x,double y,double width,double height) noexcept;
    bool hasBox(std::string_view mode,ScreenKind screen=ScreenKind::Select) const noexcept;
    void updateBox(std::string_view mode,const std::uint32_t* pixels,unsigned width,unsigned height,ScreenKind screen=ScreenKind::Select) noexcept;
    void emit(std::string_view event) noexcept;
    void setBeatorajaTimer(int id,bool enabled,bool restart=false) noexcept;
    bool isBeatoraja() const noexcept;
    // Beatoraja play skin's ending length in ms: close (failed / quit) or fadeout (cleared); 0 if none.
    int beatorajaEndingMilliseconds(bool failed) const noexcept;
    // BMZ BPM CHANGE PREVIEW lead time in ms the play skin asked for (bmzBpmChangePreview.leadMs); 0 if not asked.
    int bmzBpmChangePreviewLeadMs() const noexcept;
    // Beatoraja select skin's songlist: bar slot count and the centre (highlighted) slot; {0,0} without one.
    std::pair<int,int> beatorajaSongBars() const noexcept;
    // Beatoraja decide skin's header times in ms: scene (timer 2 starts), input (keys accepted), fadeout; 0 if unset.
    struct BeatorajaSceneTimes {int scene{},input{},fadeout{};};
    BeatorajaSceneTimes beatorajaSceneTimes(ScreenKind screen) const noexcept;
    bool hasBeatorajaHiddenCover() const noexcept;
    bool hasBeatorajaLaneCover() const noexcept; // a lane cover slider (type 4/5 or a Lua-valued downward slider)
    // True if the Play screen draws a host-baked chart graph (judgegraph/bpmgraph); otherwise the host skips baking them.
    bool usesBeatorajaGraphs() const noexcept;
    // The first gaugegraph's 24 colours (empty without one).
    std::vector<std::uint32_t> beatorajaGaugeGraphColors() const;
    void setAnimationPaused(bool paused) noexcept;
    void setPointer(float x,float y) noexcept; // window pixels; negative = no pointer (beatoraja mouseRect)
    void enterScreen(ScreenKind screen) noexcept;
    void setGearState(const SkinGearState& state) noexcept;
    // True if the active skin has a native gear for this key mode (0 = 7K).
    bool supportsGearMode(int mode) const noexcept;
    // True if the Play screen has gear-key-guide elements (the skin then shows the key names itself).
    bool hasKeyGuides() const noexcept;
    const SkinManifest* manifest() const noexcept;
    std::shared_ptr<const Bytes> hitSplash() const noexcept;
    bool hasExternalGear() const noexcept;
    const SkinScreen* screenLayout(ScreenKind screen) const noexcept;
    const SkinPackage* playfieldPackage() const noexcept;
    bool supports(ScreenKind screen) const noexcept;
    bool ownsJudgement() const noexcept;
    bool needsJudgementText() const noexcept;
    bool hasImageHud() const noexcept;
    bool coversLegacySlots(double left,double top,double right,double bottom) const noexcept;
    SkinRenderStats gpuStats() const noexcept;
    std::span<const BindingDiagnostic> diagnostics() const noexcept;
    // -1: package mode, 0: font, 1: image. Rebuild only while changing settings.
    std::optional<SkinError> setHudModes(int judgement,int combo) noexcept;
    // Reference select slots: speed=0, judgement=1, gauge=2; -1 outside visible slots.
    int selectShortcutAt(double x,double y,int width,int height) const noexcept;
    // GDI paths: transparent cached overlay, readback only on changed content/size/screen.
    bool drawDc(HDC destination,int width,int height,const SkinDataSnapshot& snapshot,SkinDrawPass pass=SkinDrawPass::All) noexcept;
    // Finish the same gameplay frame after the notes, using the preceding BeforeNotes update.
    bool drawPreparedPlayDc(HDC destination,int width,int height) noexcept;
    // Advance the GDI renderer while an opaque transition covers its output.
    bool updateDc(int width,int height,const SkinDataSnapshot& snapshot) noexcept;
    // Update before BeginDraw, then draw inside the presenter's draw transaction.
    bool prepareGpu(ID2D1RenderTarget* target,const SkinDataSnapshot& snapshot) noexcept;
    // For a select screen drawn on every frame; see SkinRenderer::deferFontPages.
    void deferFontPages() noexcept;
    bool drawGpu(float width,float height) const noexcept;
    bool drawGpuAll(float width,float height) const noexcept;
    bool drawGpuResult(int width,int height) const noexcept;
    std::optional<BeatorajaSelectControl> beatorajaSelectControlAt(float x,float y) const noexcept;
    std::array<std::optional<double>,3> activateBeatorajaSelect(int callback,int direction,const SkinDataSnapshot&) noexcept;
    bool drawGpuForeground(float width,float height) const noexcept;
    void releaseGpu() noexcept;
    const std::optional<SkinError>& error() const noexcept {return error_;}
    // Non-fatal notes from the last load (e.g. a Gear folder image the skin cannot use).
    const std::vector<std::wstring>& warnings() const noexcept {return warnings_;}
    std::uint64_t readbacks() const noexcept;
    bool hasDcSurface() const noexcept;
private:
    bool drawDcPass(HDC destination,int width,int height,ScreenKind screen,const SkinDataSnapshot* snapshot,SkinDrawPass pass) noexcept;
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::optional<SkinError> error_;
    std::vector<std::wstring> warnings_;
    int judgementMode_=-1,comboMode_=-1;
};
}
