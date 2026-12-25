#include "LuaExecution.h"
#include "BeatorajaSkin.h"
#include "skin/SkinInternal.h"
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <ctime>
#include <string>
#include <exception>
#include <map>
#include <set>
#include <stdexcept>

double soluthm::skin::BeatorajaTimerAges::age(int id) const noexcept {
    const auto slot=beatorajaTimerIndex(id);
    return slot>=beatorajaTimerIds.size()?-1:(*this)[slot];
}

namespace soluthm::skin::beatoraja {
namespace {
using J=bms::JsonValue;
using T=J::Type;
using Clock=std::chrono::steady_clock;
constexpr auto callbackKey=L"__soluthm_callback";
constexpr lua_Integer timerOff=LUA_MININTEGER;
constexpr int hookInterval=1000;
constexpr int frameInstructions=100000;
constexpr std::chrono::milliseconds frameTime{2};
// Time also passes while another program has the CPU, so one late frame says nothing about the skin. Its Lua stops
// for good only when frames in a row are late: this many, or two or more that lost this much time together.
constexpr int lateFrameLimit=30;
constexpr std::chrono::milliseconds lateTimeLimit{500};

std::atomic<int> gLoadDifficulty=-1; // see setLoadDifficulty
std::atomic<bool> gLoadOnline=false; // see setLoadOnline
std::atomic<bool> gLoadReadOnline=false; // see loadReadOnline
thread_local const SkinDataSnapshot* gLoadState=nullptr; // see LoadStateScope
thread_local bool gLoadReadState=false; // see loadReadState
struct LuaMemory {
    std::size_t bytes{};
    static void* allocate(void* context,void* ptr,std::size_t oldSize,std::size_t size) noexcept {
        auto& used=static_cast<LuaMemory*>(context)->bytes;
        if(!ptr)oldSize=0;
        if(!size){std::free(ptr);used-=oldSize;return nullptr;}
        if(size>oldSize&&size-oldSize>(16u<<20)-used)return nullptr;
        auto* result=std::realloc(ptr,size);
        if(result)used=used-oldSize+size;
        return result;
    }
};

class Vm final:public LuaCallbacks {
public:
    Vm(const Limits& limits,const ReadLuaScript& reader,const ResolveLuaPath& resolve)
        : limits_(limits),reader_(&reader),resolve_(&resolve),
          lua_(lua_newstate(LuaMemory::allocate,&memory_),lua_close) {
        if(!lua_)detail::fail(ErrorCode::AllocationFailed,"Lua","Cannot allocate Lua state");
        *static_cast<Vm**>(lua_getextraspace(lua_.get()))=this;
        lua_pushcfunction(lua_.get(),initialize);
        check(lua_pcall(lua_.get(),0,0,0));
    }

    J load(const J* config) {
        config_=config;
        snapshot_=config?gLoadState:nullptr;
        startBudget(2000000,std::chrono::milliseconds(250));
        auto* l=lua_.get();
        lua_pushcfunction(l,loadDocument);
        check(lua_pcall(l,0,0,0));
        lua_sethook(l,nullptr,0,0);
        config_=nullptr;
        snapshot_=nullptr;
        if(config)gLoadReadState=stateRead_;
        return std::move(document_);
    }
    unsigned nonFinite() const noexcept {return nonFinite_;}

    void hideBmz() {lua_pushnil(lua_.get());lua_setglobal(lua_.get(),"bmz");}
    void finishLoading() {
        reportedErrors_.resize(refs_.size());
        cacheFrame_.resize(refs_.size());
        cache_.resize(refs_.size());
        reader_=nullptr;
        resolve_=nullptr;
    }
    bool hasCallbacks() const noexcept {return !refs_.empty();}

    void beginFrame(const SkinDataSnapshot* snapshot,double sceneSeconds,const BeatorajaTimerAges& ages) noexcept override {
        snapshot_=snapshot;
        sceneSeconds_=sceneSeconds;
        ages_=ages;
        if(!late_){lateFrames_=0;lateTime_={};}
        late_=false;
        ++frame_; // results computed in an earlier frame are stale from here on
        if(sceneSeconds<lastSceneSeconds_)customTimers_.clear(); // the scene restarted
        lastSceneSeconds_=sceneSeconds;
        if(!disabled_)startBudget(frameInstructions,frameTime);
        if(!disabled_&&snapshot)runCustomTimers();
    }

    const SkinValue& evaluate(int callback) noexcept override {
        static const SkinValue empty;
        if(disabled_||callback<=0||std::size_t(callback)>refs_.size())return empty;
        // A callback's inputs (snapshot, scene time, timer ages) are fixed for the frame, so many layers sharing
        // one function (e.g. a judge parent's draw, a common CUSTOM.OP helper) run it once per frame.
        const auto slot=std::size_t(callback)-1;
        if(cacheFrame_[slot]==frame_&&frame_!=0)return cache_[slot];
        if(outOfTime())return empty;
        auto* l=lua_.get();
        lua_rawgeti(l,LUA_REGISTRYINDEX,refs_[std::size_t(callback)-1]);
        if(const int status=lua_pcall(l,0,1,0);status!=LUA_OK){
            callbackFailed(slot,status,"Lua callback failed");
            cacheFrame_[slot]=frame_;cache_[slot]=SkinValue{};
            return empty;
        }
        SkinValue out;
        try {
            switch(lua_type(l,-1)){
            case LUA_TBOOLEAN:out=bool(lua_toboolean(l,-1));break;
            case LUA_TNUMBER:
                if(lua_isinteger(l,-1))out=std::int64_t(lua_tointeger(l,-1));
                else if(const auto n=lua_tonumber(l,-1);std::isfinite(n))out=n;
                break;
            case LUA_TSTRING:{
                std::size_t size{};
                const auto* text=lua_tolstring(l,-1,&size);
                if(size<=8192){
                    // Broken text (string.sub through a character) empties this value only.
                    if(size>0&&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,int(size),nullptr,0)==0)break;
                    out=std::string(text,size);
                }
                break;
            }
            }
        } catch(...) {disable("Invalid Lua callback result");}
        lua_pop(l,1);
        if(outOfTime())return empty;
        cacheFrame_[slot]=frame_;cache_[slot]=std::move(out);
        return cache_[slot];
    }

    bool spareBudget() const noexcept override {
        return !disabled_&&!late_&&remaining_>frameInstructions/2&&deadline_-Clock::now()>frameTime/2;
    }

    void endFrame() noexcept override {
        lua_sethook(lua_.get(),nullptr,0,0);
        snapshot_=nullptr;
    }

    std::array<std::optional<double>,3> activate(int callback,int direction) noexcept override {
        if(disabled_||!snapshot_||(snapshot_->screen()!=ScreenKind::Select&&snapshot_->screen()!=ScreenKind::Result)||
           callback<=0||std::size_t(callback)>refs_.size())return {};
        const auto slot=std::size_t(callback)-1;
        auto* l=lua_.get();
        volumeWrites_={};
        acceptingInput_=true;
        lua_rawgeti(l,LUA_REGISTRYINDEX,refs_[slot]);
        lua_pushinteger(l,direction);
        lua_pushinteger(l,0);
        const int result=lua_pcall(l,2,0,0);
        acceptingInput_=false;
        if(result==LUA_OK&&Clock::now()<deadline_)return volumeWrites_;
        // Only this click fails: the next one runs the callback again.
        const auto* error=result==LUA_OK?"Lua input callback time budget exceeded":
            lua_type(l,-1)==LUA_TSTRING?lua_tostring(l,-1):"Lua input callback failed";
        OutputDebugStringA("Beatoraja Lua input callback failed: ");
        OutputDebugStringA(error);
        OutputDebugStringA("\n");
        if(result!=LUA_OK)lua_pop(l,1);
        return {};
    }

private:
    static Vm& self(lua_State* l) noexcept {return **static_cast<Vm**>(lua_getextraspace(l));}

