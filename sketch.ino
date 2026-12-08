#include <Arduino.h>
#include "esp_timer.h"

// Pins (from Task A Wokwi circuit)
#define POT_PIN        4
#define RED_LED_PIN    5
#define GREEN_LED_PIN  6
#define BUZZER_PIN     7

// Test switches: 0 = FIFO / 1 = urgent-first, 0 = knob / 1 = scripted input
#define POLICY_URGENT_FIRST  1
#define USE_SCRIPTED_INPUT   1

// Timing parameters (Table 1)
#define SENSOR_PERIOD_MS     50
#define DISPLAY_PERIOD_MS    500
#define TREND_PERIOD_MS      200
#define TX_DELAY_MS          10

#define SENSOR_EXEC_US       3000
#define DISPLAY_EXEC_US      5000
#define TREND_EXEC_US        40000
#define LINK_EXEC_US         500
#define SIREN_EXEC_US        1000

#define URGENT_DEADLINE_US   20000
#define RISE_THRESHOLD       200

#define LEVEL_ALERT          1200
#define LEVEL_DANGER         2500

// Task priorities (higher number = higher priority)
#define PRIO_SIREN    5
#define PRIO_LINK     4
#define PRIO_SENSOR   3
#define PRIO_DISPLAY  2
#define PRIO_TREND    1
#define PRIO_LOGGER   0

// Message passed from sender -> link -> receiver
typedef enum { MSG_ROUTINE = 0, MSG_URGENT = 1 } MsgType;

typedef struct {
  MsgType  type;
  uint32_t id;
  int64_t  eventUs;
  int      level;
} Message;

QueueHandle_t transmitQueue;
QueueHandle_t receiveQueue;

// Shared river level, protected by mutex
SemaphoreHandle_t levelMutex;
int sharedLevel  = 0;
int sharedStatus = 0;
volatile int riverTrend = 0;

// Common clock: microseconds since all periodic tasks are released
static int64_t t0Us = 0;
static TickType_t       startTick;

static inline int64_t nowUs() { return esp_timer_get_time() - t0Us; }

static void waitForStart() {
  TickType_t now = xTaskGetTickCount();
  if (startTick > now) vTaskDelay(startTick - now);
}

// CPU demand by computation (not vTaskDelay), calibrated at startup
static volatile uint32_t sink;
static uint32_t itersPerMs = 1;

static void spin(uint32_t iters) {
  uint32_t x = sink;
  for (uint32_t i = 0; i < iters; i++) x = x * 1103515245u + 12345u;
  sink = x;
}

static void calibrateBurn() {
  const uint32_t N = 200000;
  int64_t a = esp_timer_get_time();
  spin(N);
  int64_t b = esp_timer_get_time();
  itersPerMs = (uint32_t)((uint64_t)N * 1000ULL / (uint64_t)(b - a));
}

static void burnUs(uint32_t us) {
  spin((uint32_t)((uint64_t)itersPerMs * us / 1000ULL));
}

// Fine-tune: time burnUs() itself and correct the rate
static void refineBurn() {
  for (int k = 0; k < 3; k++) {
    int64_t a = esp_timer_get_time();
    burnUs(20000);
    int64_t b = esp_timer_get_time();
    itersPerMs = (uint32_t)((uint64_t)itersPerMs * 20000ULL / (uint64_t)(b - a));
  }
}

// Logging: tasks queue records, LoggerTask prints them at lowest priority
typedef struct {
  char     kind;
  char     name[8];
  uint32_t id;
  int64_t  a, b, c;
  int      extra;
} LogRec;

QueueHandle_t logQueue;
volatile uint32_t logDropped = 0;

static void logJob(const char *name, uint32_t job, int64_t rel, int64_t start, int64_t fin) {
  LogRec r = {'J', "", job, rel, start, fin, 0};
  strncpy(r.name, name, sizeof(r.name) - 1);
  if (xQueueSend(logQueue, &r, 0) != pdTRUE) logDropped++;
}

static void logMsg(const Message &m, int64_t deliverUs) {
  LogRec r = {'M', "", m.id, m.eventUs, deliverUs, deliverUs - m.eventUs, 0};
  r.name[0] = (m.type == MSG_URGENT) ? 'U' : 'R';
  r.extra = (m.type == MSG_URGENT) ? (deliverUs - m.eventUs <= URGENT_DEADLINE_US) : -1;
  if (xQueueSend(logQueue, &r, 0) != pdTRUE) logDropped++;
}

