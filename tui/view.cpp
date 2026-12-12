#include "view.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <format>
#include <set>
#include <sstream>
#include <vector>

#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/string.hpp>

#include "descriptions.h"

using namespace ftxui;

namespace {

// The units these machines were rated in, as the window shows them.
constexpr double Fpm = 196.85;
constexpr double Feet = 3.28084;
constexpr double Inches = 39.3701;
constexpr double Pounds = 2.20462;

// The terminal's own palette, so the marks read on its background, light or
// dark: picked up in cyan, timing in yellow, a hand or a burnt coil in red.
const Color Picked = Color::Cyan;
const Color Timing = Color::Yellow;
const Color Fault = Color::Red;
const Color Muted = Color::GrayDark;
const Color Lit = Color::Green;

// The selected car's relays outside the hoistway table, by what they do.
struct PanelGroup {
    RelayGroup group;
    const char *title;
};
constexpr PanelGroup CarPanels[] = {
    {Safety, "Safety"}, {Drive, "Drive"}, {Selector, "Selector"}, {Doors, "Doors"}, {Stepper, "Stepper"},
};

// Below this many columns the car's readings and the machine room take turns.
constexpr int AllAtOnce = 150;

std::string carLetter(int car) { return car < 0 ? std::string(" ") : std::string(1, char('A' + car)); }

Element fixed(Element element, int width) { return std::move(element) | size(WIDTH, EQUAL, width); }

Element label(const std::string &text) { return fixed(ftxui::text(text) | color(Muted), 11); }

// A label and its value on one line of a readings panel.
Element reading(const std::string &name, Element value) { return hbox({label(name), std::move(value)}); }
Element reading(const std::string &name, const std::string &value) { return reading(name, text(value)); }

Element warn(const std::string &text, bool bad) {
    return bad ? ftxui::text(text) | color(Fault) | bold : ftxui::text(text);
}

std::string percent(double fraction) { return std::format("{:.0f} %", fraction * 100); }

} // namespace

View::View(Machine &machine) : m_machine(machine) { settleCursor(); }

// How a relay stands, and the mark and words for it

View::State View::stateOf(const Relay &relay) {
    if (relay.forced > 0)
        return State::HeldIn;
    if (relay.forced < 0)
        return State::WedgedOut;
    if (relay.burnt)
        return State::Burnt;
    if (relay.picked)
        return relay.coil ? State::In : State::DroppingOut;
    return relay.coil ? State::PickingUp : State::Out;
}

const char *View::mark(State state) {
    switch (state) {
    case State::Out: return "○";
    case State::PickingUp: return "◐";
    case State::In: return "●";
    case State::DroppingOut: return "◑";
    case State::HeldIn: return "■";
    case State::WedgedOut: return "□";
    case State::Burnt: return "✕";
    }
    return "?";
}

const char *View::words(State state) {
    switch (state) {
    case State::Out: return "out";
    case State::PickingUp: return "coil on, picking up";
    case State::In: return "picked up";
    case State::DroppingOut: return "coil off, dropping out";
    case State::HeldIn: return "held in by hand";
    case State::WedgedOut: return "wedged out by hand";
    case State::Burnt: return "coil burnt out";
    }
    return "";
}

namespace {

Color stateColor(View::State state) {
    switch (state) {
    case View::State::Out: return Muted;
    case View::State::PickingUp: return Timing;
    case View::State::In:
    case View::State::DroppingOut: return Picked;
    default: return Fault;
    }
}

} // namespace

std::string View::plainText(Screen &screen) {
    std::string out;
    for (int y = 0; y < screen.dimy(); ++y) {
        std::string line;
        // A blank cell holds nothing, and so does the one a double-width
        // character covers, as FTXUI prints them.
        bool covered = false;
        for (int x = 0; x < screen.dimx(); ++x) {
            const std::string &c = screen.CellAt(x, y).character;
            if (!covered)
                line += c.empty() ? std::string(" ") : c;
            covered = c.size() > 1 && string_width(c) == 2;
        }
        while (!line.empty() && line.back() == ' ')
            line.pop_back();
        out += line + '\n';
    }
    return out;
}

// The frame

void View::setSize(int width, int height) {
    m_width = width;
    m_height = height;
}

int View::relaysOnScreen() const {
    std::set<std::pair<int, int>> seen;
    for (const Hit &h : m_hits)
        if (h.kind == Hit::Relay && h.box.x_min <= h.box.x_max && h.box.y_min <= h.box.y_max)
            seen.insert({h.bank, h.relay});
    return int(seen.size());
}