    static int initialize(lua_State* l) {
        for(const auto& lib:{luaL_Reg{"_G",luaopen_base},luaL_Reg{LUA_TABLIBNAME,luaopen_table},
                luaL_Reg{LUA_STRLIBNAME,luaopen_string},luaL_Reg{LUA_MATHLIBNAME,luaopen_math},
                luaL_Reg{LUA_UTF8LIBNAME,luaopen_utf8}}){
            luaL_requiref(l,lib.name,lib.func,1);
            lua_pop(l,1);
        }
        // Protected calls could catch the instruction hook. File loading and
        // user metatables (including finalizers) are kept out of this VM.
        for(const char* name:{"load","loadfile","dofile","print","warn","collectgarbage",
                              "getmetatable","setmetatable","pcall","xpcall"}){
            lua_pushnil(l);lua_setglobal(l,name);
        }
        // beatoraja (LuaJ) skins such as ModernChic call these; each is a bounded replacement.
        lua_pushcfunction(l,safePcall);lua_setglobal(l,"pcall");
        lua_pushcfunction(l,doFile);lua_setglobal(l,"dofile");
        lua_pushcfunction(l,noop);lua_setglobal(l,"print");
        lua_getglobal(l,"table");lua_getfield(l,-1,"unpack");lua_setglobal(l,"unpack");lua_pop(l,1);
        lua_getglobal(l,"string");
        lua_pushnil(l);lua_setfield(l,-2,"dump");
        // Pattern matching runs in native code outside the instruction hook, so inputs are bounded.
        for(const char* name:{"find","match","gmatch","gsub"}){
            lua_getfield(l,-1,name);lua_pushcclosure(l,guardedPattern,1);lua_setfield(l,-2,name);
        }
        lua_pop(l,1);
        // os: clock and date only. io: files are never opened; writes are dropped and reads see an empty file.
        lua_newtable(l);
        lua_pushcfunction(l,osTime);lua_setfield(l,-2,"time");
        lua_pushcfunction(l,osDate);lua_setfield(l,-2,"date");
        lua_pushcfunction(l,osClock);lua_setfield(l,-2,"clock");
        lua_setglobal(l,"os");
        lua_newtable(l);lua_pushcfunction(l,ioOpen);lua_setfield(l,-2,"open");lua_setglobal(l,"io");
        // luajava: Java objects become an inert stub; every field is the stub and every call returns nil.
        lua_newtable(l);
        lua_newtable(l);
        lua_pushcfunction(l,stubIndex);lua_setfield(l,-2,"__index");
        lua_pushcfunction(l,noop);lua_setfield(l,-2,"__call");
        lua_setmetatable(l,-2);
        lua_newtable(l);
        for(const char* name:{"bindClass","new","newInstance","createProxy","loadLib"}){
            lua_pushvalue(l,-2);lua_pushcclosure(l,stubValue,1);lua_setfield(l,-2,name);
        }
        self(l).luajavaRef_=luaL_ref(l,LUA_REGISTRYINDEX);
        lua_pop(l,1);
        lua_pushcfunction(l,requireModule);lua_setglobal(l,"require");
        // LuaJ's package table as skins read it. Skins slice package.path ("?.lua;<skin folder>/?.lua") to find their
        // own folder; "." is the skin folder, which skin paths are already relative to. Only strings: no loaders.
        lua_newtable(l);
        lua_pushliteral(l,"?.lua;./?.lua");lua_setfield(l,-2,"path");
        lua_pushliteral(l,"");lua_setfield(l,-2,"cpath");
        lua_newtable(l);lua_setfield(l,-2,"loaded");
        lua_setglobal(l,"package");
        lua_newtable(l);
        for(const auto& fn:stateFunctions){lua_pushcfunction(l,fn.func);lua_setfield(l,-2,fn.name);}
        lua_pushinteger(l,timerOff);lua_setfield(l,-2,"timer_off_value");
        lua_pushcfunction(l,floatNumber);lua_setfield(l,-2,"float"); // BMZ alias of float_number
        lua_pushvalue(l,-1);lua_setglobal(l,"main_state");
        // BMZ skins take their BMZ paths when this table exists. Its options are the player's BMZ settings,
        // which Soluthm does not have, so option(name, default) and get_option(name, default) give the default.
        lua_newtable(l);
        lua_pushcfunction(l,bmzOption);lua_setfield(l,-2,"option");
        lua_pushcfunction(l,bmzOption);lua_setfield(l,-2,"get_option");
        lua_setglobal(l,"bmz");
        self(l).mainStateRef_=luaL_ref(l,LUA_REGISTRYINDEX);
        lua_newtable(l);
        self(l).modulesRef_=luaL_ref(l,LUA_REGISTRYINDEX);
        lua_newtable(l);
        for(const auto& fn:timerFunctions){lua_pushcfunction(l,fn.func);lua_setfield(l,-2,fn.name);}
        self(l).timerUtilRef_=luaL_ref(l,LUA_REGISTRYINDEX);
        // beatoraja's event_util: wrappers that call an action when a condition changes.
        static constexpr std::string_view eventUtil=R"lua(
local E={}
function E.event_observe_turn_true(f,action) local last=false
  return function() local v=f() and true or false if v and not last then action() end last=v end end
function E.event_observe_turn_false(f,action) local last=false
  return function() local v=f() and true or false if last and not v then action() end last=v end end
function E.event_observe_boolean(f,on_true,on_false) local last=false
  return function() local v=f() and true or false
    if v~=last then if v then if on_true then on_true() end elseif on_false then on_false() end end last=v end end
function E.event_min_interval(interval,action) local at=nil
  return function() local now=main_state.time() if not at or now-at>=interval then at=now action() end end end
return E)lua";
        if(luaL_loadbufferx(l,eventUtil.data(),eventUtil.size(),"=event_util","t")!=LUA_OK)return lua_error(l);
        lua_call(l,0,1);
        self(l).eventUtilRef_=luaL_ref(l,LUA_REGISTRYINDEX);
        return 0;
    }

    static int requireModule(lua_State* l) {
        std::size_t size{};
        const auto* text=luaL_checklstring(l,1,&size);
        const std::string_view name(text,size);
        if(name.empty()||name.size()>256||name.find('\0')!=std::string_view::npos)
            return luaL_error(l,"Invalid Lua module name");
        auto& vm=self(l);
        if(name=="main_state"){lua_rawgeti(l,LUA_REGISTRYINDEX,vm.mainStateRef_);return 1;}
        if(name=="timer_util"){lua_rawgeti(l,LUA_REGISTRYINDEX,vm.timerUtilRef_);return 1;}
        if(name=="event_util"){lua_rawgeti(l,LUA_REGISTRYINDEX,vm.eventUtilRef_);return 1;}
        if(name=="luajava"){lua_rawgeti(l,LUA_REGISTRYINDEX,vm.luajavaRef_);return 1;}
        lua_rawgeti(l,LUA_REGISTRYINDEX,vm.modulesRef_);
        lua_pushvalue(l,1);lua_rawget(l,-2);
        if(!lua_isnil(l,-1))return 1;
        lua_pop(l,1);
        if(!vm.reader_)return luaL_error(l,"Lua modules must be loaded while loading the skin");
        if(vm.activeModules_.size()>=32)return luaL_error(l,"Lua module depth limit exceeded");
        if(std::find(vm.activeModules_.begin(),vm.activeModules_.end(),name)!=vm.activeModules_.end())
            return luaL_error(l,"Lua module cycle: %s",name.data());
        try {
            const auto [label,bytes]=(*vm.reader_)(name);
            vm.compile(label,bytes);
        } catch(const detail::Failure& e) {
            vm.loadError_=std::current_exception();return luaL_error(l,"%s",e.error.message.c_str());
        } catch(const std::exception& e) {
            vm.loadError_=std::current_exception();return luaL_error(l,"%s",e.what());
        }
        vm.activeModules_.push_back(name);
        const int status=lua_pcall(l,0,1,0);
        vm.activeModules_.pop_back();
        if(status!=LUA_OK)return lua_error(l);
        if(lua_isnil(l,-1)){lua_pop(l,1);lua_pushboolean(l,1);}
        lua_pushvalue(l,1);lua_pushvalue(l,-2);lua_rawset(l,-4);
        return 1;
    }

