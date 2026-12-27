#pragma once
// beatoraja bitmap fonts: AngelCode BMFont text descriptors (.fnt) with PNG or TGA pages.
// Only the glyph table is read when a skin loads. Page images can be very large (2048x2048, up to
// dozens of pages for a CJK font), so pages are decoded on demand. Select skins can reuse
// recently decoded pages when the next title needs a different glyph from the same image, and the
// select screen has them decoded on a worker thread: one page takes longer than two of its frames.
#include <windows.h>
#include <compressapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <vector>
#pragma comment(lib, "cabinet.lib")

namespace soluthm::skin {

struct BitmapFontGlyph { int x{},y{},width{},height{},xoffset{},yoffset{},advance{},page{}; };

struct BitmapFont {
    static constexpr std::size_t maxPages=256,maxGlyphs=100000;
    int size{},lineHeight{},base{};
    bool distanceField{}; // beatoraja font type 1: pages hold a signed distance field in alpha
    std::vector<std::filesystem::path> pages;
    std::unordered_map<char32_t,BitmapFontGlyph> glyphs;

    const BitmapFontGlyph* glyph(char32_t c) const noexcept {
        const auto found=glyphs.find(c);
        return found==glyphs.end()?nullptr:&found->second;
    }
    // Every character of the string, as code points; nothing when the font lacks one of them.
    std::optional<std::u32string> codepoints(std::wstring_view text) const {
        std::u32string out;
        for(std::size_t i=0;i<text.size();++i){
            char32_t c=text[i];
            if(c>=0xd800&&c<=0xdbff&&i+1<text.size()&&text[i+1]>=0xdc00&&text[i+1]<=0xdfff)
                c=0x10000+((c-0xd800)<<10)+(char32_t(text[++i])-0xdc00);
            if(c==L'\r'||c==L'\n')continue;
            if(!glyph(c))return std::nullopt;
            out.push_back(c);
        }
        return out;
    }
};

namespace bitmap_font_detail {
inline std::string_view trim(std::string_view s) {
    while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
    while(!s.empty()&&(s.back()==' '||s.back()=='\t'||s.back()=='\r'))s.remove_suffix(1);
    return s;
}
// key=value pairs of one descriptor line; quoted values keep their spaces.
inline std::map<std::string_view,std::string_view> fields(std::string_view line) {
    std::map<std::string_view,std::string_view> out;
    std::size_t at=line.find(' ');
    while(at!=line.npos&&at<line.size()){
        while(at<line.size()&&line[at]==' ')++at;
        const auto eq=line.find('=',at);
        if(eq==line.npos)break;
        const auto key=line.substr(at,eq-at);
        std::size_t end;
        std::string_view value;
        if(eq+1<line.size()&&line[eq+1]=='"'){
            end=line.find('"',eq+2);
            if(end==line.npos)break;
            value=line.substr(eq+2,end-eq-2);
            ++end;
        }else{
            end=line.find(' ',eq+1);
            value=line.substr(eq+1,end==line.npos?line.npos:end-eq-1);
        }
        out.emplace(key,value);
        at=end;
    }
    return out;
}
inline int number(const std::map<std::string_view,std::string_view>& f,std::string_view key,int fallback=0) {
    const auto found=f.find(key);
    if(found==f.end())return fallback;
    int value=fallback;
    const auto s=found->second;
    std::from_chars(s.data(),s.data()+s.size(),value);
    return value;
}
// A page file named by the descriptor: a plain relative name beside it, never a way out of its folder.
inline std::optional<std::filesystem::path> pagePath(const std::filesystem::path& directory,std::string_view name) {
    if(name.empty()||name.size()>260)return std::nullopt;
    std::wstring wide(name.size()+1,L'\0');
    const int count=MultiByteToWideChar(CP_UTF8,0,name.data(),int(name.size()),wide.data(),int(wide.size()));
    if(count<=0)return std::nullopt;
    wide.resize(std::size_t(count));
    const std::filesystem::path relative(wide);
    if(relative.is_absolute()||relative.has_root_name())return std::nullopt;
    for(const auto& part:relative)if(part==L".."||part==L".")return std::nullopt;
    return directory/relative;
}
} // namespace bitmap_font_detail

// Parses a BMFont text descriptor. Binary and XML descriptors are not read.
inline std::optional<BitmapFont> parseBitmapFont(std::string_view text,const std::filesystem::path& directory) {
    using namespace bitmap_font_detail;
    if(text.size()>=3&&std::uint8_t(text[0])==0xef&&std::uint8_t(text[1])==0xbb&&std::uint8_t(text[2])==0xbf)text.remove_prefix(3);
    BitmapFont font;
    bool info=false,common=false;
    std::size_t start=0;
    while(start<text.size()){
        auto end=text.find('\n',start);
        if(end==text.npos)end=text.size();
        const auto line=trim(text.substr(start,end-start));
        start=end+1;
        const auto word=line.substr(0,line.find(' '));
        const auto f=fields(line);
        if(word=="info"){font.size=std::abs(number(f,"size"));info=true;}
        else if(word=="common"){font.lineHeight=number(f,"lineHeight");font.base=number(f,"base");common=true;}
        else if(word=="page"){
            const int id=number(f,"id",-1);
            const auto file=f.find("file");
            if(id<0||std::size_t(id)>=BitmapFont::maxPages||file==f.end())return std::nullopt;
            const auto path=pagePath(directory,file->second);
            if(!path)return std::nullopt;
            if(font.pages.size()<=std::size_t(id))font.pages.resize(std::size_t(id)+1);
            font.pages[std::size_t(id)]=*path;
        }else if(word=="char"){
            if(font.glyphs.size()>=BitmapFont::maxGlyphs)return std::nullopt;
            const int id=number(f,"id",-1);
            BitmapFontGlyph g{number(f,"x"),number(f,"y"),number(f,"width"),number(f,"height"),
                number(f,"xoffset"),number(f,"yoffset"),number(f,"xadvance"),number(f,"page")};
            if(id<0||id>0x10ffff||g.x<0||g.y<0||g.width<0||g.height<0||g.width>4096||g.height>4096||
               g.page<0||std::abs(g.xoffset)>4096||std::abs(g.yoffset)>4096||g.advance<0||g.advance>8192)continue;
            font.glyphs.insert_or_assign(char32_t(id),g);
        }
    }
    if(!info||!common||font.lineHeight<=0||font.lineHeight>4096||font.glyphs.empty()||font.pages.empty())return std::nullopt;
    for(const auto& [c,g]:font.glyphs)if(std::size_t(g.page)>=font.pages.size()||font.pages[std::size_t(g.page)].empty())return std::nullopt;
    if(font.size<=0)font.size=font.lineHeight;
    return font;
}

// Decoded glyphs shared by every text layer of one renderer. Pixels are premultiplied BGRA.
class BitmapFontCache {
public:
    BitmapFontCache() = default;
    BitmapFontCache(const BitmapFontCache&) = delete;
    BitmapFontCache& operator=(const BitmapFontCache&) = delete;
    ~BitmapFontCache() {
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
        if (compressor_) CloseCompressor(compressor_);
        if (decompressor_) CloseDecompressor(decompressor_);
    }
    static constexpr std::uint64_t maxFileBytes=64ull<<20,maxPagePixels=8192ull*8192,maxCachedBytes=96ull<<20;

