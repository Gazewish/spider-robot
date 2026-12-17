#include <ESP8266WiFi.h>
#include <Servo.h>

// ============================================================================
// 基础配置
// ============================================================================

// 调试日志开关：
// 默认关闭(0)，避免 ESP8266 的 UART0 TX 向天问语音模块发送中文调试信息造成干扰；
// 如需插电脑用串口监视器调试，改为 1 即可。
#define ENABLE_DEBUG_LOG 0

#if ENABLE_DEBUG_LOG
  #define DBG_PRINT(x)    Serial.print(x)
  #define DBG_PRINTLN(x)  Serial.println(x)
#else
  #define DBG_PRINT(x)    do {} while (0)
  #define DBG_PRINTLN(x)  do {} while (0)
#endif

const char* WIFI_SSID = "spider";
const char* WIFI_PASS = "123456789";
const uint16_t WIFI_PORT = 8266;

const uint8_t NUMBER_OF_SERVOS = 8;
const uint8_t NUMBER_OF_ACE = 9; // 前 8 项为舵机目标角度，第 9 项为该步耗时(ms)

// 舵机引脚映射（已按你的 2-3-4-1 象限接法重映射，无需拔线重插！）
// 物理接线（USB 口朝前）：
//   左前(象限2): 1=大腿(D1/5),  2=小腿(D2/4)
//   左后(象限3): 3=大腿(D3/0),  4=小腿(D4/2)
//   右后(象限4): 5=大腿(D5/14), 6=小腿(D6/12)
//   右前(象限1): 7=大腿(D7/13), 8=小腿(D8/15)
// 动作表逻辑顺序：[0]右前小腿 [1]右前大腿 [2]右后大腿 [3]右后小腿 [4]左前小腿 [5]左前大腿 [6]左后大腿 [7]左后小腿
const uint8_t SERVO_PINS[NUMBER_OF_SERVOS] = { 15, 13, 14, 12, 4, 5, 0, 2 };

// 舵机零点微调偏移（按实际装机误差调整，单位：度）
int8_t servoCal[NUMBER_OF_SERVOS] = { 0, 0, 0, 0, 0, 0, 0, 0 };

// 舵机平滑插值刷新周期(ms)与启动防浪涌间隔(ms)
const uint16_t SERVO_UPDATE_MS = 10;
const uint16_t SERVO_ATTACH_STAGGER_MS = 30;
const uint16_t SINGLE_SERVO_CMD_TIMEOUT_MS = 500;

WiFiServer server(WIFI_PORT);
WiFiClient activeClient;
Servo servo[NUMBER_OF_SERVOS];

// ============================================================================
// 动作组定义（存放在 Flash 中，通过 pgm_read_word 安全读取）
// ============================================================================

// 00 零位（装机校准 / 语音：安静）
const uint16_t servoPrg00[][NUMBER_OF_ACE] PROGMEM = {
  {135, 45, 135, 45, 45, 135, 45, 135, 300}
};

// 01 待机（语音：停下）
const uint16_t servoPrg01[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 300}
};

// 02 前进
const uint16_t servoPrg02[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 30},
  {90, 90, 90, 110, 110, 90, 45, 90, 30},
  {70, 90, 90, 110, 110, 90, 45, 70, 30},
  {70, 90, 90, 90, 90, 90, 45, 70, 30},
  {70, 45, 135, 90, 90, 90, 90, 70, 30},
  {70, 45, 135, 110, 110, 90, 90, 70, 30},
  {90, 90, 135, 110, 110, 90, 90, 90, 30},
  {90, 90, 90, 110, 110, 135, 90, 90, 30},
  {70, 90, 90, 110, 110, 135, 90, 70, 30},
  {70, 90, 90, 110, 90, 135, 90, 70, 30},
  {70, 90, 90, 110, 110, 90, 90, 70, 30}
};

// 03 后退
const uint16_t servoPrg03[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 30},
  {90, 45, 90, 110, 110, 90, 90, 90, 30},
  {70, 45, 90, 110, 110, 90, 90, 70, 30},
  {70, 45, 90, 90, 90, 90, 90, 70, 30},
  {70, 90, 90, 90, 90, 135, 45, 70, 30},
  {70, 90, 90, 110, 110, 135, 45, 70, 30},
  {90, 90, 90, 110, 110, 135, 90, 90, 30},
  {90, 90, 135, 110, 110, 90, 90, 90, 30},
  {70, 90, 135, 110, 110, 90, 90, 70, 30},
  {70, 90, 135, 90, 110, 90, 90, 70, 30},
  {70, 90, 90, 110, 110, 90, 90, 70, 30}
};

