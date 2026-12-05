# Relay Lift

![Relay Lift answering calls](docs/screenshot.png)

A simulation of a vintage relay-logic passenger elevator, the kind Otis and Westinghouse installed from the 1940s to the 1960s. It has a Ward-Leonard motor-generator drive, selective-collective call relays, and a mechanical floor selector in the machine room. Every relay has its own coil, pickup time and dropout time, and the drive, brake, doors and selector react only to relay contacts. You watch the controller sequence a trip one relay at a time, then slow the clock down to see why.

## What it models

- **The floor selector.** A steel tape from the car turns a sheave and lead screw, which carry the car crosshead past a floor bar for every landing. The **advancer** carriage, on its own motor (AM), waits at the next floor the car could still stop at. When the crosshead reaches that floor bar's slowdown contact, one of two things happens:
  - With nothing registered there, the advancer steps on to the next bar.
  - With a call there, the stopping relay (ST) is already in, and the slowdown relay (SD) picks up.

  A call placed after its floor's slowdown point is passed by, as it was on the real machines. The car's position indicator is wired through the advancer, so in a run it shows the next floor the car can still stop at, not the floor it is at.
- **Ward-Leonard drive.** The MG set starts on demand, gets up to speed (GR), and runs on for 45 seconds after the last trip. The direction switches (U, D) feed the generator field, and the brake contactor (BK) lifts the brake. Three dashpot-timed accelerating contactors (1A, 2A, 3A) short out field resistance in turn. Field and motor lag give the smooth exponential ride.
- **Leveling.** Once slowing for a stop, the car-top inductor relays (LU, LD) drop the drive to leveling speed inside the leveling zone. The stopping vane drops the direction switch and sets the brake flush with the sill.
- **Selective-collective operation.** The car keeps its direction preference (UP, DP) while there are calls ahead. It stops for car calls and for hall calls in its direction, and answers a call the other way only at the far end of its travel. Each call relay latches when its button is pressed and is released when the car answers.
- **Doors and safety.** The car runs only with the gate switch (GS) closed and the hoistway door locks (DL) proved. The car stop switch opens the safety string (SAF) and sets the brake wherever the car is.

Hover any relay to see what it does. The Sequence panel logs every relay as it picks up and drops out.

## Keyboard

| Key | Action |
| :--- | :--- |
| `1`–`8` | Car call to that floor |
| `Ctrl+1`–`8` | Up hall call at that floor |
| `Alt+1`–`8` | Down hall call at that floor |
| `T` | A few random calls |
| `O` / `C` | Door open / door close button |
| `S` | Car stop switch |
| `Space` | Pause or run the clock |
| `[` / `]` | Slow motion, or faster (0.05× to 4×) |
| `Ctrl+R` | Reset the machine |
| `?` | Show or hide the shortcuts |
| `Q` | Quit |

The hall buttons in the hoistway and the buttons on the car station can be clicked too.

## Build

```sh
bin/build                                 # into build/
bin/test                                  # the tests, offscreen
cmake --install build --prefix ~/.local   # into the app launcher
```

## License

MIT
