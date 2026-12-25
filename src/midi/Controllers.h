#pragma once

#include "Controller.h"
#include "Learner.h"
#include "Mappings.h"
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

/** All devices that are plugged in. Ports call it from their threads, the window from its own. Times are seconds of
    any one clock that never goes back. */
namespace spritz::midi
{
class Controllers
{
public:
    /** Changed mappings are kept in the folder. */
    Controllers (Desk&, std::string folder);

    // For ports. An id is what tells two devices with the same name apart --------------------
    void connect (const std::string& id, const std::string& name);
    /** Lets go of everything that was held on it. */
    void disconnect (const std::string& id);
    /** One whole message. What it does has been done when this returns. */
    void receive (const std::string& id, std::span<const std::uint8_t>, double now);
    /** Returns whether to come back in a millisecond or two, and not in ten. */
    bool tick (double now);
    /** To be sent now, outside of any lock, because a port may block. */
    std::vector<Bytes> output (const std::string& id, double now);

    /** Before the program ends: lets go and puts the lamps out. Goes on calling output() until isDrained(). */
    void finish();
    bool isDrained() const;
    /** After the computer slept. */
    void refresh();

    // For the window -------------------------------------------------------------------------
    struct Device
    {
        std::string id, name, mapping, tested;
        std::vector<std::string> notes;
        bool isGeneric = false;                 // nothing is known about this device
        bool isOwn = false;                     // the mapping was changed here
        std::array<int, 2> decks {};
    };

    std::vector<Device> devices() const;
    std::vector<Controller::Ghost> ghosts() const;
    std::vector<std::string> problems() const;

    /** From now until stopLearning() the device plays nothing, and what is moved on it is looked at instead. */
    void startLearning (const std::string& id);
    std::optional<Learned> learned (double now) const;
    void learnAgain();                          // the next control
    void stopLearning();
    /** Keeps the control for this and all devices of the kind. */
    Status assign (const Learned&, const Action&, const std::string& deck);

    /** The mapping as text, to be read, copied and changed. */
    std::string mappingOf (const std::string& id) const;
    Status changeMapping (const std::string& json);
    Status restoreMapping (const std::string& name);

private:
    struct Unit
    {
        std::string name;
        std::unique_ptr<Controller> controller;
    };

    void plugIn (const std::string& id, Unit&);
    void renew();                               // all devices get the mappings as they are now
    std::array<int, 2> decksFor (const std::string& id, const Mapping&) const;

    mutable std::mutex mutex;
    Desk& desk;
    Mappings mappings;
    std::map<std::string, Unit> units;
    std::map<std::string, std::array<int, 2>> lastDecks;    // of devices that were unplugged
    std::string learnsFrom;
    Learner learner;
};
}