    static int osClock(lua_State* l) {lua_pushnumber(l,static_cast<lua_Number>(std::clock())/CLOCKS_PER_SEC);return 1;}
    static int osTime(lua_State* l) {
        if(lua_isnoneornil(l,1)){lua_pushinteger(l,static_cast<lua_Integer>(std::time(nullptr)));return 1;}
        luaL_checktype(l,1,LUA_TTABLE);
        std::tm value{};
        const auto field=[&](const char* name,int fallback) {
            lua_getfield(l,1,name);
            const auto result=lua_isinteger(l,-1)?static_cast<int>(std::clamp<lua_Integer>(lua_tointeger(l,-1),-100000,100000)):fallback;
            lua_pop(l,1);
            return result;
        };
        value.tm_year=field("year",1970)-1900;value.tm_mon=field("month",1)-1;value.tm_mday=field("day",1);
        value.tm_hour=field("hour",12);value.tm_min=field("min",0);value.tm_sec=field("sec",0);value.tm_isdst=-1;
        const auto result=std::mktime(&value);
        if(result==-1)lua_pushnil(l);else lua_pushinteger(l,static_cast<lua_Integer>(result));
        return 1;
    }
    // os.date with "*t" or a strftime format limited to conversions the CRT accepts (others are dropped).
    static int osDate(lua_State* l) {
        std::size_t size{};
        const auto* format=luaL_optlstring(l,1,"%c",&size);
        const auto when=static_cast<std::time_t>(luaL_optinteger(l,2,static_cast<lua_Integer>(std::time(nullptr))));
        std::string_view text(format,std::min<std::size_t>(size,128));
        const bool utc=!text.empty()&&text.front()=='!';
        if(utc)text.remove_prefix(1);
        std::tm value{};
        if((utc?gmtime_s(&value,&when):localtime_s(&value,&when))!=0){lua_pushnil(l);return 1;}
        if(text.substr(0,2)=="*t"){
            lua_createtable(l,0,9);
            const std::pair<const char*,int> fields[]{{"year",value.tm_year+1900},{"month",value.tm_mon+1},{"day",value.tm_mday},
                {"hour",value.tm_hour},{"min",value.tm_min},{"sec",value.tm_sec},{"wday",value.tm_wday+1},{"yday",value.tm_yday+1}};
            for(const auto& [name,number]:fields){lua_pushinteger(l,number);lua_setfield(l,-2,name);}
            lua_pushboolean(l,value.tm_isdst>0);lua_setfield(l,-2,"isdst");
            return 1;
        }
        std::string safe;
        for(std::size_t i=0;i<text.size();++i){
            if(text[i]!='%'){safe+=text[i];continue;}
            if(++i>=text.size())break;
            if(std::string_view("aAbBcdHIjmMpSUwWxXyYZ%").find(text[i])!=std::string_view::npos){safe+='%';safe+=text[i];}
        }
        char out[512]{};
        const auto written=safe.empty()?0:std::strftime(out,sizeof(out),safe.c_str(),&value);
        lua_pushlstring(l,out,written);
        return 1;
    }
    static int noop(lua_State*) {return 0;}
    static int bmzOption(lua_State* l) {lua_settop(l,2);return 1;}
    // beatoraja's main_state.offset(id): the player's adjustment of a skin offset as {x,y,w,h,r,a}. Soluthm has no
    // per-offset adjustments, so every field is 0.
    static int offset(lua_State* l) {
        lua_createtable(l,0,6);
        for(const char* field:{"x","y","w","h","r","a"}){lua_pushinteger(l,0);lua_setfield(l,-2,field);}
        return 1;
    }
    static int stubIndex(lua_State* l) {lua_pushvalue(l,1);return 1;}
    static int stubValue(lua_State* l) {lua_pushvalue(l,lua_upvalueindex(1));return 1;}
    static int fileSelf(lua_State* l) {lua_pushvalue(l,1);return 1;}
    static int fileLines(lua_State* l) {lua_pushcfunction(l,noop);return 1;}
    // A path as a beatoraja skin writes it, relative to beatoraja's folder ("skin/<skin folder>/..."), made
    // relative to the skin folder. Other paths are taken as already relative to it.
    static std::string skinRelative(std::string_view text) {
        std::string path(text);
        std::replace(path.begin(),path.end(),'\\','/');
        while(path.starts_with("./"))path.erase(0,2);
        if(path.starts_with("skin/")){const auto slash=path.find('/',5);path=slash==path.npos?std::string{}:path.substr(slash+1);}
        return path;
    }
    // Lines of a file opened for reading, without their line breaks.
    static int readLine(lua_State* l) {
        const int index=int(lua_tointeger(l,lua_upvalueindex(2)))+1;
        lua_rawgeti(l,lua_upvalueindex(1),index);
        if(lua_isnil(l,-1))return 1;
        lua_pushinteger(l,index);lua_replace(l,lua_upvalueindex(2));
        return 1;
    }
    static int readLines(lua_State* l) {
        luaL_checktype(l,1,LUA_TTABLE);
        lua_getfield(l,1,"__lines");lua_pushinteger(l,0);
        lua_pushcclosure(l,readLine,2);return 1;
    }
    static int readAll(lua_State* l) {
        luaL_checktype(l,1,LUA_TTABLE);
        const char* format=luaL_optstring(l,2,"*l");
        if(format[0]=='*')++format;
        if(format[0]=='a'){lua_getfield(l,1,"__text");return 1;}
        lua_getfield(l,1,"__next");
        if(lua_isnil(l,-1)){lua_pop(l,1);readLines(l);lua_pushvalue(l,-1);lua_setfield(l,1,"__next");}
        lua_call(l,0,1);return 1;
    }
    static int ioOpen(lua_State* l) {
        std::size_t size{};
        const auto* name=luaL_checklstring(l,1,&size);
        const std::string_view mode=luaL_optstring(l,2,"r");
        auto& vm=self(l);
        if(mode.starts_with("r")&&vm.reader_){
            // Reading: only text files of the skin folder, while the skin loads. A file that cannot be read
            // opens empty, as every file did before, since skins iterate io.open(...):lines() without a check.
            const auto path=skinRelative({name,size});
            Bytes bytes;
            try {bytes=(*vm.reader_)("file:"+path).second;}
            catch(const detail::Failure& e){
                if(e.error.code==ErrorCode::LimitExceeded)return luaL_error(l,"%s",e.error.message.c_str());
            }
            std::size_t skip=bytes.size()>=3&&bytes[0]==0xef&&bytes[1]==0xbb&&bytes[2]==0xbf?3:0;
            const std::string_view text(reinterpret_cast<const char*>(bytes.data())+skip,bytes.size()-skip);
            lua_newtable(l);
            lua_pushlstring(l,text.data(),text.size());lua_setfield(l,-2,"__text");
            lua_newtable(l);
            int line=0;
            for(std::size_t start=0;start<text.size();){
                auto end=text.find('\n',start);if(end==text.npos)end=text.size();
                auto piece=text.substr(start,end-start);
                if(!piece.empty()&&piece.back()=='\r')piece.remove_suffix(1);
                lua_pushlstring(l,piece.data(),piece.size());lua_rawseti(l,-2,++line);
                start=end+1;
            }
            lua_setfield(l,-2,"__lines");
            lua_pushcfunction(l,readLines);lua_setfield(l,-2,"lines");
            lua_pushcfunction(l,readAll);lua_setfield(l,-2,"read");
            for(const char* fn:{"close","flush","seek","setvbuf"}){lua_pushcfunction(l,noop);lua_setfield(l,-2,fn);}
            lua_pushcfunction(l,fileSelf);lua_setfield(l,-2,"write");
            return 1;
        }
        // Writing (load logs and the like): accepted and discarded.
        lua_newtable(l);
        lua_pushcfunction(l,fileSelf);lua_setfield(l,-2,"write");
        lua_pushcfunction(l,fileLines);lua_setfield(l,-2,"lines");
        for(const char* name:{"read","close","flush","seek","setvbuf"}){lua_pushcfunction(l,noop);lua_setfield(l,-2,name);}
        return 1;
    }

    // pcall that cannot catch the instruction/time limit, an allocation failure or a skin limit error.
    static int safePcall(lua_State* l) {
        luaL_checkany(l,1);
        auto& vm=self(l);
        const bool hadLoadError=static_cast<bool>(vm.loadError_);
        const int status=lua_pcall(l,lua_gettop(l)-1,LUA_MULTRET,0);
        if(status==LUA_OK){lua_pushboolean(l,1);lua_insert(l,1);return lua_gettop(l);}
        bool propagate=vm.budgetExceeded_||status==LUA_ERRMEM;
        if(!propagate&&!hadLoadError&&vm.loadError_){
            try {std::rethrow_exception(vm.loadError_);}
            catch(const detail::Failure& e){propagate=e.error.code==ErrorCode::LimitExceeded;}
            catch(...){propagate=true;}
            if(!propagate)vm.loadError_=nullptr;
        }
        if(propagate)return lua_error(l);
        lua_pushboolean(l,0);lua_insert(l,-2);
        return 2;
    }

