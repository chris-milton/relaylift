# Relay Lift

![Relay Lift running a duplex of Otis cars](docs/screenshot.png)

A simulation of vintage relay-logic passenger elevators, the kind Otis and Westinghouse installed from the 1940s to the 1960s, along with the two-speed AC car that small builders put into low buildings, and an all-relay controller whose only selector is a stepping switch. Every relay has its own coil, pickup time and dropout time, and the drive, brake, doors and selector react only to relay contacts. You watch the controller sequence a trip one relay at a time, then slow the clock down to see why. You can load the car past its rating and watch the fuses blow, wear its ropes, brake and gearing until it misses its floors and relevels, let it break down at random, add a second car under a relay dispatcher, run the car by hand on inspection, push relays in or wedge them out with a click, and listen to the machine room.

## The machines

Pick one with `M` or the Machine list.

- **Otis, 1950s.** Built for 8 floors, 100–500 ft/min (350 as built), Ward-Leonard drive.
  - **Selector.** A steel tape from the car turns the selector's sheave and lead screw, which carry the car crosshead past a floor bar for every landing. The advancer carriage, on its own motor (AM), waits at the next floor the car could still stop at. It never moves while the doors are closing: only when the doors are closed and locked and the car is ready to run does it run out ahead. When the crosshead reaches that bar's slowdown contact, the advancer either steps on, or, with a call there and the stopping relay (ST) in, the slowdown relay (SD) picks up and the hall lantern there lights.
  - **Drive.** The MG set starts on demand (MG, GR) and runs on for 45 seconds after the last trip. Three dashpot-timed accelerating contactors (1A, 2A, 3A) short out generator field resistance in turn, and the selector's contacts drop them again in reverse order through the slowdown, so the car comes down in steps.
  - **Leveling.** Car-top inductor relays (LU, LD) level the car into the floor.
- **Westinghouse, 1960s.** Built for 10 floors, 200–700 ft/min (500 as built), regulated generator drive.
  - **Selector.** Modeled on Savage's US 3,160,232: a self-synchronous motor drives the synchronous carriage in step with the car. The advance carriage leads it by a slowdown distance on a lost-motion coupling.
  - **Stopping.** A pawl relay (UPL, DPL) projects a pawl that catches the floor-stop unit of the floor where the car is to stop. The gap closing between the two carriages brings the speed pattern down smoothly, with no steps. The pattern is jerk-limited both ways. On a run too short to reach full speed (one floor, say), the car turns over onto the slowdown curve partway up, reaching about 260 ft/min on a single floor at 500 ft/min rated.
- **Two-speed AC.** Built for 6 floors, 50–200 ft/min (150 as built), a two-speed induction motor with no MG set.
  - **Selector.** There is no selector machine. Cams in the hoistway work a car-top switch, and a row of floor relays (1FL…) remembers which floor the car is bound for.
  - **Stopping.** The slowdown cam transfers the motor from its fast winding (F) to its slow one (S), and the stop cam sets the brake.
  - **No releveling.** Where the car stops depends on its load and direction, within a few inches.
