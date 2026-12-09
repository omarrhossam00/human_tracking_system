"""Turret control - run this file.

Camera only (no Mega):   python turret_control.py
With the Mega:           python turret_control.py --port COM3
                         (Linux: --port /dev/ttyACM0)

Keys in the camera window:
  SPACE = start / pause motors (they always start PAUSED)
  r     = release the locked person and pick a new one
  q     = quit
"""
import argparse
import sys
import time
from pathlib import Path

import cv2

sys.path.append(str(Path(__file__).parent / "computer vision" / "tracking"))

from person_tracking import  ObjectTracker  # AI team's file
from serial_link import ArduinoLink
from target_selector import TargetSelector

# ------------------------- settings -------------------------
FRAME_W, FRAME_H = 640, 480
MIN_CONF = 0.25         # ignore detections weaker than this (red-filtered objects score low)

# The barrel isn't exactly on the camera's axis. After test shots,
# shift the aim point (pixels) until balls land on the crosshair.
# + X = aim more right, + Y = aim lower.
AIM_OFFSET_X = 0
AIM_OFFSET_Y = 0
# ------------------------------------------------------------

FONT = cv2.FONT_HERSHEY_SIMPLEX
GREEN, RED, YELLOW, GRAY, WHITE = (0, 200, 0), (0, 0, 255), (0, 220, 255), (180, 180, 180), (255, 255, 255)


def parse_args():
    p = argparse.ArgumentParser(description="Human tracking turret control")
    p.add_argument("--port", help="TURRET Mega (pan/tilt, turret_simple.ino), e.g. COM3. Leave out for camera only.")
    p.add_argument("--shooter-port", help="SHOOTER Mega (turret_shooter.ino), e.g. COM4. Optional second board.")
    p.add_argument("--camera", type=int, default=0, help="camera index (default 0)")
    p.add_argument("--mirror", action="store_true",
                   help="mirror the DISPLAY only (like a parking camera). Motors are not affected.")
    p.add_argument("--rotate180", action="store_true",
                   help="camera is mounted upside down: rotate the image before tracking")
    return p.parse_args()


def draw_status(img, lines):
    y = 25
    for text, color in lines:
        cv2.putText(img, text, (10, y), FONT, 0.6, (0, 0, 0), 4)  # dark outline
        cv2.putText(img, text, (10, y), FONT, 0.6, color, 2)
        y += 26


def main():
    args = parse_args()

    print("Loading AI model...")
    tracker =  ObjectTracker()
    selector = TargetSelector(lost_frames=15)

    def connect(port, name):
        if not port:
            return None
        try:
            print(f"Connecting to {name} on {port}...")
            link = ArduinoLink(port)
            print(f"{name} connected.")
            return link
        except Exception as e:
            print(f"Could not open {port}: {e}")
            return None

    arduino = connect(args.port, "TURRET Mega")           # follows the target
    shooter = connect(args.shooter_port, "SHOOTER Mega")  # shoots when a target is locked

    camera = cv2.VideoCapture(args.camera)
    if not camera.isOpened():
        print("Error: Could not open camera")
        return
    camera.set(cv2.CAP_PROP_FRAME_WIDTH, FRAME_W)
    camera.set(cv2.CAP_PROP_FRAME_HEIGHT, FRAME_H)
    camera.set(cv2.CAP_PROP_BUFFERSIZE, 1)  # newest frame = less lag

    motors_on = False
    fps, t_prev = 0.0, time.time()
    print("Running. SPACE = motors on/off, r = new target, q = quit")

    try:
        while True:
            ret, frame = camera.read()
            if not ret:
                print("Error: Could not read frame")
                break

            # Upside-down mount: rotating 180 BEFORE tracking keeps directions correct.
            if args.rotate180:
                frame = cv2.rotate(frame, cv2.ROTATE_180)
            # Never mirror here (before tracking): it makes the pan turn the wrong way.

            h, w = frame.shape[:2]
            aim_x = w // 2 + AIM_OFFSET_X
            aim_y = h // 2 + AIM_OFFSET_Y

            tracked_frame, persons = tracker.track(frame)
            persons = [p for p in persons if p.get("conf", 1.0) >= MIN_CONF]
            target = selector.select(persons)

            # crosshair = where the turret is pointing
            cv2.drawMarker(tracked_frame, (aim_x, aim_y), RED, cv2.MARKER_CROSS, 30, 2)

            err_x = err_y = 0
            if target:
                err_x = target["center_x"] - aim_x
                err_y = target["center_y"] - aim_y
                x1, y1, x2, y2 = target["bbox"]
                cv2.rectangle(tracked_frame, (x1, y1), (x2, y2), RED, 3)
                cv2.line(tracked_frame, (aim_x, aim_y),
                         (target["center_x"], target["center_y"]), RED, 2)

            # ---- send to the board(s) (only when connected AND motors switched on) ----
            for link in (arduino, shooter):
                if link is not None and link.ok:
                    if motors_on and target:
                        link.send_target(True, err_x, err_y)
                    else:
                        link.send_target(False)

            # ---- print what the boards say back ----
            for name, link in (("TURRET", arduino), ("SHOOTER", shooter)):
                if link is not None and link.ok:
                    for line in link.read_lines():
                        print(f"{name}>", line)

    # ---- on-screen status ----
            now = time.time()
            dt = now - t_prev
            t_prev = now
            if dt > 0:
                fps = 0.9 * fps + 0.1 * (1.0 / dt)

            lines = [(f"FPS {fps:4.1f}", WHITE)]
            if arduino is None and shooter is None:
                lines.append(("MEGA: not connected (camera only)", GRAY))
            for name, link in (("TURRET", arduino), ("SHOOTER", shooter)):
                if link is None:
                    continue
                lines.append((f"{name}: connected", GREEN) if link.ok
                             else (f"{name}: DISCONNECTED", RED))
            if (arduino and arduino.ok) or (shooter and shooter.ok):
                lines.append(("MOTORS: ON  (SPACE = pause)", GREEN) if motors_on
                             else ("MOTORS: PAUSED  (SPACE = start)", YELLOW))
            if target:
                lines.append((f"TARGET ID {target['id']}   ex={err_x}  ey={err_y}", RED))
            else:
                lines.append(("NO TARGET", GRAY))
            # Mirror the picture only for viewing (after tracking, before text so text reads normally)
            if args.mirror:
                tracked_frame = cv2.flip(tracked_frame, 1)
            draw_status(tracked_frame, lines)

            cv2.imshow("Turret Control", tracked_frame)

            key = cv2.waitKey(1) & 0xFF
            if key == ord("q"):
                break
            elif key == ord("r"):
                selector.reset()
            elif key == ord(" "):
                motors_on = not motors_on
    finally:
        for link in (arduino, shooter):
            if link:
                link.close()
        camera.release()
        cv2.destroyAllWindows()


if __name__ == "__main__":
    main()