    // dofile(skin_config.get_path("dir/file.lua")): runs a .lua file of the skin folder through the module reader.
    static int doFile(lua_State* l) {
        auto& vm=self(l);
        if(!vm.reader_)return luaL_error(l,"dofile is only available while loading the skin");
        std::size_t size{};
        const auto* text=luaL_checklstring(l,1,&size);
        if(size<5||size>1024||std::string_view(text+size-4,4)!=".lua")return luaL_error(l,"dofile needs a skin .lua path");
        const int base=lua_gettop(l);
        const auto path=skinRelative({text,size});
        if(!vm.loadScript(path))return lua_error(l);
        lua_call(l,0,LUA_MULTRET);
        return lua_gettop(l)-base;
    }
    bool loadScript(std::string_view path) noexcept {
        auto* l=lua_.get();
        try {
            // By file path, not as a module name: skin folders may hold spaces, dots or symbols.
            const auto [label,bytes]=(*reader_)("file:"+std::string(path));
            compile(label,bytes);
            return true;
        } catch(const detail::Failure& e) {
            loadError_=std::current_exception();lua_pushstring(l,e.error.message.c_str());
        } catch(const std::exception& e) {
            loadError_=std::current_exception();lua_pushstring(l,e.what());
        }
        return false;
    }

    static int guardedPattern(lua_State* l) {
        std::size_t subject{},pattern{};
        luaL_checklstring(l,1,&subject);
        const auto* p=luaL_checklstring(l,2,&pattern);
        int quantifiers=0;
        for(std::size_t i=0;i<pattern;++i){
            if(p[i]=='%'){++i;continue;}
            if(p[i]=='*'||p[i]=='+'||p[i]=='-')++quantifiers;
        }
        if(subject>8192||pattern>128||quantifiers>4)return luaL_error(l,"Lua pattern input is too large");
        lua_pushvalue(l,lua_upvalueindex(1));lua_insert(l,1);
        lua_call(l,lua_gettop(l)-1,LUA_MULTRET);
        return lua_gettop(l);
    }

    static int getPath(lua_State* l) {
        auto& vm=self(l);
        std::size_t size{};
        const auto* path=luaL_checklstring(l,1,&size);
        if(!vm.resolve_){
            // At runtime, menu scripts pass paths to the audio and settings stubs.
            // Keep their string arguments usable without resolving or opening a file.
            luaL_argcheck(l,size>0&&size<=1024&&std::string_view(path,size).find('\0')==std::string_view::npos,
                1,"invalid skin path");
            lua_pushvalue(l,1);
            return 1;
        }
        try {
            const auto resolved=(*vm.resolve_)(std::string_view(path,size));
            lua_pushlstring(l,resolved.data(),resolved.size());
        } catch(const detail::Failure& e) {
            vm.loadError_=std::current_exception();return luaL_error(l,"%s",e.error.message.c_str());
        } catch(const std::exception& e) {
            vm.loadError_=std::current_exception();return luaL_error(l,"%s",e.what());
        }
        return 1;
    }

    static int loadDocument(lua_State* l) {
        auto& vm=self(l);
        try {
            if(vm.config_){
                vm.push(*vm.config_);
                lua_pushcfunction(l,getPath);lua_setfield(l,-2,"get_path");
                lua_setglobal(l,"skin_config");
                for(const auto& option:(*vm.config_)[L"enabled_options"].array)
                    vm.options_.insert(static_cast<int>(option.number));
            }
            const auto [label,bytes]=(*vm.reader_)({});
            vm.compile(label,bytes);
            if(lua_pcall(l,0,1,0)!=LUA_OK)return lua_error(l);
            if(!lua_istable(l,-1))return luaL_error(l,"Lua skin must return a table");
            vm.document_.type=T::Object;
            const auto read=[&](const char* name) {
                lua_pushstring(l,name);lua_rawget(l,-2);
                if(!lua_isnil(l,-1))vm.document_.object.emplace(detail::wide(name,"Lua field"),vm.project(-1,0));
                lua_pop(l,1);
            };
            for(const char* name:{"type","name","author","w","h","property","filepath","offset","close","fadeout","scene","input"})read(name);
            if(vm.config_)for(const char* name:{"customTimers","font","source","image","imageset","value","floatvalue","text","destination",
                "note","bga","gauge","judge","hiddenCover","liftCover","graph","slider","judgegraph","bpmgraph",
                "gaugegraph","timingvisualizer","hiterrorvisualizer","timingdistributiongraph","songlist","panel","bmzBpmChangePreview","soluthm"})read(name);
        } catch(const detail::Failure& e) {
            vm.loadError_=std::current_exception();return luaL_error(l,"%s",e.error.message.c_str());
        } catch(const std::exception& e) {
            vm.loadError_=std::current_exception();return luaL_error(l,"%s",e.what());
        }
        return 0;
    }

    void push(const J& value) {
        auto* l=lua_.get();
        luaL_checkstack(l,4,"skin_config");
        switch(value.type){
        case T::Object:
            lua_createtable(l,0,int(value.object.size()));
            for(const auto& [key,child]:value.object){push(child);lua_setfield(l,-2,detail::utf8(key).c_str());}
            break;
        case T::Array:
            lua_createtable(l,int(value.array.size()),0);
            for(std::size_t i=0;i<value.array.size();++i){push(value.array[i]);lua_rawseti(l,-2,i+1);}
            break;
        case T::String:{
            const auto encoded=detail::utf8(value.string);lua_pushlstring(l,encoded.data(),encoded.size());break;
        }
        case T::Boolean:lua_pushboolean(l,value.boolean);break;
        case T::Number:
            if(value.number>=INT_MIN&&value.number<=INT_MAX&&std::trunc(value.number)==value.number)
                lua_pushinteger(l,static_cast<lua_Integer>(value.number));
            else lua_pushnumber(l,value.number);
            break;
        default:lua_pushnil(l);break;
        }
    }

    std::wstring projectString(int index) {
        std::size_t size{};
        const auto* text=lua_tolstring(lua_.get(),index,&size);
        if(size>limits_.jsonBytes-projectedBytes_)
            detail::fail(ErrorCode::LimitExceeded,"Lua","Expanded Lua string byte limit exceeded");
        projectedBytes_+=size;
        return detail::wide(std::string(text,size),"Lua string");
    }

    J project(int index,unsigned depth) {
        auto* l=lua_.get();
        if(depth>=std::min(64u,limits_.jsonDepth)||++nodes_>limits_.jsonNodes||Clock::now()>=deadline_)
            detail::fail(ErrorCode::LimitExceeded,"Lua","Lua table expansion limit exceeded");
        J result;
        switch(lua_type(l,index)){
        case LUA_TNUMBER:
            result.number=lua_tonumber(l,index);
            // A skin that divides by a note count of 0 (mz-select's result before a play) is still a skin.
            if(!std::isfinite(result.number)){result.number=0;++nonFinite_;}
            result.type=T::Number;break;
        case LUA_TSTRING:result.type=T::String;result.string=projectString(index);break;
        case LUA_TBOOLEAN:result.type=T::Boolean;result.boolean=lua_toboolean(l,index)!=0;break;
        case LUA_TFUNCTION:{
            if(!config_)break;
            // The same Lua function used by several destinations gets one id, so its per-frame result is shared.
            if(const auto known=functionIds_.find(lua_topointer(l,index));known!=functionIds_.end()){
                J id;id.type=T::Number;id.number=double(known->second);
                result.type=T::Object;result.object.emplace(callbackKey,std::move(id));break;
            }
            if(refs_.size()>=16384)detail::fail(ErrorCode::LimitExceeded,"Lua","Too many Lua callbacks");
            lua_pushvalue(l,index);
            refs_.push_back(luaL_ref(l,LUA_REGISTRYINDEX));
            functionIds_.emplace(lua_topointer(l,index),int(refs_.size()));
            J id;id.type=T::Number;id.number=double(refs_.size());
            result.type=T::Object;result.object.emplace(callbackKey,std::move(id));break;
        }
        case LUA_TTABLE:{
            luaL_checkstack(l,4,"skin table");
            index=lua_absindex(l,index);
            const auto table=lua_topointer(l,index);
            if(std::find(tables_.begin(),tables_.end(),table)!=tables_.end())
                detail::fail(ErrorCode::InvalidModel,"Lua","Cyclic skin table");
            tables_.push_back(table);
            std::map<lua_Integer,J> array;
            lua_pushnil(l);
            while(lua_next(l,index)){
                if(Clock::now()>=deadline_)detail::fail(ErrorCode::LimitExceeded,"Lua","Lua table expansion time exceeded");
                if(lua_type(l,-2)==LUA_TSTRING){
                    auto key=projectString(-2);
                    if(key.starts_with(L"__soluthm_"))detail::fail(ErrorCode::InvalidModel,"Lua","Reserved skin table key");
                    if(config_&&key==L"draw"&&lua_type(l,-1)==LUA_TSTRING)
                        if(auto expression=drawExpression(-1)){result.object.emplace(std::move(key),std::move(*expression));lua_pop(l,1);continue;}
                    result.object.emplace(std::move(key),project(-1,depth+1));
                } else if(lua_isinteger(l,-2)&&lua_tointeger(l,-2)>0) {
                    const auto key=lua_tointeger(l,-2);
                    if(key>limits_.jsonNodes)detail::fail(ErrorCode::LimitExceeded,"Lua","Lua array index limit exceeded");
                    array.emplace(key,project(-1,depth+1));
                }
                lua_pop(l,1);
            }
            tables_.pop_back();
            if(result.object.empty()){
                result.type=T::Array;
                // Preserve array indices used by note sets and atlas frames.
                if(!array.empty()){
                    const auto length=static_cast<std::size_t>(array.rbegin()->first);
                    const auto holes=length-array.size();
                    if(holes>limits_.jsonNodes-nodes_)detail::fail(ErrorCode::LimitExceeded,"Lua","Lua array size limit exceeded");
                    nodes_+=holes;result.array.resize(length);
                    for(auto& [key,value]:array)result.array[static_cast<std::size_t>(key-1)]=std::move(value);
                }
            } else {
                result.type=T::Object;
                for(auto& [key,value]:array)result.object.emplace(std::to_wstring(key),std::move(value));
            }
            break;
        }
        default:break;
        }
        return result;
    }

