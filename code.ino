#include <Arduino.h>

// -------------------- Pins --------------------
const int PIN_LDR_AO   = A0;   // LDR output
const int PIN_MQ135_AO = A1;   // MQ-135 output

// Laser diode module control pin (in your project: D12/MISO -> S)
const int PIN_LASER_CTRL = 12;

// -------------------- Timing --------------------
const unsigned long SAMPLE_MS = 1000;
const unsigned long LASER_STABILIZE_MS = 50;

// -------------------- Laser/LDR -> algae density calibration --------------------
// Calibrate these two values on your setup:
// 1) clear water/no algae in the beam
// 2) max algae/thick sample you want to map to 100%
const int clearLdr = 850;   // <<< tune this
const int algaeLdr = 200;   // <<< tune this

// -------------------- MQ-135 (proxy) settings --------------------
const float ADC_VREF = 5.0; 
const int ADC_MAX = 1023; // <--- ADD THIS LINE (Use 4095 if you are on an ESP32)
// Many MQ-135 breakout boards use RL ≈ 10k on the module PCB.
// Change if your module documentation specifies a different RL.
const float RL_OHMS = 10000.0;

// R0 must be calibrated (clean air) for better relative results.
// If you don’t calibrate, treat the outputs as relative.
const float R0_OHMS = 20000.0;

const unsigned long WARMUP_MS = 30000;

// -------------------- Helpers --------------------
float readVoltage(int pin) {
  int adc = analogRead(pin);
  return (adc * ADC_VREF) / (float)ADC_MAX;
}

// Typical MQ-divider behavior on many MQ-135 modules.
float computeRs(float vOut) {
  float vcc = ADC_VREF;
  if (vOut < 0.01) vOut = 0.01;
  return RL_OHMS * (vcc / vOut - 1.0);
}

float ratioToVOCScore(float ratio) {
  // heuristic 0..100 based on deviation from 1.0
  float score = fabs(ratio - 1.0) * 500.0;
  if (score < 0) score = 0;
  if (score > 100) score = 100;
  return score;
}

float ratioToCO2Proxy(float ratio) {
  // MQ-135 cannot measure CO2 reliably; this is only a "proxy"
  float baseline = 400.0;
  float k = 1.2;
  float ppmish = baseline * pow(max(ratio, 0.1f), k);
  ppmish = constrain(ppmish, 350.0, 5000.0);
  return ppmish;
}

const char* categorizeVOC(float vocScore) {
  if (vocScore < 10) return "Low VOC";
  if (vocScore < 25) return "Mild VOC/odor";
  if (vocScore < 45) return "Strong VOC";
  if (vocScore < 70) return "High VOC/smoke-like";
  return "Very high VOC/contamination";
}

// Convert LDR reading to algae density percentage (0..100)
float ldrToAlgaeDensityPercent(int ldrValue) {
  // If algae increases -> LDR decreases (typical).
  // density% = (clear - current) / (clear - algae) * 100
  if (clearLdr == algaeLdr) return 0;

  float num = (float)(clearLdr - ldrValue);
  float den = (float)(clearLdr - algaeLdr);
  float pct = num / den * 100.0;

  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

void setup() {
  Serial.begin(115200);

  pinMode(PIN_LASER_CTRL, OUTPUT);
  digitalWrite(PIN_LASER_CTRL, LOW);

  Serial.println("Warming up MQ-135...");
  unsigned long t0 = millis();
  while (millis() - t0 < WARMUP_MS) delay(200);

  Serial.println("READY");
  Serial.println("CSV header:");
  Serial.println("t_ms,CO2_proxy_ppmish,VOC_score,Algae_density_percent,GasType");
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last < SAMPLE_MS) return;
  last = millis();

  // -------- MQ-135 --------
  float mqVout = readVoltage(PIN_MQ135_AO);
  float Rs = computeRs(mqVout);
  float ratio = Rs / R0_OHMS;

  float vocScore = ratioToVOCScore(ratio);
  float co2Proxy = ratioToCO2Proxy(ratio);
  const char* gasType = categorizeVOC(vocScore);

  // -------- Laser + LDR algae density --------
  digitalWrite(PIN_LASER_CTRL, HIGH);
  delay(LASER_STABILIZE_MS);

  int ldrValue = analogRead(PIN_LDR_AO);

  digitalWrite(PIN_LASER_CTRL, LOW);

  float algaeDensityPct = ldrToAlgaeDensityPercent(ldrValue);

  // -------- Serial Plotter CSV --------
  Serial.print(millis());
  Serial.print(",");
  Serial.print(co2Proxy, 1);
  Serial.print(",");
  Serial.print(vocScore, 1);
  Serial.print(",");
  Serial.print(algaeDensityPct, 1);
  Serial.print(",");
  Serial.println(gasType);

  // Human-readable line (optional)
  Serial.print("LDR=");
  Serial.print(ldrValue);
  Serial.print(" -> Algae=");
  Serial.print(algaeDensityPct, 1);
  Serial.print("% | ");
  Serial.print("Gas=");
  Serial.print(gasType);
  Serial.print(" | VOC_score=");
  Serial.print(vocScore, 1);
  Serial.print(" | CO2_proxy=");
  Serial.print(co2Proxy, 1);
  Serial.println(" ppmish");
}