Element View::render() {
    settleCursor();
    m_hits.clear();
    // The hoistway table with the sequence below it, the relay panel beside
    // them, and the car's readings and the machine room on the right; in a
    // narrow window those two share a panel below the relays.
    Element left = vbox({hoistway(), sequence() | flex});
    Element body = m_width >= AllAtOnce ? hbox({left, vbox({relayPanel(), filler()}) | flex, readings() | size(WIDTH, EQUAL, 44)})
                                        : hbox({left, vbox({relayPanel(), readings() | flex}) | flex});
    Element screen = vbox({header(), body | flex, detail(), footer()});
    if (m_help)
        return dbox({screen, help() | clear_under | center});
    return screen;
}

Element View::header() const {
    const Group &g = m_machine.group();
    const std::string clock = m_machine.paused()    ? "paused"
                              : m_machine.running() ? "running"
                                                    : "standing";
    const double scale = m_machine.timeScale();
    return hbox({
               text(" Relay Lift ") | bold,
               text("│ ") | color(Muted),
               text(machineName(g.profile().id)),
               text("  │ ") | color(Muted),
               text(std::format("{} floors, {}", g.profile().floors, g.carCount() == 1 ? "one car" : "two cars")),
               text("  │ ") | color(Muted),
               text(std::format("{:.1f} s  ", g.time())),
               text(scale < 1 ? std::format("{:.2f}× ", scale) : std::format("{:.0f}× ", scale)),
               text(clock) | color(m_machine.paused() ? Timing : m_machine.running() ? Lit : Muted),
               filler(),
               text("F1 help  Q quit ") | color(Muted),
           }) |
           inverted;
}

Decorator View::hit(Hit h) {
    m_hits.push_back(h);
    return reflect(m_hits.back().box);
}

Element View::relayMark(int bank, int relay) {
    if (relay < 0)
        return text("   ");
    const Relay &r = m_machine.bank(bank).relays()[relay];
    const State state = stateOf(r);
    Element mark = hbox({text(" "), text(View::mark(state)) | color(stateColor(state)), text(" ")});
    if (state == State::In)
        mark = mark | bold;
    if (m_cursor == RelayRef{bank, relay})
        mark = mark | inverted;
    return mark | hit({Hit::Relay, bank, relay});
}

Element View::relayCard(int bank, int relay) {
    const Relay &r = m_machine.bank(bank).relays()[relay];
    const State state = stateOf(r);
    std::string name = r.name;
    name.resize(std::max<std::size_t>(name.size(), 4), ' ');
    Element card = hbox({text(View::mark(state)) | color(stateColor(state)), text(name) | color(stateColor(state))});
    if (state == State::In)
        card = card | bold;
    if (state == State::Out)
        card = hbox({text(View::mark(state)) | color(Muted), text(name)});
    if (m_cursor == RelayRef{bank, relay})
        card = card | inverted;
    return hbox({card | hit({Hit::Relay, bank, relay}), text(" ")});
}

Element View::button(const std::string &label, bool lit, Hit h) {
    Element b = text(label);
    b = lit ? b | color(Lit) | bold : b | color(Muted);
    return b | hit(h);
}