    // A string `draw` (BMZ, and beatoraja's script conditions) is a boolean expression such as
    // "number(1901)==1 && !option(32)" or "nearest_rank(AA,plus)". It becomes a callback that runs the expression
    // with the main_state functions and BMZ's grade helpers as names; a failing expression is false, not an error.
    std::optional<J> drawExpression(int index) {
        auto* l=lua_.get();
        std::size_t size{};
        const char* text=lua_tolstring(l,index,&size);
        if(size==0||size>4096)return std::nullopt;
        std::string expression;
        for(std::size_t i=0;i<size;++i){
            const char c=text[i],next=i+1<size?text[i+1]:'\0';
            if(c=='&'&&next=='&'){expression+=" and ";++i;}
            else if(c=='|'&&next=='|'){expression+=" or ";++i;}
            else if(c=='!'&&next=='='){expression+="~=";++i;}
            else if(c=='!'){expression+=" not ";}
            else expression+=c;
        }
        const auto chunk="local ok,value=pcall(function() return ("+expression+") end) return ok and value~=nil and value~=false";
        if(luaL_loadbufferx(l,chunk.data(),chunk.size(),"=draw","t")!=LUA_OK){lua_pop(l,1);return std::nullopt;}
        lua_rawgeti(l,LUA_REGISTRYINDEX,expressionEnvironment());
        if(!lua_setupvalue(l,-2,1))lua_pop(l,1);
        if(refs_.size()>=16384)detail::fail(ErrorCode::LimitExceeded,"Lua","Too many Lua callbacks");
        refs_.push_back(luaL_ref(l,LUA_REGISTRYINDEX));
        J id;id.type=T::Number;id.number=double(refs_.size());
        J result;result.type=T::Object;result.object.emplace(callbackKey,std::move(id));
        return result;
    }
    // Names for draw expressions: the helpers below, then the skin's globals.
    int expressionEnvironment() {
        if(expressionEnvRef_)return expressionEnvRef_;
        auto* l=lua_.get();
        static constexpr std::string_view helpers=R"lua(
local ms=main_state
local H={MAX=9,AAA=8,AA=7,A=6,B=5,C=4,D=3,E=2,F=0,plus=1,minus=-1,timer_off=ms.timer_off_value,
  timer=ms.timer,number=ms.number,option=ms.option,float_number=ms.float_number,text=ms.text}
local function nearest()
  local m=2*(ms.number(74) or 0)
  local ex=math.floor(ms.number(71) or 0)
  if m<=0 then return 0,1 end
  ex=math.max(0,math.min(ex,m))
  if ex>=m then return 9,1 end
  local ranks={0,2,3,4,5,6,7,8,9}
  local current=1
  for i,n in ipairs(ranks) do if ex*9>=n*m then current=i end end
  local low=ranks[current];local high=ranks[current+1] or low
  local below=math.max(0,ex-math.ceil(low*m/9));local above=math.max(0,math.ceil(high*m/9)-ex)
  if below<=above then return low,1 end
  return high,-1
end
-- The grade (in ninths, F 0 .. MAX 9) whose border is nearest, and whether the score is at or above it.
function H.nearest_rank(rank,side) local r,s=nearest() return r==rank and s==side end
function H.nearest_rank_sign(side) local _,s=nearest() return s==side end
-- The next grade to reach as a WMII stage: 7 E .. 1 AAA, 0 MAX (and when MAX is reached).
function H.wmii_next_rank_stage(stage)
  local m=2*(ms.number(74) or 0)
  local ex=math.floor(ms.exscore() or 0)
  if m<=0 then return stage==7 end
  for k=2,9 do if ex<math.ceil(k*m/9) then return stage==9-k end end
  return stage==0
end
return H
)lua";
        check(luaL_loadbufferx(l,helpers.data(),helpers.size(),"=bmz-expressions","t"));
        check(lua_pcall(l,0,1,0));
        lua_newtable(l);                       // metatable: unknown names fall through to the globals
        lua_pushglobaltable(l);lua_setfield(l,-2,"__index");
        lua_setmetatable(l,-2);
        expressionEnvRef_=luaL_ref(l,LUA_REGISTRYINDEX);
        return expressionEnvRef_;
    }

    void compile(const std::string& label,const Bytes& bytes) {
        const auto skip=bytes.size()>=3&&bytes[0]==0xef&&bytes[1]==0xbb&&bytes[2]==0xbf?3u:0u;
        const char* text=bytes.empty()?"":reinterpret_cast<const char*>(bytes.data()+skip);
        check(luaL_loadbufferx(lua_.get(),text,bytes.size()-skip,("@"+label).c_str(),"t"));
        if(Clock::now()>=deadline_)detail::fail(ErrorCode::LimitExceeded,label,"Lua load time limit exceeded");
    }

    void check(int status) {
        if(status==LUA_OK)return;
        if(loadError_)std::rethrow_exception(loadError_);
        const auto* message=lua_type(lua_.get(),-1)==LUA_TSTRING?lua_tostring(lua_.get(),-1):nullptr;
        const auto code=budgetExceeded_||status==LUA_ERRMEM?ErrorCode::LimitExceeded:ErrorCode::InvalidJson;
        detail::fail(code,"Lua",message?message:"Lua evaluation failed");
    }

    void startBudget(int instructions,Clock::duration duration) noexcept {
        remaining_=instructions;deadline_=Clock::now()+duration;budgetExceeded_=false;
        lua_sethook(lua_.get(),hook,LUA_MASKCOUNT,hookInterval);
    }
    static void hook(lua_State* l,lua_Debug*) {
        auto& vm=self(l);
        vm.remaining_-=hookInterval;
        if(vm.remaining_>0&&Clock::now()<vm.deadline_)return;
        vm.budgetExceeded_=true;
        luaL_error(l,"Lua instruction or time limit exceeded");
    }
    // Pops the error a callback left. An ordinary error ends only that call: a skin may compare a value that another
    // callback sets later in the frame (Luxez-Flat's SCORE window). The instruction and memory limits stop the VM.
    void callbackFailed(std::size_t slot,int status,const char* fallback) noexcept {
        auto* l=lua_.get();
        const char* error=lua_type(l,-1)==LUA_TSTRING?lua_tostring(l,-1):fallback;
        if(status==LUA_ERRMEM||(budgetExceeded_&&remaining_<=0))disable(error);
        else if(budgetExceeded_)outOfTime();
        else if(!reportedErrors_[slot]){
            reportedErrors_[slot]=true;
            OutputDebugStringA("Beatoraja Lua callback error: ");
            OutputDebugStringA(error);
            OutputDebugStringA("\n");
        }
        lua_pop(l,1);
    }
    // Whether the frame's time is over: its remaining callbacks give empty values and run again in the next frame.
    bool outOfTime() noexcept {
        if(late_)return true;
        const auto now=Clock::now();
        if(now<deadline_)return false;
        late_=true;
        ++lateFrames_;
        lateTime_+=now-deadline_;
        if(lateFrames_>=lateFrameLimit||(lateFrames_>1&&lateTime_>=lateTimeLimit))
            disable("Lua time budget exceeded in consecutive frames");
        return true;
    }
    void disable(const char* error) noexcept {
        disabled_=true;
        OutputDebugStringA("Beatoraja Lua callbacks disabled: ");
        if(error)OutputDebugStringA(error);
        OutputDebugStringA("\n");
    }

    static std::string_view stringArg(lua_State* l) noexcept {
        std::size_t size{};
        const auto* text=lua_type(l,1)==LUA_TSTRING?lua_tolstring(l,1,&size):nullptr;
        return text?std::string_view(text,size):std::string_view{};
    }
    static int idArg(lua_State* l) noexcept {
        int valid{};
        const auto value=lua_tointegerx(l,1,&valid);
        return valid&&value>=INT_MIN&&value<=INT_MAX?static_cast<int>(value):INT_MIN;
    }
    bool rankingScreen() const noexcept {
        return snapshot_&&(screenKind()==ScreenKind::Select||screenKind()==ScreenKind::Result);
    }
    // beatoraja answers a ranking value it does not have with Integer.MIN_VALUE, and skins test for it.
    lua_Integer rankingNumber(int id) const noexcept {
        const auto* ir=snapshot_->internetRanking();
        const auto value=ir?ir->beatorajaNumber(id):std::nullopt;
        return value?*value:INT_MIN;
    }
    const SkinValue& stateValue(std::string_view name) const noexcept {
        static const SkinValue missing;
        const auto* binding=SkinBindingRegistry::find(name);
        return snapshot_&&binding?snapshot_->value(binding->id):missing;
    }
    static double numeric(const SkinValue& value) noexcept {
        if(const auto* number=std::get_if<double>(&value))return *number;
        if(const auto* number=std::get_if<std::int64_t>(&value))return static_cast<double>(*number);
        return 0;
    }
    // Skin custom timers are 10000-19999, except the BMZ engine timers in that range (19010/19011, 19068).
    static constexpr bool customTimer(int id) noexcept {
        return id>=10000&&id<20000&&std::find(beatorajaTimerIds.begin(),beatorajaTimerIds.end(),id)==beatorajaTimerIds.end();
    }
    double timerAge(int id) const noexcept {
        if(id==0)return sceneSeconds_;
        if(customTimer(id)){
            const auto found=customTimers_.find(id);
            return found==customTimers_.end()?-1:sceneSeconds_-double(found->second)/1e6;
        }
        return ages_.age(id);
    }
    // Any question about the play while the skin is built; the skin's own options (900-999) and sign-in are not one.
    static Vm& asked(lua_State* l) noexcept {auto& vm=self(l);if(vm.config_)vm.stateRead_=true;return vm;}
    static int option(lua_State* l) {
        const auto id=idArg(l);
        const auto& vm=(std::abs(id)>=900&&std::abs(id)<1000)||id==50||id==51?self(l):asked(l);
        if(!vm.snapshot_&&(id==50||id==51))gLoadReadOnline=true;
        bool value=false;
        if(id>=900&&id<1000)value=vm.options_.contains(id);
        else if(id>-1000&&id<=-900)value=!vm.options_.contains(-id);
        else if(vm.snapshot_&&id!=INT_MIN)value=beatorajaOption(vm.snapshot_->beatorajaPlay(),id).value_or(false);
        // The skin is built once, before any chart is known; beatoraja builds it per chart. Answer the
        // chart-type branch skins pick between at load (172 NO_LN / 173 LN) as "no LN" so one is always built.
        else if(!vm.snapshot_&&id==172)value=true;
        else if(!vm.snapshot_&&(id==50||id==51))value=gLoadOnline==(id==51);
        // Difficulty branches (150 unknown .. 155 insane): the chart the host is loading for, or "unknown".
        else if(!vm.snapshot_&&id>=150&&id<=155)value=std::clamp(gLoadDifficulty.load(),0,5)==id-150;
        // Same for play-kind branches: a normal play (32 autoplay off, 33 on, 290 course mode).
        else if(!vm.snapshot_&&(std::abs(id)==32||std::abs(id)==33||std::abs(id)==290))
            value=beatorajaOption(BeatorajaPlayState{},id).value_or(false);
        else if(const auto* flag=std::get_if<bool>(&vm.stateValue(stringArg(l))))value=*flag;
        lua_pushboolean(l,value);return 1;
    }
    // The best before this play and the differences from it (173, 175, 176, 178) without a record: beatoraja answers
    // Integer.MIN_VALUE, which WMII and others test for.
    bool missingBest(int id) const noexcept {
        return snapshot_&&screenKind()==ScreenKind::Result&&(id==173||id==175||id==176||id==178)&&
            std::holds_alternative<std::monostate>(stateValue(numberBinding(id,ScreenKind::Result)));
    }
    static int number(lua_State* l) {
        const auto& vm=asked(l);
        const auto name=stringArg(l);
        if(name.empty()&&vm.missingBest(idArg(l))){lua_pushinteger(l,INT_MIN);return 1;}
        if(name.empty()&&vm.rankingScreen()&&IrRankingView::isBeatorajaNumber(idArg(l))){
            lua_pushinteger(l,vm.rankingNumber(idArg(l)));return 1;
        }
        if(name.empty()&&vm.snapshot_&&vm.screenKind()==ScreenKind::Select) {
            const int id=idArg(l);
            if(const auto value=vm.snapshot_->beatorajaSelectNumber(id)){lua_pushinteger(l,*value);return 1;}
            // Without a value (no record, not a song) beatoraja answers Integer.MIN_VALUE and skins test for it
            // (mz-select's number(71) < 0).
            if(beatorajaSelectChartNumber(id)){lua_pushinteger(l,INT_MIN);return 1;}
        }
        if(name.empty()&&vm.hostNumberRef(idArg(l))){
            lua_pushinteger(l,vm.snapshot_->beatorajaHostNumber(idArg(l)).value_or(0));return 1;
        }
        // BMZ 20208 and 1903: keys of the chart's mode (7, 5, 14, 10, 9, 24, 4, 6, 8), 0 without one; 1904 its lanes.
        if(name.empty()&&(idArg(l)==20208||idArg(l)==1903||idArg(l)==1904)){
            constexpr int keys[]{7,5,14,10,9};
            const int mode=vm.snapshot_?vm.snapshot_->beatorajaPlay().keyMode:-1;
            const int count=mode==16?24:mode>=22&&mode<=24?(mode-20)*2:mode>=0&&mode<5?keys[mode]:0;
            // The scratches, and the wheel's two lanes in 24KEY.
            const int extra=idArg(l)!=1904?0:mode==0||mode==1?1:mode==2||mode==3||mode==16?2:0;
            lua_pushinteger(l,count+extra);return 1;
        }
        const auto& value=vm.stateValue(name.empty()?numberBinding(idArg(l),vm.screenKind()):name);
        if(const auto* v=std::get_if<std::int64_t>(&value))lua_pushinteger(l,*v);
        else lua_pushinteger(l,0);
        return 1;
    }
    static int floatNumber(lua_State* l) {
        const auto& vm=asked(l);
        const auto name=stringArg(l);
        // BMZ float 113, used by skins as "a best score exists": the best EX score rate, 0..1.
        if(name.empty()&&idArg(l)==113&&vm.screenKind()!=ScreenKind::Select){
            const double best=numeric(vm.stateValue(numberBinding(150,vm.screenKind())));
            const double notes=numeric(vm.stateValue(numberBinding(74,vm.screenKind())));
            lua_pushnumber(l,notes>0?std::clamp(best/(notes*2),0.,1.):0.);return 1;
        }
        if(name.empty()&&vm.rankingScreen()&&IrRankingView::isBeatorajaNumber(idArg(l))){
            lua_pushnumber(l,double(vm.rankingNumber(idArg(l))));return 1;
        }
        if(name.empty()&&vm.snapshot_&&vm.screenKind()==ScreenKind::Select)
            if(const auto value=vm.snapshot_->beatorajaSelectNumber(idArg(l))){lua_pushnumber(l,double(*value));return 1;}
        if(name.empty()&&vm.hostNumberRef(idArg(l))){
            lua_pushnumber(l,double(vm.snapshot_->beatorajaHostNumber(idArg(l)).value_or(0)));return 1;
        }
        lua_pushnumber(l,numeric(vm.stateValue(name.empty()?numberBinding(idArg(l),vm.screenKind()):name)));
        return 1;
    }
    static int text(lua_State* l) {
        const auto& vm=asked(l);
        const auto name=stringArg(l);
        if(name.empty()&&vm.rankingScreen()&&IrRankingView::isBeatorajaText(idArg(l))){
            const auto* ir=vm.snapshot_->internetRanking();
            const auto value=ir?detail::utf8(ir->beatorajaText(idArg(l))):std::string{};
            lua_pushlstring(l,value.data(),value.size());return 1;
        }
        if(name.empty()&&vm.snapshot_&&vm.screenKind()==ScreenKind::Select&&beatorajaSelectTextSlot(idArg(l))>=0){
            const auto value=vm.snapshot_->beatorajaSelectText(idArg(l));
            lua_pushlstring(l,value.empty()?"":value.data(),value.size());return 1;
        }
        if(name.empty()&&vm.snapshot_&&beatorajaHostTextSlot(idArg(l),vm.screenKind())>=0){
            const auto value=vm.snapshot_->beatorajaHostText(idArg(l));
            lua_pushlstring(l,value.empty()?"":value.data(),value.size());return 1;
        }
        const auto* value=std::get_if<std::string>(&vm.stateValue(name.empty()?textBinding(idArg(l)):name));
        if(value)lua_pushlstring(l,value->data(),value->size());
        else lua_pushliteral(l,"");
        return 1;
    }
    lua_Integer nowMicros() const noexcept {return static_cast<lua_Integer>(sceneSeconds_*1e6);}
    lua_Integer timerStart(int id) const noexcept {
        const auto age=timerAge(id);
        return age<0?timerOff:static_cast<lua_Integer>((sceneSeconds_-age)*1e6);
    }
    static int now(lua_State* l) {lua_pushinteger(l,self(l).nowMicros());return 1;}
    static int timer(lua_State* l) {
        lua_pushinteger(l,self(l).timerStart(idArg(l)));return 1;
    }
    static int timerOn(lua_State* l){lua_pushboolean(l,self(l).timerAge(idArg(l))>=0);return 1;}
    static int timerIsOff(lua_State* l){lua_pushboolean(l,self(l).timerAge(idArg(l))<0);return 1;}
    static int elapsed(lua_State* l){const auto age=self(l).timerAge(idArg(l));lua_pushinteger(l,age<0?-1:static_cast<lua_Integer>(age*1e6));return 1;}
    static int elapsedMs(lua_State* l){const auto age=self(l).timerAge(idArg(l));lua_pushinteger(l,age<0?-1:static_cast<lua_Integer>(age*1000));return 1;}
    static int elapsedSeconds(lua_State* l){lua_pushnumber(l,self(l).timerAge(idArg(l)));return 1;}
    // Score and gauge accessors beatoraja exposes beside number(); volumes are fixed and audio/event calls do nothing.
    ScreenKind screenKind() const noexcept {return snapshot_?snapshot_->screen():ScreenKind::Play;}
    static int judgeCount(lua_State* l){
        const int grade=idArg(l);
        const auto& vm=asked(l);
        lua_Integer count=0;
        if(grade>=0&&grade<5)
            count=vm.screenKind()==ScreenKind::Select?vm.snapshot_->beatorajaSelectNumber(110+grade).value_or(0):
                lua_Integer(numeric(vm.stateValue(numberBinding(110+grade,vm.screenKind()))));
        lua_pushinteger(l,count);
        return 1;
    }
    static int exScore(lua_State* l){
        const auto& vm=asked(l);
        lua_pushinteger(l,vm.screenKind()==ScreenKind::Select?vm.snapshot_->beatorajaSelectNumber(71).value_or(0):
            lua_Integer(numeric(vm.stateValue(numberBinding(71,vm.screenKind())))));return 1;
    }
    static int scoreRate(lua_State* l){
        const auto* snapshot=asked(l).snapshot_;
        lua_pushnumber(l,snapshot?snapshot->beatorajaRate(110,false).value_or(0.):0.);return 1;
    }
    static int gauge(lua_State* l){const auto* s=asked(l).snapshot_;lua_pushnumber(l,s?s->beatorajaPlay().gauge:0.);return 1;}
    static int gaugeType(lua_State* l){const auto* s=asked(l).snapshot_;lua_pushinteger(l,s?s->beatorajaPlay().gaugeType:0);return 1;}
    static int eventIndex(lua_State* l){
        const auto* s=asked(l).snapshot_;
        const int id=idArg(l);
        if(self(l).hostNumberRef(id)){lua_pushinteger(l,s->beatorajaHostNumber(id).value_or(0));return 1;}
        lua_pushinteger(l,s&&(s->screen()==ScreenKind::Select||beatorajaEventOnEveryScreen(id))?s->beatorajaSelectEventIndex(id).value_or(0):0);
        return 1;
    }
    template<int Channel> static int volume(lua_State* l){
        const auto& vm=self(l);
        lua_pushnumber(l,vm.snapshot_&&vm.screenKind()==ScreenKind::Select?
            (vm.acceptingInput_&&vm.volumeWrites_[Channel]?*vm.volumeWrites_[Channel]:
                vm.snapshot_->beatorajaRate(17+Channel,true).value_or(1.)):1.);
        return 1;
    }
    template<int Channel> static int setVolume(lua_State* l){
        auto& vm=self(l);
        int valid{};
        const double value=lua_tonumberx(l,1,&valid);
        if(vm.acceptingInput_&&valid&&std::isfinite(value))vm.volumeWrites_[Channel]=std::clamp(value,0.,1.);
        return 0;
    }
    // A number the host fills by ref on this screen, and only when no ordinary number answers that ref.
    bool hostNumberRef(int id) const noexcept {
        return snapshot_&&beatorajaHostNumberSlot(id,screenKind())>=0&&!*numberBinding(id,screenKind());
    }
    // main_state.key_pressed(code), libGDX key codes. Only the keys below, and only while the game is in front.
    static int keyPressed(lua_State* l){
        const int code=idArg(l);
        int key=0;
        if(code>=7&&code<=16)key='0'+code-7;
        else if(code>=29&&code<=54)key='A'+code-29;
        else switch(code){
        case 19:key=VK_UP;break;case 20:key=VK_DOWN;break;case 21:key=VK_LEFT;break;case 22:key=VK_RIGHT;break;
        default:break;
        }
        bool down=false;
        if(key&&self(l).snapshot_&&(GetAsyncKeyState(key)&0x8000)){
            DWORD process{};
            GetWindowThreadProcessId(GetForegroundWindow(),&process);
            down=process==GetCurrentProcessId();
        }
        lua_pushboolean(l,down);return 1;
    }
    // main_state.select_pressed(): the SELECT button is held, as option 1921.
    static int selectPressed(lua_State* l){
        const auto* s=self(l).snapshot_;
        lua_pushboolean(l,s&&s->beatorajaPlay().selectHeld);return 1;
    }
    static int nothing(lua_State*){return 0;}
    // main_state.set_timer(id, time): only the skin's own custom timers can be set; timer_off_value turns one off.
    static int setTimer(lua_State* l){
        auto& vm=self(l);
        const int id=idArg(l);
        const auto value=luaL_optinteger(l,2,timerOff);
        if(customTimer(id)){
            if(value==timerOff)vm.customTimers_.erase(id);
            else if(vm.customTimers_.size()<4096||vm.customTimers_.contains(id))vm.customTimers_[id]=value;
        }
        return 0;
    }
    void runCustomTimers() noexcept {
        auto* l=lua_.get();
        for(const auto& [id,callback]:customTimerFunctions_){
            if(outOfTime())return;
            lua_rawgeti(l,LUA_REGISTRYINDEX,refs_[std::size_t(callback)-1]);
            if(const int status=lua_pcall(l,0,1,0);status!=LUA_OK){
                callbackFailed(std::size_t(callback)-1,status,"Lua custom timer failed");
                if(disabled_||late_)return;
                continue;
            }
            if(lua_isinteger(l,-1)){
                const auto value=lua_tointeger(l,-1);
                if(value==timerOff)customTimers_.erase(id);else customTimers_[id]=value;
            }
            lua_pop(l,1);
        }
    }
