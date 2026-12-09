# Human-Tracking-System

A camera-based turret that detects and tracks a person with AI (YOLO11 + BoT-SORT), then drives pan and tilt stepper motors and a gear-motor shooter through an Arduino Mega.

Two teams work on it:
- **AI team:** person detection and tracking (`main.py`, `computer vision/tracking/`).
- **Control team:** locking onto one target, serial link, motors and shooter (`turret_control.py`, `serial_link.py`, `target_selector.py`, the Arduino sketches).

## How it works

```
Camera --> YOLO11 + BoT-SORT --> lock one person --> ex, ey (pixels from crosshair)
                                                          |
                                      USB serial  <locked,ex,ey>  ~30 times/s
                                                          v
                          Arduino Mega --> pan stepper, tilt stepper, shooter
```

1. The camera is mounted on the turret and moves with the pan and tilt axes.
2. Python finds people and locks onto one ID (the largest person). It keeps that person until they are lost for 15 frames.
3. Python sends the error `ex = person X - crosshair X`, `ey = person Y - crosshair Y` (positive = right / below).
4. The Mega turns the error into a motor speed: `speed = KP x GEAR_RATIO x error`, with a deadband and a smooth ramp.
5. As the camera turns toward the person, the error shrinks, and the motors stop by themselves.
6. If no message arrives for 300 ms, everything stops.

## Project layout

```
Human-Tracking-System/
├── main.py                       AI team: tracking demo (prints IDs and centers)
├── computer vision/tracking/
│   └── person_tracking.py        AI team: PersonTracker (YOLO11 + BoT-SORT)
├── turret_control.py             RUN THIS: camera window + serial link
├── serial_link.py                USB serial to the Mega
├── target_selector.py            keeps one target locked
├── turret_firmware/              full firmware: pan + tilt + shooter
├── turret_simple/                pan + tilt only
├── turret_shooter/               shooter only (steppers off)
└── turret_test/                  no hardware: prints where the motors WOULD move
```

Each Arduino sketch must be in its own folder with the same name as the `.ino` file. Never put two `.ino` files in one folder, or the IDE will report "redefinition" errors.

## Install

```
pip install ultralytics opencv-python pyserial
```
The first run downloads `yolo11n.pt` automatically. No Arduino library is needed.

## Run

| Goal | Command |
|---|---|
| Camera and AI only | `python turret_control.py` |
| External USB camera | `python turret_control.py --camera 1` |
| With the Mega | `python turret_control.py --camera 1 --port COM5` |
| Mirror the view (display only) | add `--mirror` |
| Camera mounted upside down | add `--rotate180` |

On Windows, find the port in Arduino IDE under Tools > Port. If `python` isn't recognized, use `py`.

Keys in the camera window:
- **SPACE:** start / pause the motors (they always start paused)
- **r:** release the target and pick a new one
- **q:** quit

The window always shows FPS, Mega status, motor status, and the locked target's `ex` and `ey`. If the Mega is unplugged, the camera keeps running.

## Testing step by step

1. **Camera only:** `python turret_control.py`. Check the red box, the line to the crosshair, and that `ex` is positive when you stand on the right.
2. **No hardware:** upload `turret_test`, then run with `--port`. The terminal prints `MEGA> HUMAN | ex=.. PAN RIGHT ...`.
3. **Motors alone:** upload `turret_simple`, close Python, open Serial Monitor (115200, Newline) and send `<1,200,0>`. Pan should turn right. Send it a few times, since each message only lasts 300 ms.
4. **Camera + motors:** run Python with `--port` and press SPACE.
5. **Shooter:** upload `turret_shooter` first (it shoots whenever a person is detected), then `turret_firmware` for the full system. Load no balls for the first test.

Close the Serial Monitor before running Python. Only one program can use the port.

## Wiring

**Pan and tilt: 2x DRV8825**

| DRV8825 pin | Pan | Tilt |
|---|---|---|
| STEP | Mega D5 | Mega D3 |
| DIR | Mega D4 | Mega D2 |
| RST + SLP | Mega 5V | Mega 5V |
| EN, M0, M1, M2, FAULT | not connected (always on, full step) | same |
| GND (logic) | Mega GND | Mega GND |
| VMOT / GND | 12V supply + / - (3A fuse, 100 uF capacitor) | same |
| A1 A2 / B1 B2 | stepper coils | stepper coils |

