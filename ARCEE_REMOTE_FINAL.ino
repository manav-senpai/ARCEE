// ================================================================
//  ARCEE REMOTE v2.0 — ESP-NOW TRANSMITTER
//  Board  : ESP32 DevKit V1 (30-pin)
//  Author : Manav Ahire
// ================================================================
//
//  BUTTON LAYOUT (4×4 matrix):
//          COL0(19)  COL1(18)  COL2(21)  COL3(4)
//  ROW0(27)   A         D         L         N
//  ROW1(14)   C         G         J         P
//  ROW2( 5)   B         H         K         M
//  ROW3(13)   E         F         I         O
//
//  BUTTON FUNCTIONS:
//    A → Speed down      P → Speed up
//    B → Left  Fwd       E → Left  Rev
//    C → Steer Left      D → Steer Right
//    M → Right Fwd       O → Right Rev
//    L → Steer Left(alt) N → Steer Right(alt)
//    F → Headlights      K → Taillights
//    H → Police LEDs     I → Chocolate Box (servo)
//    G → Cycle Joystick Mode (1→2→3→1)
//    J → Toggle Button Mode  (1↔2)
//
//  JOYSTICK MODES (G cycles):
//    1 = RC     → Right Y = throttle,  Left X = steer
//    2 = Tank   → Left X = left motor, Right X = right motor
//    3 = Single → Right Y = throttle,  Right X = steer
//
//  BUTTON MODES (J cycles):
//    1 = Unified    → All buttons share robot, conflict lock
//    2 = Independent→ Left buttons=left motor, Right=right motor
//
//  JOYSTICK SWITCHES (GPIO 25 & 26):
//    Both → Toggle chocolate box servo (same action)
//
//  LED FEEDBACK:
//    RED   blinks N times = Joystick mode N
//    GREEN blinks N times = Button mode N
//    BLUE  blinks N times = Speed level N (solid at level 5)
//
//  ⚠️  LED_BLUE is on GPIO 2  (NOT GPIO 4 — that's a matrix column!)
// ================================================================

#include <esp_now.h>
#include <WiFi.h>

