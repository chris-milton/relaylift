# Relay Lift

![Relay Lift running a duplex of Otis cars](docs/screenshot.png)

A simulation of vintage relay-logic passenger elevators, the kind Otis and Westinghouse installed from the 1940s to the 1960s, along with the two-speed AC car that small builders put into low buildings, a 1930s Westinghouse, and one of Otis's first automatic push-button cars. Every relay has its own coil, pickup time and dropout time, and the drive, brake, doors and selector react only to relay contacts. You watch the controller sequence a trip one relay at a time, then slow the clock down to see why. You can load the car past its rating and watch the fuses blow, wear its ropes, add a second car under a relay dispatcher, run the car by hand on inspection, push relays in or wedge them out with a click, and listen to the machine room.

## The machines

Pick one with `M` or the Machine list.

- **Otis, 1950s.** Built for 8 floors, 100–500 ft/min (350 as built), Ward-Leonard drive.
  - **Selector.** A steel tape from the car turns the selector's sheave and lead screw, which carry the car crosshead past a floor bar for every landing. The advancer carriage, on its own motor (AM), waits at the next floor the car could still stop at. It never moves while the doors are closing: only when the doors are closed and locked and the car is ready to run does it run out ahead. When the crosshead reaches that bar's slowdown contact, the advancer either steps on, or, with a call there and the stopping relay (ST) in, the slowdown relay (SD) picks up and the hall lantern there lights.
  - **Drive.** The MG set starts on demand (MG, GR) and runs on for 45 seconds after the last trip. Three dashpot-timed accelerating contactors (1A, 2A, 3A) short out generator field resistance in turn, and the selector's contacts drop them again in reverse order through the slowdown, so the car comes down in steps.
  - **Leveling.** Car-top inductor relays (LU, LD) level the car into the floor.
- **Westinghouse, 1960s.** Built for 10 floors, 200–700 ft/min (500 as built), regulated generator drive.
  - **Selector.** Modelled on Savage's US 3,160,232: a self-synchronous motor drives the synchronous carriage in step with the car. The advance carriage leads it by a slowdown distance on a lost-motion coupling.
  - **Stopping.** A pawl relay (UPL, DPL) projects a pawl that catches the floor-stop unit of the floor where the car is to stop. The gap closing between the two carriages brings the speed pattern down smoothly, with no steps.
- **Westinghouse, 1930s.** Built for 8 floors, 100–400 ft/min (300 as built), Ward-Leonard drive.
  - **Selector.** After Eames's US 2,057,480: two carriages hang on the ends of one chain over a sprocket, the up carriage rising as the down carriage falls, their fingers bearing on a bank of segments for every floor (the down bank reads top to bottom). The patent drives the chain continuously from a telemotor; this one is the later notched kind, standing still until the doors are closed and locked: a plate in the hoistway a slowdown distance short of each floor trips an inductor switch on the car top (NU going up, ND going down), and the selector motor (SM) steps both carriages on one floor.
  - **Stopping.** A carriage that finds a call on its floor picks up the stopping relay (Y up, Z down), which opens the notching circuit; at that floor's plate the slowdown inductor (E) drops the car to landing speed, and the leveling inductors bring it in.
  - **No releveling.**
- **Otis, 1910s.** Built for 6 floors, 50–150 ft/min (100 as built), a single-speed induction motor thrown across the line by the reversing switch.
  - **Floor controller.** After Sundh's US 848,405: a chain from the hoisting drum's shaft turns, through a worm, a shaft of narrow drums, one for each floor, half a turn over the whole travel. Each drum has a ring for up travel and one for down, with a brush over each. A call lets its floor's brush down onto the ring, and the reversing switch holds in through the brushes that are down.
  - **Stopping.** Where a ring has an insulated notch, the brush drops in, the holding circuit opens, and the car stops on its brake from full speed. There is no slowdown, no leveling and no releveling: the car stops where the brake puts it, a few centimetres off empty and as much as 20 loaded at its top speed, and its doors open anyway. A short run can't correct that, since the car can't stop within less than its stopping distance. The patents describe single automatic push-button control, one call at a time; here it collects calls like the others.
- **Two-speed AC.** Built for 6 floors, 50–200 ft/min (150 as built), a two-speed induction motor with no MG set.
  - **Selector.** There is no selector machine. Cams in the hoistway work a car-top switch, and a row of floor relays (1FL…) remembers which floor the car is bound for.
  - **Stopping.** The slowdown cam transfers the motor from its fast winding (F) to its slow one (S), and the stop cam sets the brake.
  - **No releveling.** Where the car stops depends on its load and direction, within a few centimetres.

The `−` and `+` beside the Hoistway title (`PgDn` and `PgUp`) build the shaft for 2 to 20 floors; each machine starts with the floors it was built for. The rated speed slider (`.` and `,`) changes the machine's contract speed; slowdown distances, the speed pattern and the governor's tripping speed follow it, and a new speed takes effect once the car is standing. Haughton and Montgomery built relay cars too. I couldn't find enough detail about their selectors to model them faithfully, so they aren't here.

## What all of them do

