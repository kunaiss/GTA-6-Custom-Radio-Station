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
    return 0;
}