public:
    // After loading: customTimers functions run every frame; a destination timed by a custom timer id gets a
    // callback that answers that timer's start, so it animates like any Lua timer.
    void bindCustomTimers(J& root) {
        for(const auto& entry:root[L"customTimers"].array){
            const int id=int(entry[L"id"].num());
            if(const int callback=luaCallback(entry[L"timer"]);customTimer(id)&&callback>0)
                customTimerFunctions_.emplace_back(id,callback);
        }
        auto* l=lua_.get();
        for(auto& destination:root.object[L"destination"].array){
            if(destination.type!=T::Object)continue;
            const auto& timer=destination[L"timer"];
            if(timer.type!=T::Number||!customTimer(int(timer.num())))continue;
            if(refs_.size()>=16384)detail::fail(ErrorCode::LimitExceeded,"Lua","Too many Lua callbacks");
            lua_pushinteger(l,lua_Integer(timer.num()));
            lua_pushcclosure(l,[](lua_State* state){
                lua_pushinteger(state,self(state).timerStart(static_cast<int>(lua_tointeger(state,lua_upvalueindex(1)))));
                return 1;
            },1);
            refs_.push_back(luaL_ref(l,LUA_REGISTRYINDEX));
            J id;id.type=T::Number;id.number=double(refs_.size());
            J callback;callback.type=T::Object;callback.object.emplace(callbackKey,std::move(id));
            destination.object[L"timer"]=std::move(callback);
        }
    }
