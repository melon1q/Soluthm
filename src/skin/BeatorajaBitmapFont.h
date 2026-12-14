#pragma once
// beatoraja bitmap fonts: AngelCode BMFont text descriptors (.fnt) with PNG or TGA pages.
// Only the glyph table is read when a skin loads. Page images can be very large (2048x2048, up to
// dozens of pages for a CJK font), so a page is decoded only when a string needs one of its glyphs, and only
// the glyphs that were asked for are kept.
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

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
    static constexpr std::uint64_t maxFileBytes=64ull<<20,maxPagePixels=8192ull*8192,maxCachedBytes=96ull<<20;

    // Lays the string out on one line at the font's own size. False when a page cannot be read.
    bool compose(const BitmapFont& font,std::u32string_view text,std::vector<std::uint32_t>& pixels,int& width,int& height) {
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
        for(const auto& [page,characters]:missing)if(!loadPage(font,page,characters))return false;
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
    void clear() noexcept {glyphs_.clear();bytes_=0;}

private:
    using Key=std::pair<const BitmapFont*,char32_t>;
    std::map<Key,std::vector<std::uint32_t>> glyphs_;
    std::uint64_t bytes_{};
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory_;

    bool loadPage(const BitmapFont& font,int page,const std::vector<char32_t>& characters) {
        unsigned w{},h{};
        std::vector<std::uint32_t> image;
        if(!decode(font.pages[std::size_t(page)],image,w,h))return false;
        for(const char32_t c:characters){
            if(glyphs_.contains({&font,c}))continue;
            const auto& g=*font.glyph(c);
            std::vector<std::uint32_t> out(std::size_t(g.width)*g.height,0);
            for(int y=0;y<g.height;++y)for(int x=0;x<g.width;++x){
                const unsigned sx=unsigned(g.x+x),sy=unsigned(g.y+y);
                if(sx>=w||sy>=h)continue;
                auto p=image[std::size_t(sy)*w+sx];
                if(font.distanceField){
                    // Distance in alpha, edge at one half: a narrow ramp turns it back into a solid glyph.
                    const double d=double(p>>24)/255;
                    const double t=std::clamp((d-.5)/.12+.5,0.,1.);
                    const auto a=std::uint32_t(std::lround(t*t*(3-2*t)*255));
                    p=a<<24|a<<16|a<<8|a;
                }
                out[std::size_t(y)*g.width+x]=p;
            }
            bytes_+=out.size()*4;
            glyphs_.emplace(Key{&font,c},std::move(out));
        }
        if(bytes_>maxCachedBytes){
            // Keep this string's glyphs, drop the rest.
            for(auto it=glyphs_.begin();it!=glyphs_.end();){
                if(std::find(characters.begin(),characters.end(),it->first.second)==characters.end()||it->first.first!=&font){
                    bytes_-=it->second.size()*4;it=glyphs_.erase(it);
                }else ++it;
            }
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
    bool decode(const std::filesystem::path& file,std::vector<std::uint32_t>& out,unsigned& w,unsigned& h) {
        const auto bytes=read(file);
        if(!bytes)return false;
        auto extension=file.extension().wstring();
        for(auto& c:extension)c=static_cast<wchar_t>(towlower(c));
        if(extension==L".tga")return decodeTga(*bytes,out,w,h);
        using Microsoft::WRL::ComPtr;
        if(!factory_&&FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory_))))return false;
        ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> converter;
        if(FAILED(factory_->CreateStream(&stream))||
           FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes->data()),static_cast<DWORD>(bytes->size())))||
           FAILED(factory_->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder))||
           FAILED(decoder->GetFrame(0,&frame))||FAILED(frame->GetSize(&w,&h)))return false;
        if(!w||!h||std::uint64_t(w)*h>maxPagePixels)return false;
        if(FAILED(factory_->CreateFormatConverter(&converter))||
           FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
        out.assign(std::size_t(w)*h,0);
        return SUCCEEDED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(out.size()*4),reinterpret_cast<BYTE*>(out.data())));
    }
};

} // namespace soluthm::skin
