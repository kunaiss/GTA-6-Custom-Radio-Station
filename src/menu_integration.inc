std::string key_label(int vk) {
    if (!vk)
        return "Off";
    if (auto name=fm::menu::key_name(vk); !name.empty()) return name;
    char s[10];
    std::snprintf(s, sizeof s, "0x%02X", vk);
    return s;
}
// The live levels change immediately. g_cfg retains the last saved values for
// the file conflict check. Only the tick owns this queue.
static constexpr const char* outside_edit="Volume changed outside the game.";
struct VolumeSaves {
    struct Pending {
        uint64_t due=0;
        unsigned failures=0;
    } custom, builtin;
    int adjust(bool is_custom, int delta, uint64_t now){
        const int before=is_custom?g_engine.volume():g_game_vol;
        if(is_custom)g_engine.change_volume(delta);
        else g_game_vol=std::clamp(g_game_vol+delta,0,100);
        const int level=is_custom?g_engine.volume():g_game_vol;
        if(level!=before){
            auto& pending=is_custom?custom:builtin;
            pending={};
            if(level!=(is_custom?g_cfg.volume:g_cfg.game_radio_volume))pending.due=now+550;
            logf("custom-radio: %s volume %d",is_custom?"Custom":"built-in",level);
        }
        return level;
    }
    void flush(uint64_t now,bool force=false);
};
static VolumeSaves volume_saves;

static std::string save_option(const fm::menu::Field& f, const std::string& expected, const std::string& value) {
    const auto path=g_dir+L"\\radio.ini";
    std::string text,err;
    if(!fm::menu::read_file(path,text))return "Could not load your radio settings.";
    const auto current=fm::menu::values(text);
    const auto it=current.find(f.key);
    const auto& actual=it==current.end()?f.def:it->second;
    if(!fm::menu::valid(f,actual) || !fm::menu::valid(f,expected) ||
       std::atoi(actual.c_str())!=std::atoi(expected.c_str()))return outside_edit;
    if(!fm::menu::valid(f,value))return "Invalid volume.";
    const auto next=fm::menu::edited(text,f.key,value);
    if(!fm::menu::replace_file(path,text,next,err))return err;
    if(f.key=="volume"){
        g_cfg.volume=std::atoi(value.c_str());
        volume_saves.custom={};
        g_engine.change_volume(g_cfg.volume-g_engine.volume());
    }else{
        g_cfg.game_radio_volume=g_game_vol=std::atoi(value.c_str());
        volume_saves.builtin={};
    }
    return {};
}
void VolumeSaves::flush(uint64_t now,bool force){
    auto persist=[&](Pending& pending,const char* key,int saved,int live){
        if(!pending.due || (!force && now<pending.due))return;
        if(saved==live){pending={};return;}
        const auto err=save_option(*fm::menu::field(key),std::to_string(saved),std::to_string(live));
        if(err.empty())return; // save_option also clears a superseded queued edit.
        logf("custom-radio: %s not saved: %s",key,err.c_str());
        // Never keep trying over an external change.
        if(!force && err!=outside_edit && ++pending.failures<=2)
            pending.due=now+1500;
        else pending={};
    };
    persist(custom,"volume",g_cfg.volume,g_engine.volume());
    persist(builtin,"game_radio_volume",g_cfg.game_radio_volume,g_game_vol);
}