// One row for each landing, the top one first: the car and hall buttons, the
// group's hall call relays and (with two cars) its assignment relays, the
// selected car's relays for the landing, and each car in its shaft.
Element View::hoistway() {
    const Group &g = m_machine.group();
    const Profile &p = g.profile();
    const int carBank = 1 + m_machine.selected();
    const Elevator &car = m_machine.car();
    const bool duplex = g.carCount() > 1;
    const bool camRelays = p.selector == SelectorKind::HoistwayCams;
    const bool stepRelays = p.selector == SelectorKind::RelayLogic;
    const bool waitingShown = g.passengers();

    auto heading = [](const std::string &text, int width) { return fixed(ftxui::text(text) | color(Muted), width); };
    Elements head{heading("Fl", 3), heading(" ▲▼", 4), heading(" U  D", 6)};
    if (duplex)
        head.push_back(heading(" AU AD BU BD", 12));
    head.push_back(heading(" C", 3));
    if (camRelays)
        head.push_back(heading(" FL", 3));
    if (stepRelays)
        head.push_back(heading(" FL US DS UL DL", 15));
    if (waitingShown)
        head.push_back(heading(" Wt", 4));
    for (int c = 0; c < g.carCount(); ++c)
        head.push_back(heading("   " + carLetter(c), 6));

    Elements rows{hbox(std::move(head))};
    for (int f = p.floors - 1; f >= 0; --f) {
        Elements row;
        const bool carCalled = car.carCall(f);
        row.push_back(fixed(button(std::format("{:>2}", f + 1), carCalled, {Hit::CarButton, 0, -1, f}), 3));
        row.push_back(text(" "));
        row.push_back(g.hallUpRelay(f) >= 0 ? button("▲", g.hallUp(f), {Hit::HallUp, 0, -1, f}) : text(" "));
        row.push_back(g.hallDownRelay(f) >= 0 ? button("▼", g.hallDown(f), {Hit::HallDown, 0, -1, f}) : text(" "));
        row.push_back(text(" "));
        row.push_back(relayMark(0, g.hallUpRelay(f)));
        row.push_back(relayMark(0, g.hallDownRelay(f)));
        if (duplex)
            for (int c = 0; c < 2; ++c)
                for (int direction : {1, -1})
                    row.push_back(relayMark(0, g.assignRelay(c, f, direction)));
        row.push_back(relayMark(carBank, car.carCallRelay(f)));
        if (camRelays || stepRelays)
            row.push_back(relayMark(carBank, car.floorRelay(f)));
        if (stepRelays) {
            row.push_back(relayMark(carBank, car.stopRelay(f, 1)));
            row.push_back(relayMark(carBank, car.stopRelay(f, -1)));
            row.push_back(relayMark(carBank, car.lanternRelay(f, 1)));
            row.push_back(relayMark(carBank, car.lanternRelay(f, -1)));
        }
        if (waitingShown) {
            const int waiting = g.waiting(f, 1) + g.waiting(f, -1);
            row.push_back(fixed(text(waiting ? std::format("{:>3}", waiting) : "   ") | color(Timing), 4));
        }
        // Each car at the landing it is nearest, with its direction or the
        // lantern it leaves by, green while its doors are open.
        for (int c = 0; c < g.carCount(); ++c) {
            const Elevator &e = g.car(c);
            const int nearest = std::clamp(int(std::lround(e.position() / p.floorHeight)), 0, p.floors - 1);
            Element shaft = text("   ·  ") | color(Muted);
            if (nearest == f) {
                const char *way = e.direction() > 0 ? "↑" : e.direction() < 0 ? "↓" : e.lantern() > 0 ? "▲" : e.lantern() < 0 ? "▼" : " ";
                shaft = text(std::string("  [") + carLetter(c) + way + "]");
                if (e.door() > 0)
                    shaft = shaft | color(Lit);
                if (c == m_machine.selected())
                    shaft = shaft | bold;
            }
            row.push_back(fixed(shaft, 6));
        }
        rows.push_back(hbox(std::move(row)));
    }
    const std::string title = duplex ? std::format(" Hoistway (car {}'s relays) ", carLetter(m_machine.selected())) : " Hoistway ";
    return window(text(title) | bold, vbox(std::move(rows)));
}

// The selected car's other relays, a row for each thing they do, and with two
// cars the dispatcher's own.
Element View::relayPanel() {
    const int carBank = 1 + m_machine.selected();
    Elements rows;
    auto row = [&](const char *title, int bank, auto wanted) {
        const auto &relays = m_machine.bank(bank).relays();
        Elements cards;
        for (int i = 0; i < int(relays.size()); ++i)
            if (wanted(relays[i]))
                cards.push_back(relayCard(bank, i));
        if (!cards.empty())
            rows.push_back(hbox({fixed(text(title) | color(Muted), 10), hflow(std::move(cards)) | flex}));
    };
    for (const PanelGroup &panel : CarPanels)
        // The cam car's floor relays are in the hoistway table.
        row(panel.title, carBank, [&](const Relay &r) { return r.group == panel.group && r.floor < 0; });
    row("Dispatch", 0, [](const Relay &r) { return r.group == Supervisory; });
    const std::string title = m_machine.carCount() > 1 ? std::format(" Car {}'s relays ", carLetter(m_machine.selected())) : " Relays ";
    return window(text(title) | bold, vbox(std::move(rows)));
}

// Both, or in a narrow window the one V picks.
Element View::readings() const {
    if (m_width >= AllAtOnce)
        return vbox({carReadings(), machineRoom()}) | yframe;
    return (m_machineRoomShown ? machineRoom() : carReadings()) | yframe;
}

