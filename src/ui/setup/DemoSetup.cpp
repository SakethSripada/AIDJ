#include "DemoSetup.h"

namespace spritz::ui
{
DemoSetup::DemoSetup()
{
    status.state = devices::CardStatus::State::running;
    status.driver = "CoreAudio";
    status.name = "DDJ-FLX4";
    status.rate = 44100;
    status.buffer = 256;
    status.outputs = 4;
    status.latency = 0.0091;
    status.hasCue = true;
    options.rates = { 44100, 48000 };
    options.buffers = { 64, 128, 256, 512, 1024 };
    options.outputs = { "1", "2", "3", "4" };
    settings.output = "DDJ-FLX4";
    cards = { { "CoreAudio", "MacBook Pro Speakers", true }, { "CoreAudio", "DDJ-FLX4", false }, { "CoreAudio", "Mira's AirPods", false } };
    microphones = { { "CoreAudio", "MacBook Pro Microphone", true }, { "CoreAudio", "DDJ-FLX4", false } };

    imports[Import::folder] = { "Adding tracks from Music", true, false, 0.42f };
    imports[Import::serato] = { "Found in Music/_Serato_", false, false, 0 };

    using State = ClientInfo::State;
    programs = { { "claude", "Claude Desktop", State::connected, "", "{}", true },
                 { "claude-code", "Claude Code", State::ready, "", "claude mcp add spritz", true },
                 { "codex", "Codex", State::outdated, "", "[mcp_servers.spritz-dj]", true },
                 { "gemini", "Gemini CLI", State::absent, "", "{}", true },
                 { "lm-studio", "LM Studio", State::absent, "", "{}", true } };

    session::AgentInfo claude;
    claude.connection = 1;
    claude.name = "Claude";
    claude.client = "Claude Desktop";
    claude.permission = session::Permission::perform;
    claude.doing = "Listening to the mix into Undertow";
    connected = { claude };

    modelList = { { "stems", "Stems", "Vocals, melody, bass and drums of any track", 157'268'437, ModelInfo::State::downloading, 0.35f, "" },
                  { "beats", "Beats", "Beats and bars, also in live recordings", 83'029'009, ModelInfo::State::ready, 0, "" } };
}

void DemoSetup::setCard (const devices::CardSettings& s)
{
    settings = s;
    if (! s.output.empty()) status.name = s.output;
    if (s.rate > 0) status.rate = s.rate;
    if (s.buffer > 0) status.buffer = s.buffer;
    status.isSplit = s.split && s.headphones.empty();
    status.hasCue = status.isSplit || (s.cue >= 0 && s.headphones.empty() && options.outputs.size() >= 4);
    status.hasBooth = s.booth >= 0;
    status.headphones = s.headphones;
    status.hasMic = ! s.mic.empty();
}

ImportState DemoSetup::importState (Import i) const
{
    const auto found = imports.find (i);
    return found == imports.end() ? ImportState() : found->second;
}

void DemoSetup::connectClient (const std::string& id)       { for (auto& p : programs) if (p.id == id) p.state = ClientInfo::State::connected; }
void DemoSetup::disconnectClient (const std::string& id)    { for (auto& p : programs) if (p.id == id) p.state = ClientInfo::State::ready; }
void DemoSetup::setPermission (std::uint64_t id, session::Permission p)     { for (auto& a : connected) if (a.connection == id) a.permission = p; }
void DemoSetup::download (const std::string& id)            { for (auto& m : modelList) if (m.id == id) m.state = ModelInfo::State::downloading; }
void DemoSetup::cancelDownload (const std::string& id)      { for (auto& m : modelList) if (m.id == id) m.state = ModelInfo::State::absent; }
}
