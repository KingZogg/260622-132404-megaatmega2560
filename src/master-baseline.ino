// =================================================================================
// DEKATRON DISPLAY CONTROLLER - MASTER DYNAMIC PLAYLIST ROUTING ENGINE
// =================================================================================
#include <Arduino.h>
#include <math.h> 

// =================================================================================
// [OPTIMIZATION] CENTRALIZED FAST MATH HELPERS & LOOKUP TABLES
// =================================================================================
inline float normalizePosition(float pos) {
    if (pos < 0.0f)  { pos += 30.0f; if (pos < 0.0f) pos = 0.0f; }
    if (pos >= 30.0f) { pos -= 30.0f; if (pos >= 30.0f) pos = 0.0f; }
    return pos;
}

// Pre-computed Sine lookup table scaled by 15.0 for the 30 discrete Dekatron positions
const float staticSineLUT[30] = {
    0.00, 3.12, 6.02, 8.52, 10.49, 11.83, 12.49, 12.45, 11.73, 10.33,
    8.31, 5.77, 2.85, -0.27, -3.38, -6.26, -8.72, -10.63, -11.92, -12.51,
    -12.41, -11.62, -10.17, -8.10, -5.52, -2.57, 0.55, 3.64, 6.49, 8.91
};

// =================================================================================
// VISUAL EFFECTS & GLOW STYLES ENUMS
// =================================================================================
enum PhysicsEffect { 
    WHEEL_OF_FORTUNE, 
    PENDULUM,         
    PREDATOR_PREY,    
    POV_FILL,         
    LINE_ROTATE,      
    LINE_GROWTH,      
    SYMMETRIC_EXPAND, 
    PIN_SWEEP         // Continuous multi-pin sequential block rotation
};

enum GlowStyle { 
    BOUNCE,        // Sharp Bouncing Sweep (Self-Herding)
    RADAR,         // Constant Radar Circle 
    Mr_SPIKEY      // True Constellation Mode
};

enum SystemState { HOMING, RUNNING };

// =================================================================================
// TOKEN TRANSLATION ENGINE: PLAYLIST MATRIX SWITCHES & SENTINELS
// =================================================================================
const int on = 1;
const int off = 0;
const int cw = 0;     
const int ccw = 1;  
const int rnd = -1;       
const int rnd_bool = -3;  
const int fflop = -4;     

// --- SHORT-CODE ALIASES FOR THE EFFECTS MATRIX ---
const PhysicsEffect PF = POV_FILL;
const PhysicsEffect LR = LINE_ROTATE;
const PhysicsEffect LG = LINE_GROWTH;
const PhysicsEffect SX = SYMMETRIC_EXPAND; 
const PhysicsEffect PS = PIN_SWEEP;
const PhysicsEffect WF = WHEEL_OF_FORTUNE;
const PhysicsEffect PD = PENDULUM;
const PhysicsEffect PP = PREDATOR_PREY;

// =================================================================================
// GLOBAL CONFIGURATION FOR ALL RANDOM ENGINE ODDS & BOUNDS
// =================================================================================
const int RND_LEN_MIN = 4;           
const int RND_LEN_MAX = 25;          
const int DIR_FLIP_CHANCE_PCT = 40;  
const int GROWTH_STEP_VAL = 1;       

// --- MASTER MODE CONFIGURATION TOGGLE ---
const bool TESTING_MODE = false;  

// --- USER VISUAL EMULATION CONFIGURATION TOGGLES & SPEED VARIABLES ---
const bool CLOCKWISE_UNFILL_MODE = true; 
const byte INDEX_ACTIVE_STATE = HIGH; 
const bool USE_FLYWHEEL = true;
const bool ENABLE_AUTO_REWIND = true;

// --- GLOBAL MASTER DEFAULT TIMINGS (Used if Individual Toggles are OFF) ---
const unsigned int STEP_REST_PAUSE_MS = 800;     
const unsigned int GLOBAL_FRAME_RATE_MS = 40;    
const unsigned int GLOBAL_REFRESH_RATE_US = 400; 
const unsigned int GLOBAL_HYPER_REFRESH_US = 40;     
const float PHYSICS_START_SPEED = 60.0;

SystemState systemState = HOMING;

const int TOTAL_ACTIVE_DEKS = 5;
int functionalMap[TOTAL_ACTIVE_DEKS] = { 3, 4, 5, 6, 7 };