- **Stepped selector, 1960s.** Built for 12 floors, 100–500 ft/min (400 as built), Ward-Leonard drive. The only selector is a stepping switch on the controller, notched a floor at a time by vanes in the hoistway, as in the notching selectors of the late 1960s. Everything else the other machines do with a selector, this one does with relays, 118 of them for each car at 12 floors, and 166 at 20, besides the hall call relays.
  - **The hoistway.** Notching vanes on the hoistway wall, one about a slowdown distance short of each landing each way, work a switch on the car top (UV, DV); the faster the car is rated, the longer the vanes. The vanes are all alike: nothing in the hoistway tells the controller which landing is which. A leveling vane at each landing works the leveling inductors and the door zone relay (DZ). Terminal slowdown switches (UTS, DTS) near each end of the hoistway slow the car for the end landing whatever the stepper says, and a reset switch at the top and at the bottom landing (UTR, DTR) is made while the car is there.
  - **The stepping switch.** It has a contact for every landing on each of its decks, and wipers on a ratchet that two notching magnets (SNU, SND) turn a landing up or down. Each time the car-top switch meets a notching vane in the direction of travel, the stepper notches on a landing, so, kept in step, it stands at the next landing the car could still stop at, and when the car stands still, at the landing it is at. Its floor deck picks up that landing's floor relay (1FL…), which lights the position indicator. When the slowdown distance is longer than a floor (high rated speeds, soft ride settings), the car starts with vanes already behind it, and the stepper notches through them as the car pulls away. The notching circuit runs through the direction preference, so a car stopped by its stop switch still notches for a vane it slides onto.
  - **Out of step.** The stepper only counts vanes, so once it misses a notch or takes one twice it stays out of step, and the controller can't tell. The car stops a landing early or late; the position indicator and the hall lanterns show the landing the stepper names, and the car answers that landing's calls wherever it really is. Those waiting at the named landing see their button go out and no car come, and press again once it has gone; riders step out where the indicator says they are.
  - **Terminal reset.** Only the top and bottom landings put the stepper right. With the car standing there, the reset switch's relay (UTR, DTR) drives the stepper home, its magnets interrupting themselves as a stepping switch's do, and the car neither starts nor answers a call until it is. The terminal slowdown switches make sure the car gets there, stopping it at the end landing whatever the stepper says. A car moved on inspection, or left standing between landings with nowhere to go, can't trust its stepper at all: its homing relay (HR) takes it down to the bottom landing, answering nothing on the way and out of the dispatcher's service, to have the stepper reset.
  - **Stopping.** Each landing has an up and a down stop relay (1US, 2DS…) and an up and a down hall lantern relay (1UL, 2DL…), drawn in a row with its floor relay beside the hoistway. A car call or a hall call this car may answer picks up that landing's stop relay. With the stepper notched to a landing whose stop relay is in, or with no call beyond it, while the car-top switch is still on the vane it notched for, the stopping relay (ST) picks up, then at the slowdown point the slowdown relay (SD), and the car stops at that vane's landing, whatever the stepper says. A call registered once the car is off the vane is too late, and is answered on the way back. The calls above and below relays (CA, CB) set the direction preference, from the landing the stepper stands at.
  - **Drive.** The MG set starts wye-delta (MG, MGY, MGD) behind a phase relay (PH). Five accelerating contactors (1A…5A) bring the generator field up in closer steps than the Otis's three, the last through the high-speed relay (HS). On the slowdown, four slowdown step relays (SV4…SV1), each sealed in at its vane, drop them again in reverse order. A run relay (RUN) and a brake holding relay (BKX) complete the drive.
  - **Doors.** A door open limit (DOL) starts the dwell timer, and a light ray relay (PE) holds the doors while anyone crosses the sill.
  - Inductor leveling and releveling, like the Otis's. Click any relay, the per-landing ones and the stepper's included, to hold it in or wedge it out: hold a landing's stop relay in and the car stops there with no call, wedge it out and the car runs past the call; hold the up notching magnet in and the stepper notches a landing ahead of the car, and stays out of step until the car next stands at a terminal landing; hold the homing relay in and the car goes down to the bottom landing and waits there.

The `−` and `+` beside the Hoistway title (`PgDn` and `PgUp`) build the shaft for 2 to 20 floors; each machine starts with the floors it was built for. The rated speed slider (`.` and `,`) changes the machine's contract speed; slowdown distances, the speed pattern and the governor's tripping speed follow it, and a new speed takes effect once the car is standing.

The **acceleration**, **deceleration** and **jerk** sliders (`U`, `D`, `J`, with `Shift` for less) adjust the ride, from 1.0 to 4.9 ft/s² either way and 1.6 to 13.1 ft/s³. Like the speed, they take effect once the car stands, and the slowdown distance follows the deceleration. Each machine starts as its adjuster left it. Each drive takes the settings its own way:

- **The Westinghouse pattern generator** follows them directly: the car accelerates and decelerates at the set rates, its acceleration building up and falling off at the set jerk. The field and motor round that off a little further.
- **The Otis stepped drive** has no pattern to set:
  - Acceleration sets the accelerating dashpots, and is the average from rest to full speed.
  - Deceleration moves the slowdown contacts on the floor bars, and is the average over the slowdown.
  - Jerk is the generator field's time constant, which rounds every step. A soft field (a low jerk) also holds back the acceleration and deceleration it can reach, and lengthens the slowdown to give the field time to catch up. Leveling, releveling and inspection keep their own field resistors and aren't affected.
- **The two-speed AC car** has a starting reactor for acceleration, and braking resistance on its slow winding (with the slowdown cams moved to suit) for deceleration. Its windings are thrown across the line, so there's no jerk to adjust. Haughton and Montgomery built relay cars too. I couldn't find enough detail about their selectors to model them faithfully, so they aren't here.

