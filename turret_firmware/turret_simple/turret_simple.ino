/* ========================= WIRING (DRV8825) =========================
   Arduino Mega + 2x DRV8825 (pan, tilt). Full step: M0/M1/M2 NOT connected.
   EN NOT connected (driver is always enabled).

   DRV8825 PIN    PAN driver          TILT driver
   -----------    ----------          -----------
   STEP           Mega D5             Mega D3
   DIR            Mega D4             Mega D2
   RST + SLP      both to Mega 5V     both to Mega 5V
   EN, M0-M2      leave unconnected
   FAULT          leave unconnected
   GND (logic)    Mega GND
   VMOT           motor PSU +  (8.2-45V, 12V typical)
   GND (motor)    motor PSU -
   B2,B1 / A1,A2  stepper coil B / coil A

   CURRENT LIMIT: I = 2 x Vref (1.0 A motor -> Vref 0.5 V). Set it first.
   MUST DO: common GND (Mega + PSU), 100uF cap on VMOT, heatsink,
   never unplug a motor while powered.
   ===================================================================== */

// SIMPLE TEST - no libraries. Pan + tilt only (shooter OFF).
// Works with turret_control.py:  receives <locked,err_x,err_y>
// Serial Monitor test (115200): send <1,100,0> -> pan turns right ~0.3 s

const int PAN_STEP = 5, PAN_DIR = 4;
const int TILT_STEP = 3, TILT_DIR = 2;    // same pins as your working test code

const bool PAN_INVERT  = false;       // flip if pan goes the wrong way
const bool TILT_INVERT = false;       // flip if tilt goes the wrong way

const float GEAR_RATIO = 3.0;     // motor turns 3x per 1 turn of the axis (motor on the small gear)
const float KP = 0.2;                  // steps/s per pixel (lower if it wobbles)
const int   DEADBAND = 8;             // pixels
const float MAX_SPEED = 300;        // steps/s
const float ACCEL = 1000;          // steps/s^2 (smooth start, stops buzzing/stalling)
const unsigned long TIMEOUT_MS = 500; // no message -> stop

bool locked = false;
int ex = 0, ey = 0;
unsigned long lastMsg = 0;

struct Axis {
  int stepPin, dirPin;
  unsigned long interval;   // us between steps, 0 = stopped
  unsigned long lastStep;
};
Axis pan  = {PAN_STEP,  PAN_DIR,  0, 0};
Axis tilt = {TILT_STEP, TILT_DIR, 0, 0};

void setSpeed(Axis &a, float speed, bool invert) {
  if (invert) speed = -speed;
  if (fabs(speed) < 1) { a.interval = 0; return; }
  digitalWrite(a.dirPin, speed > 0 ? HIGH : LOW);
  a.interval = (unsigned long)(1000000.0 / fabs(speed));
}

void runAxis(Axis &a) {
  if (a.interval == 0) return;
  unsigned long now = micros();
  if (now - a.lastStep >= a.interval) {
    a.lastStep = now;
    digitalWrite(a.stepPin, HIGH);
    delayMicroseconds(3);
    digitalWrite(a.stepPin, LOW);
  }
}

float approach(float cur, float target, float maxStep) {
  if (target > cur + maxStep) return cur + maxStep;
  if (target < cur - maxStep) return cur - maxStep;
  return target;
}

float errToSpeed(int err) {
  if (abs(err) <= DEADBAND) return 0;
  return constrain(KP * GEAR_RATIO * err, -MAX_SPEED, MAX_SPEED);
}

void readSerial() {
  static char buf[32];
  static byte idx = 0;
  static bool inMsg = false;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '<') { inMsg = true; idx = 0; }
    else if (inMsg && c == '>') {
      buf[idx] = '\0';
      inMsg = false;
      char *a = strtok(buf, ",");
      char *b = strtok(NULL, ",");
      char *d = strtok(NULL, ",");
      if (a && b && d) {
        locked = atoi(a);
        ex = atoi(b);
        ey = atoi(d);
        lastMsg = millis();
      }
    }
    else if (inMsg && idx < sizeof(buf) - 1) buf[idx++] = c;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PAN_STEP, OUTPUT);  pinMode(PAN_DIR, OUTPUT);
  pinMode(TILT_STEP, OUTPUT); pinMode(TILT_DIR, OUTPUT);
  pinMode(13, OUTPUT);
}

void loop() {
  readSerial();

  // update speeds every 5 ms
  static unsigned long lastUpdate = 0;
  if (millis() - lastUpdate >= 5) {
    lastUpdate = millis();
    bool active = locked && (millis() - lastMsg < TIMEOUT_MS);
    digitalWrite(13, active);
    static float panV = 0, tiltV = 0;
    float stepV = ACCEL * 0.005;
    panV  = approach(panV,  active ? errToSpeed(ex) : 0, stepV);
    tiltV = approach(tiltV, active ? errToSpeed(ey) : 0, stepV);
    setSpeed(pan,  panV,  PAN_INVERT);
    setSpeed(tilt, tiltV, TILT_INVERT);
  }

  runAxis(pan);
  runAxis(tilt);
}