// --- MATRIX SEQUENCER CONFIGURATION STRUCT ---
struct StepConfig {
    int active[TOTAL_ACTIVE_DEKS];              
    int reversed[TOTAL_ACTIVE_DEKS];            
    int lineLength[TOTAL_ACTIVE_DEKS]; 
    int useIndividualRefresh;                  
    unsigned int tubeRefreshRates[TOTAL_ACTIVE_DEKS]; 
    int useIndividualFrame;                     
    unsigned int tubeFrameRates[TOTAL_ACTIVE_DEKS]; 
    int useIndividualCycles;                    
    int tubeCycles[TOTAL_ACTIVE_DEKS];          
    PhysicsEffect effect[TOTAL_ACTIVE_DEKS];  
    GlowStyle glowStyle;               
    int cycles;                        
    unsigned long idleDuration;        
};

// =================================================================================
// 👑 GLOBAL PLAYLIST ROUTING MATRIX
// =================================================================================
const int TOTAL_STEPS_NORMAL = 12; 
const int executionOrder[] = { 9 }; 

// =================================================================================
// PLAYLIST ALTERNATIVE A: NORMAL AESTHETIC DISPLAY MODE (MIXED EFFECTS CAPABLE)
// =================================================================================
StepConfig sequenceNormal[TOTAL_STEPS_NORMAL] = {
    // ACTIVE STATUS                ROTATION DIRECTION                                   LINE LENGTHS         REF?    REFRESH RATES              FRM?    FRAME RATES                 CYC?    TUBE CYCLES        EFFECTS PER TUBE CHOSEN MATRIX MAP    STYLE      CYC      IDLE
    { { on,   on,  on,  on,  on },   {fflop,   fflop,  fflop,    fflop,   fflop    }, {  15, 15, 15, 15, 15 }, off,  { 400, 400, 400, 400, 400 }, off,  {   5,  10,  15,  25,   5 }, off,  { 0, 0, 0, 0, 0 },   { LR, PF, PF, PF, PF },                BOUNCE,    10,      0 }, // Row 1
    {  { on,  on,  on,  on,  on },   { cw,      ccw,      cw,      ccw,    cw      }, {  20, 20, 20, 20, 20 }, off,  { 400, 400, 400, 400, 400 }, off,  {  40,  40,  40,  40,  40 }, off,  { 0, 0, 0, 0, 0 },   { LR, LR, LR, LR, LR },                BOUNCE,    10,      0 }, // Row 2
    {  { on,  on,  on,  on,  on },   { cw,      cw,      cw,      cw,      cw      }, {  0,  0,  8,  0,  0 }, off,  { 400, 400, 400, 400, 400 }, off,  {  40,  40,  40,  40,  40 }, off,  { 0, 0, 0, 0, 0 },   { PF, PF, PF, PF, PF },                 BOUNCE,    10,      0 }, // Row 3
    {  { on,  on,  on,  on,  on },   { cw,      cw,      cw,      cw,      cw      }, {  0,  0,  0, 15,  0 }, off,  { 400, 400, 400, 400, 400 }, off,  {  40,  40,  40,  40,  40 }, off,  { 0, 0, 0, 0, 0 },   { LR, LR, LR, LR, LR },                 BOUNCE,    10,      0 }, // Row 4
    {  { on,  on,  on,  on,  on },   { cw,      cw,      cw,      cw,      cw      }, { 12, 12, 12, 12, 12 }, off,  { 400, 400, 400, 400, 400 }, off,  {  40,  40,  40,  40,  40 }, off,  { 0, 0, 0, 0, 0 },   { LR, LR, LR, LR, LR },                 RADAR,     10,      0 }, // Row 5
    {  { on,  on,  on,  on,  on },   { rnd,     rnd,     rnd,     rnd,     rnd     }, {  9, 15, 12, 18, 24 }, on,   { 1500,2500,1800,3000,3500}, on,   {  15, 120,  45,  60,  80 }, on,   { 15, 5,20, 8, 12},  { LR, LR, LR, LR, LR },                 Mr_SPIKEY, 10,      0 }, // Row 6
    {  { on,  on,  on,  on,  on },   { cw,      ccw,     cw,      ccw,     cw      }, { 16, 16, 16, 16, 16 }, off,  { 400, 400, 400, 400, 400 }, on,   {  20,  40,  40,  40,  10 }, off,  { 0, 0, 0, 0, 0 },   { PF, PF, PF, PF, PF },                 BOUNCE,   100,      0 }, // Row 7
    {  { on,  on,  on,  on,  on },   { cw,      cw,      cw,      cw,      cw      }, { 15, 20, 30, 12,  8 }, off,  { 400, 400, 400, 400, 400 }, on,   {  40,  30,  20,  50,  60 }, off,  { 0, 0, 0, 0, 0 },   { LG, LG, LG, LG, LG },                 BOUNCE,    15,      0 }, // Row 8
    
    // ROW 9: Custom 2-pin SWEEP running at 500ms intervals for 8000ms duration (Using robust BOUNCE engine)
    {  { on,  on,  on,  on,  on },   { ccw,      cw,      cw,      cw,      ccw      }, {  1,  2,  3,  4,  5 }, off,  { 400, 400, 400, 400, 400 }, on,   { 40, 50, 100, 150, 200 }, off,  { 0, 0, 0, 0, 0 },   { PS, PS, PS, PS, PS },             BOUNCE,     0,  30000 }, // Row 9
   
    {  { on,  on,  on,  on,  on },   { cw,      cw,      cw,      cw,      cw      }, {  0,  0,  0,  0,  0  }, off,  { 400, 400, 400, 400, 400 }, off,  {  40,  40,  40,  40,  40    }, off,  { 0, 0, 0, 0, 0 },   { PP, PP, PP, PP, PP },             BOUNCE,     0,  12000 }, // Row 10
   
    {  { on,  on,  on,  on,  on },   { cw,      cw,      cw,      cw,      cw      }, { 25, 30, 30, 30, 30 }, off,  { 400, 400, 400, 400, 400 }, on,   {  80,  80,  80,  80,  80 }, off,  { 0, 0, 0, 0, 0 },   { SX, SX, SX, SX, SX },                 BOUNCE,    10,      0 }, // Row 11
    {  { on,  on,  on,  on,  on },   { cw,     ccw,      cw,     ccw,      cw      }, {  0,  0, 15,  0,  0 }, off,  { 400, 400, 400, 400, 400 }, off,  {  40,  40,  40,  40,  40 }, off,  { 0, 0, 0, 0, 0 },   { PP, PP, PP, PP, PP },                 BOUNCE,     0, 99999999 }// Row 12
};

