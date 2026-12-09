/*
  SHOOTER ONLY TEST - the steppers do NOT run.
  Receives <locked,err_x,err_y> from turret_control.py.
  When a person is detected (locked = 1) the gear motor shoots, then waits
  for the cooldown and shoots again while the person is still detected.

  Python: press SPACE in the camera window ("MOTORS: ON") or nothing is sent.

  WIRING (L298N + gear motor)
    L298N 12V terminal    12V PSU +  (5A fuse on +)
    L298N GND terminal    12V PSU -  AND Mega GND
    L298N 5V terminal     leave empty
    OUT1 / OUT2           gear motor wires
    IN1 -> Mega D7,  IN2 -> Mega D8
    ENA -> Mega D9 (PWM)  -> REMOVE the jumper cap on ENA first
    Swap the motor wires if it spins the wrong way.

  Serial Monitor test (115200, Newline): send <1,0,0> -> shoots once after AIM_HOLD_MS.
  Send it several times, each message only counts for 300 ms.
*/

const int SHOOT_IN1 = 7, SHOOT_IN2 = 8, SHOOT_ENA = 9;
const int STATUS_LED = 13;

const bool          CONTINUOUS  = true;  // true = runs the whole time red is seen
const int           SHOOT_PWM   = 130;   // 0-255 (130 = ~50% power). Raise slowly.
const unsigned long AIM_HOLD_MS = 100;   // must be detected this long before shooting starts
const unsigned long SHOT_MS     = 300;   // (single-shot mode) motor runs this long per shot
const unsigned long COOLDOWN_MS = 300;   // (single-shot mode) minimum time between shots
const unsigned long TIMEOUT_MS  = 500;   // no message -> treated as "no person"

bool locked = false;
unsigned long lastMsg = 0;

bool firing = false;
unsigned long shotStart = 0, lastShot = 0, detectedSince = 0;

void shooterOn()  { digitalWrite(SHOOT_IN1, HIGH); digitalWrite(SHOOT_IN2, LOW); analogWrite(SHOOT_ENA, SHOOT_PWM); }
void shooterOff() { analogWrite(SHOOT_ENA, 0); digitalWrite(SHOOT_IN1, LOW); digitalWrite(SHOOT_IN2, LOW); }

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
        lastMsg = millis();
      }
    }
    else if (inMsg && idx < sizeof(buf) - 1) buf[idx++] = c;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(SHOOT_IN1, OUTPUT); pinMode(SHOOT_IN2, OUTPUT); pinMode(SHOOT_ENA, OUTPUT);
  pinMode(STATUS_LED, OUTPUT);
  shooterOff();
}

void loop() {
  readSerial();
  unsigned long now = millis();

  bool detected = locked && (now - lastMsg < TIMEOUT_MS);
  digitalWrite(STATUS_LED, detected);
  if (!detected) detectedSince = now;      // resets the hold timer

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
  } else if (detected &&
             now - detectedSince >= AIM_HOLD_MS &&
             now - lastShot >= COOLDOWN_MS) {
    shooterOn();
    firing = true;
    shotStart = now;
  }
}
