#pragma once

#include <string>
#include <vector>

#include "elevator.h"

// The machines, their relays and their breakdowns in words: one copy, for the
// window's tooltips and the terminal's status line alike.

// What the relay by this name does on a machine with this selector; floor is
// the landing a per-floor relay belongs to. Empty for a name it doesn't know.
std::string relayDescription(const std::string &name, int floor, SelectorKind selector);

// A machine by its profile id: its short name ("Otis, 1950s") and a sentence
// on what makes it what it is.
std::string machineName(const std::string &id);
std::string machineDescription(const std::string &id);

// A breakdown as the machine room lists it: what has failed and how, in full,
// and the mechanic's remedy.
struct FaultText {
    std::string kind;   // lock, coil, brake or stepper
    std::string label;  // "Door lock", "SAF coil"
    std::string value;  // "not making", "burnt out"
    std::string hint;   // the whole story
    std::string action; // Repair, Replace or Reset
    int relay = -1;     // a burnt coil's relay
    int landings = 0;   // how far out of step the stepper is, above the car if positive
};

// Everything the mechanic would find wrong with the car, each on its own,
// the stepper out of step too, which the controller itself can't tell.
std::vector<FaultText> describeFaults(const Elevator &car);
