#include "Lr2Parser.h"
#include <windows.h>
#include <algorithm>
#include <charconv>
#include <cctype>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>

namespace sevenmania::skin::lr2 {
namespace {
struct Failure : std::runtime_error { using std::runtime_error::runtime_error; };
std::string utf8(std::wstring_view value) {
    if(value.empty())return {};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    if(!n)throw Failure("Invalid Unicode string");
    std::string out(static_cast<std::size_t>(n),'\0');
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n,nullptr,nullptr))throw Failure("UTF-8 conversion failed");
    return out;
}
std::wstring wide(std::string_view value) {
    if(value.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
    if(!n)throw Failure("Invalid UTF-8 path");
    std::wstring out(static_cast<std::size_t>(n),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n))throw Failure("Path conversion failed");
    return out;
}
std::string decode(std::string_view bytes) {
    if(bytes.empty())return {};
    if(bytes.find('\0')!=bytes.npos)throw Failure("NUL in LR2 input");
    int n=MultiByteToWideChar(932,MB_ERR_INVALID_CHARS,bytes.data(),static_cast<int>(bytes.size()),nullptr,0);
    if(!n)throw Failure("Invalid MS932 input");
    std::wstring w(static_cast<std::size_t>(n),L'\0');
    if(!MultiByteToWideChar(932,MB_ERR_INVALID_CHARS,bytes.data(),static_cast<int>(bytes.size()),w.data(),n))throw Failure("MS932 conversion failed");
    return utf8(w);
}
std::string upper(std::string value) {for(char& c:value)if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');return value;}
int number(std::string_view s) {
    if(!s.empty()&&s.front()=='+')s.remove_prefix(1);
    int value{};const auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),value);
    if(s.empty()||ec!=std::errc{}||end!=s.data()+s.size())throw Failure("Invalid or out-of-range integer");
    return value;
}
std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;std::size_t start=0;
    for(;;){const auto at=line.find(',',start);fields.push_back(line.substr(start,at-start));if(at==line.npos)break;start=at+1;}
    return fields;
}
bool inside(const std::filesystem::path& root,const std::filesystem::path& path) {
    auto r=root.begin(),p=path.begin();
    for(;r!=root.end();++r,++p)if(p==path.end()||_wcsicmp(r->c_str(),p->c_str())!=0)return false;
    return true;
}
bool componentEqual(const std::filesystem::path& p,const wchar_t* name){return _wcsicmp(p.c_str(),name)==0;}
class Parser {
    Options options_;Document document_;std::filesystem::path root_;
    std::map<int,bool> values_;std::set<int> unknown_;std::set<std::string> unknownWords_;
    std::vector<std::filesystem::path> stack_;std::size_t bytes_{};
    bool inIf_{},matched_{},skip_{},sawElse_{},collectWarnings_{};
    void fail(const std::filesystem::path& file,std::size_t line,const std::string& message) {
        document_.diagnostics.push_back({file,line,message,true});throw Failure(message);
    }
    void warning(const Command& c,const std::string& message){document_.diagnostics.push_back({c.source,c.line,message,false});}
    std::vector<Command> read(const std::filesystem::path& path) {
        std::error_code ec;const auto size=std::filesystem::file_size(path,ec);
        if(ec||size>static_cast<std::uintmax_t>(std::numeric_limits<int>::max())||size>options_.limits.fileBytes||size>options_.limits.totalBytes||bytes_>options_.limits.totalBytes-size)fail(path,0,"Cannot read file or input size limit exceeded");
        std::ifstream in(path,std::ios::binary);if(!in)fail(path,0,"Cannot open file");
        std::string bytes(static_cast<std::size_t>(size),'\0');
        if(size&&!in.read(bytes.data(),static_cast<std::streamsize>(size)))fail(path,0,"Cannot read complete file");
        bytes_+=static_cast<std::size_t>(size);
        std::string text;try{text=decode(bytes);}catch(const Failure& e){fail(path,0,e.what());}
        std::vector<Command> lines;std::size_t start=0,line=1;
        while(start<text.size()) {
            auto end=text.find_first_of("\r\n",start);if(end==text.npos)end=text.size();
            auto row=text.substr(start,end-start);
            if(!row.empty()&&row.front()=='#'){
                if(lines.size()>=options_.limits.commands)fail(path,line,"Command count limit exceeded");
                if(row.size()>65536||std::count(row.begin(),row.end(),',')>4095)fail(path,line,"Command length or field count limit exceeded");
                auto fields=split(row);lines.push_back({path,line,upper(fields.front().substr(1)),std::move(fields),false});
            }
            start=end+1;if(end<text.size()&&text[end]=='\r'&&start<text.size()&&text[start]=='\n')++start;++line;
        }
        return lines;
    }
    bool evaluate(const Command& c) {
        for(std::size_t i=1;i<c.fields.size();++i){
            if(c.fields[i].empty())continue;
            std::string filtered;for(char ch:c.fields[i]){if(ch=='!')filtered+='-';else if((ch>='0'&&ch<='9')||ch=='-')filtered+=ch;}
            int id{};try{id=number(filtered);}catch(const Failure&){fail(c.source,c.line,"Invalid condition ID");}
            if(id==std::numeric_limits<int>::min())fail(c.source,c.line,"Condition ID out of range");
            const auto found=values_.find(id<0?-id:id);
            bool enabled=false;
            if(found!=values_.end())enabled=id<0?!found->second:found->second;
            else if(options_.condition){auto v=options_.condition(id);enabled=v.value_or(false);if(!v && collectWarnings_ && unknown_.insert(id).second)warning(c,"Unknown condition ID: "+std::to_string(id));}
            else if(collectWarnings_ && unknown_.insert(id).second)warning(c,"Unknown condition ID: "+std::to_string(id));
            if(!enabled)return false;
        }
        return true;
    }
    void control(const Command& c) {
        if(c.name=="IF"){
            if(inIf_)fail(c.source,c.line,"Nested IF is unsupported; reference semantics are not established");
            inIf_=true;sawElse_=false;matched_=evaluate(c);skip_=!matched_;
        } else if(c.name=="ELSEIF") {
            if(!inIf_||sawElse_)fail(c.source,c.line,"Unexpected ELSEIF");
            if(matched_)skip_=true;else {matched_=evaluate(c);skip_=!matched_;}
        } else if(c.name=="ELSE") {
            if(!inIf_||sawElse_)fail(c.source,c.line,"Unexpected ELSE");sawElse_=true;skip_=matched_;
        } else if(c.name=="ENDIF") {
            if(!inIf_)fail(c.source,c.line,"Unexpected ENDIF");inIf_=matched_=skip_=sawElse_=false;
        } else if(c.name=="SETOPTION"&&!skip_) {
            if(c.fields.size()<3)fail(c.source,c.line,"SETOPTION needs ID and value");
            try{values_[number(c.fields[1])]=number(c.fields[2])>=1;}catch(const Failure& e){fail(c.source,c.line,e.what());}
        }
    }
    void header(const Command& c) {
        auto& h=document_.header;const auto& f=c.fields;
        try {
            if(c.name=="INFORMATION") {if(f.size()<4)throw Failure("INFORMATION needs type, name and author");h.type=number(f[1]);h.name=f[2];h.author=f[3];}
            else if(c.name=="RESOLUTION") {if(f.size()<2)throw Failure("RESOLUTION needs index");const int i=number(f[1]);constexpr unsigned w[]{640,1280,1920,3840},ht[]{480,720,1080,2160};if(i<0||i>3)throw Failure("Unsupported resolution index");h.width=w[i];h.height=ht[i];}
            else if(c.name=="CUSTOMOPTION") {if(f.size()<3)throw Failure("CUSTOMOPTION needs name and ID");CustomOption o{f[1],number(f[2]),{}};for(std::size_t i=3;i<f.size();++i)if(!f[i].empty())o.choices.push_back(f[i]);if(o.firstId<0||o.choices.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()-o.firstId))throw Failure("CUSTOMOPTION ID range invalid");h.options.push_back(std::move(o));}
            else if(c.name=="CUSTOMFILE") {if(f.size()<3)throw Failure("CUSTOMFILE needs name and pattern");h.files.push_back({f[1],f[2],f.size()>3?f[3]:std::string{}});}
            else if(c.name=="CUSTOMOFFSET") {if(f.size()<3)throw Failure("CUSTOMOFFSET needs name and ID");CustomOffset o;o.name=f[1];o.id=number(f[2]);for(std::size_t i=0;i<6&&i+3<f.size();++i)o.enabled[i]=number(f[i+3])>0;h.offsets.push_back(std::move(o));}
        } catch(const Failure& e){fail(c.source,c.line,e.what());}
    }
    std::filesystem::path includePath(const Command& c) {
        if(c.fields.size()<2||c.fields[1].empty())fail(c.source,c.line,"INCLUDE needs a path");
        auto s=wide(c.fields[1]);std::replace(s.begin(),s.end(),L'\\',L'/');
        if(s.find(L':')!=s.npos||s.starts_with(L'/'))fail(c.source,c.line,"Absolute or device INCLUDE path is forbidden");
        std::filesystem::path rel=std::filesystem::path(s).lexically_normal(),candidate;
        auto it=rel.begin();
        if(it!=rel.end()&&componentEqual(*it,L"LR2files")){
            ++it;std::filesystem::path suffix;for(;it!=rel.end();++it)suffix/=*it;
            candidate=(componentEqual(root_.filename(),L"LR2files")?root_:root_/L"LR2files")/suffix;
        }else candidate=c.source.parent_path()/rel;
        std::error_code ec;candidate=std::filesystem::canonical(candidate,ec);
        if(ec||!inside(root_,candidate))fail(c.source,c.line,"INCLUDE not found or outside permitted root");
        return candidate;
    }
    void body(const std::vector<Command>& lines) {
        for(auto c:lines){
            const bool isControl=c.name=="IF"||c.name=="ELSEIF"||c.name=="ELSE"||c.name=="ENDIF";
            control(c);c.enabled=isControl||!skip_;
            if(document_.commands.size()>=options_.limits.commands)fail(c.source,c.line,"Command count limit exceeded");
            document_.commands.push_back(c);
            if(c.name=="INCLUDE"&&c.enabled){
                auto path=includePath(c);if(stack_.size()>=options_.limits.includeDepth)fail(c.source,c.line,"INCLUDE depth limit exceeded");
                if(std::any_of(stack_.begin(),stack_.end(),[&](const auto& p){return _wcsicmp(p.c_str(),path.c_str())==0;}))fail(c.source,c.line,"INCLUDE cycle detected");
                stack_.push_back(path);auto nested=read(path);body(nested);stack_.pop_back();
            } else if(c.enabled&&!isControl&&c.name!="SETOPTION"&&c.name!="INCLUDE"&&c.name!="INFORMATION"&&c.name!="RESOLUTION"&&c.name!="CUSTOMOPTION"&&c.name!="CUSTOMFILE"&&c.name!="CUSTOMOFFSET") {
                if(unknownWords_.insert(c.name).second)warning(c,"Command preserved for later phases: "+c.name);
            }
        }
    }
