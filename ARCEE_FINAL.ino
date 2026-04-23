// ================================================================
//  ARCEE ROBOT v3.0 — ESP-NOW ONLY
//  Board  : ESP32 DevKit V1 (30-pin)
//  Author : Manav Ahire
// ================================================================
//
//  LED_ESPNOW (GPIO 2):
//    Blinking = Waiting for remote
//    Solid    = Remote connected & sending packets
//
//  Signal watchdog: if no packet for 1500ms → motors stop
//
//  SERVO (GPIO 23): 10° = box closed | 170° = box open
//  MOTORS: L_FWD=32 L_REV=33 R_FWD=27 R_REV=14
//  LIGHTS: Headlights=18 Taillights=19
// ================================================================

#include <esp_now.h>
#include <WiFi.h>
#include <ESP32Servo.h>

// ─── MOTOR PINS (BTS7960) ─────────────────────────────────────
#define L_FWD  32
#define L_REV  33
#define R_FWD  27
#define R_REV  14

// ─── LIGHTING ─────────────────────────────────────────────────
#define HEADLIGHTS  18
#define TAILLIGHTS  19

// ─── STATUS LED ───────────────────────────────────────────────
#define LED_ESPNOW   2    // GPIO 16 missing on this board → using GPIO 2

// ─── SERVO (Chocolate / Payload Box) ──────────────────────────
#define SERVO_PIN   23
#define BOX_CLOSED  10    // degrees
#define BOX_OPEN   170    // degrees
Servo boxServo;

// ─── DATA PACKET (must exactly match remote struct!) ──────────
typedef struct __attribute__((packed)) {
  int8_t  leftMotor;    // -100 to 100
  int8_t  rightMotor;   // -100 to 100
  bool    headlights;
  bool    taillights;
  bool    policeMode;
  bool    boxOpen;
  uint8_t speedLevel;   // 1–5
} ArceePacket;

ArceePacket rxBuf;   // ISR writes here
ArceePacket pkt;     // main loop reads from here

volatile bool      newData        = false;
volatile bool      connected      = false;
volatile uint32_t  lastPacketTime = 0;

// ─── TIMING ───────────────────────────────────────────────────
uint32_t lastStatusBlink = 0;
uint32_t lastPoliceTick  = 0;
bool     statusLedState  = false;
int      policeStep      = 0;

#define SIGNAL_TIMEOUT  1500   // ms without packet → signal lost

// ═══════════════════════════════════════════════════════════════
//  MOTORS
// ═══════════════════════════════════════════════════════════════
void setMotors(int l, int r) {
  l = constrain(l, -255, 255);
  r = constrain(r, -255, 255);
  ledcWrite(L_FWD, l >= 0 ?  l : 0);
  ledcWrite(L_REV, l <  0 ? -l : 0);
  ledcWrite(R_FWD, r >= 0 ?  r : 0);
  ledcWrite(R_REV, r <  0 ? -r : 0);
}

void stopMotors() { setMotors(0, 0); }

// ═══════════════════════════════════════════════════════════════
//  ESP-NOW CALLBACK (ISR — keep short)
// ═══════════════════════════════════════════════════════════════
void onDataRecv(const esp_now_recv_info_t* info,
                const uint8_t* data, int len) {
  if (len == sizeof(ArceePacket)) {
    memcpy(&rxBuf, data, sizeof(ArceePacket));
    newData        = true;
    connected      = true;
    lastPacketTime = millis();
  }
}

// ═══════════════════════════════════════════════════════════════
//  APPLY PACKET
// ═══════════════════════════════════════════════════════════════
void applyPacket() {
  memcpy(&pkt, &rxBuf, sizeof(ArceePacket));

  // Map -100..100 → -255..255 for PWM
  int l = map((int)pkt.leftMotor,  -100, 100, -255, 255);
  int r = map((int)pkt.rightMotor, -100, 100, -255, 255);
  setMotors(l, r);

  // Lights (police mode handles its own pattern)
  if (!pkt.policeMode) {
    digitalWrite(HEADLIGHTS, pkt.headlights ? HIGH : LOW);
    digitalWrite(TAILLIGHTS, pkt.taillights ? HIGH : LOW);
  }

  // Servo
  boxServo.write(pkt.boxOpen ? BOX_OPEN : BOX_CLOSED);
}

