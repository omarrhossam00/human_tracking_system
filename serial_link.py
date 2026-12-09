import time
import serial


class ArduinoLink:
    """Sends target info to the Arduino Mega as: <locked,err_x,err_y>\n

    locked : 1 if a person is locked, 0 if not (Arduino stops the motors)
    err_x  : target X minus aim point X (pixels, + = person is right)
    err_y  : target Y minus aim point Y (pixels, + = person is below)

    If the Mega is unplugged while running, .ok becomes False and the
    program keeps running (camera stays on) instead of crashing.
    """

    def __init__(self, port, baud=115200, rate_hz=30):
        self.ser = serial.Serial(port, baud, timeout=0, write_timeout=0)
        time.sleep(2)  # the Mega resets when the port opens; wait for it to boot
        self.ser.reset_input_buffer()
        self.min_dt = 1.0 / rate_hz
        self.last_send = 0.0
        self.ok = True

    def send_target(self, locked, err_x=0, err_y=0):
        if not self.ok:
            return
        now = time.time()
        if now - self.last_send < self.min_dt:
            return  # don't flood the Mega's serial buffer
        self.last_send = now

        msg = f"<{int(locked)},{int(err_x)},{int(err_y)}>\n"
        try:
            self.ser.write(msg.encode())
        except serial.SerialTimeoutException:
            pass  # buffer full, skip this one
        except (serial.SerialException, OSError):
            self.ok = False
            print("\nLost connection to the Mega - camera keeps running.")

    def read_lines(self):
        """Return any complete text lines the Mega sent back (non-blocking)."""
        lines = []
        if not self.ok:
            return lines
        try:
            data = self.ser.read(self.ser.in_waiting or 0)
        except (serial.SerialException, OSError):
            self.ok = False
            return lines
        self._rx = getattr(self, "_rx", "") + data.decode(errors="ignore")
        while "\n" in self._rx:
            line, self._rx = self._rx.split("\n", 1)
            if line.strip():
                lines.append(line.strip())
        return lines

    def close(self):
        try:
            if self.ok:
                self.ser.write(b"<0,0,0>\n")
            self.ser.close()
        except Exception:
            pass
