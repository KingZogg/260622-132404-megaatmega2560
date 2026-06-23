#include <Arduino.h>

/*
  Refactored Dekatron Diagnostic Array
  Sequences only the 5 active Dekatron tubes and prints state tracking via Serial.
  Step interval set to 500,000 us (500ms) for deliberate, slow-motion visual tracing.
*/

struct Dekatron {
  uint8_t pinG1;    // Guide 1 Pin
  uint8_t pinG2;    // Guide 2 Pin
  uint8_t pinIndex; // Index / Zero-Cathode Pin
  int currentPos;   // Tracks current estimated pin position (0-29 for a 30-element tube)
};

// Define only your 5 active tubes: {Guide1, Guide2, Index, Initial Position}
const int NUM_TUBES = 5;
Dekatron tubes[NUM_TUBES] = {
  {6,  7,  5,  0}, // Tube 1
  {3,  4,  2,  0}, // Tube 2
  {30, 32, 28, 0}, // Tube 3
  {26, 24, 22, 0}, // Tube 4
  {25, 23, 27, 0}  // Tube 5
};

void setAllGuides(uint8_t g1State, uint8_t g2State);
void printDebugStatus();

// Timing variables (in microseconds)
unsigned long lastStepTime = 0;
const unsigned long STEP_INTERVAL_US = 500000; // 500ms per phase (2000ms full step cycle)
int stepPhase = 0; 

void setup() {
  // Initialize Serial at a high baud rate
  Serial.begin(115200);
  while (!Serial) { ; } 
  Serial.println("--- 5-Active Dekatron Array Initialized ---");

  // Initialize pins for the active tubes
  for (int i = 0; i < NUM_TUBES; i++) {
    pinMode(tubes[i].pinG1, OUTPUT);
    pinMode(tubes[i].pinG2, OUTPUT);
    pinMode(tubes[i].pinIndex, INPUT);
    
    digitalWrite(tubes[i].pinG1, LOW);
    digitalWrite(tubes[i].pinG2, LOW);
  }
}

void loop() {
  unsigned long currentMicros = micros();

  if (currentMicros - lastStepTime >= STEP_INTERVAL_US) {
    lastStepTime = currentMicros;
    
    // 4-Phase Clock Sequence
    switch (stepPhase) {
      case 0: // Phase 1: Pull G1 High
        setAllGuides(HIGH, LOW);
        stepPhase = 1;
        break;
        
      case 1: // Phase 2: Overlap (G1 High, G2 High)
        setAllGuides(HIGH, HIGH);
        stepPhase = 2;
        break;
        
      case 2: // Phase 3: Drop G1 Low, keep G2 High
        setAllGuides(LOW, HIGH);
        stepPhase = 3;
        break;
        
      case 3: // Phase 4: Reset both Low (Glow steps to next Main Cathode)
        setAllGuides(LOW, LOW);
        
        // Advance the virtual tracking step position
        for (int i = 0; i < NUM_TUBES; i++) {
          tubes[i].currentPos = (tubes[i].currentPos + 1) % 30;
        }
        
        // Print out the diagnostic block
        printDebugStatus();
        
        stepPhase = 0;
        break;
    }
  }
}

// Drive pins for all active tubes simultaneously
void setAllGuides(uint8_t g1State, uint8_t g2State) {
  for (int i = 0; i < NUM_TUBES; i++) {
    digitalWrite(tubes[i].pinG1, g1State);
    digitalWrite(tubes[i].pinG2, g2State);
  }
}

// Formatted multi-line block readout for clear terminal reading
void printDebugStatus() {
  Serial.println("\n=== [ CURRENT DEKATRON STATES ] ===");
  for (int i = 0; i < NUM_TUBES; i++) {
    Serial.print("Tube ");
    Serial.print(i + 1);
    Serial.print(" -> G1: Pin ");
    Serial.print(tubes[i].pinG1);
    Serial.print("\t| G2: Pin ");
    Serial.print(tubes[i].pinG2);
    Serial.print("\t| Index: Pin ");
    Serial.print(tubes[i].pinIndex);
    Serial.print("\t| Active State Pos: ");
    Serial.println(tubes[i].currentPos);
  }
}