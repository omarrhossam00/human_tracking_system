# Human Tracking Turret: How to Run

## Folder layout
```
Human-Tracking-System/
├── main.py                         AI team (flip removed)
├── turret_control.py               RUN THIS ONE
├── serial_link.py                  control team
├── target_selector.py              control team
├── computer vision/tracking/
│   └── person_tracking.py          AI team (BoT-SORT, conf, imgsz)
└── turret_firmware/
    ├── turret_simple/turret_simple.ino     pan/tilt FOLLOWS the red object (Mega #1)
    ├── turret_shooter/turret_shooter.ino  SHOOTS when a red object is locked (Mega #2)
    └── turret_combined/turret_combined.ino  follow + shoot on ONE Mega (use this for one board)
```
camera.py and human_detection.py stay as they are (not used by the turret).

## One-time setup
```
pip install ultralytics opencv-python pyserial
```
In Arduino IDE: Library Manager → install **AccelStepper** (Mike McCauley).

## Step 1: Camera only (no Mega)
```
python turret_control.py
```
Check that:
- the window opens, the FPS shows, and it says `MEGA: not connected`
- one person gets a thick red box and a line to the crosshair
- walking right makes `ex` positive; crouching makes `ey` positive
- with 2 people, it stays on the same ID (press `r` to switch)

If FPS is under ~15, change `PersonTracker()` in turret_control.py to `PersonTracker(imgsz=320)`.

## Step 2: Test the Mega alone (no camera)
1. Upload `turret_simple.ino` (Board: Arduino Mega 2560).
2. Open Serial Monitor at 115200 and send `<1,100,0>`.
   Pan should turn RIGHT for about 0.3 s. If it turns left, set `PAN_INVERT = true`.
3. Send `<1,0,100>`. The camera should tilt DOWN. If it doesn't, set `TILT_INVERT = true`.
4. **Close the Serial Monitor** before step 3 (only one program can use the port).

## Step 3: Camera + Mega
```
python turret_control.py --port COM3 --shooter-port COM4   (Windows; Tools → Port in Arduino IDE)
python turret_control.py --port /dev/ttyACM0 --shooter-port /dev/ttyACM1   (Linux)
```
`--port` = the board running turret_simple.ino (follows). `--shooter-port` = the board running
turret_shooter.ino (shoots). Each sketch needs its own board; one board can't run both.
Either option can be left out to test just one.
One board only: upload `turret_combined.ino` and run `python turret_control.py --port COM3` (no `--shooter-port`).
```
```
- Motors start **PAUSED**. The camera window works normally.
- Press **SPACE** to start the motors, and **SPACE** again to pause them.
- If the Mega is unplugged, the screen shows `MEGA: DISCONNECTED` and the camera keeps running.
- The shooter fires only when the **arm switch** is closed AND the target has stayed on the crosshair for 300 ms.
  Test tracking with the arm switch OPEN first.

## Tuning (in the .ino)
- Wobbles or overshoots → lower `KP_PAN` / `KP_TILT`.
- Too slow → raise them a little.
- Jitters when centered → raise `DEADBAND_PX`.
- Balls land off the crosshair → set `AIM_OFFSET_X` / `AIM_OFFSET_Y` in turret_control.py.

## Safety
Everyone in front of it wears eye protection. Keep the launch speed low.
Use a physical arm switch and an e-stop that cut motor power.

---

## Changes for the AI team
1. **person_tracking.py**: `bytetrack.yaml` → `botsort.yaml`. The camera moves with the turret;
   ByteTrack assumes a still camera and loses or swaps IDs. BoT-SORT compensates for camera motion.
2. **person_tracking.py**: added `conf=0.5` (no false targets) and `imgsz` (for speed), and
   each person dict now includes `"conf"`. The `track()` interface is otherwise unchanged.
3. **main.py**: removed `cv2.flip(frame, 1)`. Mirroring reverses left/right, so the pan would turn away.
   Never put a flip inside PersonTracker.
4. Keep the aim point on the body center (torso). Never move it to the head/face.