- Current limit: `I = 2 x Vref` (a 1.0 A motor needs Vref = 0.5 V). Set it before the first run.
- Use a heatsink, and never unplug a motor while its driver is powered.

**Shooter: L298N + DC gear motor**

| L298N | Connect to |
|---|---|
| 12V terminal | 12V supply +, through a 5A fuse |
| GND terminal | 12V supply - and Mega GND |
| 5V terminal | leave empty |
| OUT1 / OUT2 | gear motor |
| IN1 / IN2 | Mega D7 / D8 |
| ENA | Mega D9 (PWM), with the ENA jumper cap removed |

- The L298N has flyback diodes built in.
- It drops about 2 V, and yellow TT gear motors are usually rated 3-6 V, so `SHOOT_PWM` is limited to about 50%.
- **Optional arm switch:** Mega D22 to a switch to GND. Only used when `REQUIRE_ARM_SWITCH = true`.

**All grounds (Mega and every power supply) must be connected together.**

## Settings you will tune

In `turret_firmware.ino` (the same names are in `turret_simple.ino`):

| Setting | Current | Meaning |
|---|---|---|
| `PAN_INVERT`, `TILT_INVERT` | false | Flip if the camera turns away from the person |
| `GEAR_RATIO` | 3.0 | Motor on the small gear, 1:3 |
| `KP` | 0.2 | Steps/s per pixel. Lower it if it overshoots or wobbles |
| `MAX_SPEED` | 300 | Steps/s (full step) |
| `ACCEL` | 1000 | Ramp. Lower it if the motor buzzes |
| `DEADBAND` | 8 | Pixels ignored around the center |
| `SHOOT_PWM` | 130 | Shooter power, 0-255 |
| `FIRE_TOL_PX` | 25 | Fires only within this many pixels of the crosshair |
| `AIM_HOLD_MS` | 300 | Time on target before the first shot |
| `SHOT_MS` / `COOLDOWN_MS` | 300 / 1000 | Shot length and the time between shots |
| `REQUIRE_ARM_SWITCH` | false | Set true once a switch is wired |

In `turret_control.py`: `AIM_OFFSET_X` / `AIM_OFFSET_Y` shift the aim point so shots land on the crosshair, and `MIN_CONF` (0.5) ignores weak detections. If FPS is under ~15, use `PersonTracker(imgsz=320)`.

## Troubleshooting

| Problem | Fix |
|---|---|
| `Could not open COM3` | Wrong port. Check Tools > Port, or run `python -m serial.tools.list_ports` |
| `unrecognized arguments: --mirror` | Old `turret_control.py`. Replace it with the latest |
| Arduino error `redefinition of ...` | Two `.ino` files in one folder. Move one to its own folder |
| Terminal shows `NO HUMAN` | Press SPACE (motors paused), or no person is detected |
| Camera turns away and keeps going | Flip `PAN_INVERT` / `TILT_INVERT`, or lower `KP` |
| Motor buzzes but doesn't turn | Wrong STEP/DIR pins, `MAX_SPEED` too high, or coil wires on the wrong pairs |
| Motor doesn't move at all | Check RST + SLP on 5V, 12V on VMOT, shared GND, and Vref |
| Parking camera has guide lines | Turn them off on the camera, or mask them with `cv2.inpaint` |

## Safety

- Everyone in front of the turret wears eye protection, even though the balls are small (about 5 mm).
- Keep the launch power low and never point the barrel at faces.
- Test with **no balls loaded** first.
- Add a physical arm switch and an emergency stop that cuts motor power. Until then, unplug the 12V supply to stop it.
- Put fuses on the + wires: 3A for the steppers, 5A for the shooter.
- Aim stays on the body center. Never move it to the head or face.

## Notes for the AI team

- `person_tracking.py` uses `botsort.yaml` because the camera moves. ByteTrack assumes a still camera and loses IDs.
- Each tracked person must keep `id`, `bbox`, `center_x`, `center_y` and `conf`. The control code depends on them.
- Don't add `cv2.flip` before tracking. A mirrored image reverses the pan direction.