void LoggerTask(void *) {
  LogRec r;
  for (;;) {
    xQueueReceive(logQueue, &r, portMAX_DELAY);
    if (r.kind == 'J') {
      Serial.printf("JOB,%s,%lu,%lld,%lld,%lld,%lld,%lld\n", r.name, (unsigned long)r.id,
                    r.a, r.b, r.c, r.b - r.a, r.c - r.a);
    } else {
      Serial.printf("MSG,%s%lu,%lld,%lld,%lld,%d\n", r.name, (unsigned long)r.id,
                    r.a, r.b, r.c, r.extra);
    }
  }
}

// Input: repeatable scripted profile or the knob
#if USE_SCRIPTED_INPUT
static int scriptedLevel(uint32_t sample) {
  uint32_t s = sample % 20;
  return (s < 4) ? 1000 : 1300;
}
#endif

static int readLevel(uint32_t sample) {
#if USE_SCRIPTED_INPUT
  return scriptedLevel(sample);
#else
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(POT_PIN);
  return (int)(sum / 8);
#endif
}

static int classify(int level) {
  if (level >= LEVEL_DANGER) return 2;
  if (level >= LEVEL_ALERT)  return 1;
  return 0;
}

// SensorTask (P3, 50 ms): read level, detect rapid rise, send urgent alert
void SensorTask(void *) {
  waitForStart();
  TickType_t lastWake = startTick;
  uint32_t job = 0, urgentCount = 0;
  int prevLevel = -1;

  for (;;) {
    int64_t release = (int64_t)job * SENSOR_PERIOD_MS * 1000;
    int64_t start   = nowUs();

    int level = readLevel(job);
    burnUs(SENSOR_EXEC_US);
    int status = classify(level);
    bool rapidRise = (prevLevel >= 0) && (level - prevLevel > RISE_THRESHOLD);
    prevLevel = level;

    xSemaphoreTake(levelMutex, portMAX_DELAY);
    sharedLevel  = level;
    sharedStatus = status;
    xSemaphoreGive(levelMutex);

    if (rapidRise) {
      Message m = {MSG_URGENT, ++urgentCount, 0, level};
      m.eventUs = nowUs();
      xQueueSend(transmitQueue, &m, 0);
    }
    int64_t finish = nowUs();
    logJob("SENSOR", job, release, start, finish);

    job++;
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(SENSOR_PERIOD_MS));
  }
}

// DisplayTask (P2, 500 ms): blink green LED, send routine status message
void DisplayTask(void *) {
  waitForStart();
  TickType_t lastWake = startTick;
  uint32_t job = 0, routineCount = 0;
  bool green = false;

  for (;;) {
    int64_t release = (int64_t)job * DISPLAY_PERIOD_MS * 1000;
    int64_t start   = nowUs();

    xSemaphoreTake(levelMutex, portMAX_DELAY);
    int level = sharedLevel;
    xSemaphoreGive(levelMutex);

    burnUs(DISPLAY_EXEC_US);
    green = !green;
    digitalWrite(GREEN_LED_PIN, green ? HIGH : LOW);

    Message m = {MSG_ROUTINE, ++routineCount, nowUs(), level};
    xQueueSend(transmitQueue, &m, 0);

    int64_t finish = nowUs();
    logJob("DISPLAY", job, release, start, finish);

    job++;
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(DISPLAY_PERIOD_MS));
  }
}

// TrendTask (P1, 200 ms): background CPU load
void TrendTask(void *) {
  waitForStart();
  TickType_t lastWake = startTick;
  uint32_t job = 0;
  int lastLevel = 0;

  for (;;) {
    int64_t release = (int64_t)job * TREND_PERIOD_MS * 1000;
    int64_t start   = nowUs();

    xSemaphoreTake(levelMutex, portMAX_DELAY);
    int level = sharedLevel;
    xSemaphoreGive(levelMutex);

    burnUs(TREND_EXEC_US);
    riverTrend = level - lastLevel;
    lastLevel = level;

    int64_t finish = nowUs();
    logJob("TREND", job, release, start, finish);

    job++;
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(TREND_PERIOD_MS));
  }
}

