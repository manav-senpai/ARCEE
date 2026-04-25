// ================================================================
//  LED PIN TEST — GPIO 21, 22, 23
//  Flash to Airachnid ESP32
//  Watch which physical LED blinks and note its GPIO number
// ================================================================

#define LED_A  21
#define LED_B  22
#define LED_C  23

void blinkPin(int pin, int times, int onMs = 200, int offMs = 150) {
  for (int i = 0; i < times; i++) {
    digitalWrite(pin, HIGH); delay(onMs);
    digitalWrite(pin, LOW);  delay(offMs);
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(LED_A, OUTPUT); digitalWrite(LED_A, LOW);
  pinMode(LED_B, OUTPUT); digitalWrite(LED_B, LOW);
  pinMode(LED_C, OUTPUT); digitalWrite(LED_C, LOW);

  Serial.println("\n==============================");
  Serial.println("  Airachnid LED Pin Test");
  Serial.println("==============================");
  Serial.println("Watch which LED blinks and note the GPIO!\n");
}

void loop() {
  // GPIO 21 — blinks 1x (short pause)
  Serial.println(">>> GPIO 21 blinking... <<<");
  blinkPin(LED_A, 1, 600, 100);
  delay(1200);

  // GPIO 22 — blinks 2x
  Serial.println(">>> GPIO 22 blinking... <<<");
  blinkPin(LED_B, 2, 300, 150);
  delay(1200);

  // GPIO 23 — blinks 3x
  Serial.println(">>> GPIO 23 blinking... <<<");
  blinkPin(LED_C, 3, 200, 120);
  delay(1200);

  // All 3 together — so you can confirm all are wired
  Serial.println(">>> ALL THREE together <<<\n");
  digitalWrite(LED_A, HIGH);
  digitalWrite(LED_B, HIGH);
  digitalWrite(LED_C, HIGH);
  delay(800);
  digitalWrite(LED_A, LOW);
  digitalWrite(LED_B, LOW);
  digitalWrite(LED_C, LOW);

  delay(2000);  // pause before repeat
}