## What all of them do

- **Selective-collective operation.** The car keeps its direction preference (UP, DP) while there are calls ahead. It stops for car calls and for hall calls in its direction, and answers a call the other way only at the far end of its travel. The lantern lights as the car slows, and its direction holds the preference until the doors close, so a car that stopped for an up call leaves going up. A call placed after its floor's slowdown point is passed by, as it was on the real machines, and answered on the way back. A car left between floors finds the nearest landing on its own. A car that runs past its floor while leveling (a hard deceleration setting, a worn brake) stops and comes back to that floor before going on to its next call: by releveling if it is still in the leveling zone, or by a short run if it isn't. Its lantern stays lit meanwhile, so it still leaves the way it meant to. A car that settles a little off a floor while standing there relevels before answering a new call at that floor, rather than leaving for the next one.
- **Load.** Freight and passengers load the car. The car runs slower loaded up than empty, and stops differently with a heavy load than a light one.
  - Over capacity (the freight goes to 2½ times it), nothing refuses the call: a relay controller has no way to know better. It lifts the brake and tries, and you find out what that costs:
    - The motor draws more current and lifts more slowly. A long overloaded run heats the thermal overload relay (OL) until it trips.
    - A heavy load needs more than twice rated current. The main fuses are time-delay fuses and hold for some seconds, so the car labors a little way up before they blow and the controller goes dead.
    - A load the motor can't lift drags it backwards against its supply. It draws a stall current far above rated and blows the fuses within a second or two.
    - Sent down, a car too heavy for the motor to hold back or the brake to stop runs away. The governor trips, then sets the car safeties on the rails.
    - Standing, the brake's bedded-in shoes hold even the heaviest load, so a stopped car stays where it is.
- **Ropes.** The hoist ropes stretch with the load and with the length of rope below the sheave. Worn ropes stretch more, bounce longer, and with a heavy unbalance creep against the brake.
  - On the two MG cars, a car left off the sill by stretch is releveled (RL) after a moment to settle, with its doors open.
  - On the AC cars, it is left where it is.
- **Wear.** Three sliders in the Load and wear panel age the selected car:
  - **Rope wear** (`W`) is the stretch and creep above.
  - **Brake wear** (`L`): glazed linings grip late and weakly. The car slides past the sill as the brake sets, and a heavy unbalance creeps against the shoes while it stands, the brake lamp showing it slipping.
  - **Wear and tear** (`Y`): worn gearing and sheave grooves let the car settle off the sill once the brake holds it, and past about 70 % the ropes slip in the grooves under a heavy unbalance. Worn contacts and dried dashpots make every relay slower to pick up and drop out.
  - On the MG cars, a car left off the floor by either is brought back by the releveling relay (RL), so a worn car visibly hunts at its landings. The AC car stays where it stopped.
- **Breakdowns.** With Breakdowns on (`B`), parts fail at random, each in its own time, so one failure can come on top of another; the more worn the car, the more often. The rates are compressed so something happens within minutes rather than months: about one run in 200 fails on a new car, one in 15 on a worn-out one.
  - **A burnt-out coil.** A relay's coil stops pulling in (an accelerating contactor, the generator field relay, the advancer motor, a leveling inductor, the high-speed relay, a notching magnet, or a car call relay), drawn charred on its card. The car keeps going as well as the controller lets it: a slow run, a button that won't register, a car that won't level, a stepper that can't notch one way. More than one can go.
  - **A dragging brake.** The shoes don't lift clear. The motor works against them and heats until the overload relay trips.
  - **A blown fuse.** An old link lets go, and the controller goes dead.
  - **A governor switch** that opens on its own, stopping the car until it is reset.
  - **A door lock that won't make.** The doors close, but the lock contact (DL) stays open; after a few seconds the doors reopen and try again, as many times as it takes.
  - **A stepper that loses its place**, on the stepped-selector car: its worn pawl slips a tooth and misses a notch, or the notching circuit chatters and the magnet pulls in twice. Nothing tells the controller, and the car goes on stopping at the wrong landings until a terminal landing resets it.
  - The machine room lists each failure on its own line with its remedy: **Replace** a coil, **Repair** the brake or the lock, **Reset** the stepper by hand. `K` sees to them all at once. Fuses, the overload relay and the governor are reset on their own lines.
  - A car left dead creeps on its brake. If it creeps out of its door zone it forgets the open request and runs to a floor once it is put right; if it creeps onto a final limit, back it off on inspection.