// ═══════════════════════════════════════════════════════════════
//  POLICE LIGHT EFFECT (non-blocking)
// ═══════════════════════════════════════════════════════════════
void updatePolice() {
  uint32_t now = millis();
  if (now - lastPoliceTick < 110) return;
  lastPoliceTick = now;

  if (policeStep < 6) {
    digitalWrite(HEADLIGHTS, (policeStep % 2 == 0) ? HIGH : LOW);
    digitalWrite(TAILLIGHTS, LOW);
  } else {
    digitalWrite(HEADLIGHTS, LOW);
    digitalWrite(TAILLIGHTS, (policeStep % 2 == 0) ? HIGH : LOW);
  }
  if (++policeStep >= 12) policeStep = 0;
}

// ═══════════════════════════════════════════════════════════════
//  STATUS LED (non-blocking)
// ═══════════════════════════════════════════════════════════════
void updateStatusLED() {
  if (connected) {
    digitalWrite(LED_ESPNOW, HIGH);   // solid = linked
  } else {
    uint32_t now = millis();
    if (now - lastStatusBlink > 400) {
      lastStatusBlink = now;
      statusLedState  = !statusLedState;
      digitalWrite(LED_ESPNOW, statusLedState);
    }
  }
}

// ═══════════════════════════════════════════════════════════════
//  SIGNAL WATCHDOG
// ═══════════════════════════════════════════════════════════════
void checkSignalLoss() {
  if (!connected) return;
  if (millis() - lastPacketTime > SIGNAL_TIMEOUT) {
    connected = false;
    stopMotors();
    if (!pkt.policeMode) {
      digitalWrite(HEADLIGHTS, LOW);
      digitalWrite(TAILLIGHTS, LOW);
    }
    Serial.println("[ARCEE] Signal lost — motors stopped!");
  }
}

// ═══════════════════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n==============================");
  Serial.println("  ARCEE Robot v3.0 — ESP-NOW");
  Serial.println("==============================");

  // GPIO
  pinMode(HEADLIGHTS,  OUTPUT); digitalWrite(HEADLIGHTS,  LOW);
  pinMode(TAILLIGHTS,  OUTPUT); digitalWrite(TAILLIGHTS,  LOW);
  pinMode(LED_ESPNOW,  OUTPUT); digitalWrite(LED_ESPNOW,  LOW);

  // Boot blink: 3 flashes
  for (int i = 0; i < 3; i++) {
    digitalWrite(LED_ESPNOW, HIGH); delay(120);
    digitalWrite(LED_ESPNOW, LOW);  delay(120);
  }
  Serial.println("[OK] GPIO ready");

  // Servo
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  boxServo.setPeriodHertz(50);
  boxServo.attach(SERVO_PIN, 500, 2400);
  boxServo.write(BOX_CLOSED);
  Serial.println("[OK] Servo ready — box closed");

  // Motors (new LEDC API)
  ledcAttach(L_FWD, 2000, 8);
  ledcAttach(L_REV, 2000, 8);
  ledcAttach(R_FWD, 2000, 8);
  ledcAttach(R_REV, 2000, 8);
  stopMotors();
  Serial.println("[OK] Motors ready");

  // ESP-NOW
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ERROR] ESP-NOW init FAILED!");
    while (true) {
      digitalWrite(LED_ESPNOW, HIGH); delay(80);
      digitalWrite(LED_ESPNOW, LOW);  delay(80);
    }
  }
  esp_now_register_recv_cb(onDataRecv);
  Serial.println("[OK] ESP-NOW ready");
  Serial.println("[ARCEE] Waiting for remote...");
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
    if (!pkt.policeMode) policeStep = 0;
  }

  if (pkt.policeMode && connected) updatePolice();
}