    using Fonts = std::vector<std::shared_ptr<const BitmapFont>>;
    // Glyphs are keyed by font address, so a cache that outlives a screen keeps its fonts alive.
    void hold(Fonts fonts) { fonts_ = std::move(fonts); }
    bool holds(const Fonts& fonts) const { return fonts_ == fonts; }

    // Queues every page of the held fonts for the worker, behind the pages that texts wait for.
    void preload() {
        if (full_) return;
        std::vector<std::filesystem::path> paths;
        for (const auto& font : fonts_)
            for (const auto& page : font->pages)
                if (!page.empty() && !settled(page) && std::find(paths.begin(), paths.end(), page) == paths.end())
                    paths.push_back(page);
        if (paths.empty() || !startWorker()) return;
        {
            std::lock_guard lock(mutex_);
            for (auto& path : paths) if (!known(path)) queue_.push_back(std::move(path));
        }
        wake_.notify_one();
    }

    // Takes over what the worker finished and gives ready() its time for this frame. Call once per update.
    void collect() {
        extraction_ = {};
        std::vector<Finished> finished;
        {
            std::lock_guard lock(mutex_);
            finished.swap(finished_);
        }
        if (finished.empty()) return;
        wake_.notify_one();
        for (auto& [path, page] : finished) {
            const bool wanted = wanted_.erase(path) != 0;
            if (!page) failed_.insert(path);
            else if (page->bytes() > maxDecodedPageBytes) oversized_.insert(path);
            else if (settled(path)) continue;
            else if (!wanted && (pages_.size() >= maxDecodedPages || pageBytes_ + page->bytes() > maxDecodedPageBytes)) {
                // Full: preloading on would only push out pages that are in use.
                full_ = true;
                std::lock_guard lock(mutex_);
                std::erase_if(queue_, [&](const auto& queued) { return !wanted_.contains(queued); });
            } else keep(path, std::move(*page));
        }
    }