- **Two cars and a dispatcher.** With a second car (`G`), a dispatcher relay panel shares out the hall calls:
  - In-service relays (ISA, ISB) say which cars it may use. A car on inspection, stopped, with its safety string open, or making a homing run drops out, and its calls are thrown over to the other car, as in Watson's US 2,284,113. The dispatcher knows where each car is only from its selector, so a stepped-selector car out of step is dispatched from wherever its stepper says.
  - Each hall call is given to one car by an assignment relay (A3U, B5D…), chosen on the time to reach it and the stops on the way, the nearest car in the right direction, as Westinghouse described in 1933. A call stays with its car once given.
  - One car parks at the lobby (PA, PB) and leaves hall calls to the free car. A hall call timer (HT) brings the parked car in too when calls have waited 20 seconds.
  - A car passing a hall call in its direction stops for it, assigned to it or not, unless the other car is already stopping there for it. Whichever car stops first takes the call over, and the other car drops it, so two cars don't come for the same call. A car standing at a floor likewise leaves a new call there to a car already pulling in for it.
  - Both cars' selectors, drive meters, car stations and relay panels are shown side by side, each working its own car. Two cars need a wide window, about 2440 pixels (a 2560-pixel screen holds them); in a narrower one the window scrolls sideways.
  - The keys, and the load and machine room panels, act on the selected car, whose panel titles are lit. `Tab`, a click on a shaft, or a press of any button in a car's panels selects it.
- **Passengers.** Passengers (`P`) arrive at random, press hall buttons, board, press car buttons and get off. A car too full to squeeze into turns them away; they wait for the next car without pressing the button again while the full one stands there, so its doors close and it leaves. Pressing the hall button yourself still reopens the doors.
- **Sound.** The MG set hums, the hoist motor growls, contactors clatter, the brake thumps and the door operator whirs. All of it is synthesized as it happens.
- **Doors and safety.** The car runs only with the gate switch (GS) closed and the hoistway door locks (DL) proved. The car stop switch opens the safety string (SAF) and sets the brake wherever the car is.
- **The machine room.** Everything that trips stays tripped until you put it right, as the codes require:
  - **Main fuses** (`F`) blow on a heavy overload. Replace them.
  - **The motor overload relay** (`E`) trips on a long one, and resets only once it has cooled.
  - **The overspeed governor** (`R`) opens its switch at 115 % of rated speed, and grips its rope a little faster still, going down, setting the car safeties. Reset the governor and the car safety switch (`X`), then run the car up on inspection to pull the safeties free.
  - **Final limits** open if the car overtravels a terminal landing. Inspection can back it off.
- **Inspection.** The car-top inspection switch (`I`) cuts out automatic operation, car calls and the doors. The car then moves only while UP or DOWN is held (the arrow keys, or the buttons on the car station), at inspection speed, half the rated speed and never more than 150 ft/min.
- **Your hands on the relays.** Click a relay to hold its armature in by hand, right-click to wedge it out, as a mechanic does with a screwdriver; click again to let go, or `H` to let go of all of them. The rest of the controller then does whatever those contacts tell it, sensible or not.

- **The position indicator** is wired through the selector (on the stepped-selector car, the stepping switch's floor deck), as the real ones were: it lights the floor the selector's carriage is passing, so in a run it reads the floor ahead the car can still stop at. It steps through the floors one at a time and never skips one, however fast the car runs.
- **No load weighing.** These cars have no load-weighing switch: a full car still stops for every hall call in its direction, and an overloaded one is still sent on its way.

Hover any relay to see what it does. The Sequence panel logs every relay as it picks up and drops out.

## Sources

- **Otis.** The tape-driven selector and advancer: Otis wiring diagrams C-985B and C-1015B, and patents US 2,271,998 and US 2,247,955.
- **Westinghouse.** The selsyn selector, advance carriage and pawl: US 3,160,232. The pattern drive and leveling: US 2,414,562 and US 3,902,572.
- **Two-speed AC.** The car's cams, floor relays and stopping accuracy: Nidec MCE's notes on two-speed AC control, and an excerpt from Wiley's *Essentials of Elevatoring*.
- **The stepped slowdown.** Dunn, US 2,271,998: selector switches close the accelerating contactors in turn and open them in reverse on the slowdown.
- **The stepping selector.** Senn, US 3,592,296 (Reliance Electric, 1971): a rotary stepping switch with up and down notching magnets, notched by vanes in the hoistway. Senn also corrects the stepper from coded vanes at every landing, which this car does without.
- **Group dispatching.** Watson, US 2,284,113 (throw-over relays); Glaser, US 3,412,826 (the free and parked cars); Gina Barney's history of elevator traffic control (Westinghouse's 1933 nearest-car rule).
- **Governors and safeties.** California Code of Regulations Title 8, §3036, and the governor rules it follows: the switch opens before the jaws, stays open until reset by hand, and slow cars have a minimum tripping speed. Car-top inspection stations: constant-pressure buttons and an inspection speed of at most 150 ft/min.

