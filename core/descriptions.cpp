#include "descriptions.h"

#include <cctype>
#include <map>

namespace {

// Whether name is a landing's number followed by exactly this suffix (12US).
bool numbered(const std::string &name, const std::string &suffix) {
    if (name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
        return false;
    for (std::size_t i = 0; i < name.size() - suffix.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(name[i])))
            return false;
    return true;
}

// A dispatcher's assignment relay: a car's letter, a landing, a direction (A3U).
bool assignment(const std::string &name) {
    if (name.size() < 3 || (name.front() != 'A' && name.front() != 'B') || (name.back() != 'U' && name.back() != 'D'))
        return false;
    for (std::size_t i = 1; i + 1 < name.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(name[i])))
            return false;
    return true;
}

// The text with every %1 replaced by the value.
std::string arg(std::string text, const std::string &value) {
    for (std::size_t at = text.find("%1"); at != std::string::npos; at = text.find("%1", at + value.size()))
        text.replace(at, 2, value);
    return text;
}

const std::map<std::string, std::string> &fixedRelays() {
    static const std::map<std::string, std::string> relays = {
        {"PH", "Phase relay: proves all three phases of the line are there, the right way round; the safety string runs through it"},
        {"MGY", "Wye starting contactor: starts the MG set's motor in wye, on reduced current"},
        {"MGD", "Delta running contactor: after a timed transfer, runs the MG set's motor in delta; the wye contactor drops out"},
        {"RUN", "Run relay: a direction switch is in; feeds the high-speed relay"},
        {"BKX", "Brake holding relay: once the brake has lifted on full voltage, cuts its coil to a holding voltage"},
        {"HS", "High-speed relay: in from the start of a run until the slowdown; the last accelerating contactor runs through it"},
        {"4A", "Fourth accelerating contactor: shorts the next step of field resistance; dropped by the first slowdown step relay"},
        {"5A", "Fifth accelerating contactor: full field, rated speed; drops with the high-speed relay at the slowdown"},
        {"UV", "Up notching relay: the car-top notching switch is on an up notching vane, about a slowdown distance below a landing; it notches the stepper up a landing. The vanes are all alike: only the stepper counts the landings"},
        {"DV", "Down notching relay: the car-top notching switch is on a down notching vane, about a slowdown distance above a landing; it notches the stepper down a landing. The vanes are all alike: only the stepper counts the landings"},
        {"SNU", "Up notching magnet: pulls the stepping switch's ratchet round one landing up; at the top landing the reset switch has it interrupt itself and pull again until the stepper is there too"},
        {"SND", "Down notching magnet: pulls the stepping switch's ratchet round one landing down; at the bottom landing the reset switch has it interrupt itself and pull again until the stepper is there too"},
        {"UTR", "Up terminal reset relay: the car is at the top landing; drives the stepper up to the top landing wherever it stands, and holds the car there until it is"},
        {"DTR", "Down terminal reset relay: the car is at the bottom landing; drives the stepper down to the bottom landing wherever it stands, and holds the car there until it is"},
        {"HR", "Homing relay: the car can't trust its stepper (moved on inspection, or left between landings); takes it down to the bottom landing, answering nothing, to have the stepper reset"},
        {"SV4", "First slowdown step relay: sealed in at its vane, most of a slowdown distance out; drops the fourth accelerating contactor"},
        {"SV3", "Second slowdown step relay: sealed in at three quarters of a slowdown distance out; drops the third accelerating contactor"},
        {"SV2", "Third slowdown step relay: sealed in nearer the floor; drops the second accelerating contactor"},
        {"SV1", "Last slowdown step relay: sealed in at half a slowdown distance out; drops the first accelerating contactor, down to leveling"},
        {"CA", "Calls above relay: a call waits above the car, through the chain of floor relay contacts; sets the up preference"},
        {"CB", "Calls below relay: a call waits below the car; sets the down preference"},
        {"UTS", "Up terminal slowdown switch: opens near the top of the hoistway, and slows the car for the top landing if the stepper hasn't, whatever the stepper says"},
        {"DTS", "Down terminal slowdown switch: opens near the bottom of the hoistway, and slows the car for the bottom landing if the stepper hasn't, whatever the stepper says"},
        {"DZ", "Door zone relay: the car is within a landing's leveling vane, where the doors may open"},
        {"DOL", "Door open limit relay: the doors are fully open; starts the dwell timer"},
        {"PE", "Light ray relay: someone is crossing the doorway; holds the dwell timer off, and a moment after they are through"},
        {"SAF", "Safety relay: the car stop switch, motor overload relay, governor switch, car safety switch and final limits in series"},
        {"OL", "Motor overload relay: a thermal element that trips on a long overloaded run and stays open until it has cooled and is reset by hand"},
        {"GOV", "Governor switch relay: the overspeed governor's switch, which opens a little below its tripping speed and stays open until reset by hand"},
        {"INS", "Inspection relay: the car-top switch is on inspection; automatic operation is cut out and the car moves only while a button is held"},
        {"GS", "Gate switch relay: the car door is fully closed"},
        {"DL", "Door lock relay: the hoistway door interlocks are proved locked"},
        {"MG", "Motor-generator starter: starts the MG set on demand and keeps it running on an idle timer"},
        {"GR", "Generator ready relay: the MG set is up to speed"},
        {"UP", "Up preference: there are calls above, or the lantern shows up, so the car will travel up"},
        {"DP", "Down preference: there are calls below, or the lantern shows down, so the car will travel down"},
        {"U", "Up direction switch: sets the drive for up travel and holds itself in until the stop"},
        {"D", "Down direction switch: sets the drive for down travel and holds itself in until the stop"},
        {"BK", "Brake contactor: lifts the brake while a direction switch is in"},
        {"1A", "First accelerating contactor: shorts a step of generator field resistance, timed by its dashpot; the last to drop on the slowdown"},
        {"2A", "Second accelerating contactor: shorts the next step of field resistance; dropped by a selector contact during the slowdown"},
        {"3A", "Third accelerating contactor: full field, rated speed; the first to drop at the slowdown point"},
        {"F", "Fast-winding contactor: runs the motor on its high-speed winding"},
        {"S", "Slow-winding contactor: the slow winding brakes the car to a quarter speed for the stop, and runs it on inspection"},
        {"UPL", "Up pawl relay: projects the stop pawl to catch the next floor-stop unit going up"},
        {"DPL", "Down pawl relay: projects the stop pawl to catch the next floor-stop unit going down"},
        {"LU", "Up leveling inductor relay: the car is below the landing, inside the leveling zone"},
        {"LD", "Down leveling inductor relay: the car is above the landing, inside the leveling zone"},
        {"RL", "Releveling relay: the ropes have let the car off the sill; after a moment to settle, it levels the car back, doors open or not"},
        {"DO", "Door open relay: runs the door operator open"},
        {"DT", "Door dwell timer: holds the doors open, longer for a hall call, and while people cross the sill"},
        {"DC", "Door close relay: runs the door operator closed"},
        {"ISA", "Car A in service: on automatic operation with its safety string made up; the dispatcher may give it calls"},
        {"ISB", "Car B in service: on automatic operation with its safety string made up; the dispatcher may give it calls"},
        {"PA", "Car A parked at the lobby: it leaves hall calls to the free car"},
        {"PB", "Car B parked at the lobby: it leaves hall calls to the free car"},
        {"HT", "Hall call timer: when calls have waited 20 seconds with a car parked, the dispatcher brings the parked car in too"},
    };
    return relays;
}

} // namespace

