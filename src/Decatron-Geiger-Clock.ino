#include <Arduino.h>

// --- HARDWARE CONFIGURATION ---
// Set this to false if your high-voltage interface pulls the Mega pin LOW when homed
#define INDEX_ACTIVE_HIGH true 

enum TubeState { HOMING, PAUSED, RUNNING };

struct Dekatron {
  const uint8_t pinG1;
  const uint8_t pinG2;
  const uint8_t pinIndex;

  TubeState state;
  int stepPhase;
  unsigned long lastStepTimeMs;
  unsigned long intervalMs;     // Adjust speeds per tube here (in milliseconds)

  // High-speed hardware register cache
  volatile uint8_t* portG1; 
  uint8_t maskG1;
  volatile uint8_t* portG2;
  uint8_t maskG2;
  volatile uint8_t* pinRegIndex; 
  uint8_t maskIndex;
};

const int NUM_TUBES = 5;
Dekatron tubes[NUM_TUBES] = {
  // {G1, G2, Index, State, Phase, LastTime, IntervalMs}
  {6,  7,  5,  HOMING, 0, 0, 50},  // Tube 1
  {3,  4,  2,  HOMING, 0, 0, 30},  // Tube 2 (Configured with an alternate speed)
  {30, 32, 28, HOMING, 0, 0, 50},  // Tube 3
  {26, 24, 22, HOMING, 0, 0, 50},  // Tube 4
  {25, 23, 27, HOMING, 0, 0, 40}   // Tube 5
};

// Global control for the visual parking pause
bool systemPaused = false;
unsigned long pauseStartTime = 0;
const unsigned long PAUSE_DURATION_MS = 2000; // Park at zero for 2 seconds

// Blazing fast hardware execution step
inline void executionStep(int i) {
  switch (tubes[i].stepPhase) {
    case 0: // Phase 1: G1 High, G2 Low
      *(tubes[i].portG1) |= tubes[i].maskG1;
      *(tubes[i].portG2) &= ~tubes[i].maskG2;
      tubes[i].stepPhase = 1;
      break;
      
    case 1: // Phase 2: G1 High, G2 High (Overlap)
      *(tubes[i].portG1) |= tubes[i].maskG1;
      *(tubes[i].portG2) |= tubes[i].maskG2;
      tubes[i].stepPhase = 2;
      break;
      
    case 2: // Phase 3: G1 Low, G2 High
      *(tubes[i].portG1) &= ~tubes[i].maskG1;
      *(tubes[i].portG2) |= tubes[i].maskG2;
      tubes[i].stepPhase = 3;
      break;
      
    case 3: // Phase 4: Both Guides Low (Glow rests on Main Cathode)
      *(tubes[i].portG1) &= ~tubes[i].maskG1;
      *(tubes[i].portG2) &= ~tubes[i].maskG2;
      tubes[i].stepPhase = 0;
      break;
  }
}

void setup() {
  for (int i = 0; i < NUM_TUBES; i++) {
    pinMode(tubes[i].pinG1, OUTPUT);
    pinMode(tubes[i].pinG2, OUTPUT);
    pinMode(tubes[i].pinIndex, INPUT);
    
    // Explicitly start with both guides low (resting on main cathode)
    digitalWrite(tubes[i].pinG1, LOW);
    digitalWrite(tubes[i].pinG2, LOW);

    // Map friendly pins to direct fast registers
    tubes[i].portG1   = portOutputRegister(digitalPinToPort(tubes[i].pinG1));
    tubes[i].maskG1   = digitalPinToBitMask(tubes[i].pinG1);
    
    tubes[i].portG2   = portOutputRegister(digitalPinToPort(tubes[i].pinG2));
    tubes[i].maskG2   = digitalPinToBitMask(tubes[i].pinG2);
    
    tubes[i].pinRegIndex = portInputRegister(digitalPinToPort(tubes[i].pinIndex));
    tubes[i].maskIndex   = digitalPinToBitMask(tubes[i].pinIndex);
  }
}

void loop() {
  unsigned long currentMillis = millis();

  // Handle the master pause window once all tubes are parked at zero
  if (systemPaused) {
    if (currentMillis - pauseStartTime >= PAUSE_DURATION_MS) {
      systemPaused = false;
      for (int i = 0; i < NUM_TUBES; i++) {
        tubes[i].state = RUNNING;
        tubes[i].lastStepTimeMs = currentMillis; // Sync start times
      }
    }
    return; // Keep loops frozen and guides low during the pause duration
  }

  bool allTubesHomed = true;

  for (int i = 0; i < NUM_TUBES; i++) {
    if (tubes[i].state == HOMING) {
      allTubesHomed = false; // System cannot enter master pause yet
      
      if (currentMillis - tubes[i].lastStepTimeMs >= tubes[i].intervalMs) {
        tubes[i].lastStepTimeMs = currentMillis;

        // If phase is 0, it means the tube has been safely resting on a main 
        // cathode for a full interval. The gas discharge is perfectly stable now.
        if (tubes[i].stepPhase == 0) {
          bool indexDetected = ((*(tubes[i].pinRegIndex) & tubes[i].maskIndex) != 0);
          
          #if !INDEX_ACTIVE_HIGH
            indexDetected = !indexDetected; // Invert check if hardware is Active-LOW
          #endif

          if (indexDetected) {
            tubes[i].state = PAUSED; // Stop stepping and park
            continue; 
          }
        }
        executionStep(i);
      }
    } 
    else if (tubes[i].state == RUNNING) {
      if (currentMillis - tubes[i].lastStepTimeMs >= tubes[i].intervalMs) {
        tubes[i].lastStepTimeMs = currentMillis;
        executionStep(i);
      }
    }
    // If state is PAUSED, the loop safely bypasses execution, leaving pins LOW
  }

  // Trigger global system pause the exact loop iteration everyone reports home
  if (allTubesHomed && !systemPaused && tubes[0].state == PAUSED) {
    systemPaused = true;
    pauseStartTime = currentMillis;
  }
}