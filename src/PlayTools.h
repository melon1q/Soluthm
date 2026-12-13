#pragma once
#include "BmsParser.h"
#include <sstream>
#include <algorithm>
#include <cmath>
#include <random>

namespace bms {
inline bool validTrainer(const std::wstring& pattern) {
    if(pattern.empty())return true;
    if(pattern.size()!=7)return false;
    for(auto c:pattern)if(c!=L'x' && (c<L'1'||c>L'7'||pattern.find(c)!=pattern.rfind(c)))return false;
    return true;
}
inline std::wstring trainerMap(std::wstring pattern,uint64_t seed) {
    if(!validTrainer(pattern)||pattern.empty())return {};
    std::wstring pool;
    for(auto c=L'1';c<=L'7';++c)if(pattern.find(c)==pattern.npos)pool+=c;
    std::mt19937_64 rng(seed);
    std::shuffle(pool.begin(),pool.end(),rng);
    for(auto& c:pattern)if(c==L'x'){c=pool.back();pool.pop_back();}
    return pattern;
}
inline void applyAssists(Chart& chart,bool noMine,bool legacy) {
    if(noMine)chart.mines.clear();
    if(legacy)for(auto& n:chart.notes)if(n.longNote()){
        n.lengthSeconds=0;
        n.endSampleId.clear();
        n.mode=LongNoteMode::LN;
    }
}
// The selection screen's counts for a chart played with LEGACY NOTE: every long note is one plain note,
// so the end judgements of CN/HCN drop out. NO MINE changes no count (mines are never judged notes).
inline ChartSummary assistedSummary(ChartSummary summary,bool legacy) {
    if(!legacy)return summary;
    summary.judgementNotes-=summary.chargeTailCount;
    summary.chargeTailCount=summary.longNoteCount=0;
    summary.hasLongNotes=false;
    return summary;
}

struct SongQuery {
    struct Term {
        std::wstring field,value,op;
        double low{},high{};
    };
    std::vector<Term> terms;
    std::wstring error;
    bool active()const{return !terms.empty()||!error.empty();}
    static bool numeric(const std::wstring& s,double& n){
        if(s.empty()||s.find_first_not_of(L"0123456789.")!=s.npos)return false;
        wchar_t* end{};
        n=wcstod(s.c_str(),&end);
        return !*end&&std::isfinite(n);
    }
    explicit SongQuery(std::wstring text={}) {
        static const std::wstring fields[]={L"artist",L"ln",L"played",L"level",L"notes",L"bpm",L"lamp"};
        std::wistringstream in(text);
        std::vector<std::wstring> words;
        for(std::wstring token;in>>token;){
            const auto pos=token.find(L':');
            // Only a known field starts a condition: "re:zero" stays an ordinary search word.
            if(pos==token.npos||std::find(std::begin(fields),std::end(fields),token.substr(0,pos))==std::end(fields)){
                words.push_back(token);
                continue;
            }
            Term t{token.substr(0,pos),token.substr(pos+1)};
            auto& v=t.value;
            error=L"잘못된 검색 조건: "+token;
            if(v.empty())return;
            if(t.field==L"artist"){}
            else if(t.field==L"ln"||t.field==L"played"){
                if(v!=L"true"&&v!=L"false")return;
            }else{
                if(t.field!=L"level"&&t.field!=L"notes"&&t.field!=L"bpm"&&t.field!=L"lamp")return;
                if(v.front()==L'<'||v.front()==L'>'){
                    t.op=v.substr(0,v.size()>1&&v[1]==L'='?2:1);
                    v.erase(0,t.op.size());
                }
                if(t.field==L"lamp"){
                    static const std::wstring names[]={L"none",L"failed",L"easy",L"normal",L"hard",L"fc"};
                    auto it=std::find(std::begin(names),std::end(names),v);
                    if(it==std::end(names))return;
                    t.low=t.high=double(it-names);
                }else{
                    auto dash=v.find(L'-');
                    if(!numeric(v.substr(0,dash),t.low))return;
                    t.high=t.low;
                    if(dash!=v.npos&&(!t.op.empty()||!numeric(v.substr(dash+1),t.high)||t.high<t.low))return;
                }
            }
            terms.push_back(t);
            error.clear();
        }
        if(active())for(auto& word:words)terms.push_back({L"text",word});
    }
    bool matches(const Chart& c,const ChartSummary& summary,int lamp,bool played)const{
        if(!error.empty())return false;
        for(auto& t:terms){
            if(t.field==L"artist"||t.field==L"text"){
                auto s=c.artist+L" "+c.subartist;
                if(t.field==L"text")s+=L" "+c.title+L" "+c.subtitle+L" "+c.genre;
                std::transform(s.begin(),s.end(),s.begin(),[](wchar_t ch){return wchar_t(towlower(ch));});
                if(s.find(t.value)==s.npos)return false;
            }else if(t.field==L"ln"||t.field==L"played"){
                if((t.field==L"ln"?summary.hasLongNotes:played)!=(t.value==L"true"))return false;
            }else{
                double n=t.field==L"lamp"?lamp:t.field==L"notes"?summary.judgementNotes:c.initialBpm;
                if(t.field==L"level"&&!numeric(c.playLevel,n))return false;
                if(!(t.op==L"<"?n<t.low:t.op==L">"?n>t.low:t.op==L"<="?n<=t.low:t.op==L">="?n>=t.low:n>=t.low&&n<=t.high))return false;
            }
        }
        return true;
    }
};
}