Element View::carReadings() const {
    const Group &g = m_machine.group();
    const Profile &p = g.profile();
    const Elevator &e = m_machine.car();
    Elements lines;
    if (g.carCount() > 1) {
        const Elevator &other = g.car(1 - m_machine.selected());
        const char *way = other.direction() > 0 ? "up" : other.direction() < 0 ? "down" : "standing";
        lines.push_back(reading(std::format("Car {}", carLetter(1 - m_machine.selected())),
                                text(std::format("floor {}, {}", other.indicatorFloor() + 1, way)) | color(Muted)));
    }
    const double floors = e.position() / p.floorHeight;
    const int nearest = std::clamp(int(std::lround(floors)), 0, p.floors - 1);
    const double sill = (e.position() - nearest * p.floorHeight) * Inches;
    std::string where = std::format("{:.1f} ft, floor {}", e.position() * Feet, nearest + 1);
    if (std::abs(e.speed()) < 0.05 && std::abs(sill) < 12)
        where += std::format(", sill {:+.2f} in", sill);
    lines.push_back(reading("Position", where));
    const char *way = e.direction() > 0 ? "up " : e.direction() < 0 ? "down " : "";
    lines.push_back(reading("Speed", std::format("{}{:.0f} ft/min", way, std::abs(e.speed()) * Fpm)));
    const char *lantern = e.lantern() > 0 ? "  lantern ▲" : e.lantern() < 0 ? "  lantern ▼" : "";
    lines.push_back(reading("Indicator", std::format("{}{}", e.indicatorFloor() + 1, lantern)));
    const char *doors = e.door() <= 0 ? "closed" : e.door() >= 1 ? "open" : e.picked(Elevator::DO) ? "opening" : "closing";
    lines.push_back(reading("Doors", doors));
    lines.push_back(reading("Brake", warn(e.brakeSlip() > 0 ? "slipping" : e.picked(Elevator::BK) ? "lifted" : "set",
                                          e.brakeSlip() > 0)));
    lines.push_back(reading("Current", warn(percent(e.motorCurrent()), e.motorCurrent() > 2)));
    if (p.drive != DriveKind::AcTwoSpeed)
        lines.push_back(reading("MG set", std::format("{:.0f} rpm", e.mgSpeed() * 1150)));
    if (p.drive == DriveKind::AcTwoSpeed)
        lines.push_back(reading("Winding", e.picked(Elevator::FW) ? "fast" : e.picked(Elevator::SW) ? "slow" : "off"));
    switch (p.selector) {
    case SelectorKind::TapeAdvancer:
        lines.push_back(reading("Selector", std::format("advancer at {}, {:.1f} ft", e.advancerFloor() + 1, e.carriage() * Feet)));
        break;
    case SelectorKind::SelsynPawl:
        lines.push_back(reading("Selector", std::format("carriage {:.1f} ft, pawl {}", e.carriage() * Feet,
                                                        e.pawlEngaged() ? std::format("caught at {}", e.advancerFloor() + 1)
                                                                        : std::string("clear"))));
        break;
    case SelectorKind::HoistwayCams:
        lines.push_back(reading("Selector", std::format("floor relays at {}", e.advancerFloor() + 1)));
        break;
    case SelectorKind::RelayLogic: {
        std::string stepper = std::format("stepper at {}, bound for {}", e.advancerFloor() + 1, e.approachFloor() + 1);
        if (e.homing())
            stepper += ", homing";
        else if (e.stepperResetting())
            stepper += ", resetting";
        lines.push_back(reading("Selector", stepper));
        break;
    }
    }
    lines.push_back(reading("Load", std::format("{} riders, {:.0f} lb", e.passengers(), e.load() * Pounds)));
    std::string switches = e.stopSwitch() ? "run" : "STOP";
    switches += e.inspection() ? (e.inspectionRun() > 0 ? ", inspection ↑" : e.inspectionRun() < 0 ? ", inspection ↓" : ", inspection")
                               : "";
    lines.push_back(reading("Car top", warn(switches, !e.stopSwitch() || e.inspection())));
    std::string title = g.carCount() > 1 ? std::format(" Car {} ", carLetter(m_machine.selected())) : " Car ";
    if (m_width < AllAtOnce)
        title += "(V machine room) ";
    return window(text(title) | bold, vbox(std::move(lines)));
}