Distances, speeds and timings are representative, not taken from one installation. The stepped-selector controller is a composite: a stepping selector after Senn's patent, the two-speed AC car's floor relays, and the Otis's stepped drive and inductor leveling, scaled up into a controller that does everything with relays, rather than any one maker's wiring. I couldn't find a Westinghouse description of a stepping selector, and the terminal reset and homing run that keep this one right are my own reconstruction. The dispatcher's cost rule, the fuse and overload heating curves, and the exact wiring of the inspection and throw-over circuits are my own reconstructions in the spirit of those sources, not copies of a particular controller.

## Keyboard

| Key | Action |
| :--- | :--- |
| `1`–`9`, `0` | Car call to that floor (`0` is the tenth; higher floors are on the car station) |
| `Ctrl+1`–`0` | Up hall call at that floor |
| `Alt+1`–`0` | Down hall call at that floor |
| `T` | A few random calls |
| `P` | Passengers arrive on their own |
| `O` / `C` | Door open / door close button |
| `S` | Car stop switch |
| `I` | Inspection switch on the car top |
| `↑` / `↓` (held) | Run up or down on inspection |
| `+` / `−` | More or less freight, 200 lb |
| `W` / `Shift+W` | More or less rope wear |
| `L` / `Shift+L` | More or less brake wear |
| `Y` / `Shift+Y` | More or less wear and tear |
| `B` | Random breakdowns on or off |
| `K` | Repair every breakdown |
| `.` / `,` | Rated speed up or down, 25 ft/min |
| `U` / `Shift+U` | More or less acceleration |
| `D` / `Shift+D` | More or less deceleration |
| `J` / `Shift+J` | More or less jerk |
| `F` | Replace the main fuses |
| `E` | Reset the motor overload relay |
| `R` | Reset the governor |
| `X` | Reset the car safety switch |
| `H` | Take your hands off every relay |
| `PgUp` / `PgDn` | One floor more or less |
| `M` | Next machine |
| `G` | One car or two |
| `Tab` | Select the other car (for the keys, load and machine room) |
| `A` | Sound on or off |
| `Space` | Pause or run the clock |
| `[` / `]` | Slow motion, or faster (0.05× to 4×) |
| `Ctrl+R` | Reset the machine |
| `F1` or `?` | Show or hide the keyboard shortcuts |
| `Alt+F4` | Exit |

The hall buttons, the car station, the relays, the machine room's reset buttons, the sliders and the toggles can be clicked too.

## Running it

`bin\package.ps1` builds **`dist\Relay Lift.exe`**, a single, self-contained program for 64-bit Windows 10 or 11. It needs nothing else installed, so you can copy it anywhere or send it to a friend. Windows SmartScreen may warn about an unrecognized app the first time it runs, because the exe isn't code-signed: choose **More info**, then **Run anyway**.

The app looks and behaves like a Windows app. It uses Fluent (WinUI 3) controls, follows your light or dark mode and accent color from **Settings > Personalization > Colors** (and switches live when you change them), and has Windows 11's rounded corners. It has a menu bar, opens **Keyboard Shortcuts** on `F1`, closes with `Alt+F4`, and remembers its window size and position between runs. It's in US English.

## The terminal version

`relaylift-tui.exe` runs the same simulation in a terminal: the same four machines, one car or two, every relay, with the same descriptions, faults and sequence log. It doesn't animate the car or the selector. Instead, each relay is drawn as a mark for its state, and the car's position, selector and machine room are shown as numbers.