std::string relayDescription(const std::string &name, int floor, SelectorKind selector) {
    const std::string floorName = std::to_string(floor + 1);
    if (assignment(name))
        return arg(name.back() == 'U' ? "Assignment relay: the dispatcher has given the up hall call at floor %1 to car "
                                      : "Assignment relay: the dispatcher has given the down hall call at floor %1 to car ",
                   floorName)
               + name.front();
    if (numbered(name, "C"))
        return arg("Car call relay for floor %1, latched by its button and released when the car answers it", floorName);
    if (numbered(name, "U"))
        return arg("Up hall call relay for floor %1", floorName);
    if (numbered(name, "D"))
        return arg("Down hall call relay for floor %1", floorName);
    if (numbered(name, "FL"))
        return arg(selector == SelectorKind::RelayLogic
                       ? "Floor relay for floor %1: picked up through the stepping switch's floor deck while the stepper stands at floor %1; lights the position indicator"
                       : "Floor relay for floor %1: notched on by the hoistway cams, it marks the floor the car is bound for",
                   floorName);
    if (numbered(name, "US"))
        return arg("Up stop relay for floor %1: a car call there, or an up hall call this car may answer; with the stepper notched to floor %1 going up, it picks up the stopping relay", floorName);
    if (numbered(name, "DS"))
        return arg("Down stop relay for floor %1: a car call there, or a down hall call this car may answer; with the stepper notched to floor %1 going down, it picks up the stopping relay", floorName);
    if (numbered(name, "UL"))
        return arg("Up lantern relay for floor %1: lights the up hall lantern there, and strikes its gong once, as the car stops to leave going up", floorName);
    if (numbered(name, "DL"))
        return arg("Down lantern relay for floor %1: lights the down hall lantern there, and strikes its gong twice, as the car stops to leave going down", floorName);
    // The few whose job depends on the selector they work with.
    if (name == "AM")
        return selector == SelectorKind::SelsynPawl
                   ? "Advance motor relay: runs the advance carriage out to its lead ahead of the synchronous carriage"
                   : "Advancer motor relay: drives the selector's advancer carriage to the next floor bar, once the doors are closed and locked and the car is ready to run";
    if (name == "ST")
        return selector == SelectorKind::RelayLogic
                   ? "Stopping relay: the stepper has notched to a floor whose stop relay is in, or with nothing beyond it, while the notching switch is still on its vane; the car will stop there"
                   : "Stopping relay: the advancer's brushes found a reason to stop at their floor; the lantern there lights";
    if (name == "SD")
        return selector == SelectorKind::HoistwayCams
                   ? "Slowdown relay: the car-top switch met the slowdown cam of a floor with a call; transfers to the slow winding"
               : selector == SelectorKind::RelayLogic
                   ? "Slowdown relay: with the stopping relay in, the car reached the floor's slowdown point, or a terminal slowdown switch opened; drops the high-speed relay and arms the slowdown steps"
                   : "Slowdown relay: the crosshead's cam reached the floor bar's slowdown contact; starts notching the accelerating contactors out";
    const auto &fixed = fixedRelays();
    const auto it = fixed.find(name);
    return it == fixed.end() ? std::string() : it->second;
}