private:
    inline static const luaL_Reg stateFunctions[]{
        {"judge",judgeCount},{"exscore",exScore},{"rate",scoreRate},{"gauge",gauge},{"gauge_type",gaugeType},
        {"event_index",eventIndex},{"key_pressed",keyPressed},{"select_pressed",selectPressed},{"offset",offset},{"audio_play",nothing},{"audio_stop",nothing},
        {"volume_sys",volume<0>},{"volume_key",volume<1>},{"volume_bg",volume<2>},
        {"set_volume_sys",setVolume<0>},{"set_volume_key",setVolume<1>},{"set_volume_bg",setVolume<2>},
        {"option",option},{"number",number},{"float_number",floatNumber},{"text",text},
        {"time",now},{"timer",timer},{"timer_is_on",timerOn},{"timer_is_off",timerIsOff},{"set_timer",setTimer},
        {"timer_elapsed",elapsed},{"timer_elapsed_ms",elapsedMs},{"timer_elapsed_seconds",elapsedSeconds}};
    static int timerFunction(lua_State* l) {
        lua_pushinteger(l,idArg(l));
        lua_pushcclosure(l,[](lua_State* state){
            lua_pushinteger(state,self(state).timerStart(static_cast<int>(lua_tointeger(state,lua_upvalueindex(1)))));
            return 1;
        },1);
        return 1;
    }
    static int observeBoolean(lua_State* l) {
        luaL_checktype(l,1,LUA_TFUNCTION);
        lua_pushvalue(l,1);lua_pushinteger(l,timerOff);
        lua_pushcclosure(l,[](lua_State* state){
            lua_pushvalue(state,lua_upvalueindex(1));
            lua_call(state,0,1);
            const bool on=lua_toboolean(state,-1)!=0;
            auto value=lua_tointeger(state,lua_upvalueindex(2));
            const auto current=self(state).nowMicros();
            // A start later than now is from before the scene clock restarted (the screen was entered again, as after
            // a song): latch it anew, or the element would stay hidden until the clock caught up.
            if(!on)value=timerOff;
            else if(value==timerOff||value>current)value=current;
            lua_pushinteger(state,value);lua_copy(state,-1,lua_upvalueindex(2));
            return 1;
        },2);
        return 1;
    }
    static int timerValueOn(lua_State* l){lua_pushboolean(l,luaL_checkinteger(l,1)!=timerOff);return 1;}
    static int timerValueOff(lua_State* l){lua_pushboolean(l,luaL_checkinteger(l,1)==timerOff);return 1;}
    static int timerValueAge(lua_State* l){
        const auto value=luaL_checkinteger(l,1);
        const auto now=self(l).nowMicros();
        // Unsigned subtraction avoids signed overflow for a script-supplied timestamp.
        lua_pushinteger(l,value==timerOff?0:static_cast<lua_Integer>(lua_Unsigned(now)-lua_Unsigned(value)));
        return 1;
    }
    inline static const luaL_Reg timerFunctions[]{
        {"timer_function",timerFunction},{"timer_observe_boolean",observeBoolean},
        {"is_timer_on",timerValueOn},{"is_timer_off",timerValueOff},{"now_timer",timerValueAge}};

    Limits limits_;
    const ReadLuaScript* reader_;
    const ResolveLuaPath* resolve_;
    LuaMemory memory_;
    std::unique_ptr<lua_State,decltype(&lua_close)> lua_;
    std::vector<int> refs_;
    // Skin custom timers (beatoraja 10000-19999): start times in scene microseconds, set by main_state.set_timer or
    // each frame by a customTimers function. A timer that is absent is off.
    std::map<int,lua_Integer> customTimers_;
    std::vector<std::pair<int,int>> customTimerFunctions_; // timer id, callback
    std::vector<bool> reportedErrors_; // callbacks whose error is already in the debug output
    std::map<const void*,int> functionIds_;
    std::vector<SkinValue> cache_;
    std::vector<std::uint32_t> cacheFrame_;
    std::uint32_t frame_{};
    int modulesRef_{},mainStateRef_{},timerUtilRef_{},eventUtilRef_{},luajavaRef_{},expressionEnvRef_{};
    bool acceptingInput_{};
    std::array<std::optional<double>,3> volumeWrites_{};
    std::set<int> options_;
    const J* config_{};
    J document_;
    std::vector<std::string_view> activeModules_;
    std::vector<const void*> tables_;
    std::size_t nodes_{},projectedBytes_{};
    unsigned nonFinite_{};
    bool stateRead_{};
    std::exception_ptr loadError_;
    Clock::time_point deadline_;
    int remaining_{};
    bool budgetExceeded_{},disabled_{};
    bool late_{}; // this frame ran out of time
    int lateFrames_{}; // late frames in a row
    Clock::duration lateTime_{}; // how far those went past their time
    const SkinDataSnapshot* snapshot_{};
    double sceneSeconds_{},lastSceneSeconds_{};
    BeatorajaTimerAges ages_{-1,-1,-1};
};
}