- **Hoistway.** A row for each landing, top floor first: the floor number (click it for a car call), the hall buttons (click ▲ or ▼), the hall call relays, the dispatcher's assignment relays when there are two cars, and the selected car's relays for that landing (its car call relay, plus the floor, stop and lantern relays on the machines that have them). Each car is drawn in its shaft at the landing it's nearest, in green while its doors are open.
- **Relays.** The selected car's other relays in rows by job (safety, drive, selector, doors, stepping switch), plus the dispatcher's own relays when there are two cars.
- **Car, Machine room and Sequence.** The same readings as the window's panels, and every relay as it picks up and drops out, latest first.
- **The line at the bottom.** What the relay under the mouse, or under the cursor, does and how it stands now.

| Mark | Relay |
| :---: | :--- |
| `○` | Dropped out |
| `◐` | Coil on, picking up |
| `●` | Picked up |
| `◑` | Coil off, dropping out |
| `■` / `□` | Held in / wedged out by hand |
| `✕` | Coil burnt out |

The keys are the window's, typed: `w` is more rope wear and `W` (`Shift+W`) less, and so on. These are different:

| Key | Action |
| :--- | :--- |
| `←` `↑` `↓` `→` | Move the cursor to another relay |
| `Enter` / `Del` | Hold the cursor's relay in / wedge it out (press again to let go) |
| Click / right-click | The same on any relay. Hover over one to read about it |
| `:` | Type calls, then `Enter`: `c12` is a car call to floor 12, `u3` an up and `d7` a down hall call; `c5 u3 d7` places all three |
| `Ctrl+↑` / `Ctrl+↓` (held) | Run up or down on inspection. A terminal can't tell when a key is let go, so the car stops just after the key stops repeating |
| `V` | In a narrow terminal, switch between the car's readings and the machine room |
| `Q` | Quit |

There's no sound, so there's no `A`. Hall calls are made with `:` or by clicking, since terminals don't pass `Ctrl+1` or `Alt+1` through. Every relay fits in Windows Terminal's default 120×30. From 150 columns, the car's readings and the machine room are shown together.

`bin\package.ps1` builds it as **`dist\relaylift-tui.exe`**, again a single exe with nothing else to install. `-Install` puts it beside the app, with a **Relay Lift (terminal)** shortcut in the Start menu. To use a different terminal, run it from that terminal. It takes a few options:

```powershell
dist\relaylift-tui.exe --machine relay --cars 2 --floors 16
dist\relaylift-tui.exe --machine otis --calls "c5 u3" --seconds 4 --snapshot 160x45
```

`--machine` is `otis`, `westinghouse`, `ac` or `relay` (the stepped selector). `--cars` is 1 or 2, and `--floors` from 2 to 20. `--calls` places calls at the start, written as at the `:` prompt, and `--seconds` runs the machine that long first. `--snapshot` prints one frame of that many columns and rows as plain text and quits, which is handy for checking the layout.

## Building

You need Qt 6 from [MSYS2](https://www.msys2.org)'s UCRT64 environment. In an MSYS2 shell, install it once:

```sh
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-declarative,qt6-multimedia,qt6-static}
```

Then, in PowerShell from the project folder:

```powershell
bin\build.ps1               # build into build-win\
bin\test.ps1                # build and run the tests
bin\package.ps1             # build the standalone dist\Relay Lift.exe and dist\relaylift-tui.exe
bin\package.ps1 -Install    # ...and install them with Start menu shortcuts
```

The scripts look for MSYS2 in `C:\msys64` or `D:\msys64`; set `MSYS2_ROOT` if it's somewhere else. `bin\build.ps1` and `bin\test.ps1` use MSYS2's regular (shared) Qt; `bin\package.ps1` uses its static Qt (`qt6-static`) and links everything into the exe: Qt, the compiled QML, the Fluent style and the C++ runtime.

The relay simulation itself is in `core\`, plain C++ with no Qt, and both programs share it. The window is `src\`, and the terminal version is `tui\`, built on [FTXUI](https://github.com/ArthurSonzogni/FTXUI) (MIT), which CMake downloads at a fixed version the first time it configures and links into the exe.

### Command-line options

A normal launch needs none, but for screenshots and for checking the look the exe takes a few:

```powershell
& "dist\Relay Lift.exe" --color-scheme light --size 1280x800 --screenshot shot.png
```

`--color-scheme light` or `dark` draws in that mode whatever Windows is set to. `--size` sets the window's size. `--screenshot` saves the window to a PNG once it has settled (after `--settle` milliseconds, 2000 by default) and quits. The sound stays off while taking a screenshot.

## License

MIT
