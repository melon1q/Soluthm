#pragma once
#include <array>
#include "JsonValue.h"
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <variant>

namespace soluthm::skin {
namespace beatoraja {class LuaCallbacks;}
enum class ScreenKind { Select, Play, Result, SongInformation, SongIntro, SettingsSummary };
enum class ElementKind { Image, Text, Number, Sprite, Box };
enum class ResourceKind { Png, Jpeg, Font, AnimationData, Bmp, Dds };
enum class ErrorCode {
    Io, InvalidZip, UnsafePath, LimitExceeded, InvalidJson, InvalidManifest,
    UnsupportedVersion, MissingFile, UnsupportedResource, InvalidImage,
    InvalidScreen, DuplicateId, NotFound, InvalidModel, AllocationFailed
};
struct SkinError { ErrorCode code{}; std::string path, message; };
struct Resolution { std::uint32_t width{}, height{}; };
struct ResourcePath { std::string path; bool required = true; };
struct SkinManifest {
    std::string format, id, name, author, skinVersion, description;
    std::uint32_t formatVersion{};
    Resolution resolution{1920,1080};
    std::vector<ScreenKind> supportedScreens;
    std::map<std::string, ResourcePath> resourcePaths;
};
using Bytes = std::vector<std::uint8_t>;
struct SkinResource {
    std::string id, path;
    ResourceKind kind{};
    std::shared_ptr<const Bytes> bytes;
    std::uint32_t width{}, height{}; // metadata only; no texture or registered font
};
struct SpriteGrid { std::uint32_t frameWidth{}, frameHeight{}, columns{}, rows{}; };
struct SpritePlayback { double cycleSeconds{}; int timer{}; };
struct SkinRect { double x{}, y{}, width{}, height{}; };
struct SkinTint { std::uint8_t r=255, g=255, b=255, a=255; };
using SkinValue = std::variant<std::monostate,std::string,std::int64_t,double,bool>;
enum class TextAlign { Left, Center, Right };
enum class TextVerticalAlign { Top, Center, Bottom };
struct SkinTextStyle {
    std::string font = "Malgun Gothic"; // system/private font family, no filesystem access
    unsigned fontSize = 32;
    TextAlign align = TextAlign::Left;
    TextVerticalAlign verticalAlign = TextVerticalAlign::Top;
    bool clip = true;
};
struct SkinNumberFormat { unsigned decimals{}, minDigits{}; bool grouping{}; };
struct LuaElementCallbacks {
    int value{}, timer{}, spriteTimer{};
    std::vector<int> conditions;
};
struct SkinAtlas {
    std::string resource;
    SkinRect cell;
    unsigned columns=1,rows=1;
    double cycle{};
    int timer{};
};
// beatoraja timingvisualizer (type 0) / hiterrorvisualizer (type 1) / timingdistributiongraph (type 2) settings.
// colors are RGBA: line, center, PG, GR, GD, BD, PR, EMA; type 2 uses them as graph, average, PG..PR, deviation.
struct BeatorajaVisualizer {
    int type{},width=301,judgeMs=150,lineWidth=1,colorMode=1,hiterrorMode=1,emaMode=1,window=30;
    bool transparent{},decay=true,drawAverage=true,drawDeviation=true;
    double alpha=.1;
    std::array<std::uint32_t,8> colors{};
};
struct BitmapFont; // BeatorajaBitmapFont.h
struct BeatorajaLayer {
    enum class Kind { Plain, Digits, ImageSet, Gauge, Graph, Slider, Distribution, FolderLamps, Visualizer };
    Kind kind{};
    std::vector<SkinAtlas> atlases;
    std::vector<int> conditions;
    // soluthm block only: Boolean binding names that must all hold; a leading '!' negates one.
    std::vector<std::string> bindingConditions;
    std::string imageBinding; // soluthm imageset: the binding that picks the image, instead of ref
    int ref=-1,variantFrames{},digits{},padding{},align{},blend{},judge=-1,judgeGroup=-1;
    int segments{},gaugeAnimation{},range{},cover{},direction{}; // direction: graph/slider angle
    int turntable{}; // beatoraja offset 1 / 2 (scratch angle 1P / 2P): turns with that side's turntable
    int fill{}; // reserved solid image: 1 black (-110), 2 white (-111), 3 clear until the host fills it (-100 stagefile), 4 panelColor
    std::uint32_t panelColor{}; // fill 4: a BMZ panel's ARGB colour, straight alpha
    double spacing{},cycle{},gain=1,pivotX=.5,pivotY=.5,coverLine=-1;
    bool linear{},flipX{},flipY{},shiftJudge{},linkLift{},signedDigits{},background{};
    int selectNumber=-1,selectText=-1,selectButton{},selectAction{},clickMode{};
    int hostNumber=-1,hostText=-1; // refs the host fills by number (beatorajaHostNumberSlot / beatorajaHostTextSlot)
    int irNumber=-1,irText=-1; // internet ranking value and text refs (select and result)
    bool selectBarClickable{},selectSlider{},selectSearch{};
    // Select screen songlist part, one copy per bar slot (barSlot >= 0). Parts other than the bar are placed
    // relative to their bar's top-left. barIndex: text/level/lamp/label/trophy index; barTextMask: defined texts.
    enum class BarPart { Bar, Text, Level, Lamp, Label, Trophy, Graph };
    int barSlot=-1,barIndex{};BarPart barPart{};unsigned barTextMask{};
    double barRestX{},barRestY{}; // the bar's settled top-left (Bar part), for scroll motion toward a neighbour
    std::vector<std::uint32_t> colors; // gaugegraph: 24 ARGB colours (see BeatorajaSkin.cpp)
    BeatorajaVisualizer visualizer;    // Kind::Visualizer
    std::shared_ptr<const BitmapFont> bitmapFont; // text drawn with a .fnt bitmap font
    int bitmapFontSize{}; // its text size: glyphs scale by size / the font's own size, not by the dst height
    // An image whose source is a movie (boxMode "movie", fill 3): the renderer decodes it off the drawing thread
    // and draws the whole frame, looping from the screen's start, as beatoraja's movie images do.
    std::filesystem::path video;
    // beatoraja mouseRect: the object is drawn only while the pointer is inside this rectangle, given as the
    // skin wrote it (x, y from the drawn region's bottom-left, y up, design units).
    std::optional<SkinRect> mouseRect;
};
// Optional combined HUD style. Resource IDs resolve only inside the package.
struct SkinHudStyle {
    std::string judgementMode="font",comboMode="font";
    std::array<std::string,6> judgements; // PGREAT, GREAT, GOOD, BAD, POOR, existing MINE display
    std::array<std::string,10> digits;
    double judgementWidth=320,judgementHeight=80,digitWidth=48,digitHeight=80,spacing=0,gap=16,displayMs=850;
    bool images() const noexcept {return judgementMode=="image"||comboMode=="image";}
};
struct SkinElement {
    std::string id, resource, text, binding;
    std::string boxMode = "solid";
    ElementKind kind{};
    double x{}, y{}, width{}, height{}, opacity = 1;
    double cornerRadius{}; // design pixels; zero keeps square corners
    double rotation{}; // clockwise degrees about destination centre
    SkinTint tint;
    bool visible = true;
    std::optional<SkinRect> source; // source image pixels
    std::optional<SkinRect> clip;   // unrotated screen design coordinates
    SkinTextStyle textStyle;
    SkinNumberFormat numberFormat;
    SkinHudStyle hud;
    SkinValue defaultValue;
    std::int32_t z{};
    std::optional<SpriteGrid> sprite;
    std::optional<SpritePlayback> spritePlayback;
    std::optional<bool> afterPlayfield;
    std::optional<LuaElementCallbacks> lua;
    std::shared_ptr<const BeatorajaLayer> beatoraja;
    // Reserved declarative data only. No callbacks, scripts, or animation executor.
    bms::JsonValue extensions;
};
// The playback renderer uses these lane indices in parser order, with scratch at zero.
enum class NotePart { Tap, LongStart, LongBody, LongEnd, Mine, HeldStart, HeldBody, HeldEnd,
    HcnStart,HcnBody,HcnEnd,HcnActive,HcnDamage,HcnReactive,Processed,Hidden,Count };
inline constexpr auto notePartCount=static_cast<std::size_t>(NotePart::Count);
struct PlayNoteImage {
    std::string resource;
    SkinRect source;
    // Sprite animation: frames laid out divx across then divy down from source, `cycle` seconds per loop.
    unsigned columns=1,rows=1;
    double cycle{};
};
struct PlayLaneDesign {
    double x{}, width{}, noteHeight{};
    std::array<std::optional<PlayNoteImage>,notePartCount> images;
    // BMZ note.auto: drawn instead of images for notes the AUTO SCRATCH assist plays (empty = use images).
    std::array<std::optional<PlayNoteImage>,notePartCount> autoImages;
};
struct PlayfieldDesign {
    struct Marker {PlayNoteImage image;SkinRect destination;float opacity=1;};
    double top{}, judgeY{};
    int keyMode{}; // Beatoraja play type: 0 7KEY, 1 5KEY, 2 14KEY, 3 10KEY, 4 9KEY, 16 24KEY, BMZ 22 4KEY, 23 6KEY, 24 8KEY
    // Indexed by engine lane (0 scratch, 1-7 keys; DP adds 8 2P scratch, 9-15 2P keys; 9KEY 0-8; 4, 6 and 8KEY 0-N; 24KEY 0-23 keys, 24 / 25 wheel up / down). Unused lanes have width 0.
    std::array<PlayLaneDesign,26> lanes; // bms::maxLanes
    // Measure, BPM change, STOP, time.
    std::array<std::vector<Marker>,4> markers;
};
struct SkinScreen {
    ScreenKind kind{};
    Resolution resolution;
    std::vector<SkinElement> elements; // stable layer order after prepare()
    bms::JsonValue extensions;
    std::optional<PlayfieldDesign> playfield;
};
// Container-neutral IR: a future LR2 converter constructs this same model.
struct SkinPackage {
    SkinManifest manifest;
    std::map<std::string, SkinResource> resources;
    std::map<ScreenKind, SkinScreen> screens;
    std::shared_ptr<const Bytes> hitSplash;
    std::shared_ptr<beatoraja::LuaCallbacks> lua;
    bool beatoraja{};
};
struct Limits {
    std::uint64_t archiveBytes = 64ull << 20, totalBytes = 128ull << 20;
    std::uint32_t fileBytes = 16u << 20, jsonBytes = 1u << 20;
    std::uint32_t files = 1024, compressionRatio = 200;
    // 16384: a beatoraja effect strip may be one long row (Rmz-skin bombs, 9600 x 450). The pixel count limit is
    // unchanged, and an image the GPU cannot hold is skipped when drawn.
    std::uint32_t imageDimension = 16384, imagePixels = 16u << 20;
    std::uint64_t totalDecodedImageBytes = 256ull << 20;
    std::uint32_t jsonDepth = 64, jsonNodes = 100000, elements = 4096;
};
struct LoadResult {
    std::shared_ptr<const SkinPackage> package;
    std::optional<SkinError> error;
    explicit operator bool() const noexcept { return package != nullptr && !error; }
};
const char* screenName(ScreenKind kind) noexcept;
class SkinLoader {
public:
    explicit SkinLoader(Limits limits = {}) : limits_(limits) {}
    LoadResult load(const std::filesystem::path& file) const noexcept;
    // Same validator for native packages and future LR2 converter output.
    LoadResult prepare(SkinPackage model) const noexcept;
private:
    Limits limits_;
};
// One owner thread; callers keep returned shared_ptrs during transitions.
class SkinManager {
public:
    explicit SkinManager(Limits limits = {}) : loader_(limits) {}
    std::optional<SkinError> registerFile(const std::filesystem::path& file);
    std::optional<SkinError> registerModel(SkinPackage model);
    std::optional<SkinError> select(ScreenKind screen, const std::string& id);
    std::shared_ptr<const SkinPackage> selected(ScreenKind screen) const;
    std::shared_ptr<const SkinPackage> find(const std::string& id) const;
    bool unregisterSkin(const std::string& id);
    std::size_t size() const noexcept { return packages_.size(); }
private:
    std::optional<SkinError> add(LoadResult loaded);
    SkinLoader loader_;
    std::map<std::string, std::shared_ptr<const SkinPackage>> packages_;
    std::map<ScreenKind, std::string> selections_;
};
}