Element View::machineRoom() const {
    const Group &g = m_machine.group();
    const Elevator &e = m_machine.car();
    Elements lines;
    lines.push_back(reading("Fuses", warn(e.fusesBlown() ? "blown (F replaces)" : std::format("good, {} hot", percent(e.fuseHeat())),
                                          e.fusesBlown())));
    lines.push_back(reading("Overload", warn(e.overloadTripped() ? "tripped (E resets)" : std::format("closed, motor {} hot", percent(e.motorHeat())),
                                             e.overloadTripped())));
    lines.push_back(reading("Governor", warn(e.governorTripped() ? "tripped (R resets)" : "set", e.governorTripped())));
    lines.push_back(reading("Safeties", warn(e.safetiesSet()        ? "set on the rails"
                                             : e.safetySwitchOpen() ? "switch open (X resets)"
                                                                    : "clear",
                                             e.safetiesSet() || e.safetySwitchOpen())));
    lines.push_back(reading("Limits", warn(e.finalLimit() ? "final limit open" : "made", e.finalLimit())));
    for (const FaultText &fault : describeFaults(e))
        lines.push_back(reading(fault.label, text(fault.value + " (K)") | color(Fault) | bold));
    lines.push_back(reading("Rated", std::format("{:.0f} ft/min", g.ratedSpeed() * Fpm)));
    const Ride &ride = g.ride();
    lines.push_back(reading("Ride", std::format("{:.1f} / {:.1f} ft/s², jerk {:.1f}", ride.acceleration * Feet,
                                                ride.deceleration * Feet, ride.jerk * Feet)));
    lines.push_back(reading("Freight", std::format("{:.0f} lb", m_machine.extraLoad() * Pounds)));
    lines.push_back(reading("Wear", std::format("ropes {}, brake {}, rest {}", percent(m_machine.ropeWear()),
                                                percent(m_machine.brakeWear()), percent(m_machine.wear()))));
    lines.push_back(reading("Also", std::format("breakdowns {}, passengers {}", g.breakdowns() ? "on" : "off",
                                                g.passengers() ? "on" : "off")));
    return window(text(m_width < AllAtOnce ? " Machine room (V car) " : " Machine room ") | bold, vbox(std::move(lines)));
}

// Every relay's move, the latest first.
Element View::sequence() const {
    Elements lines;
    const bool duplex = m_machine.carCount() > 1;
    for (const auto &entry : m_machine.log()) {
        std::string name = entry.relay;
        name.resize(std::max<std::size_t>(name.size(), 5), ' ');
        const std::string who = duplex || entry.car < 0 ? (entry.car < 0 ? "  " : carLetter(entry.car) + " ") : "";
        Element line = text(std::format("{:9.3f}  {}{}{}", entry.time, who, name, entry.picked ? "picks up" : "drops out"));
        lines.push_back(entry.picked ? line | color(Picked) : line | color(Muted));
        if (lines.size() >= 120)
            break;
    }
    if (lines.empty())
        lines.push_back(text("Nothing has moved yet.") | color(Muted));
    return window(text(" Sequence ") | bold, vbox(std::move(lines)) | yframe);
}

// The relay under the mouse, or else the cursor's: its state and what it does.
Element View::detail() const {
    const RelayRef ref = m_hovering ? m_hover : m_cursor;
    if (ref.bank >= m_machine.bankCount() || ref.relay < 0 || ref.relay >= int(m_machine.bank(ref.bank).relays().size()))
        return text("");
    const Relay &r = m_machine.bank(ref.bank).relays()[ref.relay];
    const State state = stateOf(r);
    std::string owner = ref.bank == 0 ? "the group's panel" : std::format("car {}", carLetter(ref.bank - 1));
    std::string description = relayDescription(r.name, r.floor, m_machine.group().profile().selector);
    return vbox({
        hbox({text(" "), text(mark(state)) | color(stateColor(state)), text(" " + r.name) | bold,
              text(std::format("  {}  ·  {}", words(state), owner)) | color(stateColor(state)), filler(),
              text("Enter hold in  Del wedge out  H hands off ") | color(Muted)}),
        hbox({text(" "), paragraph(description) | flex}) | size(HEIGHT, EQUAL, 2),
    });
}

Element View::footer() const {
    if (m_commanding)
        return hbox({text(" :") | bold, text(m_command), text("█") | color(Picked),
                     text("   c5 car call, u3 up, d7 down; Enter places them, Esc cancels") | color(Muted)});
    if (!m_message.empty())
        return text(" " + m_message) | color(Timing);
    return text(" ←↑↓→ relay  0-9 car call  : calls  O C doors  S stop  I inspection  Space pause  [ ] speed  "
                "M machine  G cars  F1 keys") |
           color(Muted);
}