public:
    explicit Parser(Options options):options_(std::move(options)),values_(options_.initialOptions){}
    Result run(const std::filesystem::path& input) {
        try {
            std::error_code ec;auto path=std::filesystem::canonical(input,ec);if(ec)fail(input,0,"Input file not found");
            if(!componentEqual(path.extension(),L".lr2skin"))fail(path,0,"Expected .lr2skin input");
            if(!options_.root.empty()){root_=std::filesystem::canonical(options_.root,ec);if(ec||!inside(root_,path))fail(path,0,"Input is outside permitted root");}
            else {root_=path.parent_path();for(auto p=root_;!p.empty();p=p.parent_path()){if(componentEqual(p.filename(),L"LR2files")){root_=p;break;}if(p==p.root_path())break;}}
            stack_.push_back(path);const auto lines=read(path);
            // Header discovery is a separate pass: INCLUDE contents are body data.
            for(const auto& c:lines){control(c);if(!skip_)header(c);}
            if(inIf_)fail(path,0,"Unclosed IF in header pass");
            if(document_.header.type!=0)fail(path,0,"Expected INFORMATION for a 7KEY play skin (type 0)");
            values_=options_.initialOptions;
            // The CSV loader publishes the selected option, not an assumed
            // false value for every unselected option. Explicit caller values
            // remain authoritative, including explicit false values.
            for(const auto& o:document_.header.options){
                bool selected=false;
                for(std::size_t i=0;i<o.choices.size();++i){auto it=values_.find(o.firstId+static_cast<int>(i));if(it!=values_.end()&&it->second)selected=true;}
                if(!selected&&!o.choices.empty())values_.try_emplace(o.firstId,true);
            }
            inIf_=matched_=skip_=sawElse_=false;collectWarnings_=true;body(lines);
            if(inIf_)fail(path,0,"Unclosed IF");
            Result out;out.diagnostics=document_.diagnostics;out.document=std::move(document_);return out;
        } catch(const std::exception& e) {
            if(document_.diagnostics.empty()||!document_.diagnostics.back().error)document_.diagnostics.push_back({input,0,e.what(),true});
        } catch(...) {document_.diagnostics.push_back({input,0,"Unknown parser failure",true});}
        return {std::nullopt,std::move(document_.diagnostics)};
    }
};
}
Result parse(const std::filesystem::path& file,const Options& options) noexcept {
    try{return Parser(options).run(file);}catch(...){return {};}
}
}