// =================================================================================
// PLAYLIST ALTERNATIVE B: HARDENED SYSTEM PRODUCTION STRESS SUITE
// =================================================================================
const int TOTAL_STEPS_TEST = 4; 
StepConfig sequenceTest[TOTAL_STEPS_TEST] = {
    { { on, on, on, on, on }, { cw, ccw, cw, ccw, cw }, { rnd, rnd, rnd, rnd, rnd }, off, { 400, 400, 400, 400, 400 }, on, { 1, 1, 1, 1, 1 }, off, { 0, 0, 0, 0, 0 }, { PP, PP, PP, PP, PP }, BOUNCE, 50, 0 },
    { { on, on, on, on, on }, { fflop, fflop, fflop, fflop, fflop }, { 30, 30, 30, 30, 30 }, on, { 60, 60, 60, 60, 60 }, off, { 40, 40, 40, 40, 40 }, off, { 0, 0, 0, 0, 0 }, { LR, LR, LR, LR, LR }, RADAR, 100, 0 },
    { { on, on, on, on, on }, { fflop, fflop, fflop, fflop, fflop }, { 25, 25, 25, 25, 25 }, off, { 400, 400, 400, 400, 400 }, on, { 5, 5, 5, 5, 5 }, off, { 0, 0, 0, 0, 0 }, { LG, LG, LG, LG, LG }, Mr_SPIKEY, 200, 0 },
    { { on, on, on, on, on }, { rnd, rnd, rnd, rnd, rnd }, { 12, rnd, 0, 15, 30 }, on, { 200, 500, 150, 400, 300 }, on, { 10, 40, 5, 25, 8 }, off, { 0, 0, 0, 0, 0 }, { PS, PP, WF, PF, SX }, BOUNCE, 30, 1000 }
};

StepConfig* currentPlaylist; int currentExecutionIndex = 0; int totalExecutionSteps = 0; unsigned long stepStartTime = 0; bool stepInitialized = false; unsigned long globalHomingStartTime = 0; 

class dekatronStep {
private:
    byte oldIndexState; unsigned long lastIndexDebounce; unsigned long previousMicros; 
    void executeSinglePovPhase(bool forward) {
        int oldG1 = (previousGuideState == 1); int oldG2 = (previousGuideState == 2);
        if (forward) { position = (position >= 29) ? 0 : position + 1; previousGuideState = (previousGuideState + 1) % 3; } 
        else { position = (position <= 0) ? 29 : position - 1; previousGuideState = (previousGuideState == 0) ? 2 : previousGuideState - 1; }
        int newG1 = (previousGuideState == 1); int newG2 = (previousGuideState == 2);
        if (newG1 != oldG1) digitalWrite(isReversed ? Guide2 : Guide1, newG1);
        if (newG2 != oldG2) digitalWrite(isReversed ? Guide1 : Guide2, newG2);
    }
public:
    int maxAllowedIndex, minAllowedIndex, Guide1, Guide2, Index, previousGuideState, position, runtimeLineLength, tubeLogicalID, localCycleCount, currentRadius, localRotationCount;
    unsigned int localRefreshRateUs; unsigned int localFrameRateMs; int localMaxIndex; int localMinIndex; bool localUnfilling;
    unsigned long previousMillis, previousPhysicsMillis, localPovAccumulateTime;
    bool isHome, isSpinning, isReversed, movingForward, isUnfilling, localTubeDone, localTubeActive, localRandomDirEnabled, localFlipFlopEnabled, localLengthRandomEnabled;
    float floatPosition, velocity, friction, theta2, omega2, predator_pop, drivingForce, cachedLocalX;
    GlowStyle localGlowStyle; PhysicsEffect currentEffect;

