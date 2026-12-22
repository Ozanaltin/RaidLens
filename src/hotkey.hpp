// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "bridge.hpp"

namespace rl {
struct AutomationHotkey {
    static constexpr C name="RaidLens.ToggleAutomation";
    static constexpr UINT message=WM_APP+1;
    size_t id=SIZE_MAX;
    HWND target=nullptr;
    std::atomic_bool held{false};

    static void callback(P data,size_t,P,bool pressed){
        auto &key=*static_cast<AutomationHotkey*>(data);
        // Never call OBS, change the engine or write settings under the hotkey lock.
        if(!key.held.exchange(pressed) && pressed)
            PostMessageW(key.target,message,0,0);
    }
    void loadProfile(){
        if(id==SIZE_MAX)return;
        // OBS saves frontend bindings in the active profile when the user clicks Apply.
        auto profile=ob.obs_frontend_get_profile_config();
        auto json=profile?ob.config_get_string(profile,"Hotkeys",name):nullptr;
        DataRef data{json&&*json?api.json(json):nullptr};
        Arr bindings{data.ptr?ob.obs_data_get_array(data.ptr,"bindings"):nullptr};
        // Loading an empty binding also clears the previous profile's shortcut.
        ob.obs_hotkey_load(id,bindings.p);
        held=false;
    }
    void install(HWND hwnd){
        if(id!=SIZE_MAX)return;
        target=hwnd;
        id=ob.obs_hotkey_register_frontend(name,"Toggle RaidLens",callback,this);
        if(id==SIZE_MAX && api.log)api.log(200,"[RaidLens] Could not register the automation hotkey.");
        loadProfile();
    }
    void remove(){
        if(id==SIZE_MAX)return;
        ob.obs_hotkey_unregister(id);
        id=SIZE_MAX;
        held=false;
    }
};
} // namespace rl
