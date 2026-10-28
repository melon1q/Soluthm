#pragma once
#include "EditorDocument.h"
namespace sevenmania::editor {
inline const wchar_t* gearLayoutName(int position){return position==0?L"left":position==2?L"right":L"center";}
inline int editorGearPosition(const Document& doc){const auto& root=doc.screens.at(doc.screen);return int(root[L"extensions"][L"editorGearPosition"].num(1));}
inline void storeGearLayout(Document& doc){if(doc.screen!="play")return;const auto name=gearLayoutName(editorGearPosition(doc));for(auto& e:doc.elements()){auto& ext=e.object[L"extensions"];ext.type=T::Object;auto& layouts=ext.object[L"gearLayouts"];layouts.type=T::Object;auto& layout=layouts.object[name];layout.type=T::Object;for(auto key:{L"x",L"y"})layout.object[key]=e[key];}}
inline void switchGearLayout(Document& doc,int next,bool mirror,double width){
 if(doc.screen!="play")return;const int previous=editorGearPosition(doc);if(previous==next)return;
 storeGearLayout(doc);const double centers[]={342,960,1578};
 for(auto& e:doc.elements()){auto& ext=e.object[L"extensions"];auto& layouts=ext.object[L"gearLayouts"];auto& layout=layouts.object[gearLayoutName(next)];
 if(mirror&&!ext[L"nativeGearPart"].boolean&&e[L"binding"].str()!=L"play.judgementCombo"){layout.type=T::Object;layout.object[L"x"]=num(width-e[L"x"].num()-e[L"width"].num());layout.object[L"y"]=e[L"y"];}
 if(layout.type!=T::Object){layout.type=T::Object;layout.object[L"x"]=num(e[L"x"].num()+(ext[L"nativeGearPart"].boolean?centers[next]-centers[previous]:0));layout.object[L"y"]=e[L"y"];}
 for(auto key:{L"x",L"y"})e.object[key]=layout[key];
 }
 auto& root=doc.screens.at(doc.screen).object[L"extensions"];root.type=T::Object;root.object[L"editorGearPosition"]=num(next);
}
}
