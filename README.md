# Relay Lift

![Relay Lift running a duplex of Otis cars](docs/screenshot.png)

A simulation of vintage relay-logic passenger elevators, the kind Otis and Westinghouse installed from the 1940s to the 1960s, along with the two-speed AC car that small builders put into low buildings. Every relay has its own coil, pickup time and dropout time, and the drive, brake, doors and selector react only to relay contacts. You watch the controller sequence a trip one relay at a time, then slow the clock down to see why. You can load the car, wear its ropes, add a second car under group supervision, and listen to the machine room.

## The machines

Pick one with `M` or the Machine list.

- **Otis, 1950s.** 8 floors, 350 ft/min, Ward-Leonard drive.
  - **Selector.** A steel tape from the car turns the selector's sheave and lead screw, which carry the car crosshead past a floor bar for every landing. The advancer carriage, on its own motor (AM), waits at the next floor the car could still stop at. When the crosshead reaches that bar's slowdown contact, the advancer either steps on, or, with a call there and the stopping relay (ST) in, the slowdown relay (SD) picks up.
  - **Drive.** The MG set starts on demand (MG, GR) and runs on for 45 seconds after the last trip. Three dashpot-timed accelerating contactors (1A, 2A, 3A) short out generator field resistance in turn.
  - **Leveling.** Car-top inductor relays (LU, LD) level the car into the floor.
- **Westinghouse, 1960s.** 10 floors, 500 ft/min, regulated generator drive.
  - **Selector.** Modelled on Savage's US 3,160,232: a self-synchronous motor drives the synchronous carriage in step with the car. The advance carriage leads it by a slowdown distance on a lost-motion coupling.
  - **Stopping.** A pawl relay (UPL, DPL) projects a pawl that catches the floor-stop unit of the floor where the car is to stop. The gap closing between the two carriages brings the speed pattern down smoothly, with no steps.
- **Two-speed AC.** 6 floors, 150 ft/min, a two-speed induction motor with no MG set.
  - **Selector.** There is no selector machine. Cams in the hoistway work a car-top switch, and a row of floor relays (1FL…) remembers which floor the car is bound for.
  - **Stopping.** The slowdown cam transfers the motor from its fast winding (F) to its slow one (S), and the stop cam sets the brake.
  - **No releveling.** Where the car stops depends on its load and direction, within a few centimetres.

Haughton and Montgomery built relay cars too. I couldn't find enough detail about their selectors to model them faithfully, so they aren't here.

## What all of them do

- **Selective-collective operation.** The car keeps its direction preference (UP, DP) while there are calls ahead. It stops for car calls and for hall calls in its direction, and answers a call the other way only at the far end of its travel. A call placed after its floor's slowdown point is passed by, as it was on the real machines.
- **Load.** Freight and passengers load the car. The car runs slower loaded up than empty, and stops differently with a heavy load than a light one.
  - Over 80 % full, the load-weighing relay (LW) bypasses hall calls.
  - Over capacity, the overload relay (OL) holds the doors open until someone steps off.
- **Ropes.** The hoist ropes stretch with the load and with the length of rope below the sheave. Worn ropes stretch more, bounce longer, and with a heavy unbalance creep against the brake.
  - On the two MG cars, a car left off the sill by stretch is releveled (RL) after a moment to settle, with its doors open.
  - On the AC car, it is left where it is.
- **Two cars.** With a second car (`G`), the group's supervisory relays share the work:
  - One car parks at the lobby (PA, PB) and leaves hall calls to the free car.
  - A hall-call timer (HT) sends the parked car too when calls have waited too long.
  - Both cars answer to the same hall buttons. `Tab` or a click on a shaft selects which car the panels show.
- **Passengers.** Passengers (`P`) arrive at random, press hall buttons, board, press car buttons and get off.
- **Sound.** The MG set hums, the hoist motor growls, contactors clatter, the brake thumps and the door operator whirs. All of it is synthesized as it happens.
- **Doors and safety.** The car runs only with the gate switch (GS) closed and the hoistway door locks (DL) proved. The car stop switch opens the safety string (SAF) and sets the brake wherever the car is.

Hover any relay to see what it does. The Sequence panel logs every relay as it picks up and drops out.

## Sources

- **Otis.** The tape-driven selector and advancer: Otis wiring diagrams C-985B and C-1015B, and patents US 2,271,998 and US 2,247,955.
- **Westinghouse.** The selsyn selector, advance carriage and pawl: US 3,160,232. The pattern drive and leveling: US 2,414,562 and US 3,902,572.
- **Two-speed AC.** The car's cams, floor relays and stopping accuracy: Nidec MCE's notes on two-speed AC control, and an excerpt from Wiley's *Essentials of Elevatoring*.

Distances, speeds and timings are representative, not taken from one installation.

## Keyboard

| Key | Action |
| :--- | :--- |
| `1`–`9`, `0` | Car call to that floor (`0` is the tenth) |
| `Ctrl+1`–`0` | Up hall call at that floor |
| `Alt+1`–`0` | Down hall call at that floor |
| `T` | A few random calls |
| `P` | Passengers arrive on their own |
| `O` / `C` | Door open / door close button |
| `S` | Car stop switch |
| `+` / `−` | More or less freight, 100 kg |
| `W` / `Shift+W` | More or less rope wear |
| `M` | Next machine |
| `G` | One car or two |
| `Tab` | Select the other car |
| `A` | Sound on or off |
| `Space` | Pause or run the clock |
| `[` / `]` | Slow motion, or faster (0.05× to 4×) |
| `Ctrl+R` | Reset the machine |
| `?` | Show or hide the shortcuts |
| `Q` | Quit |

The hall buttons, the car station, the sliders and the toggles can be clicked too.

## Build

```sh
bin/build                                 # into build/
bin/test                                  # the tests, offscreen
cmake --install build --prefix ~/.local   # into the app launcher
```

## License

MIT