Element View::help() const {
    static const std::pair<const char *, const char *> keys[] = {
        {"← ↑ ↓ →", "Move to another relay"},
        {"Enter / Del", "Hold the relay in / wedge it out by hand (again lets go)"},
        {"Click / right-click", "The same, on any relay; hover one to read about it"},
        {"H", "Take your hands off every relay"},
        {"1-9, 0", "Car call to that floor (0 is the tenth)"},
        {":", "Type calls: c12 car call, u3 up and d7 down hall calls"},
        {"Click ▲ ▼ or a floor", "Hall call, or car call to that floor"},
        {"T / P", "A few random calls / passengers on or off"},
        {"O / C", "Door open / door close button"},
        {"S / I", "Car stop switch / inspection switch on the car top"},
        {"Ctrl+↑ / Ctrl+↓", "Run up or down on inspection, while held"},
        {"+ / -", "More or less freight, 200 lb"},
        {"w W / l L / y Y", "More or less rope wear / brake wear / wear and tear"},
        {"B / K", "Random breakdowns on or off / repair every breakdown"},
        {". / ,", "Rated speed up or down, 25 ft/min"},
        {"u U / d D / j J", "More or less acceleration / deceleration / jerk"},
        {"F E R X", "Replace fuses, reset overload, governor, safety switch"},
        {"PgUp / PgDn", "One floor more or less"},
        {"M / G / Tab", "Next machine / one car or two / the other car"},
        {"V", "The car's readings or the machine room, in a narrow window"},
        {"Space / [ ]", "Pause or run the clock / slower or faster (0.05× to 4×)"},
        {"Ctrl+R", "Reset the machine"},
        {"F1 or ?", "Show or hide this"},
        {"Q", "Quit"},
    };
    Elements lines;
    for (const auto &[key, action] : keys)
        lines.push_back(hbox({fixed(text(key) | bold, 22), text(action)}));
    lines.push_back(text(""));
    lines.push_back(text("○ out  ◐ picking up  ● picked up  ◑ dropping out  ■ held in  □ wedged out  ✕ burnt") | color(Muted));
    return window(text(" Keyboard ") | bold, vbox(std::move(lines)));
}

// Keys and the mouse

