spritz_module(spritz_session
    LINK spritz_engine spritz_plan spritz_library spritz_analysis spritz_booth spritz_critic spritz_autopilot spritz_script
    PRIVATE_LINK spritz_dsp spritz_xiph nlohmann_json::nlohmann_json Threads::Threads)