// ─── BROADCAST MAC ───────────────────────────────────────────
// Using FF:FF:FF:FF:FF:FF so we don't need to know the robot's exact MAC.
// Robot receives from any ESP-NOW sender — perfect for single-robot setups.
uint8_t robotMAC[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// ─── JOYSTICK PINS ────────────────────────────────────────────
#define LX_PIN   32   // Left  stick VRX (ADC1 CH4)
#define LY_PIN   33   // Left  stick VRY (ADC1 CH5)
#define LSW_PIN  25   // Left  stick SW  → toggle box
#define RX_PIN   34   // Right stick VRX (ADC1 CH6)
#define RY_PIN   35   // Right stick VRY (ADC1 CH7)
#define RSW_PIN  26   // Right stick SW  → toggle box

// ─── LED PINS ─────────────────────────────────────────────────
// ⚠️  IMPORTANT: LED_BLUE must be GPIO 2, NOT GPIO 4!
//     GPIO 4 is used as matrix column (buttons M, N, O, P).
//     If you had it wired to GPIO 4, move the wire to GPIO 2.
#define LED_RED    22   // Joystick mode indicator
#define LED_GREEN  23   // Button mode indicator
#define LED_BLUE    2   // Speed level indicator (also built-in LED)

// ─── BUTTON MATRIX ────────────────────────────────────────────
#define NUM_ROWS 4
#define NUM_COLS 4
const int rowPins[NUM_ROWS] = {27, 14,  5, 13};
const int colPins[NUM_COLS] = {19, 18, 21,  4};

// ─── JOYSTICK CALIBRATION ─────────────────────────────────────
#define LX_CENTER  1861
#define LY_CENTER  1918
#define RX_CENTER  1905
#define RY_CENTER  1897
#define DEADZONE    120

// ─── DATA PACKET (must exactly match robot struct!) ────────────
typedef struct __attribute__((packed)) {
  int8_t  leftMotor;    // -100 to 100
  int8_t  rightMotor;   // -100 to 100
  bool    headlights;
  bool    taillights;
  bool    policeMode;
  bool    boxOpen;
  uint8_t speedLevel;   // 1–5
} ArceePacket;

ArceePacket pkt;

// ─── STATE ────────────────────────────────────────────────────
uint8_t joyMode    = 1;   // 1=RC, 2=Tank, 3=Single
uint8_t btnMode    = 1;   // 1=Unified, 2=Independent
uint8_t speedLevel = 2;   // 1=20% 2=40% 3=60% 4=80% 5=100%

bool headOn   = false;
bool tailOn   = false;
bool policeOn = false;
bool boxOpen  = false;

// ─── MATRIX DEBOUNCE STATE ────────────────────────────────────
#define DEBOUNCE_MS 40

bool     btnState [NUM_ROWS][NUM_COLS];   // debounced final state
bool     btnRaw   [NUM_ROWS][NUM_COLS];   // raw reading
bool     btnLast  [NUM_ROWS][NUM_COLS];   // previous state (edge detect)
uint32_t btnTime  [NUM_ROWS][NUM_COLS];   // debounce timer

// ─── JOYSTICK SWITCH STATE ────────────────────────────────────
bool     lswLast = false;
bool     rswLast = false;
uint32_t lswTime = 0;
uint32_t rswTime = 0;
#define  SW_DEBOUNCE 400

// ─── MOTOR CONFLICT LOCK (unified mode) ───────────────────────
bool fwdLocked = false;
bool revLocked = false;

// ═══════════════════════════════════════════════════════════════
//  HELPERS
// ═══════════════════════════════════════════════════════════════

void blinkLED(int pin, int count, int onMs = 110, int offMs = 90) {
  for (int i = 0; i < count; i++) {
    digitalWrite(pin, HIGH);
    delay(onMs);
    digitalWrite(pin, LOW);
    if (i < count - 1) delay(offMs);
  }
}

void showSpeedFeedback() {
  if (speedLevel == 5) {
    // Max speed: stay solid for 800ms
    digitalWrite(LED_BLUE, HIGH);
    delay(800);
    digitalWrite(LED_BLUE, LOW);
  } else {
    blinkLED(LED_BLUE, speedLevel, 110, 90);
  }
}

void showJoyModeFeedback() { blinkLED(LED_RED,   joyMode, 130, 100); }
void showBtnModeFeedback() { blinkLED(LED_GREEN, btnMode,  130, 100); }

// Map joystick raw ADC → -100..100, applying deadzone
int mapAxis(int raw, int center) {
  int d = raw - center;
  if (abs(d) < DEADZONE) return 0;
  int val;
  if (d > 0) val = (int)map(d,  DEADZONE,  4095 - center,  1,  100);
  else       val = (int)map(d, -DEADZONE, -center,         -1, -100);
  return constrain(val, -100, 100);
}

// ═══════════════════════════════════════════════════════════════
//  MATRIX SCAN
//  Drives each row LOW, reads columns, applies debounce.
// ═══════════════════════════════════════════════════════════════
void scanMatrix() {
  uint32_t now = millis();
  for (int r = 0; r < NUM_ROWS; r++) {
    // Drive row LOW
    pinMode(rowPins[r], OUTPUT);
    digitalWrite(rowPins[r], LOW);
    delayMicroseconds(30);    // allow signal to settle

    for (int c = 0; c < NUM_COLS; c++) {
      bool raw = (digitalRead(colPins[c]) == LOW);
      if (raw != btnRaw[r][c]) {
        btnRaw[r][c] = raw;
        btnTime[r][c] = now;    // reset debounce timer
      }
      if (now - btnTime[r][c] >= DEBOUNCE_MS) {
        btnState[r][c] = btnRaw[r][c];
      }
    }

    // Release row back to input
    digitalWrite(rowPins[r], HIGH);
    pinMode(rowPins[r], INPUT_PULLUP);
  }
}

// Rising edge: button just pressed this cycle
bool justPressed(int r, int c) {
  return btnState[r][c] && !btnLast[r][c];
}

// ═══════════════════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n==============================");
  Serial.println("  ARCEE Remote v2.0 Booting");
  Serial.println("==============================");

  // LED setup
  pinMode(LED_RED,   OUTPUT); digitalWrite(LED_RED,   LOW);
  pinMode(LED_GREEN, OUTPUT); digitalWrite(LED_GREEN, LOW);
  pinMode(LED_BLUE,  OUTPUT); digitalWrite(LED_BLUE,  LOW);

  // Boot flash: all 3 on → off
  digitalWrite(LED_RED, HIGH); digitalWrite(LED_GREEN, HIGH); digitalWrite(LED_BLUE, HIGH);
  delay(400);
  digitalWrite(LED_RED, LOW);  digitalWrite(LED_GREEN, LOW);  digitalWrite(LED_BLUE, LOW);
  delay(200);

  // Joystick switches
  pinMode(LSW_PIN, INPUT_PULLUP);
  pinMode(RSW_PIN, INPUT_PULLUP);

  // Matrix: columns = input pullup, rows = input pullup initially
  for (int c = 0; c < NUM_COLS; c++) pinMode(colPins[c], INPUT_PULLUP);
  for (int r = 0; r < NUM_ROWS; r++) pinMode(rowPins[r], INPUT_PULLUP);

  // Clear all matrix state
  memset(btnState, 0, sizeof(btnState));
  memset(btnRaw,   0, sizeof(btnRaw));
  memset(btnLast,  0, sizeof(btnLast));
  memset(btnTime,  0, sizeof(btnTime));

  // ESP-NOW init
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ERROR] ESP-NOW init FAILED!");
    while (true) { blinkLED(LED_RED, 1, 60, 60); }
  }

  // Add broadcast as peer (no specific MAC needed)
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, robotMAC, 6);  // FF:FF:FF:FF:FF:FF
  peer.channel = 0;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println("[ERROR] Failed to add broadcast peer!");
    while (true) { blinkLED(LED_RED, 2, 60, 60); }
  }

  Serial.println("[OK] ESP-NOW ready (broadcast mode)");
  Serial.printf("[OK] JoyMode=%d  BtnMode=%d  Speed=%d%%\n",
                joyMode, btnMode, speedLevel * 20);

  // Startup feedback: blink to show initial modes
  delay(200);
  showJoyModeFeedback();   // 1 RED blink  = mode 1
  delay(300);
  showBtnModeFeedback();   // 1 GREEN blink = mode 1
  delay(300);
  showSpeedFeedback();     // 2 BLUE blinks = level 2 (40%)

  Serial.println("[ARCEE Remote] Online & transmitting!");
}

