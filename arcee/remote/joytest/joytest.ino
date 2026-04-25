// ================================================================
//  JOYTEST.ino — Joystick Axis Calibration for ARCEE Remote
//  Flash this to the REMOTE ESP32
//  Open Serial Monitor at 115200 baud and follow instructions!
//
//  At the end it prints the EXACT lines to paste into remote.ino
// ================================================================

#define LX_PIN     32
#define LY_PIN     33
#define RX_PIN     34
#define RY_PIN     35

#define LX_CENTER  1861
#define LY_CENTER  1918
#define RX_CENTER  1905
#define RY_CENTER  1897

#define COUNTDOWN_MS    3000   // 3 sec to get ready
#define MEASURE_MS      5000   // 5 sec of measuring

// ─── Each test phase ──────────────────────────────────────────
struct TestPhase {
  const char* instruction;
  int         pin;
  int         center;
  const char* axisName;
  const char* direction;
};

TestPhase phases[] = {
  { "Move LEFT  joystick FORWARD  (push away from you)", LY_PIN, LY_CENTER, "LY", "FORWARD"  },
  { "Move LEFT  joystick BACKWARD (pull toward  you)",   LY_PIN, LY_CENTER, "LY", "BACKWARD" },
  { "Move LEFT  joystick LEFT",                          LX_PIN, LX_CENTER, "LX", "LEFT"     },
  { "Move LEFT  joystick RIGHT",                         LX_PIN, LX_CENTER, "LX", "RIGHT"    },
  { "Move RIGHT joystick FORWARD  (push away from you)", RY_PIN, RY_CENTER, "RY", "FORWARD"  },
  { "Move RIGHT joystick BACKWARD (pull toward  you)",   RY_PIN, RY_CENTER, "RY", "BACKWARD" },
  { "Move RIGHT joystick LEFT",                          RX_PIN, RX_CENTER, "RX", "LEFT"     },
  { "Move RIGHT joystick RIGHT",                         RX_PIN, RX_CENTER, "RX", "RIGHT"    },
};

#define NUM_PHASES 8

long  phaseResult[NUM_PHASES];   // average deviation per phase
int   phase          = -1;       // -1 = waiting to start
bool  counting       = true;    // auto-start immediately
bool  measuring      = false;
long  sumDev         = 0;
int   samples        = 0;
unsigned long tPhase = 0;
unsigned long tLastPrint = 0;

// ═══════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println();
  Serial.println("╔══════════════════════════════════════════════╗");
  Serial.println("║   ARCEE Remote — Joystick Calibration Test   ║");
  Serial.println("╚══════════════════════════════════════════════╝");
  Serial.println();
  Serial.println("This will tell us exactly what each joystick");
  Serial.println("axis reads in each direction so we can fix the code.");
  Serial.println();
  Serial.println("RULES:");
  Serial.println("  • Keep joystick CENTERED until the prompt says MOVE");
  Serial.println("  • Push HARD in the direction asked — max deflection");
  Serial.println("  • Hold until it says DONE");
  Serial.println();
  Serial.println("Auto-starting in 5 seconds — CENTER both joysticks!");
  Serial.println("(Do NOT touch them until told to MOVE)");  
  delay(5000);
  startPhase(0);
}

// ═══════════════════════════════════════════════════════════════
void loop() {

  // (auto-start handled in setup — nothing to wait for)

  // ── All phases done ───────────────────────────────────────
  if (phase >= NUM_PHASES) {
    printResults();
    while (true) delay(1000);
  }

  unsigned long now  = millis();
  unsigned long elap = now - tPhase;

  // ── Countdown ─────────────────────────────────────────────
  if (counting) {
    if (elap >= COUNTDOWN_MS) {
      counting  = false;
      measuring = true;
      tPhase    = now;
      sumDev    = 0;
      samples   = 0;
      Serial.printf("\n  ▶ MOVE NOW! Measuring %s for 5 sec...\n",
                    phases[phase].axisName);
    }
    return;
  }

  // ── Measuring ─────────────────────────────────────────────
  if (measuring) {
    if (elap >= MEASURE_MS) {
      // Phase complete
      phaseResult[phase] = (samples > 0) ? sumDev / samples : 0;
      Serial.printf("\n  ✓ %s %s → avg deviation = %+ld  (%s)\n",
                    phases[phase].axisName,
                    phases[phase].direction,
                    phaseResult[phase],
                    phaseResult[phase] > 50  ? "POSITIVE (high ADC)" :
                    phaseResult[phase] < -50 ? "NEGATIVE (low ADC)"  :
                                               "⚠ Very low — re-test?");
      measuring = false;
      phase++;
      if (phase < NUM_PHASES) startPhase(phase);
    } else {
      // Sample current axis
      int raw = analogRead(phases[phase].pin);
      sumDev += (raw - phases[phase].center);
      samples++;

      // Print live reading every 500 ms
      if (now - tLastPrint >= 500) {
        tLastPrint = now;
        int secLeft = ((MEASURE_MS - elap) / 1000) + 1;
        Serial.printf("    [%ds]  raw=%-4d  deviation=%+d\n",
                      secLeft,
                      raw,
                      raw - phases[phase].center);
      }
    }
  }
}

