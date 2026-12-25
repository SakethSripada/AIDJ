#pragma once

#include "analysis/models/ModelFiles.h"
#include "ui/setup/SetupHost.h"
#include <functional>
#include <memory>

namespace spritz::app
{
/** Files that only do something together, as one thing to download. */
struct ModelPack
{
    std::string id, name, what;
    std::vector<analysis::ModelFile> files;
    std::int64_t bytes() const;
};

/** Everything that this version offers. */
std::vector<ModelPack> offeredModels();

/** Fetches models one after the other. A download that was interrupted goes on where it stopped, and a file gets its
    name only once its checksum is right, so what is in the folder can be trusted.

    The work is done by curl, which macOS, Windows 10 and nearly every Linux come with. Message thread only. */
class ModelStore
{
public:
    /** `address` is where the files are, with the slash at its end. */
    ModelStore (std::string folder, std::string address = releaseAddress, std::vector<ModelPack> = offeredModels());
    ~ModelStore();

    std::vector<ui::ModelInfo> list() const;
    void download (const std::string& id);
    void cancel (const std::string& id);

    /** On the message thread, when a pack is complete. */
    std::function<void (const std::string& id)> onReady;

    static constexpr const char* releaseAddress = "https://github.com/SakethSripada/SpritzDJ/releases/download/models-1/";

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