    dekatronStep(int pin1, int pin2, int pin3) {
        Guide1 = pin1; Guide2 = pin2; Index = pin3; position = 0; floatPosition = 0.0; velocity = 0.0; friction = 0.995;
        isSpinning = false; isReversed = false; localGlowStyle = BOUNCE; localPovAccumulateTime = 0; tubeLogicalID = 0;
        runtimeLineLength = 0; localTubeActive = false; currentRadius = 0; drivingForce = 0.0; cachedLocalX = 0.0;
        localRefreshRateUs = 400; localFrameRateMs = 40; localMaxIndex = 0; localMinIndex = 0; localUnfilling = false; localRotationCount = 0;
    }
    void initPins() { pinMode(Guide1, OUTPUT); pinMode(Guide2, OUTPUT); pinMode(Index, INPUT_PULLUP); }
    void updateDriver(unsigned long currentMillis, unsigned long fixedDelay);
    void advanceAnimation(unsigned long currentMillis, int targetLength, int targetCycles);
    void backgroundHome(unsigned long currentMillis);
    void startSpin(int dirState, GlowStyle glowState, PhysicsEffect effectState, unsigned int refreshUs, unsigned int frameMs, int logicalID);
    void hardPark();
};

dekatronStep dekatrons[16] = {
    dekatronStep(0,0,0), dekatronStep(12,13,11), dekatronStep(9,10,8), dekatronStep(6,7,5), dekatronStep(3,4,2),
    dekatronStep(30,32,28), dekatronStep(26,24,22), dekatronStep(25,23,27), dekatronStep(29,31,33), dekatronStep(35,39,37),
    dekatronStep(41,45,43), dekatronStep(40,42,44), dekatronStep(34,38,36), dekatronStep(69,68,67), dekatronStep(66,65,64), dekatronStep(63,62,61)
};

// =================================================================================
// METHOD IMPLEMENTATIONS WITH DIRECT-DWELL CORE & CENTRAL CONFIGURATION RESOLUTION
// =================================================================================

