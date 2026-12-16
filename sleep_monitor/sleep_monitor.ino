#include <Wire.h>
#include <BH1750.h>
#include <SensirionI2cScd30.h>
#include "Waveshare_LCD1602_RGB.h"

// Hardware pins
const uint8_t MIC_PIN = A0;
const uint8_t BUTTON_PIN = A3;

// Tune these for the room after observing BH1750 readings.
const float DARK_THRESHOLD_LUX = 50.0;
const unsigned long DARK_CONFIRM_MS = 10000UL;

// Sound sampling window; the result is a relative sound level, not dB.
const unsigned long SOUND_WINDOW_MS = 1000UL;
const unsigned long SENSOR_POLL_MS = 500UL;
const unsigned long LIGHT_POLL_MS = 1000UL;
const unsigned long BUTTON_DEBOUNCE_MS = 40UL;
const unsigned long DISPLAY_TIMEOUT_MS = 30000UL;
const unsigned long INFO_SWITCH_MS = 3000UL;
const unsigned long BUTTON_HOLD_MS = 5000UL;
const unsigned long PREVIOUS_RESULT_TIMEOUT_MS = 10000UL;

BH1750 lightMeter;
SensirionI2cScd30 scd30;
Waveshare_LCD1602_RGB lcd(16, 2);

enum MonitorState { WAITING_FOR_DARK, MONITORING, SHOWING_SUMMARY };
MonitorState state = WAITING_FOR_DARK;

bool bh1750OK = false;
bool scd30OK = false;

float lux = NAN;
float co2ppm = NAN;
float temperatureC = NAN;
float humidityRH = NAN;

// Session accumulators. Each metric has its own valid sample count.
double co2Sum = 0;
double tempSum = 0;
double humiditySum = 0;
double noiseSum = 0;
unsigned long co2Count = 0;
unsigned long tempCount = 0;
unsigned long humidityCount = 0;
unsigned long noiseCount = 0;

// Short-window sound statistics, centered on a tracked DC bias.
double micBaseline = 0;
double micDeviationSum = 0;
unsigned long micSamples = 0;
float currentNoiseLevel = NAN;

uint8_t displayPage = 0;  // 0 CO2, 1 temperature, 2 humidity, 3 noise
bool lastButtonReading = LOW;
bool stableButtonState = LOW;
unsigned long buttonChangedAt = 0;

unsigned long darkSince = 0;
unsigned long sessionStartedAt = 0;
unsigned long lastLightPoll = 0;
unsigned long lastSensorPoll = 0;
unsigned long lastSoundWindow = 0;
unsigned long lastLcdUpdate = 0;
unsigned long lastButtonAction = 0;
bool displayAwake = false;
bool thresholdHoldActive = false;
unsigned long thresholdHoldSince = 0;
bool previewPreviousSummary = false;

void writeLCDLine(uint8_t row, String text) {
  while (text.length() < 16) text += ' ';
  text = text.substring(0, 16);
  lcd.setCursor(0, row);
  lcd.send_string(text.c_str());
}

void showMessage(const char *line1, const char *line2) {
  writeLCDLine(0, String(line1));
  writeLCDLine(1, String(line2));
}

void resetSession() {
  co2Sum = tempSum = humiditySum = noiseSum = 0;
  co2Count = tempCount = humidityCount = noiseCount = 0;
  currentNoiseLevel = NAN;
  micBaseline = 0;
  micDeviationSum = 0;
  micSamples = 0;
  displayPage = 0;
  previewPreviousSummary = false;
}

void beginSession() {
  resetSession();
  sessionStartedAt = millis();
  state = MONITORING;
  Serial.println(F("Night monitoring started"));
  lcd.setRGB(0, 40, 180);
  showMessage("Monitoring", "Collecting data");
}

void endSession() {
  state = SHOWING_SUMMARY;
  darkSince = 0;
  lastButtonAction = millis();
  Serial.println(F("Night monitoring ended; summary ready"));
  lcd.setRGB(0, 160, 30);
  updateLCD();
}

bool darkThresholdQualified(unsigned long now) {
  return (state == WAITING_FOR_DARK || state == SHOWING_SUMMARY) &&
         darkSince != 0 && now - darkSince >= DARK_CONFIRM_MS;
}

bool thresholdActionPending(unsigned long now) {
  return darkThresholdQualified(now);
}

bool hasPreviousSummary() {
  return co2Count || tempCount || humidityCount || noiseCount;
}