    // True when compose(..., true) can run without decoding a page. Otherwise the missing pages are
    // on their way from the worker, or this frame has cut out enough glyphs; ask again after collect().
    bool ready(const BitmapFont& font, std::u32string_view text) {
        std::map<int, std::vector<char32_t>> missing;
        for (const char32_t c : text) if (!glyphs_.contains({&font, c})) missing[font.glyph(c)->page].push_back(c);
        bool complete = true;
        for (const auto& [page, characters] : missing) {
            const auto& path = font.pages[std::size_t(page)];
            if (!settled(path)) {
                if (!request(path)) return true; // no worker: decode here, as other screens do
                complete = false;
            } else if (!failed_.contains(path) && !oversized_.contains(path)) {
                if (extraction_ >= maxExtraction) {
                    complete = false;
                    continue;
                }
                // Take the glyphs now, before another page can push this one out.
                const auto start = std::chrono::steady_clock::now();
                if (!loadPage(font, page, characters, text, true)) return true;
                extraction_ += std::chrono::steady_clock::now() - start;
            }
        }
        return complete;
    }

    // Lays the string out on one line at the font's own size. False when a page cannot be read.
    bool compose(const BitmapFont& font,std::u32string_view text,std::vector<std::uint32_t>& pixels,int& width,int& height,
        bool reusePages=false) {
        int left=0,right=0,pen=0;
        for(const char32_t c:text){
            const auto& g=*font.glyph(c);
            left=std::min(left,pen+g.xoffset);
            right=std::max(right,std::max(pen+g.advance,pen+g.xoffset+g.width));
            pen+=g.advance;
            if(right-left>8192)return false;
        }
        width=std::max(1,right-left);height=font.lineHeight;
        for(const char32_t c:text){const auto& g=*font.glyph(c);height=std::max(height,g.yoffset+g.height);}
        height=std::min(height,4096);
        // Fetch every glyph first so a page is decoded at most once for the string.
        std::map<int,std::vector<char32_t>> missing;
        for(const char32_t c:text)if(!glyphs_.contains({&font,c}))missing[font.glyph(c)->page].push_back(c);
        for(const auto& [page,characters]:missing)if(!loadPage(font,page,characters,text,reusePages))return false;
        pixels.assign(std::size_t(width)*height,0);
        pen=-left;
        for(const char32_t c:text){
            const auto& g=*font.glyph(c);
            const auto& cached=glyphs_.at({&font,c});
            for(int y=0;y<g.height;++y){
                const int ty=g.yoffset+y;
                if(ty<0||ty>=height)continue;
                for(int x=0;x<g.width;++x){
                    const int tx=pen+g.xoffset+x;
                    if(tx<0||tx>=width)continue;
                    const auto source=cached[std::size_t(y)*g.width+x];
                    auto& dest=pixels[std::size_t(ty)*width+tx];
                    // Overlapping glyph boxes: source over destination, premultiplied.
                    const std::uint32_t a=source>>24,inv=255-a;
                    if (a == 0) continue;
                    if (a == 255 || dest == 0) { dest = source; continue; }
                    std::uint32_t out=0;
                    for(int shift=0;shift<32;shift+=8){
                        const std::uint32_t v=((source>>shift)&255)+(((dest>>shift)&255)*inv+127)/255;
                        out|=std::min<std::uint32_t>(v,255)<<shift;
                    }
                    dest=out;
                }
            }
            pen+=g.advance;
        }
        return true;
    }

private:
    using Key=std::pair<const BitmapFont*,char32_t>;
    std::map<Key,std::vector<std::uint32_t>> glyphs_;
    std::uint64_t bytes_{};
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory_;

