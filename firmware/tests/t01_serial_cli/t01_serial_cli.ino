// Sprint 1 / t01 test sketch for the pump controller project — must pass on real hardware before being merged into the main firmware.
// Self-contained: all code lives in this single .ino, no shared lib/ folder.

#include <Arduino.h>
#include <stdarg.h>
#include <string.h>

#define SERIAL_BAUD 115200
#define FIRMWARE_NAME "pump_controller"
#define SPRINT_LABEL "Sprint 1"
#define CLI_TAG "CLI"
#define CMD_BUFFER_SIZE 64
#define LOG_MSG_BUFFER_SIZE 160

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

static void printHelp() {
  logf(LOG_INFO, CLI_TAG, "Available commands:");
  logf(LOG_INFO, CLI_TAG, "  help                       - list commands");
  logf(LOG_INFO, CLI_TAG, "  status                     - firmware/sprint, free heap, uptime");
  logf(LOG_INFO, CLI_TAG, "  loglevel <ERROR|WARN|INFO|DEBUG> - set runtime log level");
  logf(LOG_INFO, CLI_TAG, "  reboot                     - restart the device");
}

static void printStatus() {
  logf(LOG_INFO, CLI_TAG, "firmware=%s sprint=%s", FIRMWARE_NAME, SPRINT_LABEL);
  logf(LOG_INFO, CLI_TAG, "free_heap=%lu bytes", (unsigned long)ESP.getFreeHeap());
  logf(LOG_INFO, CLI_TAG, "uptime=%lu ms", (unsigned long)millis());
}

static bool parseLevel(const char* name, LogLevel* outLevel) {
  if (strcmp(name, "ERROR") == 0) { *outLevel = LOG_ERROR; return true; }
  if (strcmp(name, "WARN") == 0)  { *outLevel = LOG_WARN;  return true; }
  if (strcmp(name, "INFO") == 0)  { *outLevel = LOG_INFO;  return true; }
  if (strcmp(name, "DEBUG") == 0) { *outLevel = LOG_DEBUG; return true; }
  return false;
}

static void handleLoglevel(char* arg) {
  if (arg == NULL || strlen(arg) == 0) {
    logf(LOG_ERROR, CLI_TAG, "loglevel: missing argument (ERROR|WARN|INFO|DEBUG)");
    return;
  }
  LogLevel level;
  if (!parseLevel(arg, &level)) {
    logf(LOG_ERROR, CLI_TAG, "loglevel: unrecognized level '%s'", arg);
    return;
  }
  currentLogLevel = level;
  logf(LOG_INFO, CLI_TAG, "loglevel set to %s", arg);
}

static void handleCommand(char* line) {
  char* cmd = strtok(line, " ");
  if (cmd == NULL) {
    return;
  }

  if (strcmp(cmd, "help") == 0) {
    printHelp();
  } else if (strcmp(cmd, "status") == 0) {
    printStatus();
  } else if (strcmp(cmd, "loglevel") == 0) {
    char* arg = strtok(NULL, " ");
    handleLoglevel(arg);
  } else if (strcmp(cmd, "reboot") == 0) {
    logf(LOG_INFO, CLI_TAG, "rebooting now");
    ESP.restart();
  } else {
    logf(LOG_ERROR, CLI_TAG, "unrecognized command: '%s'", cmd);
  }
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  logf(LOG_INFO, CLI_TAG, "%s %s ready. Type 'help' for commands.", FIRMWARE_NAME, SPRINT_LABEL);
}

void loop() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();

    if (c == '\r') {
      continue;
    }

    if (c == '\n') {
      cmdBuffer[cmdLen] = '\0';
      if (cmdLen > 0) {
        handleCommand(cmdBuffer);
      }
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
}
