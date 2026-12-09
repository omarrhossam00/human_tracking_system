/* ===== TURRET COMBINED: pan + tilt FOLLOW and gear-motor SHOOTS, one Mega =====
   Receives <locked,err_x,err_y> from turret_control.py (use --port only).

   PAN  DRV8825: STEP D5, DIR D4        TILT DRV8825: STEP D3, DIR D2
   (RST+SLP to 5V, EN/M0-M2 unconnected, common GND, 100uF on VMOT, set Vref)

   SHOOTER L298N: IN1 D7, IN2 D8, ENA D9 (PWM, remove ENA jumper cap)
   L298N GND and Mega GND common. L298N 5V terminal empty.
*/

// ---------- pins ----------
const int PAN_STEP = 5, PAN_DIR = 4;
const int TILT_STEP = 3, TILT_DIR = 2;
const int SHOOT_IN1 = 7, SHOOT_IN2 = 8, SHOOT_ENA = 9;
const int STATUS_LED = 13;

// ---------- follow settings ----------
const bool  PAN_INVERT  = false;
const bool  TILT_INVERT = false;
const float GEAR_RATIO  = 3.0;
const float KP          = 0.2;     // steps/s per pixel
const int   DEADBAND    = 8;       // pixels
const float MAX_SPEED   = 300;     // steps/s
const float ACCEL       = 1000;    // steps/s^2

// ---------- shoot settings ----------
const bool          CONTINUOUS  = true;  // true = motor runs the whole time red is seen, stops when it's gone
const int           SHOOT_PWM   = 130;   // 0-255 = shot speed/power. Raise slowly (e.g. 160, 190, 220)
const unsigned long AIM_HOLD_MS = 100;   // red must be seen this long before shooting starts
// Only used when CONTINUOUS = false (single shots):
const unsigned long SHOT_MS     = 300;
const unsigned long COOLDOWN_MS = 300;

const unsigned long TIMEOUT_MS = 500;    // no message -> no target

bool locked = false;
int ex = 0, ey = 0;
unsigned long lastMsg = 0;

// ---------- stepper axes ----------
struct Axis { int stepPin, dirPin; unsigned long interval, lastStep; };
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

// ---------- shooter ----------
bool firing = false;
unsigned long shotStart = 0, lastShot = 0, detectedSince = 0;
void shooterOn()  { digitalWrite(SHOOT_IN1, HIGH); digitalWrite(SHOOT_IN2, LOW); analogWrite(SHOOT_ENA, SHOOT_PWM); }
void shooterOff() { analogWrite(SHOOT_ENA, 0); digitalWrite(SHOOT_IN1, LOW); digitalWrite(SHOOT_IN2, LOW); }

void updateShooter(bool detected) {
  unsigned long now = millis();
  if (!detected) detectedSince = now;
  if (CONTINUOUS) {
    if (detected && now - detectedSince >= AIM_HOLD_MS) { if (!firing) { shooterOn(); firing = true; } }
    else if (firing) { shooterOff(); firing = false; }
    return;
  }
  if (firing) {
    if (now - shotStart >= SHOT_MS || !detected) {
      shooterOff();
      firing = false;
      lastShot = now;
    }
  } else if (detected && now - detectedSince >= AIM_HOLD_MS && now - lastShot >= COOLDOWN_MS) {
    shooterOn();
    firing = true;
    shotStart = now;
  }
}

// ---------- serial ----------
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
  pinMode(SHOOT_IN1, OUTPUT); pinMode(SHOOT_IN2, OUTPUT); pinMode(SHOOT_ENA, OUTPUT);
  pinMode(STATUS_LED, OUTPUT);
  shooterOff();
}

void loop() {
  readSerial();

  bool active = locked && (millis() - lastMsg < TIMEOUT_MS);
  digitalWrite(STATUS_LED, active);
  updateShooter(active);

  static unsigned long lastUpdate = 0;
  if (millis() - lastUpdate >= 5) {
    lastUpdate = millis();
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