// 04 左移
const uint16_t servoPrg04[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 30},
  {70, 90, 45, 90, 90, 90, 90, 70, 30},
  {70, 90, 45, 110, 110, 90, 90, 70, 30},
  {90, 90, 45, 110, 110, 90, 90, 90, 30},
  {90, 135, 90, 110, 110, 45, 90, 90, 30},
  {70, 135, 90, 110, 110, 45, 90, 70, 30},
  {70, 135, 90, 90, 90, 90, 90, 70, 30},
  {70, 90, 90, 90, 90, 90, 135, 70, 30},
  {70, 90, 90, 110, 110, 90, 135, 70, 30},
  {70, 90, 90, 110, 110, 90, 135, 90, 30},
  {70, 90, 90, 110, 110, 90, 90, 70, 30}
};

// 05 右移
const uint16_t servoPrg05[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 30},
  {70, 90, 90, 90, 90, 45, 90, 70, 30},
  {70, 90, 90, 110, 110, 45, 90, 70, 30},
  {90, 90, 90, 110, 110, 45, 90, 90, 30},
  {90, 90, 45, 110, 110, 90, 135, 90, 30},
  {70, 90, 45, 110, 110, 90, 135, 70, 30},
  {70, 90, 90, 90, 90, 90, 135, 70, 30},
  {70, 135, 90, 90, 90, 90, 90, 70, 30},
  {70, 135, 90, 110, 110, 90, 90, 70, 30},
  {90, 135, 90, 110, 110, 90, 90, 70, 30},
  {70, 90, 90, 110, 110, 90, 90, 70, 30}
};

// 06 左转
const uint16_t servoPrg06[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 30},
  {90, 90, 90, 110, 110, 90, 90, 90, 30},
  {90, 135, 90, 110, 110, 90, 135, 90, 30},
  {70, 135, 90, 110, 110, 90, 135, 70, 30},
  {70, 135, 90, 90, 90, 90, 135, 70, 30},
  {70, 135, 135, 90, 90, 135, 135, 70, 30},
  {70, 135, 135, 110, 110, 135, 135, 70, 30},
  {70, 90, 90, 110, 110, 90, 90, 70, 30}
};

// 07 右转
const uint16_t servoPrg07[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 30},
  {70, 90, 90, 90, 90, 90, 90, 70, 30},
  {70, 90, 45, 90, 90, 45, 90, 70, 30},
  {70, 90, 45, 110, 110, 45, 90, 70, 30},
  {90, 90, 45, 110, 110, 45, 90, 90, 30},
  {90, 45, 45, 110, 110, 45, 45, 90, 30},
  {70, 45, 45, 110, 110, 45, 45, 70, 30},
  {70, 90, 90, 110, 110, 90, 90, 70, 30}
};

// 08 躺（语音：趴下）
const uint16_t servoPrg08[][NUMBER_OF_ACE] PROGMEM = {
  {110, 90, 90, 70, 70, 90, 90, 110, 200}
};

// 09 打招呼
const uint16_t servoPrg09[][NUMBER_OF_ACE] PROGMEM = {
  {120, 90, 90, 110, 60, 90, 90, 70, 100},
  {70, 90, 90, 110, 110, 90, 90, 70, 100},
  {120, 90, 90, 110, 60, 90, 90, 70, 100},
  {70, 90, 90, 110, 110, 90, 90, 70, 100}
};

// 10 战斗
const uint16_t servoPrg10[][NUMBER_OF_ACE] PROGMEM = {
  {120, 90, 90, 110, 60, 90, 90, 70, 50},
  {120, 70, 70, 110, 60, 70, 70, 70, 50},
  {120, 110, 110, 110, 60, 110, 110, 70, 50},
  {120, 70, 70, 110, 60, 70, 70, 70, 50},
  {120, 110, 110, 110, 60, 110, 110, 70, 50},
  {70, 90, 90, 70, 110, 90, 90, 110, 50},
  {70, 70, 70, 70, 110, 70, 70, 110, 50},
  {70, 110, 110, 70, 110, 110, 110, 110, 50},
  {70, 70, 70, 70, 110, 70, 70, 110, 50},
  {70, 110, 110, 70, 110, 110, 110, 110, 50},
  {70, 90, 90, 70, 110, 90, 90, 110, 50}
};