bool View::handle(Event event) {
    if (event.is_mouse())
        return handleMouse(event);
    m_message.clear();
    if (m_commanding) {
        if (event == Event::Return) {
            runCommand();
        } else if (event == Event::Escape) {
            m_commanding = false;
        } else if (event == Event::Backspace) {
            if (!m_command.empty())
                m_command.pop_back();
        } else if (event.is_character() && m_command.size() < 60) {
            m_command += event.character();
        }
        return true;
    }
    if (m_help) {
        if (event == Event::F1 || event == Event::Character('?') || event == Event::Escape || event == Event::Character('q')
            || event == Event::Character('Q'))
            m_help = false;
        return true;
    }

    Machine &m = m_machine;
    const Ride ride = m.group().ride();
    // Steps the size the window's keys take, in its units.
    const double freight = 200 / Pounds, rate = 0.25 / Feet, jerk = 0.5 / Feet, speed = 25 / Fpm;

    if (event == Event::ArrowLeft) moveCursor(-1, 0);
    else if (event == Event::ArrowRight) moveCursor(1, 0);
    else if (event == Event::ArrowUp) moveCursor(0, -1);
    else if (event == Event::ArrowDown) moveCursor(0, 1);
    else if (event == Event::Return) toggleForce(m_cursor, 1);
    else if (event == Event::Delete || event == Event::Backspace) toggleForce(m_cursor, -1);
    else if (event == Event::ArrowUpCtrl || event == Event::ArrowDownCtrl) {
        if (!m.car().inspection()) {
            m_message = "The car runs from the car top only on inspection: I turns it on.";
        } else {
            m.inspectionRun(event == Event::ArrowUpCtrl ? 1 : -1);
            m_inspectionHold = 0.6;
        }
    } else if (event == Event::Tab || event == Event::TabReverse) {
        if (m.carCount() > 1) {
            const bool onCar = m_cursor.bank > 0;
            const std::string name = onCar ? m.bank(m_cursor.bank).relays()[m_cursor.relay].name : "";
            m.selectCar(1 - m.selected());
            if (onCar && !focus(name))
                m_cursor = {1 + m.selected(), 0};
        }
    } else if (event == Event::PageUp) m.setFloors(m.floors() + 1);
    else if (event == Event::PageDown) m.setFloors(m.floors() - 1);
    else if (event == Event::F1) m_help = true;
    else if (event == Event::CtrlR) m.reset();
    else if (event.is_character()) {
        const std::string c = event.character();
        if (c.size() == 1 && c[0] >= '0' && c[0] <= '9') {
            m.carCall(c[0] == '0' ? 9 : c[0] - '1');
        } else if (c == ":") {
            m_commanding = true;
            m_command.clear();
        } else if (c == "?") m_help = true;
        else if (c == "q" || c == "Q") m_quit = true;
        else if (c == "o" || c == "O") m.doorOpen();
        else if (c == "c" || c == "C") m.doorClose();
        else if (c == "s" || c == "S") m.toggleStopSwitch();
        else if (c == "i" || c == "I") m.toggleInspection();
        else if (c == "t" || c == "T") m.traffic();
        else if (c == "p" || c == "P") m.togglePassengers();
        else if (c == "h" || c == "H") m.releaseRelays();
        else if (c == "v" || c == "V") m_machineRoomShown = !m_machineRoomShown;
        else if (c == "m" || c == "M") m.nextProfile();
        else if (c == "g" || c == "G") m.setCarCount(m.carCount() == 1 ? 2 : 1);
        else if (c == "b" || c == "B") m.toggleBreakdowns();
        else if (c == "k" || c == "K") m.repair();
        else if (c == "f" || c == "F") m.replaceFuses();
        else if (c == "e" || c == "E") m.resetOverload();
        else if (c == "r" || c == "R") m.resetGovernor();
        else if (c == "x" || c == "X") m.resetSafetySwitch();
        else if (c == " ") m.togglePause();
        else if (c == "[") m.slower();
        else if (c == "]") m.faster();
        else if (c == "+" || c == "=") m.setExtraLoad(m.extraLoad() + freight);
        else if (c == "-") m.setExtraLoad(m.extraLoad() - freight);
        else if (c == "w") m.setRopeWear(m.ropeWear() + 0.1);
        else if (c == "W") m.setRopeWear(m.ropeWear() - 0.1);
        else if (c == "l") m.setBrakeWear(m.brakeWear() + 0.1);
        else if (c == "L") m.setBrakeWear(m.brakeWear() - 0.1);
        else if (c == "y") m.setWear(m.wear() + 0.1);
        else if (c == "Y") m.setWear(m.wear() - 0.1);
        else if (c == "u") m.setAcceleration(ride.acceleration + rate);
        else if (c == "U") m.setAcceleration(ride.acceleration - rate);
        else if (c == "d") m.setDeceleration(ride.deceleration + rate);
        else if (c == "D") m.setDeceleration(ride.deceleration - rate);
        else if (c == "j" && m.group().profile().drive != DriveKind::AcTwoSpeed) m.setJerk(ride.jerk + jerk);
        else if (c == "J" && m.group().profile().drive != DriveKind::AcTwoSpeed) m.setJerk(ride.jerk - jerk);
        else if (c == ".") m.setRatedSpeed(m.group().ratedSpeed() + speed);
        else if (c == ",") m.setRatedSpeed(m.group().ratedSpeed() - speed);
        else return false;
    } else {
        return false;
    }
    return true;
}

bool View::handleMouse(Event &event) {
    const Mouse &mouse = event.mouse();
    const Hit *found = nullptr;
    for (const Hit &h : m_hits)
        if (h.box.Contain(mouse.x, mouse.y)) {
            found = &h;
            break;
        }
    m_hovering = found && found->kind == Hit::Relay;
    if (m_hovering)
        m_hover = {found->bank, found->relay};
    if (!found || mouse.motion != Mouse::Pressed || m_help || m_commanding)
        return true;
    if (mouse.button == Mouse::Left || mouse.button == Mouse::Right) {
        switch (found->kind) {
        case Hit::Relay:
            m_cursor = {found->bank, found->relay};
            toggleForce(m_cursor, mouse.button == Mouse::Right ? -1 : 1);
            break;
        case Hit::CarButton: m_machine.carCall(found->floor); break;
        case Hit::HallUp: m_machine.hallCall(found->floor, 1); break;
        case Hit::HallDown: m_machine.hallCall(found->floor, -1); break;
        }
    }
    return true;
}