void dekatronStep::updateDriver(unsigned long currentMillis, unsigned long fixedDelay) {
    if (systemState == HOMING) {
        if (digitalRead(Index) == INDEX_ACTIVE_STATE) { isHome = true; position = 0; floatPosition = 0.0; hardPark(); return; }
        if (!isHome && (currentMillis - previousMillis >= fixedDelay)) {
            previousMillis = currentMillis; position = (position >= 29) ? 0 : position + 1; previousGuideState = (previousGuideState + 1) % 3;
            digitalWrite(isReversed ? Guide2 : Guide1, (previousGuideState == 1)); digitalWrite(isReversed ? Guide1 : Guide2, (previousGuideState == 2));
        }
        return;
    }

    if (isSpinning) {
        if (localTubeDone) return;
        unsigned long currentMicros = micros();

        bool isPhysicsEffect = (currentEffect == PREDATOR_PREY || currentEffect == WHEEL_OF_FORTUNE);
        
        if (USE_FLYWHEEL && isPhysicsEffect) {
            if (currentMillis - previousPhysicsMillis >= 5) {
                previousPhysicsMillis = currentMillis;
                float dt = 0.005; 

                if (currentEffect == WHEEL_OF_FORTUNE) {
                    velocity *= friction; floatPosition += velocity * dt; 
                } 
                else if (currentEffect == PREDATOR_PREY) {
                    drivingForce += 0.03; 
                    int lookupIdx = position % 30;
                    if (lookupIdx < 0) lookupIdx += 30;
                    cachedLocalX = staticSineLUT[lookupIdx];
                    
                    int waveIdx = ((int)(drivingForce * 4.77f) + (tubeLogicalID * 5)) % 30;
                    if (waveIdx < 0) waveIdx += 30;
                    float fastCosPusher = staticSineLUT[(waveIdx + 7) % 30] / 15.0f;

                    const float TUBE_SPACING = 13.0; 
                    float absoluteX = (float)tubeLogicalID * TUBE_SPACING + cachedLocalX;
                    float netForceX = 0.0;
                    float magneticCharge = 15000.0; 

                    for (int n = 0; n < TOTAL_ACTIVE_DEKS; n++) {
                        if (n == tubeLogicalID) continue; 
                        int neighborPhysIdx = functionalMap[n];
                        if (dekatrons[neighborPhysIdx].isSpinning && dekatrons[neighborPhysIdx].currentEffect == PREDATOR_PREY) {
                            float neighborAbsoluteX = (float)n * TUBE_SPACING + dekatrons[neighborPhysIdx].cachedLocalX;
                            float distX = absoluteX - neighborAbsoluteX;
                            netForceX += (distX > 0.0f ? magneticCharge : -magneticCharge) / ((distX * distX) + 15.0);
                        }
                    }

                    velocity += (netForceX + (fastCosPusher * 120.0)) * dt;
                    velocity *= 0.985; floatPosition += velocity * dt;
                }
                floatPosition = normalizePosition(floatPosition);
            }
            
            int leadPin = (int)floatPosition % 30; if (leadPin < 0) leadPin += 30;
            int currentLength = runtimeLineLength > 0 ? runtimeLineLength : 1;
            maxAllowedIndex = leadPin; minAllowedIndex = (leadPin - currentLength + 30) % 30;
        }

        // --- HIGH-SPEED PULSING LAYER ---
        if (currentMicros - previousMicros >= localRefreshRateUs) {
            previousMicros = currentMicros;

            if (localGlowStyle == RADAR || localGlowStyle == Mr_SPIKEY) {
                bool inActiveZone = (minAllowedIndex <= maxAllowedIndex) ? 
                                    (position >= minAllowedIndex && position <= maxAllowedIndex) : 
                                    (position >= minAllowedIndex || position <= maxAllowedIndex);
                                    
                unsigned int dynamicDelay = localRefreshRateUs;
                if (localGlowStyle == Mr_SPIKEY) {
                    dynamicDelay = (inActiveZone && (position % 3 == 0)) ? localRefreshRateUs : 120;
                } else { 
                    unsigned int dynamicHyper = (localRefreshRateUs * GLOBAL_HYPER_REFRESH_US) / GLOBAL_REFRESH_RATE_US;
                    if (dynamicHyper < 40) dynamicHyper = 40;
                    dynamicDelay = inActiveZone ? localRefreshRateUs : dynamicHyper;
                }

                if (dynamicDelay != localRefreshRateUs) {
                    if (micros() - previousMicros < dynamicDelay) return;
                    previousMicros = micros();
                }
                executeSinglePovPhase(!isReversed);
            } 
           else { 
                // HIGH-SPEED BITMASKED BOUNCE ENGINE (Self-Herding Edition)
                
                // Edge Case: If length is 1, dynamically chase the dot
                if (minAllowedIndex == maxAllowedIndex) {
                    if (position != minAllowedIndex) {
                        int fDist = (minAllowedIndex - position + 30) % 30;
                        int bDist = (position - minAllowedIndex + 30) % 30;
                        executeSinglePovPhase(fDist <= bDist);
                    }
                    return;
                }

                // Normal Mode: Oscillation
                bool inActiveZone = (minAllowedIndex <= maxAllowedIndex) ? 
                                    (position >= minAllowedIndex && position <= maxAllowedIndex) : 
                                    (position >= minAllowedIndex || position <= maxAllowedIndex);

                if (!inActiveZone) {
                    // ESCAPE BUG FIX: If plasma is left behind when the math window moves,
                    // calculate the shortest path back and reverse direction instantly.
                    int fDist = (minAllowedIndex - position + 30) % 30;
                    int bDist = (position - minAllowedIndex + 30) % 30;
                    movingForward = (fDist <= bDist);
                } else {
                    // Standard Oscillation within bounds
                    if (position == maxAllowedIndex) movingForward = false;
                    else if (position == minAllowedIndex) movingForward = true;
                }
                
                // Execute the bounce. Hardware routing applies isReversed internally.
                executeSinglePovPhase(movingForward);
            }
           
        }
    }
}

