#include <Arduino.h>

// --- HARDWARE TUNING ---
#define INDEX_ACTIVE_HIGH true 

enum TubeState {
  STATE_HOMING,          
  STATE_STARTUP_HOLD,    
  STATE_CONSTANT_RUN,    
  STATE_WHEEL_ACCEL,     
  STATE_WHEEL_DECEL,     
  STATE_WHEEL_HOLD       
};

// ==========================================
// GLOBAL CONFIGURATION SECTION
// ==========================================
const int NUM_TUBES = 5;

// Baseline pacing interval per tube (ms)
const unsigned long TUBE_SPEEDS[NUM_TUBES] = {6, 30, 60, 15, 45};

// Startup synchronization hold duration
const unsigned long GLOBAL_PAUSE_DURATION = 2000; 

// ==========================================
// PHYSICS TIMING & TUNING CONSTANTS
// ==========================================
const unsigned long PHYSICS_TICK_MS      = 10;    
const float         PHYSICS_TICK_SEC     = 0.010; 
const float         WHEEL_ACCEL_FORCE    = 190.0; 
const float         WHEEL_FRICTION_MECH  = 10.0;  
const float         WHEEL_FRICTION_AIR   = 0.16;  
const float         WHEEL_STOP_THRESHOLD = 2.5;   
const float         WHEEL_START_KICK     = 5.0;   
const unsigned long WHEEL_HOLD_MS        = 3500;  

struct Dekatron {
  const uint8_t pinG1;
  const uint8_t pinG2;
  const uint8_t pinIndex;
  
  unsigned long baseIntervalMs;
  TubeState state;
  int stepPhase;
  unsigned long lastStepTimeMs;
  unsigned long intervalMs;          
  float velocity;                    
  unsigned long lastPhysicsTimeMs;   

  volatile uint8_t* portG1; uint8_t maskG1;
  volatile uint8_t* portG2; uint8_t maskG2;
  volatile uint8_t* pinRegIndex; uint8_t maskIndex;

  Dekatron(uint8_t g1, uint8_t g2, uint8_t idx) : 
    pinG1(g1), pinG2(g2), pinIndex(idx), baseIntervalMs(50), 
    state(STATE_HOMING), stepPhase(0), lastStepTimeMs(0), intervalMs(50), 
    velocity(0.0), lastPhysicsTimeMs(0),
    portG1(nullptr), maskG1(0), portG2(nullptr), maskG2(0), pinRegIndex(nullptr), maskIndex(0) {}
};

// ==========================================
// CLEAN HARDWARE PIN MAP
// ==========================================
Dekatron tubes[NUM_TUBES] = {
  {6,  7,  5},   // Tube 1 (Physics Wheel)
  {3,  4,  2},   // Tube 2
  {30, 32, 28},  // Tube 3
  {26, 24, 22},  // Tube 4
  {25, 23, 27}   // Tube 5
};

bool globalStartupPauseActive = true;
unsigned long globalPauseStartMs = 0;

inline void executionStep(int i) {
  switch (tubes[i].stepPhase) {
    case 0:
      *(tubes[i].portG1) |= tubes[i].maskG1;
      *(tubes[i].portG2) &= ~tubes[i].maskG2;
      tubes[i].stepPhase = 1;
      break;
    case 1:
      *(tubes[i].portG1) |= tubes[i].maskG1;
      *(tubes[i].portG2) |= tubes[i].maskG2;
      tubes[i].stepPhase = 2;
      break;
    case 2:
      *(tubes[i].portG1) &= ~tubes[i].maskG1;
      *(tubes[i].portG2) |= tubes[i].maskG2;
      tubes[i].stepPhase = 3;
      break;
    case 3:
      *(tubes[i].portG1) &= ~tubes[i].maskG1;
      *(tubes[i].portG2) &= ~tubes[i].maskG2;
      tubes[i].stepPhase = 0;
      break;
  }
}

inline bool isIndexActive(int i) {
  bool active = ((*(tubes[i].pinRegIndex) & tubes[i].maskIndex) != 0);
  #if !INDEX_ACTIVE_HIGH
    active = !active;
  #endif
  return active;
}