void View::toggleForce(RelayRef ref, int how) {
    if (ref.bank >= m_machine.bankCount() || ref.relay < 0 || ref.relay >= int(m_machine.bank(ref.bank).relays().size()))
        return;
    const int forced = m_machine.bank(ref.bank).relays()[ref.relay].forced;
    m_machine.forceRelay(ref.bank, ref.relay, forced == how ? 0 : how);
}

// To the nearest relay on the screen that way, going by where the last frame
// drew them: across a row before down to another, down a column before
// across to another.
void View::moveCursor(int dx, int dy) {
    auto drawn = [](const Hit &h) { return h.kind == Hit::Relay && h.box.x_min <= h.box.x_max; };
    const Hit *from = nullptr;
    for (const Hit &h : m_hits)
        if (drawn(h) && h.bank == m_cursor.bank && h.relay == m_cursor.relay)
            from = &h;
    if (!from) {
        for (const Hit &h : m_hits)
            if (drawn(h)) {
                m_cursor = {h.bank, h.relay};
                break;
            }
        return;
    }
    const int fx = from->box.x_min + from->box.x_max, fy = 2 * from->box.y_min;
    const Hit *best = nullptr;
    long bestScore = 0;
    for (const Hit &h : m_hits) {
        if (!drawn(h) || &h == from)
            continue;
        const int ddx = h.box.x_min + h.box.x_max - fx, ddy = 2 * h.box.y_min - fy;
        const int ahead = dx ? ddx * dx : ddy * dy;
        if (ahead <= 0)
            continue;
        const long score = dx ? ahead + 16L * std::abs(ddy) : 4L * ahead + std::abs(ddx);
        if (!best || score < bestScore) {
            best = &h;
            bestScore = score;
        }
    }
    if (best)
        m_cursor = {best->bank, best->relay};
}

bool View::focus(const std::string &name) {
    for (int bank : {1 + m_machine.selected(), 0}) {
        const auto &relays = m_machine.bank(bank).relays();
        for (int i = 0; i < int(relays.size()); ++i)
            if (relays[i].name == name) {
                m_cursor = {bank, i};
                return true;
            }
    }
    return false;
}

void View::settleCursor() {
    const bool otherCar = m_cursor.bank > 0 && m_cursor.bank != 1 + m_machine.selected();
    if (otherCar || m_cursor.bank >= m_machine.bankCount() || m_cursor.relay < 0
        || m_cursor.relay >= int(m_machine.bank(m_cursor.bank).relays().size()))
        m_cursor = {1 + m_machine.selected(), 0};
    if (m_hovering && (m_hover.bank >= m_machine.bankCount() || m_hover.relay >= int(m_machine.bank(m_hover.bank).relays().size())))
        m_hovering = false;
}

void View::runCommand() {
    m_commanding = false;
    if (!placeCalls(m_machine, m_command))
        m_message = std::format("Not calls: \"{}\". Type c5 for a car call, u3 or d7 for hall calls, floors 1 to {}.",
                                m_command, m_machine.floors());
}

bool View::placeCalls(Machine &machine, const std::string &calls) {
    struct Call {
        char kind;
        int floor;
    };
    std::vector<Call> placed;
    std::istringstream in(calls);
    for (std::string word; in >> word;) {
        char kind = 'c';
        if (std::isalpha(static_cast<unsigned char>(word[0]))) {
            kind = char(std::tolower(static_cast<unsigned char>(word[0])));
            word.erase(0, 1);
        }
        if (word.empty() || word.size() > 2 || !std::all_of(word.begin(), word.end(), [](char ch) { return ch >= '0' && ch <= '9'; }))
            return false;
        const int floor = std::stoi(word) - 1;
        const int top = machine.floors() - 1;
        const bool fits = floor >= 0 && floor <= top && (kind == 'c' || (kind == 'u' && floor < top) || (kind == 'd' && floor > 0));
        if (!fits)
            return false;
        placed.push_back({kind, floor});
    }
    if (placed.empty())
        return false;
    for (const Call &call : placed) {
        if (call.kind == 'c')
            machine.carCall(call.floor);
        else
            machine.hallCall(call.floor, call.kind == 'u' ? 1 : -1);
    }
    return true;
}

void View::tick(double seconds) {
    m_machine.tick(seconds);
    if (m_inspectionHold > 0) {
        m_inspectionHold -= seconds;
        if (m_inspectionHold <= 0)
            m_machine.inspectionRun(0);
    }
}

bool View::wantsFrames() const { return m_machine.running() || m_inspectionHold > 0; }