void dekatronStep::advanceAnimation(unsigned long currentMillis, int targetLength, int targetCycles) {
    if (localTubeDone) return;
    
    if (currentEffect == SYMMETRIC_EXPAND) {
        if (currentMillis - localPovAccumulateTime >= localFrameRateMs) {
            localPovAccumulateTime = currentMillis; currentRadius++;
            if (currentRadius >= 30) { currentRadius = 0; localCycleCount++; if (localCycleCount >= targetCycles) { localTubeDone = true; hardPark(); } }
        }
        if (currentRadius <= 15) { maxAllowedIndex = currentRadius; minAllowedIndex = (30 - currentRadius) % 30; } 
        else { int inverseRadius = currentRadius - 15; minAllowedIndex = inverseRadius; maxAllowedIndex = 30 - inverseRadius; }
        return;
    }
    
    else if (currentEffect == POV_FILL) {
        int myMaxTarget = (targetLength > 0) ? (targetLength - 1) : 0;
        if (currentMillis - localPovAccumulateTime >= localFrameRateMs) {
            localPovAccumulateTime = currentMillis;
            if (!localUnfilling) { if (localMaxIndex < myMaxTarget) localMaxIndex++; else { localUnfilling = true; if (CLOCKWISE_UNFILL_MODE) localMinIndex++; else localMaxIndex--; } } 
            else { if (CLOCKWISE_UNFILL_MODE) { if (localMinIndex < myMaxTarget) localMinIndex++; } else { if (localMaxIndex > 0) localMaxIndex--; } }
        }
        maxAllowedIndex = localMaxIndex; minAllowedIndex = localMinIndex; isUnfilling = localUnfilling;
        
        bool animationCollapsed = (localUnfilling && ((CLOCKWISE_UNFILL_MODE && localMinIndex >= myMaxTarget) || (!CLOCKWISE_UNFILL_MODE && localMaxIndex <= 0)));
        if (animationCollapsed) {
            localCycleCount++; if (localRandomDirEnabled && (random(0, 100) < DIR_FLIP_CHANCE_PCT)) isReversed = !isReversed; if (localFlipFlopEnabled) isReversed = !isReversed; 
            if (localCycleCount < targetCycles) { localMaxIndex = 0; localMinIndex = 0; localUnfilling = false; movingForward = true; isUnfilling = false; localPovAccumulateTime = currentMillis; if (localLengthRandomEnabled) runtimeLineLength = random(RND_LEN_MIN, RND_LEN_MAX); } 
            else { localTubeDone = true; hardPark(); }
        }
    }
    
    else if (currentEffect == LINE_ROTATE) {
        int lengthDelta = (targetLength - 1);
        if (currentMillis - localPovAccumulateTime >= localFrameRateMs) { localPovAccumulateTime = currentMillis; localMinIndex = (localMinIndex + 1) % 30; localMaxIndex = (localMaxIndex + 1) % 30; localRotationCount++; }
        maxAllowedIndex = localMaxIndex; minAllowedIndex = (localMaxIndex - lengthDelta + 30) % 30;
        if (localRotationCount >= 30) {
            localCycleCount++; if (localRandomDirEnabled && (random(0, 100) < DIR_FLIP_CHANCE_PCT)) isReversed = !isReversed; if (localFlipFlopEnabled) isReversed = !isReversed; 
            if (localCycleCount < targetCycles) { localRotationCount = 0; localPovAccumulateTime = currentMillis; if (localLengthRandomEnabled) runtimeLineLength = random(RND_LEN_MIN, RND_LEN_MAX); } 
            else { localTubeDone = true; hardPark(); }
        }
    }
    
    else if (currentEffect == LINE_GROWTH) {
        int myMaxTarget = (targetLength > 0) ? (targetLength - 1) : 0;
        if (currentMillis - localPovAccumulateTime >= localFrameRateMs) {
            localPovAccumulateTime = currentMillis;
            if (localMaxIndex < myMaxTarget) { localMaxIndex += GROWTH_STEP_VAL; if (localMaxIndex > myMaxTarget) localMaxIndex = myMaxTarget; } 
            else {
                localCycleCount++; if (localRandomDirEnabled && (random(0, 100) < DIR_FLIP_CHANCE_PCT)) isReversed = !isReversed; if (localFlipFlopEnabled) isReversed = !isReversed; 
                if (localCycleCount < targetCycles) { localMaxIndex = 0; localPovAccumulateTime = currentMillis; if (localLengthRandomEnabled) runtimeLineLength = random(RND_LEN_MIN, RND_LEN_MAX); } 
                else { localTubeDone = true; hardPark(); }
            }
        }
        maxAllowedIndex = localMaxIndex; minAllowedIndex = 0; 
    }
    
    else if (currentEffect == PIN_SWEEP) {
        if (currentMillis - localPovAccumulateTime >= localFrameRateMs) {
            localPovAccumulateTime = currentMillis;
            // ALWAYS increment logically. The hardware pin mapping handles physical CCW/CW.
            localMaxIndex = (localMaxIndex + 1) % 30;
        }
        
        int lengthDelta = (targetLength > 0) ? (targetLength - 1) : 0;
        
        maxAllowedIndex = localMaxIndex;
        minAllowedIndex = (localMaxIndex - lengthDelta + 30) % 30;
        
        localRotationCount = 0; 
    }
    
    else if (currentEffect == PREDATOR_PREY || currentEffect == WHEEL_OF_FORTUNE) {
        if (targetCycles == 0) return; 
        if (currentMillis - localPovAccumulateTime >= localFrameRateMs) {
            localPovAccumulateTime = currentMillis; localRotationCount++;
            if (localRotationCount >= 30) { localRotationCount = 0; localCycleCount++; if (localCycleCount >= targetCycles) { localTubeDone = true; hardPark(); } }
        }
    }
}