void updateTubeState(int i, unsigned long currentMillis) {
  switch (tubes[i].state) {
    case STATE_HOMING:
      if (currentMillis - tubes[i].lastStepTimeMs >= tubes[i].intervalMs) {
        tubes[i].lastStepTimeMs = currentMillis;
        if (tubes[i].stepPhase == 0 && isIndexActive(i)) {
          tubes[i].state = STATE_STARTUP_HOLD;
          return;
        }
        executionStep(i);
      }
      break;

    case STATE_STARTUP_HOLD:
      break;

    case STATE_CONSTANT_RUN:
      if (currentMillis - tubes[i].lastStepTimeMs >= tubes[i].intervalMs) {
        tubes[i].lastStepTimeMs = currentMillis;
        executionStep(i);
      }
      break;

    case STATE_WHEEL_ACCEL:
      if (currentMillis - tubes[i].lastPhysicsTimeMs >= PHYSICS_TICK_MS) {
        tubes[i].lastPhysicsTimeMs = currentMillis;
        
        tubes[i].velocity += WHEEL_ACCEL_FORCE * PHYSICS_TICK_SEC; 

        float maxAllowedVelocity = 1000.0 / tubes[i].baseIntervalMs; 
        if (tubes[i].velocity >= maxAllowedVelocity) {
          tubes[i].velocity = maxAllowedVelocity;
          tubes[i].state = STATE_WHEEL_DECEL; 
        }
        tubes[i].intervalMs = (unsigned long)(1000.0 / tubes[i].velocity);
      }

      if (currentMillis - tubes[i].lastStepTimeMs >= tubes[i].intervalMs) {
        tubes[i].lastStepTimeMs = currentMillis;
        executionStep(i);
      }
      break;

    case STATE_WHEEL_DECEL:
      // Only run the calculations if the wheel hasn't already flagged a stop request
      if (tubes[i].velocity > 0.0) {
        if (currentMillis - tubes[i].lastPhysicsTimeMs >= PHYSICS_TICK_MS) {
          tubes[i].lastPhysicsTimeMs = currentMillis;
          
          float dragDecel = WHEEL_FRICTION_MECH + (WHEEL_FRICTION_AIR * tubes[i].velocity);
          tubes[i].velocity -= dragDecel * PHYSICS_TICK_SEC;

          if (tubes[i].velocity <= WHEEL_STOP_THRESHOLD) {
            tubes[i].velocity = 0.0;
            tubes[i].intervalMs = 150; // Final crawl pacing (150ms per phase) for a smooth stop
          } else {
            tubes[i].intervalMs = (unsigned long)(1000.0 / tubes[i].velocity);
          }
        }
      }

      if (currentMillis - tubes[i].lastStepTimeMs >= tubes[i].intervalMs) {
        tubes[i].lastStepTimeMs = currentMillis;
        executionStep(i);

        // Transition safely ONLY when the full cycle clears and pins are confirmed LOW (Phase 0)
        if (tubes[i].velocity == 0.0 && tubes[i].stepPhase == 0) {
          tubes[i].state = STATE_WHEEL_HOLD;
        }
      }
      break;

    case STATE_WHEEL_HOLD:
      if (currentMillis - tubes[i].lastStepTimeMs >= WHEEL_HOLD_MS) {
        tubes[i].velocity = WHEEL_START_KICK; 
        tubes[i].state = STATE_WHEEL_ACCEL;
        tubes[i].lastPhysicsTimeMs = currentMillis;
        tubes[i].lastStepTimeMs = currentMillis;
      }
      break;
  }
}

void setup() {
  for (int i = 0; i < NUM_TUBES; i++) {
    tubes[i].baseIntervalMs = TUBE_SPEEDS[i];

    pinMode(tubes[i].pinG1, OUTPUT);
    pinMode(tubes[i].pinG2, OUTPUT);
    pinMode(tubes[i].pinIndex, INPUT);
    
    digitalWrite(tubes[i].pinG1, LOW);
    digitalWrite(tubes[i].pinG2, LOW);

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

  for (int i = 0; i < NUM_TUBES; i++) {
    updateTubeState(i, currentMillis);
  }

  if (globalStartupPauseActive) {
    bool readyToRelease = true;
    for (int i = 0; i < NUM_TUBES; i++) {
      if (tubes[i].state == STATE_HOMING) {
        readyToRelease = false;
      }
    }

    if (readyToRelease) {
      if (globalPauseStartMs == 0) {
        globalPauseStartMs = currentMillis;
      }
      
      if (currentMillis - globalPauseStartMs >= GLOBAL_PAUSE_DURATION) {
        globalStartupPauseActive = false;
        
        tubes[0].velocity = WHEEL_START_KICK; 
        tubes[0].state = STATE_WHEEL_ACCEL;
        tubes[0].lastPhysicsTimeMs = currentMillis;
        tubes[0].lastStepTimeMs = currentMillis;

        for (int i = 1; i < NUM_TUBES; i++) {
          tubes[i].state = STATE_CONSTANT_RUN;
          tubes[i].intervalMs = tubes[i].baseIntervalMs; // Fixed running speed hook applied
          tubes[i].lastStepTimeMs = currentMillis;
        }
      }
    }
  }
}