    struct DecodedPage {
        static constexpr unsigned stripHeight = 32;
        struct Strip {
            std::vector<std::uint8_t> data;
            bool compressed{};
        };
        std::filesystem::path path;
        std::vector<std::uint32_t> pixels;
        std::vector<Strip> strips;
        unsigned width{}, height{};
        std::uint64_t packedBytes{};
        std::uint64_t bytes() const noexcept {
            return strips.empty() ? std::uint64_t(pixels.size()) * sizeof(std::uint32_t) : packedBytes;
        }
        void pack(COMPRESSOR_HANDLE compressor) {
            if (!compressor || bytes() < (1ull << 20)) return;
            const auto stride = std::size_t(width) * sizeof(std::uint32_t);
            std::vector<std::uint8_t> compressed(stride * stripHeight);
            std::vector<Strip> packed;
            packed.reserve((height + stripHeight - 1) / stripHeight);
            auto* source = reinterpret_cast<std::uint8_t*>(pixels.data());
            std::uint64_t total = 0;
            for (unsigned y = 0; y < height; y += stripHeight) {
                const auto count = stride * std::min(stripHeight, height - y);
                SIZE_T size{};
                auto& strip = packed.emplace_back();
                if (Compress(compressor, source + y * stride, count, compressed.data(), compressed.size(), &size) &&
                    size < count) {
                    strip.compressed = true;
                    strip.data.assign(compressed.begin(), compressed.begin() + size);
                } else strip.data.assign(source + y * stride, source + y * stride + count);
                total += strip.data.size();
            }
            if (total + packed.size() * sizeof(Strip) >= bytes()) return;
            packedBytes = total + packed.size() * sizeof(Strip);
            strips = std::move(packed);
            std::vector<std::uint32_t>().swap(pixels);
        }
        const std::uint32_t* row(unsigned y, DECOMPRESSOR_HANDLE decompressor,
            std::vector<std::uint32_t>& scratch, unsigned& scratchStrip) const {
            if (strips.empty()) return pixels.data() + std::size_t(y) * width;
            const unsigned index = y / stripHeight;
            if (scratchStrip != index) {
                scratch.resize(std::size_t(width) * std::min(stripHeight, height - index * stripHeight));
                const auto size = scratch.size() * sizeof(std::uint32_t);
                const auto& strip = strips[index];
                if (strip.compressed) {
                    SIZE_T written{};
                    if (!Decompress(decompressor, strip.data.data(), strip.data.size(), scratch.data(), size, &written) ||
                        written != size)
                        return nullptr;
                } else std::memcpy(scratch.data(), strip.data.data(), size);
                scratchStrip = index;
            }
            return scratch.data() + std::size_t(y % stripHeight) * width;
        }
    };
    static constexpr std::uint64_t maxDecodedPageBytes = 64ull << 20;
    static constexpr std::size_t maxDecodedPages = 64;
    static constexpr std::size_t maxFinishedPages = 4; // the worker waits while nobody collects
    // Several pages can finish together; their glyphs are spread over frames once this much is spent.
    static constexpr std::chrono::milliseconds maxExtraction{2};
    std::chrono::steady_clock::duration extraction_{};
    Fonts fonts_;
    // Pages that will not come from the worker: unreadable, or too large to keep.
    std::set<std::filesystem::path> failed_, oversized_;
    std::set<std::filesystem::path> wanted_; // requested by a text, not collected yet
    bool full_{}; // preloading reached the page budget

    // Shared with the worker, under mutex_.
    struct Finished { std::filesystem::path path; std::optional<DecodedPage> page; };
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::filesystem::path> queue_;
    std::filesystem::path inFlight_;
    std::vector<Finished> finished_;
    bool stopping_{};
    std::thread worker_;