void processThresholdButton(unsigned long now) {
  // Start still requires sustained darkness. Stop can be requested at any time
  // during monitoring by holding the button for BUTTON_HOLD_MS.
  bool qualified = state == MONITORING || darkThresholdQualified(now);
  bool isHeld = digitalRead(BUTTON_PIN) == HIGH && stableButtonState == HIGH;

  if (!qualified || !isHeld) {
    thresholdHoldActive = false;
    thresholdHoldSince = 0;
    return;
  }

  if (!thresholdHoldActive) {
    thresholdHoldActive = true;
    thresholdHoldSince = now;
    displayAwake = true;
    lastButtonAction = now;
    Serial.println(F("Hold button for 5 seconds to confirm"));
  }

  if (now - thresholdHoldSince >= BUTTON_HOLD_MS) {
    thresholdHoldActive = false;
    thresholdHoldSince = 0;
    if (state == MONITORING) endSession();
    else if (darkThresholdQualified(now)) beginSession();
  }
}

void checkButton() {
  // Confirmed with the user's button test: pressed=HIGH, released=LOW.
  bool reading = digitalRead(BUTTON_PIN);
  if (reading != lastButtonReading) {
    lastButtonReading = reading;
    buttonChangedAt = millis();
  }

  if (millis() - buttonChangedAt >= BUTTON_DEBOUNCE_MS &&
      reading != stableButtonState) {
    stableButtonState = reading;
    if (stableButtonState == HIGH) {
      lastButtonAction = millis();
      bool inDarkWait = state != MONITORING && darkSince != 0;
      if (!displayAwake) {
        displayAwake = true;
        lcd.setRGB(0, 80, 180);
        Serial.println(F("Display awake"));
      }

      if (inDarkWait && hasPreviousSummary()) {
        bool alreadyPreviewing = previewPreviousSummary;
        previewPreviousSummary = true;
        displayPage = alreadyPreviewing ? (displayPage + 1) % 4 : 0;
        Serial.println(F("Previewing previous session summary"));
      } else if (!thresholdActionPending(millis())) {
        displayPage = (displayPage + 1) % 4;
        Serial.print(F("Display page: "));
        Serial.println(displayPage + 1);
      }
      if (inDarkWait && hasPreviousSummary()) updateLCD();
      else if (!thresholdActionPending(millis())) updateLCD();
    }
  }
}

void readLightAndUpdateState(unsigned long now) {
  if (!bh1750OK || now - lastLightPoll < LIGHT_POLL_MS) return;
  lastLightPoll = now;
  float reading = lightMeter.readLightLevel();
  if (reading < 0) {
    Serial.println(F("BH1750 read error"));
    return;
  }
  lux = reading;

  if (state == WAITING_FOR_DARK || state == SHOWING_SUMMARY) {
    if (lux <= DARK_THRESHOLD_LUX) {
      if (darkSince == 0) darkSince = now;
    } else {
      darkSince = 0;
      thresholdHoldActive = false;
      thresholdHoldSince = 0;
    }
  }
}

void pollScd30() {
  if (!scd30OK) return;

  uint16_t dataReady = 0;
  uint16_t error = scd30.getDataReady(dataReady);
  if (error != 0) {
    Serial.print(F("SCD-30 data-ready error: "));
    Serial.println(error);
    return;
  }

  if (dataReady != 0) {
    float newCO2, newTemp, newHumidity;
    error = scd30.readMeasurementData(newCO2, newTemp, newHumidity);
    if (error != 0) {
      Serial.print(F("SCD-30 read error: "));
      Serial.println(error);
      return;
    }

    co2ppm = newCO2;
    temperatureC = newTemp;
    humidityRH = newHumidity;
    if (state == MONITORING) {
      co2Sum += newCO2;
      tempSum += newTemp;
      humiditySum += newHumidity;
      co2Count++;
      tempCount++;
      humidityCount++;
    }

    Serial.print(F("CO2=")); Serial.print(newCO2, 0);
    Serial.print(F(" ppm, T=")); Serial.print(newTemp, 1);
    Serial.print(F(" C, RH=")); Serial.print(newHumidity, 1);
    Serial.println(F(" %"));
  }
}

void sampleMicrophone(unsigned long now) {
  int sample = analogRead(MIC_PIN);
  if (micSamples == 0) micBaseline = sample;
  // Track the module's DC bias slowly; measure the changing audio around it.
  micBaseline = micBaseline * 0.995 + sample * 0.005;
  micDeviationSum += fabs(sample - micBaseline);
  micSamples++;

  if (now - lastSoundWindow >= SOUND_WINDOW_MS) {
    lastSoundWindow = now;
    if (micSamples > 0) {
      currentNoiseLevel = micDeviationSum / micSamples;
      if (state == MONITORING) {
        noiseSum += currentNoiseLevel;
        noiseCount++;
      }
      Serial.print(F("Relative sound level (ADC): "));
      Serial.println(currentNoiseLevel, 2);
    }
    micDeviationSum = 0;
    micSamples = 0;
  }
}

String averageText(double sum, unsigned long count, uint8_t decimals,
                   const char *unit) {
  if (count == 0) return String("No samples");
  return String(sum / count, decimals) + unit;
}