// ═══════════════════════════════════════════════════════════════
//  LOOP
// ═══════════════════════════════════════════════════════════════
void loop() {
  // Save previous state (for edge detection)
  memcpy(btnLast, btnState, sizeof(btnState));

  // Scan the 4×4 matrix
  scanMatrix();

  uint32_t now = millis();

  // ────────────────────────────────────────────────────────────
  //  JOYSTICK SWITCHES → both toggle chocolate box servo
  // ────────────────────────────────────────────────────────────
  bool lswNow = (digitalRead(LSW_PIN) == LOW);
  if (lswNow && !lswLast && (now - lswTime > SW_DEBOUNCE)) {
    lswTime  = now;
    boxOpen  = !boxOpen;
    // Quick blue blink as confirmation
    digitalWrite(LED_BLUE, HIGH); delay(70); digitalWrite(LED_BLUE, LOW);
    Serial.printf("[Box] %s (LSW)\n", boxOpen ? "OPEN" : "CLOSED");
  }
  lswLast = lswNow;

  bool rswNow = (digitalRead(RSW_PIN) == LOW);
  if (rswNow && !rswLast && (now - rswTime > SW_DEBOUNCE)) {
    rswTime = now;
    boxOpen = !boxOpen;
    digitalWrite(LED_BLUE, HIGH); delay(70); digitalWrite(LED_BLUE, LOW);
    Serial.printf("[Box] %s (RSW)\n", boxOpen ? "OPEN" : "CLOSED");
  }
  rswLast = rswNow;

  // ────────────────────────────────────────────────────────────
  //  G [1][1] → Cycle Joystick Mode  (RED LED blinks)
  // ────────────────────────────────────────────────────────────
  if (justPressed(1, 1)) {
    joyMode = (joyMode % 3) + 1;   // 1→2→3→1
    Serial.printf("[JoyMode] %d\n", joyMode);
    showJoyModeFeedback();
  }

  // ────────────────────────────────────────────────────────────
  //  J [1][2] → Toggle Button Mode  (GREEN LED blinks)
  // ────────────────────────────────────────────────────────────
  if (justPressed(1, 2)) {
    btnMode = (btnMode == 1) ? 2 : 1;
    Serial.printf("[BtnMode] %d\n", btnMode);
    showBtnModeFeedback();
  }

  // ────────────────────────────────────────────────────────────
  //  A [0][0] = Speed Down  |  P [1][3] = Speed Up
  //  BLUE LED blinks = speed level (solid at max)
  // ────────────────────────────────────────────────────────────
  if (justPressed(0, 0) && speedLevel > 1) {
    speedLevel--;
    Serial.printf("[Speed] Level %d = %d%%\n", speedLevel, speedLevel * 20);
    showSpeedFeedback();
  }
  if (justPressed(1, 3) && speedLevel < 5) {
    speedLevel++;
    Serial.printf("[Speed] Level %d = %d%%\n", speedLevel, speedLevel * 20);
    showSpeedFeedback();
  }

  // ────────────────────────────────────────────────────────────
  //  LIGHTS & EFFECTS
  // ────────────────────────────────────────────────────────────
  if (justPressed(3, 1)) { headOn   = !headOn;   Serial.printf("[Head]   %s\n", headOn   ? "ON" : "OFF"); }
  if (justPressed(2, 2)) { tailOn   = !tailOn;   Serial.printf("[Tail]   %s\n", tailOn   ? "ON" : "OFF"); }
  if (justPressed(2, 1)) { policeOn = !policeOn; Serial.printf("[Police] %s\n", policeOn ? "ON" : "OFF"); }

  // ────────────────────────────────────────────────────────────
  //  I [3][2] → Chocolate Box servo (button toggle)
  // ────────────────────────────────────────────────────────────
  if (justPressed(3, 2)) {
    boxOpen = !boxOpen;
    Serial.printf("[Box(I)] %s\n", boxOpen ? "OPEN" : "CLOSED");
  }

  // ────────────────────────────────────────────────────────────
  //  READ JOYSTICK AXES
  // ────────────────────────────────────────────────────────────
  int lx = mapAxis(analogRead(LX_PIN), LX_CENTER);
  int ly = -mapAxis(analogRead(LY_PIN), LY_CENTER);  // negated: joystick mounted rotated
  int rx = mapAxis(analogRead(RX_PIN), RX_CENTER);
  int ry = -mapAxis(analogRead(RY_PIN), RY_CENTER);  // negated: joystick mounted rotated

  // ────────────────────────────────────────────────────────────
  //  JOYSTICK → MOTOR VALUES
  // ────────────────────────────────────────────────────────────
  int joyLeft = 0, joyRight = 0;

  switch (joyMode) {
    case 1:
      // RC MODE: Right Y = throttle, Left X = steer
      // lx signs flipped vs classic: physical motor wiring is mirrored on Arcee
      joyLeft  = constrain(ry + lx, -100, 100);
      joyRight = constrain(ry - lx, -100, 100);
      break;
    case 2:
      // TANK MODE: Left Y = left motor fwd/rev, Right Y = right motor fwd/rev
      joyLeft  = ly;
      joyRight = ry;
      break;
    case 3:
      // DUAL STICK: Either joystick controls the robot — whichever is deflected more wins
      {
        int ll = constrain(ly + lx, -100, 100);
        int lr = constrain(ly - lx, -100, 100);
        int rl = constrain(ry + rx, -100, 100);
        int rr = constrain(ry - rx, -100, 100);
        joyLeft  = (abs(ll) >= abs(rl)) ? ll : rl;
        joyRight = (abs(lr) >= abs(rr)) ? lr : rr;
      }
      break;
  }

  // ────────────────────────────────────────────────────────────
  //  BUTTON → MOTOR VALUES
  // ────────────────────────────────────────────────────────────
  int btnLeft = 0, btnRight = 0;

  // Button state aliases (easier to read)
  bool B  = btnState[2][0];   // Left  Forward
  bool E  = btnState[3][0];   // Left  Reverse
  bool C  = btnState[1][0];   // Steer Left
  bool D  = btnState[0][1];   // Steer Right
  bool M  = btnState[2][3];   // Right Forward
  bool Ob = btnState[3][3];   // Right Reverse   (Ob = O button, avoid macro conflict)
  bool Lb = btnState[0][2];   // Steer Left (alt)
  bool N  = btnState[0][3];   // Steer Right (alt)

  if (btnMode == 1) {
    // ── UNIFIED SAFE MODE ────────────────────────────
    // Both sides share control; fwd/rev conflict is locked.
    bool anyFwd = B || M;
    bool anyRev = E || Ob;
    bool anyL   = C || Lb;
    bool anyR   = D || N;

    // Update conflict lock
    if (anyFwd && !revLocked) { fwdLocked = true;  revLocked = false; }
    if (anyRev && !fwdLocked) { revLocked = true;  fwdLocked = false; }
    if (!anyFwd && !anyRev)   { fwdLocked = false; revLocked = false; }

    int base = 0;
    if (fwdLocked) base =  100;
    if (revLocked) base = -100;

    if      (anyL && !anyR) { btnLeft = base - 65; btnRight = base + 65; }
    else if (anyR && !anyL) { btnLeft = base + 65; btnRight = base - 65; }
    else                    { btnLeft = base;       btnRight = base;      }

  } else {
    // ── INDEPENDENT MOTOR MODE ───────────────────────
    // Left buttons → left motor only
    if      (B)                 btnLeft  =  100;
    else if (E)                 btnLeft  = -100;
    else if (C && !B && !E)     btnLeft  = -100;   // C alone = spin (left motor back)

    // Right buttons → right motor only
    if      (M)                 btnRight =  100;
    else if (Ob)                btnRight = -100;
    else if (N && !M && !Ob)    btnRight = -100;   // N alone = spin (right motor back)
  }

  // ────────────────────────────────────────────────────────────
  //  BLEND JOYSTICK + BUTTONS, THEN APPLY SPEED
  // ────────────────────────────────────────────────────────────
  // Joystick: FULL speed always (push sensitivity = natural speed control)
  // Buttons: scaled by speed level (digital = all-or-nothing, needs limiting)
  int speedPct       = speedLevel * 20;
  int scaledBtnLeft  = (btnLeft  * speedPct) / 100;
  int scaledBtnRight = (btnRight * speedPct) / 100;

  int finalLeft  = constrain(joyLeft  + scaledBtnLeft,  -100, 100);
  int finalRight = constrain(joyRight + scaledBtnRight, -100, 100);

  // ────────────────────────────────────────────────────────────
  //  PACK & SEND via ESP-NOW
  // ────────────────────────────────────────────────────────────
  // ⚠️  Motors are physically crisscross-wired on Arcee — swap here so all modes work correctly
  pkt.leftMotor  = (int8_t)finalRight;
  pkt.rightMotor = (int8_t)finalLeft;
  pkt.headlights = headOn;
  pkt.taillights = tailOn;
  pkt.policeMode = policeOn;
  pkt.boxOpen    = boxOpen;
  pkt.speedLevel = speedLevel;

  esp_now_send(robotMAC, (uint8_t*)&pkt, sizeof(pkt));

  delay(20);   // 50 Hz transmit rate
}
