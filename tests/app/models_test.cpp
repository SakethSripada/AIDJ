#include "Scratch.h"
#include "app/ModelStore.h"
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using State = ui::ModelInfo::State;

namespace
{
/** "one" and "two", whose checksums are well known by now. */
app::ModelPack pack()
{
    analysis::ModelFile one { analysis::ModelSet::beats, "one.onnx", 3, "7692c3ad3540bb803c020b3aee66cd8887123234ea0c6e7143c0add73ff431ed", "", "", "", true },
                        two { analysis::ModelSet::beats, "two.onnx", 3, "3fc4ccfe745870e2c0d99f71f30ff0656c8dedd41cc1d7d3d376b0dbe685e2f3", "", "", "", true };
    return { "pack", "Pack", "", { one, two } };
}

struct Server
{
    Server()                                    { source.createDirectory(); offer ("one", "two"); }
    void offer (const char* one, const char* two)
    {
        source.getChildFile ("one.onnx").replaceWithText (one);
        source.getChildFile ("two.onnx").replaceWithText (two);
    }
    std::string address() const                 { return ("file://" + source.getFullPathName().replaceCharacter ('\\', '/') + "/").toStdString(); }

    test::Scratch scratch;
    juce::File source { scratch.file ("source") }, folder { scratch.file ("models") };
};

State run (app::ModelStore& store)
{
    store.download ("pack");
    for (int i = 0; i < 1000; ++i)
    {
        const auto state = store.list().front().state;
        if (state == State::ready || state == State::failed) return state;
        juce::Thread::sleep (10);
    }
    return State::absent;
}
}

TEST_CASE ("models are downloaded, checked and found again", "[models]")
{
    const Server server;
    {
        app::ModelStore store (server.folder.getFullPathName().toStdString(), server.address(), { pack() });
        CHECK (store.list().front().state == State::absent);
        CHECK (run (store) == State::ready);
    }
    CHECK (server.folder.getChildFile ("one.onnx").loadFileAsString() == "one");
    CHECK (server.folder.getNumberOfChildFiles (juce::File::findFiles) == 2);
    CHECK (app::ModelStore (server.folder.getFullPathName().toStdString(), server.address(), { pack() }).list().front().state == State::ready);
}

TEST_CASE ("a file that isn't what was expected is never used", "[models]")
{
    Server server;
    server.offer ("one", "twx");
    app::ModelStore store (server.folder.getFullPathName().toStdString(), server.address(), { pack() });
    CHECK (run (store) == State::failed);
    CHECK_FALSE (store.list().front().problem.empty());
    CHECK_FALSE (server.folder.getChildFile ("two.onnx").exists());
    CHECK_FALSE (server.folder.getChildFile ("two.onnx.part").exists());

    // What was right stays, and another try gets the rest.
    server.offer ("gone", "two");
    CHECK (run (store) == State::ready);
}

TEST_CASE ("an interrupted download goes on where it stopped", "[models]")
{
    const Server server;
    server.folder.createDirectory();
    server.folder.getChildFile ("one.onnx.part").replaceWithText ("on");
    app::ModelStore store (server.folder.getFullPathName().toStdString(), server.address(), { pack() });
    CHECK (run (store) == State::ready);
}

TEST_CASE ("what can't be reached is said", "[models]")
{
    const Server server;
    app::ModelStore store (server.folder.getFullPathName().toStdString(), "file:///nowhere/at/all/", { pack() });
    CHECK (run (store) == State::failed);
}

TEST_CASE ("every model that is offered has a size and a checksum", "[models]")
{
    REQUIRE (app::offeredModels().size() == 2);
    for (auto& p : app::offeredModels()) for (auto& f : p.files) { CHECK (f.bytes > 0); CHECK (f.sha256.size() == 64); }
}
