// UnitChecker: Cardputer ADV の Grove 端子につないだ Unit を 1 台ずつ確認する。
//
// 本体のキー、または USB シリアル (115200) の同じ文字で切り替える。
//   1 I2C スキャン / 2 Joystick2 / 3 Mini OLED / 4 Mini PDM / 0 メニュー
// 起動時に Joystick2 が見つかれば、その画面から始める。
// LoRa、Wi-Fi、Bluetooth は初期化しない。スピーカーも使わない。

#include <M5Cardputer.h>
#include <M5UnitMiniOLED.h>

namespace {

constexpr const char *kVersion = "1.0.0";

// Grove (HY2.0-4P): 黄 = G2 (SDA / PDM DAT)、白 = G1 (SCL / PDM CLK)
constexpr int kPinYellow = 2;
constexpr int kPinWhite = 1;
constexpr uint32_t kI2cFreq = 100000;

constexpr uint8_t kJoystickAddr = 0x63;
constexpr uint8_t kOledAddr = 0x3C;

// Joystick2 のレジスター。M5Unit-Joystick2 の公開ヘッダーと同じ値。
constexpr uint8_t kRegAdc16 = 0x00;
constexpr uint8_t kRegButton = 0x20;
constexpr uint8_t kRegRgb = 0x30;
constexpr uint8_t kRegOffset12 = 0x50;
constexpr uint8_t kRegFirmware = 0xFE;

enum class Mode { Menu, Scan, Joystick, Oled, Pdm };

Mode mode = Mode::Menu;
M5Canvas canvas(&M5Cardputer.Display);
uint32_t lastDraw = 0;
uint32_t lastReport = 0;

struct JoystickState {
  bool online = false;
  uint8_t firmware = 0;
  uint16_t rawX = 0, rawY = 0;
  int16_t x = 0, y = 0;
  bool pressed = false;
  int16_t minX = 0, maxX = 0, minY = 0, maxY = 0;
  uint32_t presses = 0;
  uint32_t errors = 0;
};
JoystickState joy;

M5UnitMiniOLED *oled = nullptr;
bool oledReady = false;

m5::Mic_Class pdmMic;
constexpr size_t kPdmSamples = 256;
int16_t pdmBuffer[2][kPdmSamples];
uint8_t pdmIndex = 0;
int32_t pdmLevel = 0;
bool pdmReady = false;

void beginGroveI2c() {
  M5.Ex_I2C.begin(I2C_NUM_0, kPinYellow, kPinWhite);
}

void leaveMode() {
  if (mode == Mode::Pdm) {
    pdmMic.end();
    pdmReady = false;
  }
  if (mode == Mode::Oled && oledReady) {
    oled->fillScreen(TFT_BLACK);
  }
  if (mode == Mode::Joystick && joy.online) {
    const uint8_t off[4] = {0, 0, 0, 0};
    M5.Ex_I2C.writeRegister(kJoystickAddr, kRegRgb, off, sizeof(off), kI2cFreq);
  }
}

void header(const char *title) {
  canvas.fillSprite(TFT_BLACK);
  canvas.setFont(&fonts::lgfxJapanGothic_16);
  canvas.setTextColor(TFT_WHITE, TFT_BLACK);
  canvas.setCursor(4, 2);
  canvas.print(title);
  canvas.drawFastHLine(0, 20, canvas.width(), TFT_DARKGREY);
  canvas.setCursor(0, 26);
}

void line(uint16_t color, const char *format, ...) {
  char text[96];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  canvas.setTextColor(color, TFT_BLACK);
  canvas.setCursor(4, canvas.getCursorY());
  canvas.println(text);
}

void footer() {
  canvas.setFont(&fonts::lgfxJapanGothic_12);
  canvas.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  canvas.setCursor(4, 120);
  canvas.print("1:スキャン 2:スティック 3:OLED 4:PDM");
  canvas.pushSprite(0, 0);
}

void runScan() {
  bool found[120] = {};
  M5.Ex_I2C.scanID(found, kI2cFreq);
  header("I2C スキャン");
  int count = 0;
  Serial.print("SCAN");
  for (int address = 8; address < 0x78; ++address) {
    if (!found[address]) {
      continue;
    }
    ++count;
    const char *name = address == kJoystickAddr ? "Joystick2"
                       : address == kOledAddr   ? "Mini OLED"
                                                : "不明な機器";
    if (count <= 4) {
      line(TFT_GREEN, "0x%02X %s", address, name);
    }
    Serial.printf(" 0x%02X", address);
  }
  Serial.printf(" count=%d\n", count);
  if (count == 0) {
    line(TFT_YELLOW, "見つかりません");
    line(TFT_WHITE, "Mini PDM は I2C ではありません");
  }
  footer();
}

bool readJoystick() {
  uint8_t adc[4];
  int16_t offset[2];
  uint8_t button = 1;
  const bool ok = M5.Ex_I2C.readRegister(kJoystickAddr, kRegAdc16, adc, sizeof(adc), kI2cFreq) &&
                  M5.Ex_I2C.readRegister(kJoystickAddr, kRegOffset12, reinterpret_cast<uint8_t *>(offset),
                                         sizeof(offset), kI2cFreq) &&
                  M5.Ex_I2C.readRegister(kJoystickAddr, kRegButton, &button, 1, kI2cFreq);
  if (!ok) {
    ++joy.errors;
    joy.online = false;
    return false;
  }
  joy.rawX = adc[0] | (adc[1] << 8);
  joy.rawY = adc[2] | (adc[3] << 8);
  joy.x = offset[0];
  joy.y = offset[1];
  joy.minX = std::min(joy.minX, joy.x);
  joy.maxX = std::max(joy.maxX, joy.x);
  joy.minY = std::min(joy.minY, joy.y);
  joy.maxY = std::max(joy.maxY, joy.y);
  const bool pressed = button == 0;
  if (pressed && !joy.pressed) {
    ++joy.presses;
  }
  joy.pressed = pressed;
  return true;
}

bool connectJoystick() {
  if (!M5.Ex_I2C.scanID(kJoystickAddr, kI2cFreq)) {
    return false;
  }
  const uint32_t errors = joy.errors;
  joy = JoystickState{};
  joy.errors = errors;
  joy.online = M5.Ex_I2C.readRegister(kJoystickAddr, kRegFirmware, &joy.firmware, 1, kI2cFreq);
  return joy.online;
}

void drawJoystick() {
  header("Joystick2");
  if (!joy.online) {
    line(TFT_YELLOW, "0x63 が応答しません");
    line(TFT_WHITE, "Grove ケーブルを挿し直してください");
    footer();
    return;
  }
  line(TFT_WHITE, "X %6d", joy.x);
  line(TFT_WHITE, "Y %6d", joy.y);
  line(joy.pressed ? TFT_GREEN : TFT_WHITE, "ボタン %s", joy.pressed ? "押下中" : "離れています");
  line(TFT_LIGHTGREY, "押した回数 %lu", static_cast<unsigned long>(joy.presses));

  constexpr int size = 88, left = 146, top = 26;
  canvas.drawRect(left, top, size, size, TFT_DARKGREY);
  canvas.drawFastHLine(left, top + size / 2, size, TFT_DARKGREY);
  canvas.drawFastVLine(left + size / 2, top, size, TFT_DARKGREY);
  const int px = left + size / 2 + constrain(static_cast<int>(joy.x), -4095, 4095) * (size / 2 - 6) / 4095;
  const int py = top + size / 2 - constrain(static_cast<int>(joy.y), -4095, 4095) * (size / 2 - 6) / 4095;
  canvas.fillCircle(px, py, 5, joy.pressed ? TFT_GREEN : TFT_WHITE);
  footer();
}

void tickJoystick(uint32_t now) {
  if (now - lastDraw < 40) {
    return;
  }
  lastDraw = now;
  if (!joy.online && !connectJoystick()) {
    drawJoystick();
    if (now - lastReport >= 1000) {
      lastReport = now;
      Serial.println("JOY online=0");
    }
    delay(200);
    return;
  }
  const bool wasPressed = joy.pressed;
  if (readJoystick()) {
    // Unit の LED は、離している間は弱い白、押している間は緑。
    const uint8_t rgb[4] = {static_cast<uint8_t>(joy.pressed ? 0 : 8), static_cast<uint8_t>(joy.pressed ? 40 : 8),
                            static_cast<uint8_t>(joy.pressed ? 0 : 8), 0};
    if (wasPressed != joy.pressed || lastReport == 0) {
      M5.Ex_I2C.writeRegister(kJoystickAddr, kRegRgb, rgb, sizeof(rgb), kI2cFreq);
    }
  }
  drawJoystick();
  if (now - lastReport >= 250 || wasPressed != joy.pressed) {
    lastReport = now;
    Serial.printf(
        "JOY online=%d fw=%u raw=%u,%u x=%d y=%d button=%d presses=%lu "
        "range=%d..%d,%d..%d errors=%lu\n",
        joy.online, joy.firmware, joy.rawX, joy.rawY, joy.x, joy.y, joy.pressed,
        static_cast<unsigned long>(joy.presses), joy.minX, joy.maxX, joy.minY, joy.maxY,
        static_cast<unsigned long>(joy.errors));
  }
}

void enterOled() {
  oledReady = false;
  if (M5.Ex_I2C.scanID(kOledAddr, kI2cFreq)) {
    if (oled == nullptr) {
      oled = new M5UnitMiniOLED(kPinYellow, kPinWhite, 400000, I2C_NUM_0, kOledAddr);
    }
    oledReady = oled->init();
  }
  header("Mini OLED");
  if (oledReady) {
    oled->setRotation(1);
    oled->fillScreen(TFT_BLACK);
    oled->setTextColor(TFT_WHITE);
    oled->setCursor(2, 2);
    oled->print("OK");
    oled->drawRect(0, 0, oled->width(), oled->height(), TFT_WHITE);
    line(TFT_GREEN, "0x3C 応答あり");
    line(TFT_WHITE, "OLED に枠と OK が出れば正常");
  } else {
    line(TFT_YELLOW, "0x3C が応答しません");
  }
  Serial.printf("OLED online=%d\n", oledReady);
  footer();
}

void enterPdm() {
  // Grove を I2C から PDM へ切り替える。別の画面へ移ると I2C に戻す。
  M5.Ex_I2C.release();
  auto config = pdmMic.config();
  config.pin_data_in = kPinYellow;
  config.pin_ws = kPinWhite;
  config.pin_bck = I2S_PIN_NO_CHANGE;
  config.pin_mck = I2S_PIN_NO_CHANGE;
  config.sample_rate = 16000;
  config.stereo = false;
  config.i2s_port = I2S_NUM_0;
  pdmMic.config(config);
  pdmReady = pdmMic.begin();
  pdmLevel = 0;
}

void tickPdm(uint32_t now) {
  if (pdmReady && pdmMic.record(pdmBuffer[pdmIndex], kPdmSamples, 16000)) {
    // 録音は 2 面のバッファーを交互に使う。書き込み中でない側を読む。
    pdmIndex ^= 1;
    int16_t low = INT16_MAX, high = INT16_MIN;
    for (const int16_t sample : pdmBuffer[pdmIndex]) {
      low = std::min(low, sample);
      high = std::max(high, sample);
    }
    pdmLevel = std::max<int32_t>(high - low, pdmLevel * 9 / 10);
  }
  if (now - lastDraw < 50) {
    return;
  }
  lastDraw = now;
  header("Mini PDM");
  if (pdmReady) {
    line(TFT_WHITE, "音の大きさ %ld", static_cast<long>(pdmLevel));
    line(TFT_LIGHTGREY, "話しかけて棒が伸びれば正常");
    canvas.drawRect(4, 80, 232, 20, TFT_DARKGREY);
    canvas.fillRect(6, 82, std::min<int32_t>(228, pdmLevel * 228 / 20000), 16, TFT_GREEN);
  } else {
    line(TFT_YELLOW, "マイクを開始できません");
  }
  footer();
  if (now - lastReport >= 250) {
    lastReport = now;
    Serial.printf("PDM ready=%d level=%ld\n", pdmReady, static_cast<long>(pdmLevel));
  }
}

void drawMenu() {
  header("Unit チェッカー");
  line(TFT_WHITE, "Unit を Grove に 1 台つなぐ");
  line(TFT_WHITE, "番号キーで確認を始める");
  line(TFT_LIGHTGREY, "0: この画面に戻る");
  footer();
}

void setMode(Mode next) {
  leaveMode();
  const bool fromPdm = mode == Mode::Pdm;
  mode = next;
  lastDraw = 0;
  lastReport = 0;
  if (fromPdm && next != Mode::Pdm) {
    beginGroveI2c();
  }
  switch (mode) {
    case Mode::Menu: drawMenu(); break;
    case Mode::Scan: runScan(); break;
    case Mode::Joystick: joy = JoystickState{}; break;
    case Mode::Oled: enterOled(); break;
    case Mode::Pdm: enterPdm(); break;
  }
}

void handleKey(char key) {
  switch (key) {
    case '0':
    case '`': setMode(Mode::Menu); break;
    case '1': setMode(Mode::Scan); break;
    case '2': setMode(Mode::Joystick); break;
    case '3': setMode(Mode::Oled); break;
    case '4': setMode(Mode::Pdm); break;
    case '?':
      Serial.printf("INFO unit-checker=%s board=%d grove=%d,%d\n", kVersion, static_cast<int>(M5.getBoard()),
                    M5.Ex_I2C.getSDA(), M5.Ex_I2C.getSCL());
      break;
    default: break;
  }
}

}  // namespace

void setup() {
  auto config = M5.config();
  config.internal_spk = false;
  config.internal_mic = false;
  M5Cardputer.begin(config, true);
  Serial.begin(115200);
  M5Cardputer.Display.setRotation(1);
  canvas.createSprite(M5Cardputer.Display.width(), M5Cardputer.Display.height());
  beginGroveI2c();
  delay(100);
  handleKey('?');
  setMode(M5.Ex_I2C.scanID(kJoystickAddr, kI2cFreq) ? Mode::Joystick : Mode::Menu);
}

void loop() {
  M5Cardputer.update();
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    for (const char key : M5Cardputer.Keyboard.keysState().word) {
      Serial.printf("KEY %c\n", key);
      handleKey(key);
    }
  }
  while (Serial.available()) {
    handleKey(static_cast<char>(Serial.read()));
  }
  const uint32_t now = millis();
  if (mode == Mode::Joystick) {
    tickJoystick(now);
  } else if (mode == Mode::Pdm) {
    tickPdm(now);
  }
  delay(5);
}
