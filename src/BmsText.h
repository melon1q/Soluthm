#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <stdexcept>
#include <string>
#include <vector>

namespace bms {
inline std::wstring decodeBmsText(const std::vector<char>& bytes) {
    if (bytes.empty()) return {};
    const auto u = [&](size_t i) { return static_cast<uint32_t>(static_cast<unsigned char>(bytes[i])); };
    const auto utf32 = [&](bool little) {
        std::wstring out;
        if ((bytes.size() - 4) % 4) throw std::runtime_error("truncated UTF-32");
        for (size_t i = 4; i < bytes.size(); i += 4) {
            uint32_t cp = little ? u(i) | u(i+1)<<8 | u(i+2)<<16 | u(i+3)<<24 : u(i)<<24 | u(i+1)<<16 | u(i+2)<<8 | u(i+3);
            if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) throw std::runtime_error("invalid Unicode");
            if (cp < 0x10000) out.push_back(static_cast<wchar_t>(cp));
            else { cp -= 0x10000; out.push_back(static_cast<wchar_t>(0xd800 + (cp>>10))); out.push_back(static_cast<wchar_t>(0xdc00 + (cp&1023))); }
        }
        return out;
    };
    if (bytes.size() >= 4 && u(0)==0xff && u(1)==0xfe && !u(2) && !u(3)) return utf32(true);
    if (bytes.size() >= 4 && !u(0) && !u(1) && u(2)==0xfe && u(3)==0xff) return utf32(false);
    if (bytes.size() >= 2 && ((u(0)==0xff && u(1)==0xfe) || (u(0)==0xfe && u(1)==0xff))) {
        if (bytes.size()%2) throw std::runtime_error("truncated UTF-16");
        const bool little = u(0)==0xff; std::wstring out;
        for (size_t i=2;i<bytes.size();i+=2) out.push_back(static_cast<wchar_t>(little ? u(i)|(u(i+1)<<8) : (u(i)<<8)|u(i+1)));
        return out;
    }
    const bool bom = bytes.size()>=3 && u(0)==0xef && u(1)==0xbb && u(2)==0xbf;
    std::string ascii(bytes.begin(), bytes.end());
    std::transform(ascii.begin(), ascii.end(), ascii.begin(), [](unsigned char c) { return c < 128 ? static_cast<char>(tolower(c)) : ' '; });
    UINT cp = 0;
    const auto declaration = ascii.find("#charset");
    if (!bom && declaration != std::string::npos) {
        const auto end = ascii.find_first_of("\r\n", declaration);
        const auto name = ascii.substr(declaration+8, end-declaration-8);
        if (name.find("euc-kr")!=std::string::npos || name.find("cp949")!=std::string::npos || name.find("windows-949")!=std::string::npos) cp=949;
        else if (name.find("shift")!=std::string::npos || name.find("932")!=std::string::npos) cp=932;
        else if (name.find("utf-8")!=std::string::npos) cp=CP_UTF8;
    }
    const char* data=bytes.data()+(bom?3:0); const int size=static_cast<int>(bytes.size()-(bom?3:0));
    const auto decode = [&](UINT page, DWORD flags) {
        int count=MultiByteToWideChar(page,flags,data,size,nullptr,0); if (count<=0) return std::wstring{};
        std::wstring out(count,L'\0'); MultiByteToWideChar(page,flags,data,size,out.data(),count); return out;
    };
    if (bom || cp==CP_UTF8 || cp==0) {
        auto out=decode(CP_UTF8,MB_ERR_INVALID_CHARS); if (!out.empty()) return out;
        if (bom || cp==CP_UTF8) throw std::runtime_error("invalid UTF-8");
    }
    if (cp) { auto out=decode(cp,MB_ERR_INVALID_CHARS); if (out.empty()) throw std::runtime_error("invalid declared charset"); return out; }
    auto sjis=decode(932,MB_ERR_INVALID_CHARS), korean=decode(949,MB_ERR_INVALID_CHARS);
    // Legacy detection is necessarily ambiguous. Prefer a lossless Hangul-rich
    // Korean decode; an explicit CHARSET or BOM always wins over heuristics.
    const auto hangul=std::count_if(korean.begin(),korean.end(),[](wchar_t c){return c>=0xac00&&c<=0xd7a3;});
    const auto kana=std::count_if(sjis.begin(),sjis.end(),[](wchar_t c){return c>=0x3040&&c<=0x30ff;});
    if (!korean.empty() && (sjis.empty() || (hangul>=3 && hangul>kana*2))) return korean;
    if (!sjis.empty()) return sjis;
    throw std::runtime_error("unknown chart encoding");
}
} // namespace bms
