// Exercise the real volume queue with a disposable profile and fake mixer sessions.
#include "../src/plugin.cpp"
#include "../src/mixer_session.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
namespace fs = std::filesystem;
#define REQUIRE(expr)                                                                                                  \
    do {                                                                                                               \
        if (!(expr)) {                                                                                                 \
            std::cerr << "FAIL " << __LINE__ << " " << #expr << std::endl;                                             \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (0)
static void put(const fs::path &p, const std::string &s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
}
static std::string get(const fs::path &p) {
    std::string s;
    fm::menu::read_file(p, s);
    return s;
}

int wmain(int argc,wchar_t** argv) {
    if(argc!=2)return 2;
    const fs::path root=argv[1];
    REQUIRE(fs::create_directory(root));
    struct Volume {
        float level;
        BOOL mute;
        bool unreadable=false;
        HRESULT GetMasterVolume(float* out){*out=level;return unreadable?E_FAIL:S_OK;}
        HRESULT GetMute(BOOL* out){*out=mute;return S_OK;}
        HRESULT SetMasterVolume(float value,void*){level=value;return S_OK;}
        HRESULT SetMute(BOOL value,void*){mute=value;return S_OK;}
    } app{.25f,TRUE}, web{.58f,FALSE};
    fm::MixerSession a,b;
    REQUIRE(a.apply(&app,.01f,true) && !app.mute);
    REQUIRE(b.apply(&web,.18f,true));
    a.restore(&app);
    REQUIRE(app.level==.25f && app.mute && web.level==.18f);
    web.level=.7f;
    b.restore(&web);
    REQUIRE(web.level==.7f && !web.mute);
    REQUIRE(a.apply(&app,.01f,true));
    app.level=.35f;
    REQUIRE(a.apply(&app,.04f,false));
    a.restore(&app);
    REQUIRE(app.level==.35f && app.mute);
    app.unreadable=true;
    REQUIRE(!a.apply(&app,.1f,true) && app.mute && app.level==.35f);
    g_dir=root.wstring();
    const auto path=root/L"radio.ini";
    const std::string original="; Keep me\r\nvolume=90\r\ngame_radio_volume=100\r\nstation_name=Untouched\r\ncustom_logo=test.png\r\n";
    put(path,original);
    g_cfg=load_config(path.wstring());
    g_game_vol=g_cfg.game_radio_volume;
    g_engine.change_volume(g_cfg.volume-g_engine.volume());
    REQUIRE(volume_saves.adjust(true,-5,100)==85);
    REQUIRE(volume_saves.adjust(true,-5,550)==80);
    REQUIRE(volume_saves.adjust(false,-7,600)==93);
    volume_saves.flush(1099);
    REQUIRE(get(path)==original && g_cfg.volume==90);
    volume_saves.flush(1100);
    auto saved=fm::menu::edited(original,"volume","80");
    REQUIRE(get(path)==saved && g_cfg.volume==80 && g_game_vol==93);
    volume_saves.flush(1150);
    saved=fm::menu::edited(saved,"game_radio_volume","93");
    REQUIRE(get(path)==saved && !volume_saves.custom.due && !volume_saves.builtin.due);
    const auto after_restart=load_config(path.wstring());
    REQUIRE(after_restart.volume==80 && after_restart.game_radio_volume==93);
    REQUIRE(volume_saves.adjust(true,5,1200)==85 && volume_saves.adjust(true,-5,1210)==80);
    REQUIRE(!volume_saves.custom.due && get(path)==saved);
    REQUIRE(volume_saves.adjust(true,5,1220)==85 && volume_saves.adjust(false,20,1221)==100);
    volume_saves.flush(1300,true);
    const auto snapshot=fm::menu::values(get(path));
    REQUIRE(snapshot.at("volume")=="85" && snapshot.at("game_radio_volume")=="100");
    REQUIRE(volume_saves.adjust(false,10,1400)==100 && !volume_saves.builtin.due);
    // A direct setting change or external write may supersede a shortcut.
    REQUIRE(volume_saves.adjust(true,5,1500)==90);
    REQUIRE(save_option(*fm::menu::field("volume"),"85","71").empty());
    REQUIRE(!volume_saves.custom.due && g_engine.volume()==71);
    REQUIRE(volume_saves.adjust(true,5,1600)==76);
    REQUIRE(volume_saves.adjust(false,-5,1600)==95);
    const auto manual=fm::menu::edited(get(path),"volume","32");
    put(path,manual);
    volume_saves.flush(1650,true);
    REQUIRE(get(path)==fm::menu::edited(manual,"game_radio_volume","95"));
    REQUIRE(!volume_saves.custom.due && !volume_saves.builtin.due);
    // A transient sharing failure must not change the file or lose the adjustment.
    REQUIRE(volume_saves.adjust(false,-5,1700)==90);
    HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    REQUIRE(h!=INVALID_HANDLE_VALUE);
    volume_saves.flush(2300);
    CloseHandle(h);
    REQUIRE(volume_saves.builtin.due>2300 && g_cfg.game_radio_volume==95);
    volume_saves.flush(4000);
    REQUIRE(!volume_saves.builtin.due && g_cfg.game_radio_volume==90);
    REQUIRE(get(path)==fm::menu::edited(manual,"game_radio_volume","90"));
    const std::string bom="\xef\xbb\xbf";
    put(path,bom+"volume=090 ; existing\r\ngame_radio_volume=090\r\n");
    g_cfg=load_config(path.wstring());
    g_engine.change_volume(90-g_engine.volume());
    g_game_vol=90;
    REQUIRE(volume_saves.adjust(true,-5,5000)==85 && volume_saves.adjust(false,-10,5000)==80);
    volume_saves.flush(6000);
    REQUIRE(get(path)==bom+"volume=85 ; existing\r\ngame_radio_volume=80\r\n");
    REQUIRE(g_cfg.volume==85 && g_engine.volume()==85 && g_game_vol==80);
    REQUIRE(load_config(path.wstring()).volume==85);
    put(path,bom+"volume=85oops\r\n");
    REQUIRE(!save_option(*fm::menu::field("volume"),"85","80").empty());
    REQUIRE(get(path)==bom+"volume=85oops\r\n");
    std::cout<<"PASS mixer ownership, independent volumes, restart, debounce, conflict, retry, shutdown and numeric values.\n";
    g_state_path=(root/L"state.ini").wstring();
    fm::SpotifySelection policy;
    policy.preferences("auto",true);
    auto word=policy.select(1);
    REQUIRE(!policy.should_launch(word,false,false) && policy.should_launch(word,true,false));
    REQUIRE(!policy.should_launch(word,true,true));
    policy.select(0);policy.preferences("browser",true);
    REQUIRE(!policy.should_launch(policy.select(1),true,false));
    policy.select(0);policy.preferences("app",false);
    REQUIRE(!policy.should_launch(policy.select(1),true,false));

    const std::string first=youtube_id("https://youtu.be/12345678901");
    const std::string second=youtube_id("https://youtu.be/12345678902");
    REQUIRE(first!=second && first==youtube_id("https://www.youtube.com/watch?v=12345678901"));
    std::vector<fm::Station> lists{{L"Mix","one",true},{L"Mix","two",true}};
    source_ids[0]=first; source_ids[1]=second;
    g_saved_source="Mix";g_saved_station=0;g_saved_id.clear();
    REQUIRE(initial_source(lists,false)==0);
    g_saved_id=first;
    save_state();
    g_saved_id.clear();load_state();
    std::swap(source_ids[0],source_ids[1]);
    lists[1].name=L"New name";
    REQUIRE(initial_source(lists,false)==1);
    plex_scope="plex:server:";
    g_saved_id=plex_id("42");
    REQUIRE(initial_source(lists,true)==0 && pending_source==g_saved_id);
    g_engine.start(&logf,{{L"Local Music",""},{L"Playlist","plex:mix",true},{L"Spotify","",false,1}}, {}, false, 35, 0);
    source_ids[0]="local";source_ids[2]="spotify";
    source_arrived(1,plex_id("41"));
    REQUIRE(g_engine.station_index()==0);
    source_arrived(1,plex_id("42"));
    REQUIRE(g_engine.station_index()==1 && pending_source.empty());
    pending_source=plex_id("44");
    REQUIRE(g_engine.select_station(0));
    remember_source();
    source_arrived(1,plex_id("44"));
    REQUIRE(g_engine.station_index()==0 && g_saved_id=="local");
    REQUIRE(g_engine.select_station(2) && !g_engine.media_requested(2));
    g_engine.request_media();
    REQUIRE(g_engine.media_requested(2));
    g_engine.prev_station();
    g_engine.next_station();
    REQUIRE(!g_engine.media_requested(2));
    g_engine.stop();

    // If the saved library is gone, Spotify may be the only remaining
    // source: no Next Source button can resolve the pending selection.
    std::vector<fm::Station> only{{L"Spotify","",false,1}};
    source_ids[0]="spotify";
    g_saved_id="local";
    const int start=initial_source(only,false);
    REQUIRE(start==0 && pending_source=="local");
    g_engine.start(&logf,only,{},false,35,start);
    request_selected_player(false);
    REQUIRE(!g_engine.media_requested(0) && pending_source=="local");
    request_selected_player(true);
    REQUIRE(g_engine.media_requested(0) && pending_source.empty() && g_saved_id=="spotify");
    REQUIRE(get(root/L"state.ini").find("custom_source_id=spotify")!=std::string::npos);
    g_engine.stop();
    std::cout<<"PASS source identities, player intent, delayed libraries and source recall.\n";
    // The second '=' is the binding itself, not an empty value or a second delimiter.
    const auto defaults = parse_config(kDefaultIni);
    REQUIRE(defaults.key_vol_down == VK_OEM_MINUS && defaults.key_vol_up == VK_OEM_PLUS);
    REQUIRE(Config{}.key_vol_down == VK_OEM_MINUS && Config{}.key_vol_up == VK_OEM_PLUS);
    const std::string legacy = "key_vol_up=]\r\nkey_vol_down=[\r\n";
    const auto oldKeys = parse_config(legacy);
    REQUIRE(oldKeys.key_vol_up == VK_OEM_6 && oldKeys.key_vol_down == VK_OEM_4);
    const auto rebound = fm::menu::edited(fm::menu::edited(legacy, "key_vol_down", "-"), "key_vol_up", "=");
    REQUIRE(rebound == "key_vol_up==\r\nkey_vol_down=-\r\n");
    const auto keys = fm::menu::values(rebound);
    REQUIRE(keys.at("key_vol_up") == "=" && keys.at("key_vol_down") == "-");
    REQUIRE(parse_config(rebound).key_vol_up == VK_OEM_PLUS && parse_config(rebound).key_vol_down == VK_OEM_MINUS);
    std::cout << "PASS volume keys: down=- up==; defaults, INI round trip and legacy overrides.\n";
    {
        const auto file=root/L"bindings.ini";
        const auto second=root/L"controls.ini";
        const auto native=root/L"truekeys.ini";
        WheelBindings mapping;
        mapping.paths={{file.wstring()},{second.wstring()},{native.wstring(),true}};
        put(second,"dpad_left=F9\n");
        mapping.update(10);
        REQUIRE(mapping.keys.arrows==std::vector<int>{VK_F9});
        put(file,"\xef\xbb\xbf" "DpadLeft=Mouse4\n");
        mapping.update(500);
        REQUIRE(mapping.keys.arrows==std::vector<int>{VK_F9});
        mapping.update(1100);
        REQUIRE(mapping.keys.arrows==std::vector<int>{VK_XBUTTON1});
        put(file,"DpadLeft=\n");
        mapping.update(2200);
        REQUIRE(mapping.keys.arrows.empty());
        put(native,"[vehicle]\nR=toggle:key:F15 toggle:layer:radio\n");
        mapping.update(3300);
        REQUIRE(mapping.keys.toggles==std::vector<int>{'R'});
        REQUIRE(get(file)=="DpadLeft=\n");
        std::cout<<"PASS live controls: priority, refresh throttle, BOM, unbind, TrueKeys override and read-only input.\n";
    }
    PlaybackGate gate;
    REQUIRE(!gate.sample(false,1) && !gate.sample(true,1));
    REQUIRE(gate.sample(true,1) && gate.blocked==1);
    REQUIRE(gate.sample(true,0) && !gate.blocked);
    REQUIRE(!gate.sample(false,0));
    g_cfg.custom_text=false;
    REQUIRE(playback_input_allowed(true,false,false));
    REQUIRE(!playback_input_allowed(false,false,false) && !playback_input_allowed(true,true,false));
    REQUIRE(!playback_input_allowed(true,false,true));
    REQUIRE(wheel_input_open(true,100,219) && !wheel_input_open(true,100,220));
    REQUIRE(!wheel_input_open(true,0,40) && !wheel_input_open(false,100,105));
    WheelSeek seek;
    REQUIRE(seek.poll(false,1,1,0,255,false,false,5)==0);
    REQUIRE(seek.poll(true,2,2,0,255,false,false,5)==0);
    REQUIRE(seek.poll(true,3,3,0,0,false,false,5)==0);
    REQUIRE(seek.poll(true,4,4,0,255,false,false,5)==5);
    REQUIRE(seek.poll(true,5,5,0,0,false,true,5)==-1);
    REQUIRE(seek.poll(true,5,350,0,0,true,false,5)==0);
    std::cout<<"PASS input gate, driving guard, trigger and keyboard seeking.\n";
    return 0;
}