// 11 俯卧撑（语音：浮动）
const uint16_t servoPrg11[][NUMBER_OF_ACE] PROGMEM = {
  {70, 90, 90, 110, 110, 90, 90, 70, 150},
  {100, 90, 90, 80, 80, 90, 90, 100, 200},
  {70, 90, 90, 110, 110, 90, 90, 70, 250},
  {100, 90, 90, 80, 80, 90, 90, 100, 300},
  {70, 90, 90, 110, 110, 90, 90, 70, 350},
  {100, 90, 90, 80, 80, 90, 90, 100, 650},
  {70, 90, 90, 110, 110, 90, 90, 70, 900},
  {135, 90, 90, 45, 45, 90, 90, 135, 100},
  {70, 90, 90, 45, 60, 90, 90, 135, 250},
  {70, 90, 90, 45, 110, 90, 90, 135, 250},
  {70, 90, 90, 110, 110, 90, 90, 70, 250}
};

// 12 睡觉
const uint16_t servoPrg12[][NUMBER_OF_ACE] PROGMEM = {
  {30, 90, 90, 150, 150, 90, 90, 30, 100},
  {30, 45, 135, 150, 150, 135, 45, 30, 100}
};

// 13 跳舞1
const uint16_t servoPrg13[][NUMBER_OF_ACE] PROGMEM = {
  {90, 90, 90, 90, 90, 90, 90, 90, 150},
  {50, 90, 90, 90, 90, 90, 90, 90, 80},
  {90, 90, 90, 130, 90, 90, 90, 90, 80},
  {90, 90, 90, 90, 90, 90, 90, 50, 80},
  {90, 90, 90, 90, 130, 90, 90, 90, 80},
  {50, 90, 90, 90, 90, 90, 90, 90, 80},
  {90, 90, 90, 130, 90, 90, 90, 90, 80},
  {90, 90, 90, 90, 90, 90, 90, 50, 80},
  {90, 90, 90, 90, 130, 90, 90, 90, 80},
  {90, 90, 90, 90, 90, 90, 90, 90, 150}
};

// 14 跳舞2
const uint16_t servoPrg14[][NUMBER_OF_ACE] PROGMEM = {
  {70, 45, 135, 110, 110, 135, 45, 70, 150},
  {115, 45, 135, 65, 110, 135, 45, 70, 80},
  {70, 45, 135, 110, 65, 135, 45, 115, 80},
  {115, 45, 135, 65, 110, 135, 45, 70, 80},
  {70, 45, 135, 110, 65, 135, 45, 115, 80},
  {115, 45, 135, 65, 110, 135, 45, 70, 80},
  {70, 45, 135, 110, 65, 135, 45, 115, 80},
  {115, 45, 135, 65, 110, 135, 45, 70, 80},
  {75, 45, 135, 105, 110, 135, 45, 70, 150}
};

// 15 跳舞3
const uint16_t servoPrg15[][NUMBER_OF_ACE] PROGMEM = {
  {70, 45, 45, 110, 110, 135, 135, 70, 150},
  {110, 45, 45, 60, 70, 135, 135, 70, 80},
  {70, 45, 45, 110, 110, 135, 135, 70, 80},
  {110, 45, 45, 110, 70, 135, 135, 120, 80},
  {70, 45, 45, 110, 110, 135, 135, 70, 80},
  {110, 45, 45, 60, 70, 135, 135, 70, 80},
  {70, 45, 45, 110, 110, 135, 135, 70, 80},
  {110, 45, 45, 110, 70, 135, 135, 120, 80},
  {70, 45, 45, 110, 110, 135, 135, 70, 80},
  {70, 90, 90, 110, 110, 90, 90, 70, 150}
};

// ============================================================================
// 统一动作注册表（修改循环次数或是否自动回待机，只需改这里）
// ============================================================================

