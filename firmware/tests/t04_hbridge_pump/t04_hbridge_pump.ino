// Sprint 4 / t04 test sketch for the pump controller project — must pass on real hardware before being merged into the main firmware.
// Self-contained: all code lives in this single .ino, no shared lib/ folder.
// Pure hardware test: no WiFi/MQTT in this sketch.
//
// SAFETY: dry-running damages many pumps. Do NOT run 'pump on' without water/fluid
// present unless your pump is explicitly rated for dry-run. Keep the first power-on
// in a safe, observed state (pump disconnected from load or in a test basin).

#include <Arduino.h>
#include <stdarg.h>
#include <string.h>

#define SERIAL_BAUD 115200
#define FIRMWARE_NAME "pump_controller"
#define SPRINT_LABEL "Sprint 4"
#define CLI_TAG "CLI"
#define PUMP_TAG "PUMP"
#define CMD_BUFFER_SIZE 64
#define LOG_MSG_BUFFER_SIZE 160

// L298N control pins. Binary ON/OFF only: IN1 HIGH + IN2 LOW drives the pump
// forward (ON); IN1 LOW + IN2 LOW coasts (OFF). ENA must be tied HIGH via a
// jumper on the L298N board; if that jumper is removed, ENA_PIN below drives
// it HIGH from the ESP32 instead. [VERIFY FOR YOUR S3 BOARD]
#define L298N_IN1_PIN 4   // [VERIFY FOR YOUR S3 BOARD]
#define L298N_IN2_PIN 5   // [VERIFY FOR YOUR S3 BOARD]
#define L298N_ENA_PIN 6   // [VERIFY FOR YOUR S3 BOARD] — only needed if ENA jumper removed

// Adjustable default max continuous run time, in milliseconds. Change via the
// 'maxrun <seconds>' CLI command for bench testing, or edit this default.
#define DEFAULT_MAX_RUNTIME_MS 600000UL  // 10 minutes

enum LogLevel {
  LOG_ERROR = 0,
  LOG_WARN = 1,
  LOG_INFO = 2,
  LOG_DEBUG = 3
};

static LogLevel currentLogLevel = LOG_INFO;
static char cmdBuffer[CMD_BUFFER_SIZE];
static size_t cmdLen = 0;

static const char* levelName(LogLevel level) {
  switch (level) {
    case LOG_ERROR: return "ERROR";
    case LOG_WARN:  return "WARN";
    case LOG_INFO:  return "INFO";
    case LOG_DEBUG: return "DEBUG";
  }
  return "?";
}

static void logf(LogLevel level, const char* module, const char* fmt, ...) {
  if (level > currentLogLevel) {
    return;
  }
  char msg[LOG_MSG_BUFFER_SIZE];
  va_list args;
  va_start(args, fmt);
  vsnprintf(msg, sizeof(msg), fmt, args);
  va_end(args);
  Serial.print('[');
  Serial.print(millis());
  Serial.print("][");
  Serial.print(levelName(level));
  Serial.print("][");
  Serial.print(module);
  Serial.print("] ");
  Serial.println(msg);
}

// --- Pump control ---
static bool pumpOn = false;
static unsigned long pumpStartMs = 0;
static unsigned long maxRuntimeMs = DEFAULT_MAX_RUNTIME_MS;

static void pumpSetOff() {
  digitalWrite(L298N_IN1_PIN, LOW);
  digitalWrite(L298N_IN2_PIN, LOW);
  pumpOn = false;
}

static void pumpSetOn() {
  digitalWrite(L298N_IN1_PIN, HIGH);
  digitalWrite(L298N_IN2_PIN, LOW);
  pumpOn = true;
  pumpStartMs = millis();
}

static void pumpTick() {
  if (!pumpOn) return;
  unsigned long elapsed = millis() - pumpStartMs;
  if (elapsed >= maxRuntimeMs) {
    pumpSetOff();
    logf(LOG_WARN, PUMP_TAG, "auto-shutoff: max runtime reached (%lu ms)", maxRuntimeMs);
  }
}