void dekatronStep::backgroundHome(unsigned long currentMillis) {
    if (isHome) return;
    if (digitalRead(Index) == INDEX_ACTIVE_STATE) { isHome = true; position = 0; floatPosition = 0.0; hardPark(); return; }
    if (currentMillis - previousMillis >= 30) {
        previousMillis = currentMillis; position = (position >= 29) ? 0 : position + 1; previousGuideState = (previousGuideState + 1) % 3;
        digitalWrite(isReversed ? Guide2 : Guide1, (previousGuideState == 1)); digitalWrite(isReversed ? Guide1 : Guide2, (previousGuideState == 2));
    }
}

void dekatronStep::startSpin(int dirState, GlowStyle glowState, PhysicsEffect effectState, unsigned int refreshUs, unsigned int frameMs, int logicalID) {
    if (dirState == rnd) { localRandomDirEnabled = true; localFlipFlopEnabled = false; isReversed = (random(0, 2) == 1); } 
    else if (dirState == fflop) { localRandomDirEnabled = false; localFlipFlopEnabled = true; isReversed = false; } 
    else { localRandomDirEnabled = false; localFlipFlopEnabled = false; isReversed = (dirState == ccw); }
    localGlowStyle = glowState; currentEffect = effectState; localRefreshRateUs = refreshUs; localFrameRateMs = frameMs; tubeLogicalID = logicalID;
    isHome = false; isSpinning = true; maxAllowedIndex = 0; minAllowedIndex = 0; movingForward = true; isUnfilling = false; floatPosition = 0.0; position = 0; previousGuideState = 0;
    
    localUnfilling = false; localRotationCount = 0; localCycleCount = 0; localTubeDone = false;
    if (effectState == PIN_SWEEP) {
        localMaxIndex = position; // Instantly lock math pointer to actual tube gas node to stop jumps
    } else {
        localMaxIndex = 0;
    }
    localMinIndex = 0;
    
    localPovAccumulateTime = millis(); previousMicros = micros(); previousPhysicsMillis = millis(); cachedLocalX = 0.0;
    if (currentEffect == PREDATOR_PREY) floatPosition = 15.0; else if (currentEffect != POV_FILL && currentEffect != LINE_ROTATE && currentEffect != LINE_GROWTH && currentEffect != SYMMETRIC_EXPAND && currentEffect != PIN_SWEEP) velocity = PHYSICS_START_SPEED;
}

void dekatronStep::hardPark() { digitalWrite(Guide1, LOW); digitalWrite(Guide2, LOW); isSpinning = false; velocity = 0; }

void setup() {
    Serial.begin(115200); randomSeed(analogRead(0)); 
    for (int i = 1; i <= 15; i++) dekatrons[i].initPins();
    
    currentPlaylist = TESTING_MODE ? sequenceTest : sequenceNormal;
    totalExecutionSteps = TESTING_MODE ? TOTAL_STEPS_TEST : TOTAL_STEPS_NORMAL;
    
    systemState = HOMING; globalHomingStartTime = millis(); 
    Serial.println(F("[HOMING] Commencing background home check execution loop..."));
}

