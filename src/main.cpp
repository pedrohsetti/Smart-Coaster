#include <Arduino.h>

#define buzzerPin 10
#define fsrPin A0
#define buttonPin A2

// =============================================================================
// Smart Coaster
// =============================================================================
// IDLE      : No container on the coaster
// PLACING   : Container just placed, waiting for stability to capture full weight
// MONITORING: Tracking the bottle, detecting drinks and missed reminders
// LIFTED    : Bottle in hand, waiting for return
// REMINDER  : Time to drink! (buzzer active)
// =============================================================================
enum State {
  IDLE,
  PLACING,
  MONITORING,
  LIFTED,
  REMINDER
};

// ---- Thresholds (ADC counts -- calibrate for your FSR) ----
const float containerThreshold  = 30.0;   // Min weight to detect a container
const float absentThreshold   = 10.0;   // Max weight to confirm absence
const float stableRange       = 20.0;   // Max fluctuation to be "stable"
const float drinkThreshold    = 15.0;   // Min consumption (counts) to count as a drink

// ---- Timing (ms) ----
const unsigned long presentDebounce   = 500;               // Confirm container present
const unsigned long absentDebounce    = 1500;              // Confirm container absent
const unsigned long stabilizationTime   = 2000;              // Required weight stability on place/return
const unsigned long reminderInterval    = 5UL * 60UL * 1000UL; // 5 minutes
const unsigned long buzzerDuration      = 1000;              // Buzzer on duration
const unsigned long buzzerRepeatDelay   = 1000;              // Delay between buzzer pulses

// ---- Filter ----
const int filterSize = 10;

// =============================================================================
// Session Data (sent to visualization)
// =============================================================================
struct SessionData {
  unsigned long startTime;      // millis() when container was accepted
  unsigned long endTime;        // millis() when session ended (button press)
  unsigned int  liftCount;      // how many times the bottle was lifted
  float         totalVolume;    // total consumed ADC counts
};

// =============================================================================
// Global State
// =============================================================================
State currentState = IDLE;

// Weight measurements
float currentWeight  = 0;          // Filtered current reading
float beforeWeight = 0;          // Last stable weight before a lift

// Sensor filter
int rawWeight = 0;
int samples[filterSize];
int sampleIndex = 0;
long sampleSum = 0;

// Button (edge-detected, debounced)
bool buttonPressed = false;
unsigned long lastButtonPress = 0;
const unsigned long buttonDebounce = 200;

// Container presence (debounce timestamps)
unsigned long containerArrivedAt = 0;
unsigned long containerLeftAt    = 0;

// Stability tracking
float stableWeight = 0;
unsigned long stableStartTime = 0;

// Buzzer
bool buzzerActive = false;
unsigned long buzzerStartTime = 0;
unsigned long buzzerOffTime   = 0;
bool buzzerPulsing = true;         // true = beep-beep, false = continuous

// Drink tracking
unsigned long lastDrinkTime = 0;

// Session data
SessionData session = {0, 0, 0, 0.0f};

// =============================================================================
// Function Prototypes
// =============================================================================
void updateWeight();
void updateButton();
void updateBuzzer();

bool isStable();
void resetStability();

void setState(State newState);
const char* stateName(State s);

bool isContainerPresent();
bool isContainerAbsent();

void handleIdle();
void handlePlacing();
void handleMonitoring();
void handleLifted();
void handleReminder();

void recordAndResetSession();
void logDrink(float amount);

void activateBuzzer();
void deactivateBuzzer();

void debug();

// =============================================================================
// Setup
// =============================================================================
void setup() {
  Serial.begin(9600);

  pinMode(buzzerPin, OUTPUT);
  pinMode(buttonPin, INPUT_PULLUP);

  // Initialize filter
  int initial = analogRead(fsrPin);
  for (int i = 0; i < filterSize; i++) {
    samples[i] = initial;
    sampleSum += initial;
  }

  currentWeight = initial;
  stableWeight  = initial;
}

// =============================================================================
// Main Loop
// =============================================================================
void loop() {
  updateWeight();
  updateButton();

  switch (currentState) {
    case IDLE:       handleIdle();     break;
    case PLACING:    handlePlacing();  break;
    case MONITORING: handleMonitoring(); break;
    case LIFTED:     handleLifted();   break;
    case REMINDER:   handleReminder(); break;
  }

  updateBuzzer();
  debug();
}

