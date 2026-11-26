
#include <Wire.h>
#include <MPU9250_asukiaaa.h>
#include <Adafruit_BMP280.h>
#include <math.h>
#include <string.h>

// ==================================================
// 1. PIN CONFIGURATION
// ==================================================

const uint8_t RAIN_PIN = 2;

// LED wiring confirmed:
// Red channel -> D3, Green channel -> D5, Yellow channel -> D6
const uint8_t RED_PIN = 3;
const uint8_t GREEN_PIN = 5;
const uint8_t YELLOW_PIN = 6;

const uint8_t BUZZER_PIN = 7;
const uint8_t MOISTURE_PIN = A1;

// false = Common cathode (use PWM values directly)
// true  = Common anode (PWM values are inverted)
const bool COMMON_ANODE_RGB = false;

// ==================================================
// 2. SENSOR CALIBRATION
// ==================================================

// Arduino Uno ADC maximum = 1023
const int SOIL_DRY_RAW = 1023;
const int SOIL_WET_RAW = 300;

// Tilt change thresholds
const float TILT_WARNING_DEG = 2.0;
const float TILT_CRITICAL_DEG = 10.0;

// Risk thresholds
const float WARNING_RISK = 30.0;
const float CRITICAL_RISK = 60.0;
const float VOTE_THRESHOLD = 60.0;

// ==================================================
// 3. FILTER AND TIMING SETTINGS
// ==================================================

const float FILTER_ALPHA = 0.20;

// A condition must remain detected for 3 seconds before activation.
const unsigned long DETECTION_CONFIRM_MS = 3000;

// Keep an activated WARNING or CRITICAL alert for at least 15 seconds.
const unsigned long ALERT_HOLD_MS = 15000;

const unsigned long SAMPLE_INTERVAL_MS = 1000;

// ==================================================
// 4. SENSOR OBJECTS
// ==================================================

MPU9250_asukiaaa mpu;
Adafruit_BMP280 bmp;

bool bmpReady = false;
bool accelReady = false;
bool gyroReady = false;

// ==================================================
// 5. GLOBAL VARIABLES
// ==================================================

float baselineRoll = 0;
float baselinePitch = 0;

float smoothedRisk = 0;

bool filterInitialized = false;

int riskState = 0;

// 0 = LOW RISK
// 1 = WARNING
// 2 = CRITICAL

unsigned long warningStart = 0;
unsigned long criticalStart = 0;
unsigned long alertStart = 0;

unsigned long lastSample = 0;

// ==================================================
// 6. MATHEMATICAL FUNCTIONS
// ==================================================

float radToDeg(float value) {
  return value * 57.2957795;
}

// Calculate difference between angles correctly
float angleDifference(float a, float b) {
  float difference = a - b;

  while (difference > 180) difference -= 360;
  while (difference < -180) difference += 360;

  return difference;
}

// ==================================================
// 7. RGB LED CONTROL
// ==================================================

void setLed(uint8_t red, uint8_t green, uint8_t yellow) {

  if (COMMON_ANODE_RGB) {
    red = 255 - red;
    green = 255 - green;
    yellow = 255 - yellow;
  }

  analogWrite(RED_PIN, red);
  analogWrite(GREEN_PIN, green);
  analogWrite(YELLOW_PIN, yellow);
}

// ==================================================
// 8. BUZZER AND WARNING CONTROL
// ==================================================

void setAlertOutputs() {

  switch (riskState) {

    case 0:
      // LOW RISK: GREEN LED, BUZZER OFF
      setLed(0, 255, 0);
      digitalWrite(BUZZER_PIN, LOW);
      break;

    case 1:
      // WARNING: YELLOW CHANNEL ONLY, INTERMITTENT BUZZER
      setLed(0, 0, 255);
      digitalWrite(
        BUZZER_PIN,
        (millis() % 1200UL) < 180UL ? HIGH : LOW
      );
      break;

    case 2:
      // CRITICAL: RED LED, BUZZER CONTINUOUSLY ON
      setLed(255, 0, 0);
      digitalWrite(BUZZER_PIN, HIGH);
      break;

    default:
      setLed(0, 0, 0);
      digitalWrite(BUZZER_PIN, LOW);
      break;
  }
}

// ==================================================
// 9. SOIL MOISTURE CALCULATION
// ==================================================

float calculateMoisturePercent(int raw) {

  float percentage =
    100.0 * (SOIL_DRY_RAW - raw) /
    (float)(SOIL_DRY_RAW - SOIL_WET_RAW);

  return constrain(percentage, 0.0, 100.0);
}

// ==================================================
// 10. MOVEMENT CALCULATION
// ==================================================

float calculateMovementScore(float tiltChange) {

  if (tiltChange <= TILT_WARNING_DEG) {
    return 0;
  }

  if (tiltChange >= TILT_CRITICAL_DEG) {
    return 100;
  }

  return 100.0 *
    (tiltChange - TILT_WARNING_DEG) /
    (TILT_CRITICAL_DEG - TILT_WARNING_DEG);
}

// ==================================================
// 11. TILT CALCULATION
// ==================================================

