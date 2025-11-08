/***************************************************
 *  Project: Cảnh báo mở cửa qua Blynk IoT + còi
 *  Board: NodeMCU ESP8266
 ***************************************************/
#define BLYNK_TEMPLATE_ID "TMPL6GBpAfd25"
#define BLYNK_TEMPLATE_NAME "TUYENDOAN"
#define BLYNK_FIRMWARE_VERSION "1.0.4"

#define APP_DEBUG
#define USE_NODE_MCU_BOARD
#include "BlynkEdgent.h"

/*================= CẤU HÌNH PHẦN CỨNG =================*/
#define DOOR_SENSOR D1   // Cảm biến cửa
#define RELAY_PIN   D2   // Còi cảnh báo
bool runMode = true;      // Trạng thái bật/tắt cảnh báo (V2)
bool manualMode = false;  // Chế độ điều khiển còi thủ công (V3)
bool lastDoorState = HIGH;
bool ledState = false;
BlynkTimer timer;
/*======================================================*/

/*------------------ XỬ LÝ V2: BẬT/TẮT CẢNH BÁO ------------------*/
BLYNK_WRITE(V2) {
  runMode = param.asInt(); // 1 = bật cảnh báo, 0 = tắt
  if (runMode)
    Serial.println("🚨 CHẾ ĐỘ CẢNH BÁO: BẬT");
  else {
    Serial.println("🛑 CHẾ ĐỘ CẢNH BÁO: TẮT");
    digitalWrite(RELAY_PIN, LOW); // Tắt còi
  }
}

/*------------------ XỬ LÝ V3: BẬT/TẮT CÒI THỦ CÔNG ------------------*/
BLYNK_WRITE(V3) {
  int relayState = param.asInt();
  manualMode = (relayState == 1);

  if (manualMode) {
    digitalWrite(RELAY_PIN, HIGH);
    Serial.println("🔔 Còi bật thủ công");
  } else {
    digitalWrite(RELAY_PIN, LOW);
    Serial.println("🔕 Còi tắt thủ công");
  }
}

/*------------------ KIỂM TRA CỬA ------------------*/
void checkDoor() {
  int currentDoorState = digitalRead(DOOR_SENSOR);

  if (currentDoorState != lastDoorState) {
    if (currentDoorState == HIGH) { // HIGH = cửa mở
      Blynk.virtualWrite(V1, "🚪 CỬA MỞ");
      Serial.println("🚨 CỬA MỞ!");

      if (runMode && !manualMode) {
        digitalWrite(RELAY_PIN, HIGH);   // Bật còi nếu cảnh báo đang bật
        Blynk.logEvent("door_open", "🚨 Cửa vừa được mở!");
      }
    } else { // LOW = cửa đóng
      Blynk.virtualWrite(V1, "✅ CỬA ĐÓNG");
      Serial.println("✅ CỬA ĐÓNG!");
      if (!manualMode) {
        digitalWrite(RELAY_PIN, LOW);    // Tắt còi nếu không bật thủ công
      }
    }
    lastDoorState = currentDoorState;
  }
}

/*------------------ LED ẢO V0 NHẤP NHÁY KHI KẾT NỐI ------------------*/
void blinkLedV0() {
  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    ledState = !ledState;
    Blynk.virtualWrite(V0, ledState ? 255 : 0); // nhấp nháy
  } else {
    Blynk.virtualWrite(V0, 0); // tắt khi chưa kết nối
  }
}

/*------------------ SETUP & LOOP ------------------*/
void setup() {
  Serial.begin(115200);
  pinMode(DOOR_SENSOR, INPUT_PULLUP);
  pinMode(RELAY_PIN, OUTPUT);

  digitalWrite(RELAY_PIN, LOW);

  BlynkEdgent.begin();

  timer.setInterval(300L, checkDoor);
  timer.setInterval(400L, blinkLedV0);
}

void loop() {
  BlynkEdgent.run();
  timer.run();
}
