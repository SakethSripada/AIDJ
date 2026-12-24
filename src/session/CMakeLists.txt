aidj_module(aidj_session
    LINK aidj_engine aidj_plan aidj_library aidj_analysis aidj_booth aidj_critic aidj_autopilot aidj_script
    PRIVATE_LINK aidj_dsp aidj_xiph nlohmann_json::nlohmann_json Threads::Threads)