- **Selective-collective operation.** The car keeps its direction preference (UP, DP) while there are calls ahead. It stops for car calls and for hall calls in its direction, and answers a call the other way only at the far end of its travel. The lantern lights as the car slows, and its direction holds the preference until the doors close, so a car that stopped for an up call leaves going up. A call placed after its floor's slowdown point is passed by, as it was on the real machines, and answered on the way back. A car left between floors finds the nearest landing on its own.
- **Load.** Freight and passengers load the car. The car runs slower loaded up than empty, and stops differently with a heavy load than a light one.
  - Over capacity (the freight goes to 2½ times it), nothing refuses the call: a relay controller has no way to know better. It lifts the brake and tries, and you find out what that costs:
    - The motor draws more current and lifts more slowly. A long overloaded run heats the thermal overload relay (OL) until it trips.
    - A heavy load needs more than twice rated current. The main fuses are time-delay fuses and hold for some seconds, so the car labours a little way up before they blow and the controller goes dead.
    - A load the motor can't lift drags it backwards against its supply. It draws a stall current far above rated and blows the fuses within a second or two.
    - Sent down, a car too heavy for the motor to hold back or the brake to stop runs away. The governor trips, then sets the car safeties on the rails.
    - Standing, the brake's bedded-in shoes hold even the heaviest load, so a stopped car stays where it is.
- **Ropes.** The hoist ropes stretch with the load and with the length of rope below the sheave. Worn ropes stretch more, bounce longer, and with a heavy unbalance creep against the brake.
  - On the two MG cars, a car left off the sill by stretch is releveled (RL) after a moment to settle, with its doors open.
  - On the AC cars, it is left where it is.
- **Two cars and a dispatcher.** With a second car (`G`), a dispatcher relay panel shares out the hall calls:
  - In-service relays (ISA, ISB) say which cars it may use. A car on inspection, stopped, or with its safety string open drops out, and its calls are thrown over to the other car, as in Watson's US 2,284,113.
  - Each hall call is given to one car by an assignment relay (A3U, B5D…), chosen on the time to reach it and the stops on the way, the nearest car in the right direction, as Westinghouse described in 1933. A call stays with its car once given.
  - One car parks at the lobby (PA, PB) and leaves hall calls to the free car. A hall call timer (HT) brings the parked car in too when calls have waited 20 seconds.
  - A car still stops for any hall call in its direction that it passes, assigned to it or not.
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
- **Inspection.** The car-top inspection switch (`I`) cuts out automatic operation, car calls and the doors. The car then moves only while UP or DOWN is held (the arrow keys, or the buttons on the car station), at inspection speed, half the rated speed and never more than 150 ft/min (the 1910s Otis has only one speed, so it runs at its rated speed).
- **Your hands on the relays.** Click a relay to hold its armature in by hand, right-click to wedge it out, as a mechanic does with a screwdriver; click again to let go, or `H` to let go of all of them. The rest of the controller then does whatever those contacts tell it, sensible or not.

- **The position indicator** is wired through the selector, as the real ones were: it lights the floor the selector's carriage is passing, so in a run it reads the floor ahead the car can still stop at. It steps through the floors one at a time and never skips one, however fast the car runs.
- **No load weighing.** These cars have no load-weighing switch: a full car still stops for every hall call in its direction, and an overloaded one is still sent on its way.

Hover any relay to see what it does. The Sequence panel logs every relay as it picks up and drops out.

## Sources

- **Otis.** The tape-driven selector and advancer: Otis wiring diagrams C-985B and C-1015B, and patents US 2,271,998 and US 2,247,955.
- **Westinghouse.** The selsyn selector, advance carriage and pawl: US 3,160,232. The pattern drive and leveling: US 2,414,562 and US 3,902,572.
- **Two-speed AC.** The car's cams, floor relays and stopping accuracy: Nidec MCE's notes on two-speed AC control, and an excerpt from Wiley's *Essentials of Elevatoring*.
- **Otis, 1910s.** The chain-driven drum floor controller, its brushes let down by floor relays and the half turn over the travel: Sundh, US 848,405 (filed 1905). An up and a down stopping contact for each floor, each set on its own: Sundh, US 998,653 (filed 1907), whose controller is a carriage on a screw rather than drums. The separate up and down rings, the notch a stopping distance short of the floor, and the brushes dropping for hall calls the car's way are my reading of the two together.
- **Westinghouse, 1930s.** The two chain-hung carriages, their segments, the stopping relays Y and Z and the slowdown inductor E: Eames, US 2,057,480 (filed 1933). The notching of the chain a floor at a time by car-top inductors and hoistway plates follows one seen in service; the patent itself drives the chain from a telemotor.
- **The stepped slowdown.** Dunn, US 2,271,998: selector switches close the accelerating contactors in turn and open them in reverse on the slowdown.
- **Group dispatching.** Watson, US 2,284,113 (throw-over relays); Glaser, US 3,412,826 (the free and parked cars); Gina Barney's history of lift traffic control (Westinghouse's 1933 nearest-car rule).
- **Governors and safeties.** California Code of Regulations Title 8, §3036, and the governor rules it follows: the switch opens before the jaws, stays open until reset by hand, and slow cars have a minimum tripping speed. Car-top inspection stations: constant-pressure buttons and an inspection speed of at most 150 ft/min.

Distances, speeds and timings are representative, not taken from one installation. The dispatcher's cost rule, the fuse and overload heating curves, and the exact wiring of the inspection and throw-over circuits are my own reconstructions in the spirit of those sources, not copies of a particular controller.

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
| `+` / `−` | More or less freight, 100 kg |
| `W` / `Shift+W` | More or less rope wear |
| `.` / `,` | Rated speed up or down, 25 ft/min |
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
| `?` | Show or hide the shortcuts |
| `Q` | Quit |

The hall buttons, the car station, the relays, the machine room's reset buttons, the sliders and the toggles can be clicked too.

## Build

```sh
bin/build                                 # into build/
bin/test                                  # the tests, offscreen
cmake --install build --prefix ~/.local   # into the app launcher
```

## License

MIT