void readTilt(float &roll, float &pitch) {

  float ax = mpu.accelX();
  float ay = mpu.accelY();
  float az = mpu.accelZ();

  roll = radToDeg(atan2(ay, az));

  pitch = radToDeg(
    atan2(-ax, sqrt(ay * ay + az * az))
  );
}

// ==================================================
// 12. INITIAL TILT CALIBRATION
// ==================================================

void calibrateTiltBaseline() {

  Serial.println(
    F("# Keep GY-91 stationary during calibration")
  );

  const int samples = 30;

  float rollSum = 0;
  float pitchSum = 0;

  int validSamples = 0;

  for (int i = 0; i < samples; i++) {

    if (mpu.accelUpdate() == 0) {

      float roll, pitch;

      readTilt(roll, pitch);

      rollSum += roll;
      pitchSum += pitch;

      validSamples++;
    }

    delay(100);
  }

  if (validSamples >= 20) {

    baselineRoll = rollSum / validSamples;
    baselinePitch = pitchSum / validSamples;

    Serial.println(F("# Tilt baseline calibrated"));

  } else {

    Serial.println(F("# WARNING: Tilt calibration incomplete"));

  }
}

// ==================================================
// 13. RISK STATE MACHINE
// ==================================================

void updateRiskState(
  float riskScore,
  int votes,
  unsigned long now
) {
  // Exponential moving average
  if (!filterInitialized) {
    smoothedRisk = riskScore;
    filterInitialized = true;
  } else {
    smoothedRisk =
      smoothedRisk +
      FILTER_ALPHA * (riskScore - smoothedRisk);
  }

  bool warningCondition =
    (smoothedRisk >= WARNING_RISK || votes >= 1);

  bool criticalCondition =
    (smoothedRisk >= CRITICAL_RISK && votes >= 2);

  bool normalCondition =
    (smoothedRisk < 20.0 && votes == 0);

  // CRITICAL must be detected continuously for 3 seconds.
  // It can activate from LOW or escalate an active WARNING.
  if (criticalCondition) {
    if (criticalStart == 0) {
      criticalStart = now;
    }

    if (
      riskState != 2 &&
      now - criticalStart >= DETECTION_CONFIRM_MS
    ) {
      riskState = 2;
      alertStart = now;
      warningStart = 0;
    }
  } else {
    criticalStart = 0;
  }

  // WARNING must be detected continuously for 3 seconds.
  // CRITICAL has priority over WARNING.
  if (!criticalCondition && warningCondition) {
    if (warningStart == 0) {
      warningStart = now;
    }

    if (
      riskState == 0 &&
      now - warningStart >= DETECTION_CONFIRM_MS
    ) {
      riskState = 1;
      alertStart = now;
    }
  } else {
    warningStart = 0;
  }

  // Keep the active alert for at least 15 seconds.
  // After that, reset to LOW only when readings are normal.
  // If readings remain abnormal, keep the current alert active.
  if (riskState != 0) {
    bool holdFinished =
      (now - alertStart >= ALERT_HOLD_MS);

    if (holdFinished && normalCondition) {
      riskState = 0;
      warningStart = 0;
      criticalStart = 0;
      alertStart = 0;
    }
  }
}

// ==================================================
// 14. SETUP
// ==================================================

void setup() {

  Serial.begin(9600);

  Wire.begin();

  pinMode(RAIN_PIN, INPUT);

  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(YELLOW_PIN, OUTPUT);

  pinMode(BUZZER_PIN, OUTPUT);

  setLed(0, 0, 0);

  digitalWrite(BUZZER_PIN, LOW);

  Serial.println(F("# LANDSLIDE MONITORING SYSTEM"));

  // BMP280 initialization

  if (bmp.begin(0x76)) {

    bmpReady = true;

  }

  else if (bmp.begin(0x77)) {

    bmpReady = true;

  }

  // MPU9250 initialization

  mpu.setWire(&Wire);

  mpu.beginAccel();
  mpu.beginGyro();

  delay(300);

  if (mpu.accelUpdate() == 0) {
    accelReady = true;
  }

  if (mpu.gyroUpdate() == 0) {
    gyroReady = true;
  }

  // Calibrate tilt
  if (accelReady) {
    calibrateTiltBaseline();
  }

  // Initialization status

  Serial.print(F("# BMP280="));
  Serial.println(bmpReady ? F("OK") : F("MISSING"));

  Serial.print(F("# ACCELEROMETER="));
  Serial.println(accelReady ? F("OK") : F("MISSING"));

  Serial.print(F("# GYROSCOPE="));
  Serial.println(gyroReady ? F("OK") : F("MISSING"));

  // CSV HEADER - DO NOT CHANGE COLUMN ORDER
  Serial.println(
    F("ms,rain,soil_raw,soil_pct,acc_x,acc_y,acc_z,"
      "gyro_x,gyro_y,gyro_z,temp_c,pressure_hpa,altitude_m,"
      "tilt_change_deg,rain_score,soil_score,movement_score,"
      "risk_score,votes,status")
  );

  lastSample = millis();
}