// LinkTask (P4): select next message by policy, 10 ms transmission
void LinkTask(void *) {
  const int MAX_PENDING = 16;
  Message pending[MAX_PENDING];
  int n = 0;
  uint32_t job = 0;

  for (;;) {
    Message m;
    if (n == 0) {
      xQueueReceive(transmitQueue, &m, portMAX_DELAY);
      pending[n++] = m;
    }
    while (n < MAX_PENDING && xQueueReceive(transmitQueue, &m, 0) == pdTRUE) {
      pending[n++] = m;
    }

    int64_t start = nowUs();

    int pick = 0;
#if POLICY_URGENT_FIRST
    for (int i = 0; i < n; i++) {
      if (pending[i].type == MSG_URGENT) { pick = i; break; }
    }
#endif
    m = pending[pick];
    for (int i = pick; i < n - 1; i++) pending[i] = pending[i + 1];
    n--;

    burnUs(LINK_EXEC_US);

    int64_t txEnd = nowUs() + (int64_t)TX_DELAY_MS * 1000;
    vTaskDelay(pdMS_TO_TICKS(TX_DELAY_MS));
    while (nowUs() < txEnd) vTaskDelay(1);

    xQueueSend(receiveQueue, &m, portMAX_DELAY);
    int64_t finish = nowUs();
    logJob("LINK", job, m.eventUs, start, finish);
    job++;
  }
}

// SirenTask (P5): receiver, urgent -> siren on, Normal status -> siren off
void SirenTask(void *) {
  bool sirenOn = false;
  uint32_t job = 0;

  for (;;) {
    Message m;
    xQueueReceive(receiveQueue, &m, portMAX_DELAY);
    int64_t start = nowUs();

    burnUs(SIREN_EXEC_US);
    if (m.type == MSG_URGENT) {
      digitalWrite(RED_LED_PIN, HIGH);
      tone(BUZZER_PIN, 1000);
      sirenOn = true;
    } else if (sirenOn && classify(m.level) == 0) {
      digitalWrite(RED_LED_PIN, LOW);
      noTone(BUZZER_PIN);
      sirenOn = false;
    }
    int64_t finish = nowUs();

    logMsg(m, finish);
    logJob("SIREN", job, m.eventUs, start, finish);
    job++;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(RED_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  analogReadResolution(12);

  calibrateBurn();
  refineBurn();
  Serial.printf("# Flood warning start. tick=%d Hz, itersPerMs=%lu, policy=%s, input=%s\n",
                configTICK_RATE_HZ, (unsigned long)itersPerMs,
                POLICY_URGENT_FIRST ? "URGENT_FIRST" : "FIFO",
                USE_SCRIPTED_INPUT ? "SCRIPTED" : "KNOB");

  transmitQueue = xQueueCreate(16, sizeof(Message));
  receiveQueue  = xQueueCreate(16, sizeof(Message));
  logQueue      = xQueueCreate(64, sizeof(LogRec));
  levelMutex    = xSemaphoreCreateMutex();

  // t0 = exact time of the common start tick
  TickType_t t = xTaskGetTickCount();
  while (xTaskGetTickCount() == t) {}
  int64_t tickUs = esp_timer_get_time();
  startTick = t + 1 + pdMS_TO_TICKS(100);
  t0Us = tickUs + 100000;

  xTaskCreate(SirenTask,   "Siren",   4096, NULL, PRIO_SIREN,   NULL);
  xTaskCreate(LinkTask,    "Link",    4096, NULL, PRIO_LINK,    NULL);
  xTaskCreate(SensorTask,  "Sensor",  4096, NULL, PRIO_SENSOR,  NULL);
  xTaskCreate(DisplayTask, "Display", 4096, NULL, PRIO_DISPLAY, NULL);
  xTaskCreate(TrendTask,   "Trend",   4096, NULL, PRIO_TREND,   NULL);
  xTaskCreate(LoggerTask,  "Logger",  4096, NULL, PRIO_LOGGER,  NULL);
}

// Remove Arduino loop task so it does not compete with TrendTask
void loop() {
  vTaskDelete(NULL);
}