std::string machineName(const std::string &id) {
    if (id == "otis")
        return "Otis, 1950s";
    if (id == "westinghouse")
        return "Westinghouse, 1960s";
    if (id == "ac")
        return "Two-speed AC";
    if (id == "relay")
        return "Stepped selector, 1960s";
    return id;
}

std::string machineDescription(const std::string &id) {
    if (id == "otis")
        return "Tape-driven selector with a motor-driven advancer; Ward-Leonard drive with three accelerating contactors, notched back down by the selector; inductor leveling and releveling.";
    if (id == "westinghouse")
        return "Selsyn-driven selector whose advance carriage is caught by a stop pawl, the closing gap shaping a smooth slowdown; regulated generator drive.";
    if (id == "ac")
        return "No MG set: a two-speed AC motor, slowed and stopped by hoistway cams, with floor relays notched on by the cams. No releveling.";
    if (id == "relay")
        return "A stepping switch on the controller for a selector, notched a floor at a time by vanes in the hoistway that are all alike, and reset at the top and bottom landings; relays for the rest, with floor, stop and lantern relays at every landing; Ward-Leonard drive with five accelerating contactors and a wye-delta MG starter.";
    return "";
}

std::vector<FaultText> describeFaults(const Elevator &car) {
    std::vector<FaultText> faults;
    if (car.doorLockFault())
        faults.push_back({"lock", "Door lock", "not making",
                          "A door lock contact isn't making: the car won't start, and the doors reopen now and then to wipe it.",
                          "Repair"});
    for (int relay : car.burntRelays()) {
        const std::string name = car.bank().relays()[relay].name;
        faults.push_back({"coil", name + " coil", "burnt out",
                          "The " + name + " coil has burnt out: energized, its armature stays out.", "Replace", relay});
    }
    if (car.brakeDragging())
        faults.push_back({"brake", "Brake", "dragging", "The brake isn't lifting clear: it drags, and the motor heats.",
                          "Repair"});
    if (const int landings = car.stepperError(); landings != 0) {
        const int n = landings > 0 ? landings : -landings;
        faults.push_back({"stepper", "Stepper",
                          std::to_string(n) + (n == 1 ? " landing" : " landings") + (landings > 0 ? " high" : " low"),
                          "The stepper is out of step with the car, and the controller can't tell: the reset switch at the top or bottom landing puts it right, or the mechanic by hand.",
                          "Reset", -1, landings});
    }
    return faults;
}
