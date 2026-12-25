#include "dsp/core/Numbers.h"
#include "host/Commands.h"
#include "host/Home.h"
#include <cstdlib>
#include <iostream>

namespace
{
using namespace spritz;

constexpr const char* help = R"(spritz import FOLDER...          adds music to the library and analyzes it
spritz list [SEARCH]             what is in the library, such as spritz list "bpm=122..128 energy>=6"
spritz mix FOLDER... [-o FILE]   makes a set of a folder and prints its plan; with a file, renders it to WAV or FLAC
    --energy 4,6,9,7           the way of the set, from 1 to 10
    --bars 64                  how long tracks stay
    --stems                    separates tracks first, so that voices and drums can be mixed one by one

--home FOLDER                  another library than the application's
)";

int fail (const std::string& message)
{
    std::cerr << "spritz: " << message << '\n';
    return EXIT_FAILURE;
}

Result<std::vector<float>> readEnergy (std::string_view text)
{
    std::vector<float> values;
    while (! text.empty())
    {
        const auto end = std::min (text.find (','), text.size());
        const auto value = dsp::readNumber (text.substr (0, end));
        if (! value || *value < 1 || *value > 10) return Error { "--energy needs numbers from 1 to 10, such as 4,6,9,7" };
        values.push_back ((float) *value);
        text.remove_prefix (std::min (end + 1, text.size()));
    }
    return values;
}
}

int main (int count, char** given)
{
    const auto arguments = host::readArguments ({ given + 1, (std::size_t) std::max (0, count - 1) }, { "home", "out", "energy", "bars" }, { "stems", "help" });
    if (! arguments) return fail (arguments.error().message);
    if (arguments->has ("help") || arguments->words.empty()) { std::cout << help; return arguments->has ("help") ? EXIT_SUCCESS : EXIT_FAILURE; }

    const auto command = arguments->words.front();
    const std::vector<std::string> rest (arguments->words.begin() + 1, arguments->words.end());
    if (command != "import" && command != "list" && command != "mix") return fail ("there is no command '" + command + "'. See --help");
    if (command != "list" && rest.empty()) return fail (command + " needs a folder");

    host::MixOptions mix;
    mix.file = arguments->text ("out");
    mix.stems = arguments->has ("stems");
    const auto energy = readEnergy (arguments->text ("energy"));
    if (! energy) return fail (energy.error().message);
    mix.energy = *energy;
    const auto bars = arguments->number ("bars", 0);
    if (! bars) return fail (bars.error().message);
    mix.barsPerTrack = *bars;

    const auto home = host::homeFolder (arguments->text ("home"));
    if (! home) return fail (home.error().message);
    const auto session = session::Session::create (host::optionsFor (*home, given[0]));
    if (! session) return fail (session.error().message);

    std::string search;
    for (auto& word : rest) search += (search.empty() ? "" : " ") + word;

    const host::Console console { std::cout, std::cerr };
    const auto done = command == "import" ? host::importMusic (**session, rest, console)
                      : command == "list" ? host::listTracks (**session, search, console)
                                          : host::mixFolder (**session, rest, mix, console);
    return done ? EXIT_SUCCESS : fail (done.error().message);
}