// --- CLI ---
static void printHelp() {
  logf(LOG_INFO, CLI_TAG, "Available commands:");
  logf(LOG_INFO, CLI_TAG, "  help                 - list commands");
  logf(LOG_INFO, CLI_TAG, "  status               - pump state, elapsed run time, max run time");
  logf(LOG_INFO, CLI_TAG, "  pump on              - turn pump on (ensure fluid present!)");
  logf(LOG_INFO, CLI_TAG, "  pump off             - turn pump off");
  logf(LOG_INFO, CLI_TAG, "  maxrun <seconds>     - change max run time for bench testing");
  logf(LOG_INFO, CLI_TAG, "  reboot               - restart the device");
}

static void printStatus() {
  logf(LOG_INFO, CLI_TAG, "firmware=%s sprint=%s uptime=%lu ms", FIRMWARE_NAME, SPRINT_LABEL, (unsigned long)millis());
  if (pumpOn) {
    logf(LOG_INFO, CLI_TAG, "pump=ON elapsed=%lu ms max_runtime=%lu ms", (unsigned long)(millis() - pumpStartMs), maxRuntimeMs);
  } else {
    logf(LOG_INFO, CLI_TAG, "pump=OFF max_runtime=%lu ms", maxRuntimeMs);
  }
}

static void handleMaxrun(char* arg) {
  if (arg == NULL || strlen(arg) == 0) {
    logf(LOG_ERROR, CLI_TAG, "maxrun: missing argument (seconds)");
    return;
  }
  long seconds = atol(arg);
  if (seconds <= 0) {
    logf(LOG_ERROR, CLI_TAG, "maxrun: invalid value '%s'", arg);
    return;
  }
  maxRuntimeMs = (unsigned long)seconds * 1000UL;
  logf(LOG_INFO, CLI_TAG, "maxrun set to %lu seconds", (unsigned long)seconds);
}

static void handleCommand(char* line) {
  char* cmd = strtok(line, " ");
  if (cmd == NULL) return;

  if (strcmp(cmd, "help") == 0) {
    printHelp();
  } else if (strcmp(cmd, "status") == 0) {
    printStatus();
  } else if (strcmp(cmd, "pump") == 0) {
    char* sub = strtok(NULL, " ");
    if (sub == NULL) {
      logf(LOG_ERROR, CLI_TAG, "pump: missing subcommand (on|off)");
    } else if (strcmp(sub, "on") == 0) {
      pumpSetOn();
      logf(LOG_INFO, PUMP_TAG, "pump turned ON via CLI");
    } else if (strcmp(sub, "off") == 0) {
      pumpSetOff();
      logf(LOG_INFO, PUMP_TAG, "pump turned OFF via CLI");
    } else {
      logf(LOG_ERROR, CLI_TAG, "pump: unrecognized subcommand '%s'", sub);
    }
  } else if (strcmp(cmd, "maxrun") == 0) {
    handleMaxrun(strtok(NULL, " "));
  } else if (strcmp(cmd, "reboot") == 0) {
    logf(LOG_INFO, CLI_TAG, "rebooting now");
    ESP.restart();
  } else {
    logf(LOG_ERROR, CLI_TAG, "unrecognized command: '%s'", cmd);
  }
}

void setup() {
  pinMode(L298N_IN1_PIN, OUTPUT);
  pinMode(L298N_IN2_PIN, OUTPUT);
  pinMode(L298N_ENA_PIN, OUTPUT);
  digitalWrite(L298N_ENA_PIN, HIGH);  // only needed if ENA jumper removed
  pumpSetOff();  // pump boots OFF before anything else runs

  Serial.begin(SERIAL_BAUD);
  logf(LOG_INFO, CLI_TAG, "%s %s ready. Type 'help' for commands.", FIRMWARE_NAME, SPRINT_LABEL);
  logf(LOG_WARN, PUMP_TAG, "dry-run can damage the pump — ensure fluid present before 'pump on'");
}

void loop() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      cmdBuffer[cmdLen] = '\0';
      if (cmdLen > 0) handleCommand(cmdBuffer);
      cmdLen = 0;
      continue;
    }
    if (cmdLen < CMD_BUFFER_SIZE - 1) {
      cmdBuffer[cmdLen++] = c;
    } else {
      logf(LOG_ERROR, CLI_TAG, "input line too long, discarding");
      cmdLen = 0;
    }
  }

  pumpTick();
}