    bool settled(const std::filesystem::path& path) const {
        return failed_.contains(path) || oversized_.contains(path) ||
            std::any_of(pages_.begin(), pages_.end(), [&](const auto& page) { return page.path == path; });
    }
    // Lock held.
    bool known(const std::filesystem::path& path) const {
        return inFlight_ == path || std::find(queue_.begin(), queue_.end(), path) != queue_.end() ||
            std::any_of(finished_.begin(), finished_.end(), [&](const auto& item) { return item.path == path; });
    }
    bool startWorker() {
        if (worker_.joinable()) return true;
        try {
            worker_ = std::thread(&BitmapFontCache::decodePages, this);
        } catch (const std::system_error&) {
            return false;
        }
        SetThreadPriority(worker_.native_handle(), THREAD_PRIORITY_BELOW_NORMAL);
        return true;
    }
    bool request(const std::filesystem::path& path) {
        if (wanted_.contains(path)) return true;
        if (!startWorker()) return false;
        wanted_.insert(path);
        {
            std::lock_guard lock(mutex_);
            if (const auto queued = std::find(queue_.begin(), queue_.end(), path); queued != queue_.end()) queue_.erase(queued);
            if (!known(path)) queue_.push_front(path); // what is on screen now goes first
        }
        wake_.notify_one();
        return true;
    }
    const DecodedPage& keep(const std::filesystem::path& path, DecodedPage page) {
        while (!pages_.empty() && (pages_.size() >= maxDecodedPages || pageBytes_ + page.bytes() > maxDecodedPageBytes)) {
            pageBytes_ -= pages_.back().bytes();
            pages_.pop_back();
        }
        page.path = path;
        pages_.push_front(std::move(page));
        pageBytes_ += pages_.front().bytes();
        return pages_.front();
    }
    void decodePages() {
        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
            COMPRESSOR_HANDLE compressor{};
            CreateCompressor(COMPRESS_ALGORITHM_XPRESS, nullptr, &compressor);
            std::unique_lock lock(mutex_);
            for (;;) {
                wake_.wait(lock, [&] {
                    return stopping_ || (!queue_.empty() && finished_.size() < maxFinishedPages);
                });
                if (stopping_) break;
                inFlight_ = std::move(queue_.front());
                queue_.pop_front();
                const auto path = inFlight_;
                lock.unlock();
                std::optional<DecodedPage> page;
                try {
                    page.emplace();
                    if (decode(path, page->pixels, page->width, page->height, factory)) page->pack(compressor);
                    else page.reset();
                } catch (...) {
                    page.reset();
                }
                lock.lock();
                finished_.push_back({path, std::move(page)});
                inFlight_.clear();
            }
            lock.unlock();
            if (compressor) CloseCompressor(compressor);
        }
        if (SUCCEEDED(apartment)) CoUninitialize();
    }
    std::list<DecodedPage> pages_;
    std::uint64_t pageBytes_{};
    COMPRESSOR_HANDLE compressor_{};
    DECOMPRESSOR_HANDLE decompressor_{};

    const DecodedPage* pageImage(const std::filesystem::path& path, DecodedPage& local, bool reusePages) {
        if (reusePages) {
            const auto cached = std::find_if(pages_.begin(), pages_.end(), [&](const auto& page) {
                return page.path == path;
            });
            if (cached != pages_.end()) {
                pages_.splice(pages_.begin(), pages_, cached);
                return &pages_.front();
            }
            if (failed_.contains(path)) return nullptr;
        }
        if (!decode(path, local.pixels, local.width, local.height, factory_)) return nullptr;
        if (!reusePages || local.bytes() > maxDecodedPageBytes) return &local;
        // Retain several fonts' page working sets under one fixed budget. Independently
        // packed rows let a new glyph read only its part of an already decoded page.
        if (!compressor_) CreateCompressor(COMPRESS_ALGORITHM_XPRESS, nullptr, &compressor_);
        local.pack(compressor_);
        return &keep(path, std::move(local));
    }