// ═══════════════════════════════════════════════════════════════
void startPhase(int p) {
  phase    = p;
  counting = true;
  tPhase   = millis();
  Serial.println();
  Serial.println("──────────────────────────────────────────────");
  Serial.printf("TEST %d/8:  %s\n", p + 1, phases[p].instruction);
  Serial.println("  CENTER joystick now! Starting in 3 seconds...");
}

// ═══════════════════════════════════════════════════════════════
void printResults() {
  //        phase: 0=LY fwd  1=LY bck  2=LX left  3=LX right
  //               4=RY fwd  5=RY bck  6=RX left  7=RX right

  long lyFwd  = phaseResult[0];
  long lyBck  = phaseResult[1];
  long lxLeft = phaseResult[2];
  long lxRight= phaseResult[3];
  long ryFwd  = phaseResult[4];
  long ryBck  = phaseResult[5];
  long rxLeft = phaseResult[6];
  long rxRight= phaseResult[7];

  Serial.println();
  Serial.println("╔══════════════════════════════════════════════╗");
  Serial.println("║              CALIBRATION RESULTS             ║");
  Serial.println("╚══════════════════════════════════════════════╝");
  Serial.println();

  Serial.println("── RAW DEVIATIONS ──────────────────────────────");
  Serial.printf("LY  forward=%-6ld  backward=%-6ld\n", lyFwd,  lyBck);
  Serial.printf("LX  left=%-6ld    right=%-6ld\n",     lxLeft, lxRight);
  Serial.printf("RY  forward=%-6ld  backward=%-6ld\n", ryFwd,  ryBck);
  Serial.printf("RX  left=%-6ld    right=%-6ld\n",     rxLeft, rxRight);

  // Determine sign flags
  // Convention we want:
  //   Y axes: forward = POSITIVE
  //   X axes: LEFT = NEGATIVE, RIGHT = POSITIVE
  bool negLY = (lyFwd  < 0);
  bool negLX = (lxLeft > 0);   // if left gives positive, needs negate
  bool negRY = (ryFwd  < 0);
  bool negRX = (rxLeft > 0);   // if left gives positive, needs negate

  Serial.println();
  Serial.println("── VERDICT ─────────────────────────────────────");
  Serial.printf("LY: forward=%s → %s\n",
    lyFwd < 0 ? "NEGATIVE" : "POSITIVE",
    negLY ? "NEEDS NEGATE (-)" : "OK as-is");
  Serial.printf("LX: left=%s   → %s\n",
    lxLeft < 0 ? "NEGATIVE (correct)" : "POSITIVE",
    negLX ? "NEEDS NEGATE (-)" : "OK as-is");
  Serial.printf("RY: forward=%s → %s\n",
    ryFwd < 0 ? "NEGATIVE" : "POSITIVE",
    negRY ? "NEEDS NEGATE (-)" : "OK as-is");
  Serial.printf("RX: left=%s   → %s\n",
    rxLeft < 0 ? "NEGATIVE (correct)" : "POSITIVE",
    negRX ? "NEEDS NEGATE (-)" : "OK as-is");

  Serial.println();
  Serial.println("── PASTE THESE 4 LINES INTO remote.ino ─────────");
  Serial.println("   (Replace the existing joystick read section)");
  Serial.println();
  Serial.printf("  int lx = %smapAxis(analogRead(LX_PIN), LX_CENTER);\n", negLX ? "-" : " ");
  Serial.printf("  int ly = %smapAxis(analogRead(LY_PIN), LY_CENTER);\n", negLY ? "-" : " ");
  Serial.printf("  int rx = %smapAxis(analogRead(RX_PIN), RX_CENTER);\n", negRX ? "-" : " ");
  Serial.printf("  int ry = %smapAxis(analogRead(RY_PIN), RY_CENTER);\n", negRY ? "-" : " ");

  Serial.println();
  Serial.println("✓ Done! Copy the 4 lines above into remote.ino and reflash.");
  Serial.println("══════════════════════════════════════════════════");
}