void updateLCD() {
  String label;
  String value;
  bool showSessionAverage = state == SHOWING_SUMMARY || previewPreviousSummary;
  // After 3 seconds without a button action, alternate between the measured
  // result and its reference range every 3 seconds. Noise has no calibrated
  // recommendation because the microphone value is relative ADC data.
  bool showRecommendation = displayPage < 3 &&
      (((millis() - lastButtonAction) / INFO_SWITCH_MS) % 2 == 1);

  if (displayPage == 0) {
    if (showRecommendation) {
      label = "CO2 recommend";
      value = "Under 1000 ppm";
    } else {
      label = "CO2 average";
      value = showSessionAverage
                  ? averageText(co2Sum, co2Count, 0, " ppm")
                  : (isnan(co2ppm) ? String("Waiting...") : String(co2ppm, 0) + " ppm now");
    }
  } else if (displayPage == 1) {
    if (showRecommendation) {
      label = "Temp recommend";
      value = "18-20 C";
    } else {
      label = "Temp average";
      value = showSessionAverage
                  ? averageText(tempSum, tempCount, 1, " C")
                  : (isnan(temperatureC) ? String("Waiting...") : String(temperatureC, 1) + " C now");
    }
  } else if (displayPage == 2) {
    if (showRecommendation) {
      label = "RH recommend";
      value = "40-60 %";
    } else {
      label = "Humidity avg";
      value = showSessionAverage
                  ? averageText(humiditySum, humidityCount, 1, " %")
                  : (isnan(humidityRH) ? String("Waiting...") : String(humidityRH, 1) + " % now");
    }
  } else {
    label = "Noise avg (rel)";
    value = showSessionAverage
                ? averageText(noiseSum, noiseCount, 2, " ADC")
                : (isnan(currentNoiseLevel) ? String("Waiting...") : String(currentNoiseLevel, 2) + " ADC now");
  }

  writeLCDLine(0, label);
  writeLCDLine(1, value);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(BUTTON_PIN, INPUT); // Button module was measured: pressed HIGH, released LOW.
  Wire.begin();

  lcd.init();
  lcd.setRGB(0, 0, 0);
  displayAwake = false;
  showMessage("Sleep monitor", "Initializing...");

  bh1750OK = lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
  Serial.print(F("BH1750: "));
  Serial.println(bh1750OK ? F("OK") : F("NOT FOUND"));

  scd30.begin(Wire, 0x61);
  uint16_t error = scd30.startPeriodicMeasurement(0);
  scd30OK = (error == 0);
  Serial.print(F("SCD-30: "));
  Serial.println(scd30OK ? F("OK") : F("START FAILED"));

  if (!bh1750OK) {
    lcd.setRGB(180, 0, 0);
    showMessage("BH1750 error", "Check I2C/power");
  } else {
    state = WAITING_FOR_DARK;
    showMessage("Waiting for", "darkness...");
  }
  Serial.println(F("Start requires sustained darkness plus a 5-second hold; stop requires a 5-second hold."));
}

void loop() {
  unsigned long now = millis();
  checkButton();
  sampleMicrophone(now);
  readLightAndUpdateState(now);
  processThresholdButton(millis());

  if (now - lastSensorPoll >= SENSOR_POLL_MS) {
    lastSensorPoll = now;
    pollScd30();
  }

  if (now - lastLcdUpdate >= 500) {
    lastLcdUpdate = now;
    if (previewPreviousSummary &&
        now - lastButtonAction >= PREVIOUS_RESULT_TIMEOUT_MS) {
      previewPreviousSummary = false;
    }

    if (displayAwake && now - lastButtonAction >= DISPLAY_TIMEOUT_MS) {
      displayAwake = false;
      lcd.setRGB(0, 0, 0);
      Serial.println(F("Display asleep after inactivity"));
    }

    if (displayAwake) {
      if (thresholdHoldActive) {
        lcd.setRGB(255, 180, 0);
        showMessage("Hold the button", "for 5s");
      } else if (previewPreviousSummary && state != MONITORING) {
        lcd.setRGB(0, 160, 30);
        updateLCD();
      } else if (state != MONITORING && darkSince != 0) {
        lcd.setRGB(255, 180, 0);
        showMessage("Waiting to start", "Darkness held...");
      } else if (state == WAITING_FOR_DARK) {
        lcd.setRGB(0, 80, 180);
        if (isnan(lux)) showMessage("Waiting for", "light reading");
        else {
          writeLCDLine(0, "Waiting darkness");
          writeLCDLine(1, String(lux, 1) + " lux");
        }
      } else if (state == MONITORING || state == SHOWING_SUMMARY) {
        lcd.setRGB(state == MONITORING ? 0 : 0,
                   state == MONITORING ? 40 : 160,
                   state == MONITORING ? 180 : 30);
        updateLCD();
      }
    }
  }
}
