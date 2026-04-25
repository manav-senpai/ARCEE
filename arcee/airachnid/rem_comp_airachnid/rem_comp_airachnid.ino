// ================================================================
//  AIRACHNID — Remote Compatible Receiver
//  Works with ARCEE's remote (no changes needed on remote side)
//  Board : ESP32 DevKit V1
// ================================================================
//
//  MOTOR DRIVER: Dir+PWM style (NOT BTS7960)
//    Left:  Dir1=14  Dir2=27  PWM=13
//    Right: Dir1=26  Dir2=33  PWM=25
//
//  STATUS LED: GPIO 2 (onboard)
//    Blinking = Waiting for remote
//    Solid    = Receiving packets
//
//  ⚠ If directions seem flipped, swap the Dir1/Dir2 pair or
//    negate the motor value in applyPacket() below.
//
//  PACKET (must match remote exactly):
//    leftMotor  = -100..100
//    rightMotor = -100..100
//    headlights, taillights, policeMode, boxOpen → ignored for now
//    speedLevel → ignored (remote already applies speed to joystick)
// ================================================================

#include <esp_now.h>
#include <WiFi.h>

// ─── MOTOR PINS ───────────────────────────────────────────────
#define L_DIR1  14
#define L_DIR2  27
#define L_PWM   13

#define R_DIR1  26
#define R_DIR2  33
#define R_PWM   25

// ─── STATUS LED ───────────────────────────────────────────────
#define LED_STATUS  2

// ─── PWM SETTINGS ─────────────────────────────────────────────
#define PWM_FREQ   5000
#define PWM_RES    8      // 8-bit: 0-255

// ─── DATA PACKET (must exactly match remote struct!) ──────────
typedef struct __attribute__((packed)) {
  int8_t  leftMotor;
  int8_t  rightMotor;
  bool    headlights;
  bool    taillights;
  bool    policeMode;
  bool    boxOpen;
  uint8_t speedLevel;
} ArceePacket;

ArceePacket rxBuf;
ArceePacket pkt;

volatile bool     newData       = false;
volatile bool     connected     = false;
volatile uint32_t lastPktTime   = 0;

uint32_t lastBlink = 0;
bool     blinkState = false;

#define SIGNAL_TIMEOUT 1500   // ms

// ═══════════════════════════════════════════════════════════════
//  MOTOR CONTROL
// ═══════════════════════════════════════════════════════════════
void setMotor(int dir1Pin, int dir2Pin, int pwmPin, int val) {
  // val: -100 to 100
  val = constrain(val, -100, 100);
  int spd = map(abs(val), 0, 100, 0, 255);

  if (val > 0) {
    digitalWrite(dir1Pin, HIGH);
    digitalWrite(dir2Pin, LOW);
  } else if (val < 0) {
    digitalWrite(dir1Pin, LOW);
    digitalWrite(dir2Pin, HIGH);
  } else {
    digitalWrite(dir1Pin, LOW);
    digitalWrite(dir2Pin, LOW);
  }
  ledcWrite(pwmPin, spd);
}

void stopMotors() {
  setMotor(L_DIR1, L_DIR2, L_PWM, 0);
  setMotor(R_DIR1, R_DIR2, R_PWM, 0);
}

// ═══════════════════════════════════════════════════════════════
//  ESP-NOW CALLBACK (ISR)
// ═══════════════════════════════════════════════════════════════
void onDataRecv(const esp_now_recv_info_t* info,
                const uint8_t* data, int len) {
  if (len == sizeof(ArceePacket)) {
    memcpy(&rxBuf, data, sizeof(ArceePacket));
    newData     = true;
    connected   = true;
    lastPktTime = millis();
  }
}

// ═══════════════════════════════════════════════════════════════
//  APPLY PACKET
// ═══════════════════════════════════════════════════════════════
void applyPacket() {
  memcpy(&pkt, &rxBuf, sizeof(ArceePacket));
  // ⚠ Motors physically cross-wired — swap here to correct
  setMotor(L_DIR1, L_DIR2, L_PWM, (int)pkt.rightMotor);
  setMotor(R_DIR1, R_DIR2, R_PWM, (int)pkt.leftMotor);
  // headlights / taillights / policeMode / boxOpen:
  // → add GPIO assignments here once LED pins are known
}

// ═══════════════════════════════════════════════════════════════
//  STATUS LED (non-blocking)
// ═══════════════════════════════════════════════════════════════
void updateStatusLED() {
  if (connected) {
    digitalWrite(LED_STATUS, HIGH);
  } else {
    uint32_t now = millis();
    if (now - lastBlink > 400) {
      lastBlink  = now;
      blinkState = !blinkState;
      digitalWrite(LED_STATUS, blinkState);
    }
  }
}

// ═══════════════════════════════════════════════════════════════
//  SIGNAL WATCHDOG
// ═══════════════════════════════════════════════════════════════
void checkSignalLoss() {
  if (!connected) return;
  if (millis() - lastPktTime > SIGNAL_TIMEOUT) {
    connected = false;
    stopMotors();
    Serial.println("[AIRACHNID] Signal lost — motors stopped!");
  }
}

// ═══════════════════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("\n==============================");
  Serial.println("  AIRACHNID — Remote Receiver");
  Serial.println("==============================");

  // Status LED
  pinMode(LED_STATUS, OUTPUT);
  digitalWrite(LED_STATUS, LOW);

  // Boot blink: 3 flashes
  for (int i = 0; i < 3; i++) {
    digitalWrite(LED_STATUS, HIGH); delay(120);
    digitalWrite(LED_STATUS, LOW);  delay(120);
  }

  // Motor direction pins
  pinMode(L_DIR1, OUTPUT); pinMode(L_DIR2, OUTPUT);
  pinMode(R_DIR1, OUTPUT); pinMode(R_DIR2, OUTPUT);
  Serial.println("[OK] Motor DIR pins ready");

  // Motor PWM
  ledcAttach(L_PWM, PWM_FREQ, PWM_RES);
  ledcAttach(R_PWM, PWM_FREQ, PWM_RES);
  stopMotors();
  Serial.println("[OK] Motors ready");

  // ESP-NOW
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ERROR] ESP-NOW init FAILED!");
    while (true) {
      digitalWrite(LED_STATUS, HIGH); delay(80);
      digitalWrite(LED_STATUS, LOW);  delay(80);
    }
  }
  esp_now_register_recv_cb(onDataRecv);
  Serial.println("[OK] ESP-NOW ready — waiting for Arcee's remote...");
}

// ═══════════════════════════════════════════════════════════════
//  LOOP
// ═══════════════════════════════════════════════════════════════
void loop() {
  updateStatusLED();
  checkSignalLoss();

  if (newData) {
    newData = false;
    applyPacket();
  }
}