LuaSkinDocument executeSkin(const Limits& limits,const ReadLuaScript& read,
                            const BuildLuaConfig& build,const ResolveLuaPath& resolve) {
    J header;
    {
        Vm vm(limits,read,resolve);
        header=vm.load(nullptr);
    }
    const auto config=build(header);
    auto runtime=std::make_shared<Vm>(limits,read,resolve);
    // BMZ's extensions are offered on every screen Soluthm takes a beatoraja skin for: play (types 0-4, battle
    // and 24 keys), select, decide, result, key config, skin select and course result. Sound set (10) and
    // theme (11) skins have no screen here.
    if(const int type=static_cast<int>(header[L"type"].num());!((type>=0&&type<=9)||(type>=12&&type<=18)))
        runtime->hideBmz();
    auto root=runtime->load(&config);
    root.object.merge(header.object);
    runtime->bindCustomTimers(root);
    runtime->finishLoading();
    const bool callbacks=runtime->hasCallbacks();
    const unsigned nonFinite=runtime->nonFinite();
    return {std::move(root),callbacks?std::move(runtime):nullptr,nonFinite};
}

void setLoadDifficulty(int difficulty) noexcept {gLoadDifficulty=difficulty;}
void setLoadOnline(bool online) noexcept {gLoadOnline=online;gLoadReadOnline=false;}
bool loadReadOnline() noexcept {return gLoadReadOnline;}
LoadStateScope::LoadStateScope(const SkinDataSnapshot* state) noexcept {gLoadState=state;gLoadReadState=false;}
LoadStateScope::~LoadStateScope() {gLoadState=nullptr;}
bool loadReadState() noexcept {return gLoadReadState;}
int luaCallback(const J& value) noexcept {
    if(value.type!=T::Object)return 0;
    const auto id=value[callbackKey].num();
    return id>=1&&id<=16384?static_cast<int>(id):0;
}
}