void loop() {
    unsigned long currentMillis = millis();

    if (systemState == HOMING) {
        bool allHomed = true;
        for (int i = 0; i < TOTAL_ACTIVE_DEKS; i++) {
            int physIdx = functionalMap[i]; dekatrons[physIdx].backgroundHome(currentMillis);
            if (!dekatrons[physIdx].isHome) allHomed = false;
        }
        if (allHomed || (currentMillis - globalHomingStartTime > 3000)) {
            systemState = RUNNING; currentExecutionIndex = 0; stepInitialized = false;
            Serial.println(allHomed ? F("[SYSTEM] All tubes anchored safely. Advancing to playlist matrix...") : F("[WARNING] Homing timeout! Forcing start..."));
        }
        return;
    }

    if (systemState == RUNNING) {
        // Dynamic array length calculation to find out how many slots are in your playlist
        int activeOrderSize = sizeof(executionOrder) / sizeof(executionOrder[0]);
        
        // Loop safety boundary check using the custom playlist size instead of total sheet size
        if (currentExecutionIndex >= activeOrderSize) currentExecutionIndex = 0;
        
        int targetStepIndex = executionOrder[currentExecutionIndex];
        if (targetStepIndex > totalExecutionSteps) {
            targetStepIndex = (currentExecutionIndex % totalExecutionSteps) + 1;
        }
        
        int currentStepIndex = targetStepIndex - 1;
        StepConfig& step = currentPlaylist[currentStepIndex];

        if (!stepInitialized) {
            Serial.print(F("[SEQUENCER] Playing Schedule Slot ")); Serial.print(currentExecutionIndex + 1); 
            Serial.print(F(" -> Mapping Matrix Asset Row ")); Serial.println(targetStepIndex);             
            for (int i = 0; i < TOTAL_ACTIVE_DEKS; i++) {
                int physIdx = functionalMap[i]; bool tubeActive = (step.active[i] == rnd_bool) ? (random(0, 2) == 1) : (step.active[i] == on);
                dekatrons[physIdx].localTubeActive = tubeActive;
                if (tubeActive) {
                    dekatrons[physIdx].localLengthRandomEnabled = (step.lineLength[i] == rnd);
                    dekatrons[physIdx].runtimeLineLength = dekatrons[physIdx].localLengthRandomEnabled ? random(RND_LEN_MIN, RND_LEN_MAX) : step.lineLength[i];
                    unsigned int refreshUs = step.useIndividualRefresh ? step.tubeRefreshRates[i] : GLOBAL_REFRESH_RATE_US;
                    unsigned int frameMs   = step.useIndividualFrame   ? step.tubeFrameRates[i]   : GLOBAL_FRAME_RATE_MS;
                    dekatrons[physIdx].startSpin(step.reversed[i], step.glowStyle, step.effect[i], refreshUs, frameMs, i);
                } else {
                    dekatrons[physIdx].hardPark(); dekatrons[physIdx].localTubeDone = true;
                }
            }
            stepInitialized = true; stepStartTime = currentMillis;
        }

        bool allActiveTubesDone = true;
        for (int i = 0; i < TOTAL_ACTIVE_DEKS; i++) {
            int physIdx = functionalMap[i];
            if (dekatrons[physIdx].localTubeActive) {
                int targetCycles = step.useIndividualCycles ? step.tubeCycles[i] : step.cycles;
                dekatrons[physIdx].updateDriver(currentMillis, GLOBAL_FRAME_RATE_MS);
                dekatrons[physIdx].advanceAnimation(currentMillis, dekatrons[physIdx].runtimeLineLength, targetCycles);
                if (!dekatrons[physIdx].localTubeDone) allActiveTubesDone = false;
            }
        }

        // DECOUPLED TIMER: Separates cycle-based advances from purely timed advances
        bool isTimedRow = (step.cycles == 0);
        bool stepReadyToAdvance = false;

        if (isTimedRow) {
            if (currentMillis - stepStartTime >= step.idleDuration) {
                stepReadyToAdvance = true;
            }
        } else {
            if (allActiveTubesDone && (currentMillis - stepStartTime >= step.idleDuration)) {
                stepReadyToAdvance = true;
            }
        }

        if (stepReadyToAdvance) {
            currentExecutionIndex = (currentExecutionIndex + 1) % totalExecutionSteps; 
            stepInitialized = false; 
            if (currentExecutionIndex == 0 && ENABLE_AUTO_REWIND) {
                Serial.println(F("[SEQUENCER] Playlist Schedule reached termination bound. Auto-rewinding tracker loop..."));
            }
        }

        // =================================================================================
        // [DYNAMIC SWITCH] HARDWARE PROFILING & CONDITIONAL MONITOR
        // =================================================================================
        static unsigned long lastMetricsReport = 0; static unsigned long loopCounter = 0;
        loopCounter++;
        if (currentMillis - lastMetricsReport >= 1000) {
            lastMetricsReport = currentMillis;
            float avgLoopTimeUs = 1000000.0 / (float)loopCounter;
            bool exceededBenchmarkChoke = (loopCounter < 1200);

            if (TESTING_MODE || exceededBenchmarkChoke) {
                Serial.print(F("[STRESS METRICS] Loops/Sec: ")); Serial.print(loopCounter);
                Serial.print(F(" | Avg Loop Cycle: ")); Serial.print(avgLoopTimeUs, 2); Serial.println(F(" uS"));
                if (exceededBenchmarkChoke) {
                    Serial.println(F("[WARNING] CPU math bounds are choking! Decreasing performance integrity."));
                } else {
                    Serial.println(F("[HEALTHY] SRAM Stable. Clock cycles clearing margins safely."));
                }
            } 
            else {
                int activeProgressCycle = 0;
                for (int i = 0; i < TOTAL_ACTIVE_DEKS; i++) {
                    int physIdx = functionalMap[i];
                    if (dekatrons[physIdx].localTubeActive) {
                        activeProgressCycle = dekatrons[physIdx].localCycleCount;
                        break;
                    }
                }
                int stepTotalTargetCycles = step.cycles;
                
                Serial.print(F("[SEQUENCER] Active Row: ")); Serial.print(targetStepIndex);
                Serial.print(F(" | Progress Cycle: ")); Serial.print(activeProgressCycle);
                Serial.print(F(" / ")); Serial.println(stepTotalTargetCycles);
            }
            loopCounter = 0;
        }
    }
}