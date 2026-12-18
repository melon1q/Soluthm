#pragma once
#include "SkinPackage.h"
#include <stdexcept>

struct IWICImagingFactory;
namespace soluthm::skin::detail {
struct Failure { SkinError error; };
[[noreturn]] inline void fail(ErrorCode code, const std::string& path, const std::string& message) {
    throw Failure{{code, path, message}};
}
std::wstring wide(const std::string& text, const std::string& path);
std::string utf8(const std::wstring& text);
std::string safePath(const std::string& path);
bms::JsonValue json(const Bytes& data, const std::string& path, const Limits& limits);
using Archive = std::map<std::string, std::shared_ptr<const Bytes>>;
// Semaskin: the v1 whitelist. Package: a beatoraja skin folder zipped as .soluthmskin (docs/SoluthmSkinPackage-v1.md);
// accepts scripts, JSON and images but never executables, and keeps every other ZIP safety check.
enum class ZipProfile { Semaskin, Package };
Archive readZip(const std::filesystem::path& file, const Limits& limits, ZipProfile profile = ZipProfile::Semaskin);
void imageInfo(SkinResource& resource, const Limits& limits, bool allowBmp=false);
Bytes decodeImage(IWICImagingFactory* factory,const SkinResource& resource,bool* hasAlpha=nullptr);
void verifyRenderableImage(const SkinResource& resource);
}