#define FRAME_COUNT(arr) ((uint8_t)(sizeof(arr) / sizeof((arr)[0])))

struct ActionDef {
  char cmd;
  const uint16_t (*frames)[NUMBER_OF_ACE];
  uint8_t stepCount;
  uint8_t repeats;        // 循环次数
  bool returnToStandby;   // true: 完成后平滑回待机; false: 保持在当前姿态
  const char* name;
};

const ActionDef ACTIONS[] = {
  // 指令  动作数组     步数                     遍数  结束后回待机  名称
  { 'a', servoPrg06, FRAME_COUNT(servoPrg06),  5,   true,        "左转"   },
  { 'b', servoPrg02, FRAME_COUNT(servoPrg02),  5,   true,        "前进"   },
  { 'c', servoPrg07, FRAME_COUNT(servoPrg07),  5,   true,        "右转"   },
  { 'd', servoPrg04, FRAME_COUNT(servoPrg04),  5,   true,        "左移"   },
  { 'e', servoPrg03, FRAME_COUNT(servoPrg03),  5,   true,        "后退"   },
  { 'f', servoPrg05, FRAME_COUNT(servoPrg05),  5,   true,        "右移"   },
  { 'g', servoPrg01, FRAME_COUNT(servoPrg01),  1,   false,       "待机"   }, // 语音：停下
  { 'h', servoPrg09, FRAME_COUNT(servoPrg09),  3,   true,        "打招呼" },
  { 'i', servoPrg11, FRAME_COUNT(servoPrg11),  2,   true,        "俯卧撑" }, // 语音：浮动
  { 'j', servoPrg08, FRAME_COUNT(servoPrg08),  1,   false,       "躺"     }, // 语音：趴下（保持）
  { 'k', servoPrg10, FRAME_COUNT(servoPrg10),  3,   true,        "战斗"   },
  { 'l', servoPrg12, FRAME_COUNT(servoPrg12),  1,   false,       "睡觉"   }, // 语音：睡觉（保持）
  { 'm', servoPrg13, FRAME_COUNT(servoPrg13),  2,   true,        "跳舞1"  },
  { 'n', servoPrg14, FRAME_COUNT(servoPrg14),  2,   true,        "跳舞2"  },
  { 'o', servoPrg15, FRAME_COUNT(servoPrg15),  2,   true,        "跳舞3"  },
  { 'p', servoPrg00, FRAME_COUNT(servoPrg00),  1,   false,       "零位"   }  // 语音：安静（保持，便于装机校准）
};

const uint8_t ACTION_COUNT = (uint8_t)(sizeof(ACTIONS) / sizeof(ACTIONS[0]));
const uint8_t STANDBY_ACTION_INDEX = 6; // ACTIONS[6] == 'g' 待机

// ============================================================================
// 非阻塞动作状态机 & WiFi 单舵机解析状态
// ============================================================================

struct MotionState {
  const ActionDef* action;
  bool running;
  uint8_t stepIndex;
  uint8_t repeatDone;
  int16_t currentPos[NUMBER_OF_SERVOS];
  int16_t startPos[NUMBER_OF_SERVOS];
  int16_t targetPos[NUMBER_OF_SERVOS];
  uint16_t stepDurationMs;
  unsigned long stepStartMs;
  unsigned long lastTickMs;
};

MotionState motion;

// WiFi 单舵机指令 ('s'~'z' + 3 位数字，例如 "s090") 的非阻塞接收状态
int8_t pendingServoIdx = -1;
char pendingDigits[3];
uint8_t pendingDigitCount = 0;
unsigned long pendingServoStartMs = 0;

// ============================================================================
// 舵机控制与状态机实现
// ============================================================================

static int16_t clampAngle(int angle) {
  if (angle < 0) return 0;
  if (angle > 180) return 180;
  return (int16_t)angle;
}

static void writeServoSafe(uint8_t idx, int16_t logicalAngle) {
  if (idx >= NUMBER_OF_SERVOS) {
    return;
  }
  int16_t clampedLogical = clampAngle(logicalAngle);
  int16_t physicalAngle = clampAngle((int)clampedLogical + (int)servoCal[idx]);
  motion.currentPos[idx] = clampedLogical;
  servo[idx].write(physicalAngle);
}