// =============================================================================
// Core Functions
// =============================================================================
void updateWeight() {
  rawWeight = analogRead(fsrPin);

  sampleSum -= samples[sampleIndex];
  samples[sampleIndex] = rawWeight;
  sampleSum += rawWeight;
  sampleIndex = (sampleIndex + 1) % filterSize;

  currentWeight = (float)sampleSum / filterSize;
}

void updateButton() {
  static int lastReading = HIGH;
  int reading = digitalRead(buttonPin);

  // Edge detection: HIGH -> LOW (button pressed, active low with pull-up)
  if (lastReading == HIGH && reading == LOW) {
    if (millis() - lastButtonPress >= buttonDebounce) {
      buttonPressed = true;
      lastButtonPress = millis();
    }
  }

  lastReading = reading;
}

// Pulses the buzzer (beeps every second) while in reminder state
void updateBuzzer() {
  if (!buzzerActive) {
    // Check if we should start a new beep
    if (buzzerPulsing && (millis() - buzzerOffTime >= buzzerRepeatDelay)) {
      digitalWrite(buzzerPin, HIGH);
      buzzerActive = true;
      buzzerStartTime = millis();
    }
    return;
  }

  // Turn off after duration
  if (millis() - buzzerStartTime >= buzzerDuration) {
    digitalWrite(buzzerPin, LOW);
    buzzerActive = false;
    buzzerOffTime = millis();
  }
}

// ---- Stability ----
// Weight must stay within ±stableRange of the current stableWeight for 2 seconds.
// Returns true once the condition has held long enough.
bool isStable() {
  if (abs(currentWeight - stableWeight) > stableRange) {
    stableWeight = currentWeight;
    stableStartTime = millis();
    return false;
  }
  return (millis() - stableStartTime) >= stabilizationTime;
}

void resetStability() {
  stableWeight = currentWeight;
  stableStartTime = millis();
}

// ---- State ----
void setState(State newState) {
  if (newState == currentState) return;

  // State exit actions
  switch (currentState) {
    case REMINDER:
      deactivateBuzzer();
      buzzerPulsing = false;
      break;
    default:
      break;
  }

  currentState = newState;
  String msg = "-> " + String(stateName(currentState));

  // State entry actions
  switch (currentState) {
    case PLACING:
      resetStability();
      msg += " capturing...";
      break;
    case MONITORING:
      break;
    case LIFTED:
      resetStability();
      msg += " prevWeight=" + String(beforeWeight);
      break;
    case REMINDER:
      deactivateBuzzer();
      buzzerPulsing = true;
      break;
    default:
      break;
  }

  Serial.println(msg);
}

// ---- Container detection ----
bool isContainerPresent() {
  return currentWeight > containerThreshold;
}

bool isContainerAbsent() {
  return currentWeight < absentThreshold;
}

// =============================================================================
// State Handlers
// =============================================================================

// 0. IDLE -- Waiting for a container to be placed
void handleIdle() {
  if (isContainerPresent()) {
    if (containerArrivedAt == 0) {
      containerArrivedAt = millis();
    }
    if (millis() - containerArrivedAt >= presentDebounce) {
      setState(PLACING);
      containerArrivedAt = 0;
    }
  } else {
    containerArrivedAt = 0;
  }

  containerLeftAt = 0;
}

// 0.a) PLACING -- Container placed, wait for stability then capture full weight
void handlePlacing() {
  buttonPressed = false;  // ignore button presses while waiting for stability

  // Auto-capture the full weight once weight stabilizes
  if (isStable()) {
    beforeWeight = currentWeight;
    lastDrinkTime   = millis();

    session.startTime  = millis();
    session.liftCount  = 0;
    session.totalVolume = 0.0f;

    Serial.println("Container accepted: fullWeight=" + String(beforeWeight));
    setState(MONITORING);
  }
}

