// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "studio.hpp"
#include <objidl.h>
#include <gdiplus.h>
namespace rl {
// A small opaque PNG with the dock's two-chevron mark. The full-size color
// source underneath remains in the scene if the foreground is replaced or lost.
inline bool makeBadge(const fs::path& p){
    using namespace Gdiplus;
    Bitmap image(480,150,PixelFormat32bppARGB);
    {
        Graphics g(&image);g.Clear(Color(255,23,25,32));g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        Pen p1(Color(255,177,152,255),6);p1.SetStartCap(LineCapRound);p1.SetEndCap(LineCapRound);
        for(int i:{0,12}){g.DrawLine(&p1,129,76+i,147,62+i);g.DrawLine(&p1,147,62+i,165,76+i);}
        FontFamily ff(L"Segoe UI");Font font(&ff,34,FontStyleBold,UnitPixel);
        SolidBrush fg(Color(255,246,245,255));g.DrawString(L"RaidLens",-1,&font,PointF(175,51),&fg);
    }
    CLSID png{};CLSIDFromString(L"{557cf406-1a04-11d3-9a73-0000f81ef32e}",&png);
    return image.Save(p.c_str(),&png,nullptr)==Ok;
}
inline P getCover(P scene){
    P result=nullptr;
    ob.obs_scene_enum_items(scene,[](P,P it,P ctx){
        if(!ob.obs_group_from_source(ob.obs_sceneitem_get_source(it))||!hasMark(it))return true;
        *static_cast<P*>(ctx)=it;return false;
    },&result);return result;
}
inline P layer(P scene,C type,const string& name,const string& json){
    auto id=ob.obs_get_latest_input_type_id(type);
    if(!id)return nullptr;
    DataRef settings{api.json(json.c_str())};if(!settings.ptr)return nullptr;
    SourceRef src{ob.obs_source_create(id,name.c_str(),settings.ptr,nullptr)};
    if(!src.p)return nullptr;
    P it=ob.obs_scene_add(scene,src.p);
    if(it)ob.obs_sceneitem_set_locked(it,true);
    return it;
}
inline wstring configureCover(Studio& ui,bool lock){
    if(!ob.ready||ui.info.id.empty()||ui.file.empty())return L"Select a scene first";
    SourceRef root{ob.obs_get_source_by_uuid(ui.info.id.c_str())};
    P scene=root.p?ob.obs_scene_from_source(root.p):nullptr;if(!scene)return L"Scene no longer available";
    P it=getCover(scene);
    if(it){
        if(lock)ob.obs_sceneitem_set_locked(it,!ob.obs_sceneitem_locked(it));
        else{
            bool show=!ob.obs_sceneitem_visible(it);
            if(show)ob.obs_sceneitem_set_order(it,2); // OBS_ORDER_MOVE_TOP
            ob.obs_sceneitem_set_visible(it,show);
        }
        ob.obs_frontend_save();ui.refresh();return {};
    }
    if(lock)return L"Enable the cover first";
    auto badge=ui.file.parent_path()/L"chat-cover-v1.png";
    std::error_code ec;fs::create_directories(badge.parent_path(),ec);
    bool png=fs::is_regular_file(badge,ec)||makeBadge(badge);
    string suffix=" - "+ui.info.id.substr(0,8);
    it=ob.obs_scene_add_group(scene,("RaidLens Chat Cover"+suffix).c_str());
    if(!it)return L"Unable to add cover group";
    auto group=ob.obs_group_from_source(ob.obs_sceneitem_get_source(it));
    if(!group||!layer(group,"color_source","RaidLens backing"+suffix,
        "{\"width\":480,\"height\":150,\"color\":4280293655}")){
        ob.obs_sceneitem_remove(it);return L"OBS Color Source missing";
    }
    DataRef priv{ob.obs_sceneitem_get_private_settings(it)};
    if(!priv.ptr){ob.obs_sceneitem_remove(it);return L"Could not save cover";}
    ob.obs_data_set_string(priv.ptr,"raidlens_owner","chat-cover-v1");
    if(png)png=layer(group,"image_source","RaidLens logo"+suffix,
        "{\"file\":"+quote(utf8(badge))+",\"unload\":false}")!=nullptr;
    auto width=ob.obs_source_get_width(root.p),height=ob.obs_source_get_height(root.p);
    auto scale=width?float(width)/1920.f:1.f;
    V2 pos{14*scale,std::max(0.f,float(height)-175*scale)},factor{scale,scale};
    ob.obs_sceneitem_set_scale(it,&factor);ob.obs_sceneitem_set_pos(it,&pos);
    ob.obs_sceneitem_set_order(it,2);
    ob.obs_sceneitem_set_locked(it,false);ob.obs_frontend_save();ui.refresh();
    return png?L"Drag the group over chat in OBS, then lock":L"Solid cover only - logo unavailable";
}
} // namespace rl