static const ActionDef* findAction(char cmd) {
  for (uint8_t i = 0; i < ACTION_COUNT; i++) {
    if (ACTIONS[i].cmd == cmd) {
      return &ACTIONS[i];
    }
  }
  return NULL;
}

static void loadStep(uint8_t stepIdx) {
  motion.stepIndex = stepIdx;
  for (uint8_t j = 0; j < NUMBER_OF_SERVOS; j++) {
    motion.startPos[j] = motion.currentPos[j];
    motion.targetPos[j] = (int16_t)pgm_read_word(&motion.action->frames[stepIdx][j]);
  }
  uint16_t dur = pgm_read_word(&motion.action->frames[stepIdx][NUMBER_OF_ACE - 1]);
  motion.stepDurationMs = (dur < SERVO_UPDATE_MS) ? SERVO_UPDATE_MS : dur;
  motion.stepStartMs = millis();
  motion.lastTickMs = motion.stepStartMs;
}

static void startActionDef(const ActionDef* act, const char* source) {
  (void)source;
  if (act == NULL) {
    return;
  }
  motion.action = act;
  motion.running = true;
  motion.repeatDone = 0;
  loadStep(0);

  DBG_PRINT("[");
  DBG_PRINT(source);
  DBG_PRINT("] 执行动作: ");
  DBG_PRINT(act->name);
  DBG_PRINT(" (cmd=");
  DBG_PRINT(act->cmd);
  DBG_PRINT(", repeats=");
  DBG_PRINT(act->repeats);
  DBG_PRINTLN(")");
}

static bool dispatchActionCommand(char cmd, const char* source) {
  const ActionDef* act = findAction(cmd);
  if (act == NULL) {
    return false;
  }
  startActionDef(act, source);
  return true;
}

static void updateMotion() {
  if (!motion.running || motion.action == NULL) {
    return;
  }

  unsigned long now = millis();
  if (now - motion.lastTickMs < SERVO_UPDATE_MS) {
    return;
  }
  motion.lastTickMs = now;

  unsigned long elapsed = now - motion.stepStartMs;
  if (elapsed < motion.stepDurationMs) {
    // 线性平滑插值，减小 8 舵机同时跳变造成的锂电池电流冲击
    for (uint8_t j = 0; j < NUMBER_OF_SERVOS; j++) {
      long delta = (long)(motion.targetPos[j] - motion.startPos[j]);
      int16_t pos = motion.startPos[j] + (int16_t)(delta * (long)elapsed / (long)motion.stepDurationMs);
      writeServoSafe(j, pos);
    }
    return;
  }

  // 当前步到位，写入精确目标角度
  for (uint8_t j = 0; j < NUMBER_OF_SERVOS; j++) {
    writeServoSafe(j, motion.targetPos[j]);
  }

  uint8_t nextStep = motion.stepIndex + 1;
  if (nextStep < motion.action->stepCount) {
    loadStep(nextStep);
    return;
  }

  // 完成 1 遍完整动作
  motion.repeatDone++;
  if (motion.repeatDone < motion.action->repeats) {
    loadStep(0);
    return;
  }

  // 所有遍数完成：循环动作平滑回待机，静态姿态保持不动
  if (motion.action->returnToStandby) {
    startActionDef(&ACTIONS[STANDBY_ACTION_INDEX], "AUTO");
  } else {
    motion.running = false;
    DBG_PRINT("动作完成并保持姿态: ");
    DBG_PRINTLN(motion.action->name);
  }
}

// ============================================================================
// 串口（天问语音模块）与 WiFi 非阻塞指令接收
// ============================================================================

static void resetPendingServoCmd() {
  pendingServoIdx = -1;
  pendingDigitCount = 0;
}

static void handleSerialInput() {
  // 单字节即时读取：兼容天问语音模块发送的不带 '\n' 的单字母指令，零超时延迟
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n' || c == ' ') {
      continue;
    }
    if (!dispatchActionCommand(c, "SERIAL")) {
      DBG_PRINT("[SERIAL] 忽略未知指令: ");
      DBG_PRINTLN(c);
    }
  }
}

