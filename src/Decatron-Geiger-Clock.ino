#include <Arduino.h>

/*
  Multi-Dekatron Array with Homing Routine
  - Automatically homes and parks each tube at its index pin on startup.
  - Switches to synchronized rotation once homing is complete.
  - Timing managed entirely in milliseconds.
*/

struct Dekatron {
  uint8_t pinG1;    // Guide 1 Pin
  uint8_t pinG2;    // Guide 2 Pin
  uint8_t pinIndex; // Index / Zero-Cathode Pin
};

// Define your 5 active tubes: {Guide1, Guide2, Index}
const int NUM_TUBES = 5;
Dekatron tubes[NUM_TUBES] = {
  {6,  7,  5},  // Tube 1
  {3,  4,  2},  // Tube 2
  {30, 32, 28}, // Tube 3
  {26, 24, 22}, // Tube 4
  {25, 23, 27}  // Tube 5
};

// Timing configurations (in milliseconds)
unsigned long lastStepTime = 0;
const unsigned long STEP_INTERVAL_MS = 50; // 50ms per phase (200ms per full step)
int stepPhase = 0; 

// Helper function to step a specific tube through the 4-phase sequence
void stepSingleTube(int tubeIndex, int phase) {
  switch (phase) {
    case 0: // Phase 1: G1 High, G2 Low
      digitalWrite(tubes[tubeIndex].pinG1, HIGH);
      digitalWrite(tubes[tubeIndex].pinG2, LOW);
      break;
    case 1: // Phase 2: G1 High, G2 High (Overlap)
      digitalWrite(tubes[tubeIndex].pinG1, HIGH);
      digitalWrite(tubes[tubeIndex].pinG2, HIGH);
      break;
    case 2: // Phase 3: G1 Low, G2 High
      digitalWrite(tubes[tubeIndex].pinG1, LOW);
      digitalWrite(tubes[tubeIndex].pinG2, HIGH);
      break;
    case 3: // Phase 4: G1 Low, G2 Low (Hand off to Main Cathode)
      digitalWrite(tubes[tubeIndex].pinG1, LOW);
      digitalWrite(tubes[tubeIndex].pinG2, LOW);
      break;
  }
}

// Drive pins for all tubes simultaneously during normal loop execution
void setAllGuides(uint8_t g1State, uint8_t g2State) {
  for (int i = 0; i < NUM_TUBES; i++) {
    digitalWrite(tubes[i].pinG1, g1State);
    digitalWrite(tubes[i].pinG2, g2State);
  }
}

// Blocks execution until a specific tube finds its home index pin
void homeTube(int tubeIndex) {
  int homePhase = 0;
  
  // Keep stepping until the index pin reads HIGH (assuming active-high index signal)
  // We check the index pin only when homePhase returns to 0 (resting on a main cathode)
  while (digitalRead(tubes[tubeIndex].pinIndex) == LOW || homePhase != 0) {
    stepSingleTube(tubeIndex, homePhase);
    delay(STEP_INTERVAL_MS);
    
    homePhase = (homePhase + 1) % 4;
  }
  
  // Ensure guides are fully idle and parked for this tube
  digitalWrite(tubes[tubeIndex].pinG1, LOW);
  digitalWrite(tubes[tubeIndex].pinG2, LOW);
}

void setup() {
  // Initialize hardware pins
  for (int i = 0; i < NUM_TUBES; i++) {
    pinMode(tubes[i].pinG1, OUTPUT);
    pinMode(tubes[i].pinG2, OUTPUT);
    pinMode(tubes[i].pinIndex, INPUT);
    
    digitalWrite(tubes[i].pinG1, LOW);
    digitalWrite(tubes[i].pinG2, LOW);
  }

  // Sequentially home and park every tube before entering the main loop
  for (int i = 0; i < NUM_TUBES; i++) {
    homeTube(i);
  }
  
  // Small delay after homing all tubes to visually confirm they are parked at zero
  delay(1000); 
}

void loop() {
  unsigned long currentMillis = millis();

  if (currentMillis - lastStepTime >= STEP_INTERVAL_MS) {
    lastStepTime = currentMillis;
    
    // Synchronized 4-Phase Clock Sequence
    switch (stepPhase) {
      case 0:
        setAllGuides(HIGH, LOW);
        stepPhase = 1;
        break;
        
      case 1:
        setAllGuides(HIGH, HIGH);
        stepPhase = 2;
        break;
        
      case 2:
        setAllGuides(LOW, HIGH);
        stepPhase = 3;
        break;
        
      case 3:
        setAllGuides(LOW, LOW);
        stepPhase = 0;
        break;
    }
  }
}