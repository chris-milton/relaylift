// Relay Lift in a terminal: the same machines as the window, relay by relay,
// drawn as text with FTXUI.

#include <atomic>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <string>
#include <thread>

#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/terminal.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "appinfo.h"
#include "machine.h"
#include "view.h"

namespace {

const char *Usage = R"(Relay Lift in a terminal: relay-logic elevators, simulated relay by relay.

Usage: relaylift-tui [options]

  --machine <name>     otis, westinghouse, ac or relay (the stepped selector)
  --cars <1|2>         one car, or two under the relay dispatcher
  --floors <n>         build the shaft for 2 to 20 floors
  --calls "<calls>"    place calls at the start: c5 car call, u3 up, d7 down
  --seconds <s>        run the machine this long before showing it
  --snapshot <WxH>     print one frame of that many columns and rows as plain
                       text, and quit
  --help, --version

In the program, F1 shows every key.
)";

struct Options {
    std::string machine;
    int cars = 1;
    int floors = 0;
    std::string calls;
    double seconds = 0;
    int width = 0, height = 0;
};

bool parse(int argc, char **argv, Options &options, std::string &error) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                error = arg + " needs a value";
                return {};
            }
            return argv[++i];
        };
        try {
            if (arg == "--machine")
                options.machine = value();
            else if (arg == "--cars")
                options.cars = std::stoi(value());
            else if (arg == "--floors")
                options.floors = std::stoi(value());
            else if (arg == "--calls")
                options.calls = value();
            else if (arg == "--seconds")
                options.seconds = std::stod(value());
            else if (arg == "--snapshot") {
                const std::string size = value();
                const auto x = size.find('x');
                if (x == std::string::npos)
                    throw std::invalid_argument("size");
                options.width = std::stoi(size.substr(0, x));
                options.height = std::stoi(size.substr(x + 1));
                if (options.width < 20 || options.height < 10)
                    throw std::invalid_argument("size");
            } else {
                error = "unknown option " + arg;
            }
        } catch (const std::exception &) {
            error = "bad value for " + arg;
        }
        if (!error.empty())
            return false;
    }
    return true;
}

// The machine as the options set it up.
bool setUp(Machine &machine, const Options &options, std::string &error) {
    if (!options.machine.empty()) {
        int index = -1;
        for (int i = 0; i < int(profiles().size()); ++i)
            if (profiles()[i].id == options.machine)
                index = i;
        if (index < 0) {
            error = "no machine called " + options.machine + " (otis, westinghouse, ac or relay)";
            return false;
        }
        machine.setProfile(index);
    }
    if (options.cars != 1)
        machine.setCarCount(options.cars);
    if (options.floors)
        machine.setFloors(options.floors);
    if (!options.calls.empty() && !View::placeCalls(machine, options.calls)) {
        error = "not calls: " + options.calls;
        return false;
    }
    if (options.seconds > 0)
        machine.advance(options.seconds);
    return true;
}

// One frame, as plain text.
void snapshot(View &view, int width, int height) {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    ftxui::Render(screen, view.render());
    const std::string out = View::plainText(screen);
    std::fwrite(out.data(), 1, out.size(), stdout);
}

// The program itself: the screen, redrawn on every key and click, and about
// thirty times a second while the machine runs.
int run(Machine &machine) {
    View view(machine);
    auto screen = ftxui::App::Fullscreen();
    auto component = ftxui::Renderer([&] {
        const auto size = ftxui::Terminal::Size();
        view.setSize(size.dimx, size.dimy);
        return view.render();
    });

    using Clock = std::chrono::steady_clock;
    Clock::time_point lastFrame = Clock::now();
    bool ticking = false;
    std::atomic<bool> wantFrames = view.wantsFrames();
    std::atomic<bool> done = false;

    component = ftxui::CatchEvent(component, [&](ftxui::Event event) {
        if (event == ftxui::Event::Custom) {
            const auto now = Clock::now();
            if (ticking)
                view.tick(std::chrono::duration<double>(now - lastFrame).count());
            lastFrame = now;
            ticking = true;
        } else {
            view.handle(event);
            if (view.quitRequested())
                screen.Exit();
        }
        if (!view.wantsFrames())
            ticking = false;
        wantFrames = view.wantsFrames();
        return true;
    });

    std::thread clock([&] {
        while (!done) {
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
            if (wantFrames)
                screen.PostEvent(ftxui::Event::Custom);
        }
    });
    screen.Loop(component);
    done = true;
    clock.join();
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    // The marks and box drawing are UTF-8.
    SetConsoleOutputCP(CP_UTF8);
    Options options;
    std::string error;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h" || arg == "/?") {
            std::fputs(Usage, stdout);
            return 0;
        }
        if (arg == "--version") {
            std::printf("%s %s\n", "relaylift-tui", APP_VERSION);
            return 0;
        }
    }
    Machine machine;
    if (!parse(argc, argv, options, error) || !setUp(machine, options, error)) {
        std::fprintf(stderr, "relaylift-tui: %s\n\n%s", error.c_str(), Usage);
        return 2;
    }
    if (options.width) {
        View view(machine);
        view.setSize(options.width, options.height);
        snapshot(view, options.width, options.height);
        return 0;
    }
    return run(machine);
}