static void handleWifiByte(char c) {
  // 正在等待单舵机指令的 3 位角度数字
  if (pendingServoIdx >= 0) {
    if (c >= '0' && c <= '9') {
      pendingDigits[pendingDigitCount++] = c;
      if (pendingDigitCount == 3) {
        int16_t angle = (pendingDigits[0] - '0') * 100
                      + (pendingDigits[1] - '0') * 10
                      + (pendingDigits[2] - '0');
        motion.running = false; // 手动单舵机调试时停止当前动作组
        writeServoSafe((uint8_t)pendingServoIdx, angle);

        DBG_PRINT("[WIFI] 舵机");
        DBG_PRINT(pendingServoIdx);
        DBG_PRINT(" -> ");
        DBG_PRINTLN(clampAngle(angle));
        resetPendingServoCmd();
      }
      return;
    }
    // 收到非数字字符：取消未完成的单舵机指令，并继续按普通指令解析该字节
    resetPendingServoCmd();
  }

  if (c == '\r' || c == '\n' || c == ' ') {
    return;
  }

  // 's'~'z' 对应舵机 0~7 的单控指令，后跟 3 位数字（如 "s090"）
  if (c >= 's' && c <= 'z') {
    pendingServoIdx = (int8_t)(c - 's');
    pendingDigitCount = 0;
    pendingServoStartMs = millis();
    return;
  }

  if (!dispatchActionCommand(c, "WIFI")) {
    DBG_PRINT("[WIFI] 忽略未知指令: ");
    DBG_PRINTLN(c);
  }
}

static void handleWifiInput() {
  // 单舵机指令接收超时保护
  if (pendingServoIdx >= 0 && (millis() - pendingServoStartMs > SINGLE_SERVO_CMD_TIMEOUT_MS)) {
    resetPendingServoCmd();
  }

  // 接受新客户端（非阻塞，不锁死串口）
  WiFiClient newClient = server.available();
  if (newClient) {
    if (activeClient && activeClient.connected()) {
      activeClient.stop();
    }
    activeClient = newClient;
    resetPendingServoCmd();
    DBG_PRINTLN("[WIFI] 客户端已连接");
  }

  if (activeClient) {
    while (activeClient.available() > 0) {
      handleWifiByte((char)activeClient.read());
    }
    if (!activeClient.connected()) {
      activeClient.stop();
      resetPendingServoCmd();
      DBG_PRINTLN("[WIFI] 客户端已断开");
    }
  }
}

// ============================================================================
// Arduino 入口
// ============================================================================

void setup() {
  Serial.begin(115200);
  DBG_PRINTLN("\n四足蜘蛛机器人启动中...");

  // 配置并开启 WiFi 热点
  IPAddress softLocal(192, 168, 1, 101);
  IPAddress softGateway(192, 168, 1, 101);
  IPAddress softSubnet(255, 255, 255, 0);
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(softLocal, softGateway, softSubnet);
  WiFi.softAP(WIFI_SSID, WIFI_PASS);
  server.begin();

  DBG_PRINT("WiFi 热点已创建，IP: ");
  DBG_PRINTLN(WiFi.softAPIP());

  // 初始化状态机并分时上电挂载舵机到待机位置，降低启动瞬间电流尖峰
  motion.action = &ACTIONS[STANDBY_ACTION_INDEX];
  motion.running = false;
  motion.stepIndex = 0;
  motion.repeatDone = 0;

  for (uint8_t i = 0; i < NUMBER_OF_SERVOS; i++) {
    int16_t initAngle = (int16_t)pgm_read_word(&servoPrg01[0][i]);
    motion.currentPos[i] = initAngle;
    int16_t physicalAngle = clampAngle((int)initAngle + (int)servoCal[i]);
    servo[i].write(physicalAngle); // 先预设目标脉宽，再 attach 避免上电抽搐
    servo[i].attach(SERVO_PINS[i]);
    delay(SERVO_ATTACH_STAGGER_MS);
  }

  DBG_PRINTLN("舵机已初始化到待机位置，就绪。");
}

void loop() {
  handleSerialInput(); // 语音模块串口指令（随时响应）
  handleWifiInput();   // WiFi 手机遥控指令（与语音并发不互斥）
  updateMotion();      // 非阻塞平滑插值推进舵机动作
  yield();             // 喂狗并让出时间片给 ESP8266 WiFi 协议栈
}