    bool loadPage(const BitmapFont& font,int page,const std::vector<char32_t>& characters,
        std::u32string_view activeText,bool reusePages) {
        DecodedPage local;
        const auto* image = pageImage(font.pages[std::size_t(page)], local, reusePages);
        if (!image) return false;
        if (!image->strips.empty() && !decompressor_ &&
            !CreateDecompressor(COMPRESS_ALGORITHM_XPRESS, nullptr, &decompressor_)) return false;
        std::vector<std::uint32_t> scratch;
        unsigned scratchStrip = UINT_MAX;
        for(const char32_t c:characters){
            if(glyphs_.contains({&font,c}))continue;
            const auto& g=*font.glyph(c);
            const auto glyphBytes = std::uint64_t(g.width) * g.height * sizeof(std::uint32_t);
            if (bytes_ + glyphBytes > maxCachedBytes) {
                // Loading one page must not evict glyphs on other pages that this
                // string still needs for composition.
                for (auto it = glyphs_.begin(); it != glyphs_.end() && bytes_ + glyphBytes > maxCachedBytes;) {
                    if (it->first.first != &font || activeText.find(it->first.second) == activeText.npos) {
                        bytes_ -= it->second.size() * sizeof(std::uint32_t);
                        it = glyphs_.erase(it);
                    } else ++it;
                }
                if (bytes_ + glyphBytes > maxCachedBytes) return false;
            }
            std::vector<std::uint32_t> out(std::size_t(g.width)*g.height,0);
            for(int y=0;y<g.height;++y){
                const unsigned sy = unsigned(g.y+y);
                if (sy >= image->height) continue;
                const auto* row = image->row(sy, decompressor_, scratch, scratchStrip);
                if (!row) return false;
                for(int x=0;x<g.width;++x){
                    const unsigned sx=unsigned(g.x+x);
                    if(sx>=image->width)continue;
                    auto p=row[sx];
                    if(font.distanceField){
                        // Distance in alpha, edge at one half: a narrow ramp turns it back into a solid glyph.
                        const double d=double(p>>24)/255;
                        const double t=std::clamp((d-.5)/.12+.5,0.,1.);
                        const auto a=std::uint32_t(std::lround(t*t*(3-2*t)*255));
                        p=a<<24|a<<16|a<<8|a;
                    }
                    out[std::size_t(y)*g.width+x]=p;
                }
            }
            glyphs_.emplace(Key{&font,c},std::move(out));
            bytes_ += glyphBytes;
        }
        return true;
    }
    static std::optional<std::vector<std::uint8_t>> read(const std::filesystem::path& file) {
        std::error_code error;
        const auto size=std::filesystem::file_size(file,error);
        if(error||!size||size>maxFileBytes)return std::nullopt;
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
        std::ifstream in(file,std::ios::binary);
        if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))return std::nullopt;
        return bytes;
    }
    // 24/32-bit true-color TGA, raw or RLE.
    static bool decodeTga(const std::vector<std::uint8_t>& b,std::vector<std::uint32_t>& out,unsigned& w,unsigned& h) {
        if(b.size()<18)return false;
        const unsigned depth=b[16],descriptor=b[17];
        const bool rle=b[2]==10;
        if(b[1]!=0||(b[2]!=2&&!rle)||(depth!=24&&depth!=32))return false;
        w=unsigned(b[12])|unsigned(b[13])<<8;h=unsigned(b[14])|unsigned(b[15])<<8;
        const std::uint64_t count=std::uint64_t(w)*h;
        if(!count||count>maxPagePixels)return false;
        const std::size_t bytesPer=depth/8;
        std::size_t in=18+b[0];
        if(in>b.size())return false;
        out.assign(static_cast<std::size_t>(count),0);
        const bool alpha=depth==32;
        for(std::uint64_t pixel=0;pixel<count;){
            unsigned packet=0;
            if(rle){if(in>=b.size())return false;packet=b[in++];}
            const std::uint64_t length=rle?(packet&127)+1:count;
            const bool repeated=rle&&(packet&128);
            if(length>count-pixel||(repeated?bytesPer:length*bytesPer)>b.size()-in)return false;
            for(std::uint64_t i=0;i<length;++i,++pixel){
                const auto* s=b.data()+in+(repeated?0:i*bytesPer);
                const auto column=unsigned(pixel%w),row=unsigned(pixel/w);
                const auto x=(descriptor&0x10)?w-1-column:column,y=(descriptor&0x20)?row:h-1-row;
                const std::uint32_t a=alpha?s[3]:255;
                const auto pm=[&](std::uint32_t c){return (c*a+127)/255;};
                out[std::size_t(y)*w+x]=a<<24|pm(s[2])<<16|pm(s[1])<<8|pm(s[0]);
            }
            in+=repeated?bytesPer:std::size_t(length*bytesPer);
        }
        return true;
    }
    static bool decode(const std::filesystem::path& file,std::vector<std::uint32_t>& out,unsigned& w,unsigned& h,
        Microsoft::WRL::ComPtr<IWICImagingFactory>& factory) {
        const auto bytes=read(file);
        if(!bytes)return false;
        auto extension=file.extension().wstring();
        for(auto& c:extension)c=static_cast<wchar_t>(towlower(c));
        if(extension==L".tga")return decodeTga(*bytes,out,w,h);
        using Microsoft::WRL::ComPtr;
        if(!factory&&FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))return false;
        ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> converter;
        if(FAILED(factory->CreateStream(&stream))||
           FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes->data()),static_cast<DWORD>(bytes->size())))||
           FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder))||
           FAILED(decoder->GetFrame(0,&frame))||FAILED(frame->GetSize(&w,&h)))return false;
        if(!w||!h||std::uint64_t(w)*h>maxPagePixels)return false;
        if(FAILED(factory->CreateFormatConverter(&converter))||
           FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
        out.assign(std::size_t(w)*h,0);
        return SUCCEEDED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(out.size()*4),reinterpret_cast<BYTE*>(out.data())));
    }
};

} // namespace soluthm::skin
