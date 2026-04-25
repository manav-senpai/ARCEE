// ================================================================
//  LED CHECK — ARCEE ROBOT
//  Tests GPIO 2 (ESP-NOW LED) and GPIO 12 (WiFi LED)
//  Switch on GPIO 13 cycles through states
//
//  STATE 0: Both OFF
//  STATE 1: GPIO 2  ON  (should glow)
//  STATE 2: GPIO 12 ON  (should glow)
//  STATE 3: BOTH   ON
// ================================================================

#define LED_A      2    // ESP-NOW status LED (was GPIO 16, now GPIO 2)
#define LED_B     12    // WiFi status LED    (was GPIO 17, now GPIO 12)
#define SWITCH    13    // Mode button (same as always)

int state = 0;
bool lastBtn = HIGH;
unsigned long lastDebounce = 0;

void setup() {
  Serial.begin(115200);
  pinMode(LED_A,  OUTPUT);
  pinMode(LED_B,  OUTPUT);
  pinMode(SWITCH, INPUT_PULLUP);

  digitalWrite(LED_A, LOW);
  digitalWrite(LED_B, LOW);

  // Quick startup: both blink 3 times so we know it booted
  for (int i = 0; i < 3; i++) {
    digitalWrite(LED_A, HIGH); digitalWrite(LED_B, HIGH); delay(200);
    digitalWrite(LED_A, LOW);  digitalWrite(LED_B, LOW);  delay(200);
  }

  Serial.println("LED Check Ready.");
  Serial.println("Press switch to cycle states.");
  Serial.println("STATE 0: Both OFF");
}

void loop() {
  bool btn = digitalRead(SWITCH);

  if (btn == LOW && lastBtn == HIGH && millis() - lastDebounce > 50) {
    lastDebounce = millis();
    state++;
    if (state > 3) state = 0;

    switch (state) {
      case 0:
        digitalWrite(LED_A, LOW);  digitalWrite(LED_B, LOW);
        Serial.println("STATE 0: Both OFF");
        break;
      case 1:
        digitalWrite(LED_A, HIGH); digitalWrite(LED_B, LOW);
        Serial.println("STATE 1: GPIO 2 ON  ← does this LED glow?");
        break;
      case 2:
        digitalWrite(LED_A, LOW);  digitalWrite(LED_B, HIGH);
        Serial.println("STATE 2: GPIO 12 ON ← does this LED glow?");
        break;
      case 3:
        digitalWrite(LED_A, HIGH); digitalWrite(LED_B, HIGH);
        Serial.println("STATE 3: BOTH ON    ← both should glow");
        break;
    }
  }

  lastBtn = btn;
}