// ==================================================
// 15. MAIN LOOP
// ==================================================

void loop() {

  unsigned long now = millis();

  if (now - lastSample < SAMPLE_INTERVAL_MS) {

    setAlertOutputs();
    return;

  }

  lastSample = now;

  // -----------------------------------------------
  // RAIN SENSOR
  // HIGH = RAIN DETECTED
  // -----------------------------------------------

  int rainRaw = digitalRead(RAIN_PIN);

  int rainDetected =
    (rainRaw == HIGH) ? 1 : 0;

  // -----------------------------------------------
  // SOIL MOISTURE
  // -----------------------------------------------

  int soilRaw = analogRead(MOISTURE_PIN);

  float soilPct =
    calculateMoisturePercent(soilRaw);

  // -----------------------------------------------
  // DEFAULT SENSOR VALUES
  // -----------------------------------------------

  float ax = NAN, ay = NAN, az = NAN;

  float gx = NAN, gy = NAN, gz = NAN;

  float tiltChange = NAN;

  // -----------------------------------------------
  // ACCELEROMETER
  // -----------------------------------------------

  bool accelValid = false;

  if (accelReady && mpu.accelUpdate() == 0) {

    ax = mpu.accelX();
    ay = mpu.accelY();
    az = mpu.accelZ();

    float roll, pitch;

    readTilt(roll, pitch);

    float dRoll =
      angleDifference(roll, baselineRoll);

    float dPitch =
      angleDifference(pitch, baselinePitch);

    tiltChange =
      sqrt(dRoll * dRoll + dPitch * dPitch);

    accelValid = true;
  }

  // -----------------------------------------------
  // GYROSCOPE
  // -----------------------------------------------

  if (gyroReady && mpu.gyroUpdate() == 0) {

    gx = mpu.gyroX();
    gy = mpu.gyroY();
    gz = mpu.gyroZ();

  }

  // -----------------------------------------------
  // BMP280
  // -----------------------------------------------

  float tempC = NAN;
  float pressureHpa = NAN;
  float altitudeM = NAN;

  if (bmpReady) {

    tempC = bmp.readTemperature();

    pressureHpa =
      bmp.readPressure() / 100.0;

    altitudeM =
      bmp.readAltitude(1013.25);

  }

  // ==================================================
  // 16. ANOMALY SCORES
  // ==================================================

  // Rain score
  float rainScore =
    rainDetected ? 100.0 : 0.0;

  // Soil moisture score
  float soilScore = 0;

  if (soilPct >= 85.0) {

    soilScore = 100.0;

  }

  else if (soilPct > 60.0) {

    soilScore =
      (soilPct - 60.0) * 4.0;

  }

  // Movement score
  float movementScore = 0;

  if (accelValid && !isnan(tiltChange)) {

    movementScore =
      calculateMovementScore(tiltChange);

  }

  // ==================================================
  // 17. WEIGHTED RISK SCORE
  // ==================================================

  float riskScore =
    0.25 * rainScore +
    0.35 * soilScore +
    0.40 * movementScore;

  // ==================================================
  // 18. CONSENSUS VOTING
  // ==================================================

  int votes = 0;

  if (rainScore >= VOTE_THRESHOLD) {
    votes++;
  }

  if (soilScore >= VOTE_THRESHOLD) {
    votes++;
  }

  if (
    accelValid &&
    movementScore >= VOTE_THRESHOLD
  ) {
    votes++;
  }

  // ==================================================
  // 19. FILTERED WARNING DECISION
  // ==================================================

  updateRiskState(riskScore, votes, now);

  // Update RGB LED and buzzer
  setAlertOutputs();

  // ==================================================
  // 20. CSV SERIAL OUTPUT
  // ==================================================

  Serial.print(now);
  Serial.print(',');

  Serial.print(rainDetected);
  Serial.print(',');

  Serial.print(soilRaw);
  Serial.print(',');

  Serial.print(soilPct, 1);
  Serial.print(',');

  Serial.print(ax, 3);
  Serial.print(',');

  Serial.print(ay, 3);
  Serial.print(',');

  Serial.print(az, 3);
  Serial.print(',');

  Serial.print(gx, 3);
  Serial.print(',');

  Serial.print(gy, 3);
  Serial.print(',');

  Serial.print(gz, 3);
  Serial.print(',');

  Serial.print(tempC, 2);
  Serial.print(',');

  Serial.print(pressureHpa, 2);
  Serial.print(',');

  Serial.print(altitudeM, 2);
  Serial.print(',');

  Serial.print(tiltChange, 2);
  Serial.print(',');

  Serial.print(rainScore, 1);
  Serial.print(',');

  Serial.print(soilScore, 1);
  Serial.print(',');

  Serial.print(movementScore, 1);
  Serial.print(',');

  Serial.print(smoothedRisk, 1);
  Serial.print(',');

  Serial.print(votes);
  Serial.print(',');

  if (riskState == 0) {

    Serial.println(F("LOW_RISK"));

  }

  else if (riskState == 1) {

    Serial.println(F("WARNING"));

  }

  else {

    Serial.println(F("CRITICAL"));

  }
}