// 1. MONITORING -- Bottle is on coaster, track drinks and reminders
void handleMonitoring() {
  // Keep updating the stable baseline while the bottle is on the coaster
  if (isStable()) {
    beforeWeight = currentWeight;
  }

  // Button ends the session and records data
  if (buttonPressed) {
    buttonPressed = false;
    recordAndResetSession();
    return;
  }

  // Detect lift: bottle lifted off coaster
  if (isContainerAbsent()) {
    // beforeWeight already holds the last stable weight before the drop
    setState(LIFTED);
    return;
  }

  // Reminder: time since last drink
  if (millis() - lastDrinkTime >= reminderInterval) {
    setState(REMINDER);
    return;
  }
}

// 2. LIFTED -- Bottle in hand, wait for return
void handleLifted() {
  // Button ends the session even while bottle is in hand
  if (buttonPressed) {
    buttonPressed = false;
    recordAndResetSession();
    return;
  }

  // Bottle still off coaster
  if (isContainerAbsent()) {
    // Optional: timeout if user is gone too long
    if (containerLeftAt == 0) {
      containerLeftAt = millis();
    }
    if (millis() - containerLeftAt >= 30UL * 1000UL) { // 30s timeout
      Serial.println("Bottle gone too long, session ended");
      recordAndResetSession();
      containerLeftAt = 0;
    }
    return;
  }

  // Bottle returned to coaster
  containerLeftAt = 0;

  // Wait for stability before computing consumption
  if (isStable()) {
    float afterWeight = currentWeight;
    float consumed = beforeWeight - afterWeight;

    if (consumed > drinkThreshold) {
      // Genuine drink detected
      session.liftCount++;
      session.totalVolume += consumed;
      lastDrinkTime = millis();
      logDrink(consumed);
    } else {
      // Returned with same weight (or close enough) -- no drink, keep timer running
      Serial.println("Returned without drinking (" + String(consumed, 1) + ")");
    }

    beforeWeight = afterWeight;
    setState(MONITORING);
  }
}

// REMINDER -- Time to drink!
void handleReminder() {

  activateBuzzer();
  
  // Button ends the session and records data
  if (buttonPressed) {
    buttonPressed = false;
    recordAndResetSession();
    return;
  }

  // Lift bottle to drink -> stop reminder
  if (isContainerAbsent()) {
    setState(LIFTED);
    return;
  }
}

// =============================================================================
// Utilities
// =============================================================================

// Called when the session ends (button press or timeout)
void recordAndResetSession() {
  session.endTime = millis();

  // Print session data to serial (ready for future visualization upload)
  Serial.println("========== SESSION RECORDED ==========");
  Serial.println("  Duration:   " + String((session.endTime - session.startTime) / 1000.0f, 1) + " s");
  Serial.println("  Lift Count: " + String(session.liftCount));
  Serial.println("  Total Vol:  " + String(session.totalVolume, 1) + " counts");
  Serial.println("  Remaining:  " + String(beforeWeight, 1) + " counts");
  Serial.println("======================================");

  // Reset session data
  session = {0, 0, 0, 0.0f};
  beforeWeight = 0;
  buttonPressed = false;

  deactivateBuzzer();
  setState(IDLE);
}

void logDrink(float amount) {
  Serial.print("Drink #");
  Serial.print(session.liftCount);
  Serial.print(": ");
  Serial.print(amount, 1);
  Serial.println(" counts");
}

// These are kept for compatibility but buzzer is pulsed by updateBuzzer()
void activateBuzzer() {}
void deactivateBuzzer() {
  digitalWrite(buzzerPin, LOW);
  buzzerActive = false;
}

const char* stateName(State s) {
  switch (s) {
    case IDLE:       return "IDLE";
    case PLACING:    return "PLACING";
    case MONITORING: return "MONITORING";
    case LIFTED:     return "LIFTED";
    case REMINDER:   return "REMINDER";
    default:         return "UNKNOWN";
  }
}

// ---- Debug output (rate-limited to 2 Hz) ----
void debug() {
  static unsigned long lastDebug = 0;
  if (millis() - lastDebug < 500) return;
  lastDebug = millis();

  Serial.print(stateName(currentState));
  Serial.print(" W=");   Serial.print(currentWeight, 1);
  Serial.print(" Before="); Serial.print(beforeWeight, 1);
  Serial.print(" Lifts="); Serial.print(session.liftCount);
  Serial.println();
}
