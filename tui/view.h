#pragma once

#include <deque>
#include <string>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>
#include <ftxui/screen/screen.hpp>

#include "machine.h"

// The terminal's screen: drawn from the Machine afresh for every frame, with
// every key and click turned into what it does to the machine.
//
// Every relay is on it. The hoistway table has a row for each landing: its
// buttons, the group's hall call and dispatcher relays, and the selected
// car's relays for that landing. The rest of the selected car's relays sit in
// panels by what they do, beside the car's readings, the machine room and the
// sequence log. A relay is drawn as a mark for its state: ○ out, ◐ its coil
// on and picking up, ● picked up, ◑ its coil off and dropping out, ■ held in
// or □ wedged out by hand, ✕ its coil burnt out.
class View {
public:
    explicit View(Machine &machine);

    // The terminal's size, which the layout follows: all at once from 150
    // columns, the car's readings and the machine room taking turns below.
    void setSize(int width, int height);
    ftxui::Element render();
    // A key or a mouse event: true if it did anything.
    bool handle(ftxui::Event event);
    // The frame clock: real seconds since the last frame.
    void tick(double seconds);
    // Whether the clock has anything to do: the machine running, or a car-top
    // button held.
    bool wantsFrames() const;
    bool quitRequested() const { return m_quit; }

    // A relay: bank 0 is the group's panel, 1 + n car n's.
    struct RelayRef {
        int bank = 1;
        int relay = 0;
        bool operator==(const RelayRef &) const = default;
    };
    RelayRef cursor() const { return m_cursor; }
    // Puts the cursor on the relay by this name, the selected car's or the
    // group's; false if there's none.
    bool focus(const std::string &name);
    bool helpShown() const { return m_help; }
    // How many relays the last frame drew where they can be seen.
    int relaysOnScreen() const;

    // Calls as typed at the : prompt, separated by spaces: c5 (or just 5) a car
    // call to floor 5, u3 an up and d7 a down hall call; floors count from 1.
    // False, placing none, if any of them isn't one.
    static bool placeCalls(Machine &machine, const std::string &calls);

    // A drawn screen as plain UTF-8 text, a line for each row, trailing blanks
    // trimmed: what --snapshot prints, and what the tests read.
    static std::string plainText(ftxui::Screen &screen);

    // How a relay stands, and the mark and words for it.
    enum class State { Out, PickingUp, In, DroppingOut, HeldIn, WedgedOut, Burnt };
    static State stateOf(const Relay &relay);
    static const char *mark(State state);
    static const char *words(State state);

private:
    // Something on the screen a click acts on, where the last frame put it.
    struct Hit {
        enum Kind { Relay, CarButton, HallUp, HallDown } kind = Relay;
        int bank = 0;
        int relay = -1;
        int floor = -1;
        ftxui::Box box{-1, -2, -1, -2};
    };

    ftxui::Element header() const;
    ftxui::Element hoistway();
    ftxui::Element relayPanel();
    ftxui::Element readings() const;
    ftxui::Element carReadings() const;
    ftxui::Element machineRoom() const;
    ftxui::Element sequence() const;
    ftxui::Element detail() const;
    ftxui::Element footer() const;
    ftxui::Element help() const;

    // A relay's mark alone (the hoistway table's columns name it), or its
    // mark and name; nothing where there is no relay.
    ftxui::Element relayMark(int bank, int relay);
    ftxui::Element relayCard(int bank, int relay);
    ftxui::Element button(const std::string &label, bool lit, Hit hit);
    ftxui::Decorator hit(Hit hit);

    bool handleMouse(ftxui::Event &event);
    void toggleForce(RelayRef ref, int how);
    void moveCursor(int dx, int dy);
    // Keeps the cursor on a relay that is drawn: the selected car's or the
    // group's, and there at all after the machine was rebuilt.
    void settleCursor();
    void runCommand();

    Machine &m_machine;
    int m_width = 200;
    int m_height = 60;
    // In a small window: the machine room instead of the car's readings.
    bool m_machineRoomShown = false;
    RelayRef m_cursor;
    RelayRef m_hover;
    bool m_hovering = false;
    bool m_help = false;
    bool m_quit = false;
    bool m_commanding = false;
    std::string m_command;
    std::string m_message;
    // The car-top button the terminal can't see let go: it holds while the
    // key repeats, and lets go this long after the last repeat.
    double m_inspectionHold = 0;
    // Written as each frame is laid out; a deque, so each box stays put while
    // the rest are added.
    std::deque<Hit> m_hits;
};
