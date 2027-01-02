void check_mobile_preferences() {
    namespace fs=std::filesystem;
    using starfox::app::seed_mobile_campaign_preferences;
    const auto root=fs::temp_directory_path()/("sfe-mobile-preferences-"+std::to_string(SDL_GetTicksNS()));
    require(!fs::exists(root),"mobile preference fixture collision");fs::create_directories(root);
    struct Cleanup {fs::path root;~Cleanup(){std::error_code ec;fs::remove_all(root,ec);}} cleanup{root};
    const auto read=[](const fs::path& path){std::ifstream input(path,std::ios::binary);return std::string{std::istreambuf_iterator<char>(input),{}};};
    starfox::app::PregameSettings device_settings;device_settings.on_screen_controls=false;device_settings.presentation_fps=30;device_settings.renderer_mode=1;
    require(starfox::app::save_pregame_settings(root/"pregame.cfg",device_settings),"cannot write device preferences fixture");
    const auto device=read(root/"pregame.cfg");
    {std::ofstream(root/"input-bindings.cfg")<<"controller bindings";
     std::ofstream(root/"hud-layout.cfg")<<"hud";std::ofstream(root/"touch-layout.cfg")<<"touch";
     std::ofstream(root/"starfox-ex.srm")<<"existing SRAM";std::ofstream(root/"campaign-checkpoint.sfe")<<"existing checkpoint";}
    const auto first=root/"campaigns"/"pack-first"/"revision-1",second=root/"campaigns"/"pack-second"/"revision-1";
    seed_mobile_campaign_preferences(root,root);seed_mobile_campaign_preferences(root,first);
    require(read(first/"pregame.cfg")==device && read(root/"pregame.cfg")==device,"device preferences were changed or not seeded");
    starfox::app::PregameSettings settings;
    require(starfox::app::load_pregame_settings(first/"pregame.cfg",settings) && settings==device_settings,"TV defaults were not preserved");
    for(const auto* name:{"input-bindings.cfg","hud-layout.cfg","touch-layout.cfg"})require(read(first/name)==read(root/name),"layout/bindings were not seeded");
    for(const auto* name:{"starfox-ex.srm","campaign-checkpoint.sfe","interception-checkpoint.sfe"})require(!fs::exists(first/name),"gameplay state was copied into a new campaign");
    std::ofstream(first/"pregame.cfg")<<"campaign-specific settings";
    seed_mobile_campaign_preferences(root,first);seed_mobile_campaign_preferences(root,second);
    require(read(first/"pregame.cfg")=="campaign-specific settings" && read(second/"pregame.cfg")==device,"seeding overwrote campaign settings or shared state");
    bool rejected=false;try{seed_mobile_campaign_preferences(root,root.parent_path()/"outside");}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"mobile preferences escaped app storage");
    for(const auto& file:fs::recursive_directory_iterator(root))require(file.path().string().find(".sfe-tmp-")==std::string::npos,"preference transaction remained");
}
