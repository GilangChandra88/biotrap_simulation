#include <SPI.h>
#include <LoRa.h>
#define LIMIT_SWITCH_PIN D1

#define LORA_SS D8
#define LORA_RST D0
#define LORA_DIO0 -1

enum Status {
  PERSIAPAN,
  SIAP,
  TERTANGKAP,
  MACET
};

Status statusTrap = PERSIAPAN;
String deviceId = "Biotrap010";
unsigned long seqNum = 1;
int tikusTertangkap = 0;
float batteryPercentage = 38.6;
int lastSwitchState = -1;
unsigned long trapStartTime = 0;
unsigned long lastResetPress = 0;

String statusName(Status s) {
  switch (s) {
    case PERSIAPAN: return "PERSIAPAN";
    case SIAP: return "SIAP";
    case TERTANGKAP: return "TERTANGKAP";
    case MACET: return "MACET";
    default: return "UNKNOWN";
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.println("=== Module2_Trap boot ===");
  Serial.print("LIMIT_SWITCH_PIN="); Serial.println(LIMIT_SWITCH_PIN);
  pinMode(LIMIT_SWITCH_PIN, INPUT_PULLUP);
  lastSwitchState = digitalRead(LIMIT_SWITCH_PIN);



  Serial.println("Init LoRa SPI...");
  SPI.begin();
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);
  Serial.print("LoRa.begin result: ");
  if (!LoRa.begin(433E6)) {
    Serial.println("FAIL");
    while (1) {
      Serial.println("LoRa init failed, halting.");
      delay(2000);
    }
  }
  Serial.println("OK");

  LoRa.setSpreadingFactor(9);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(6);
  LoRa.setTxPower(10);

  Serial.print("deviceId="); Serial.println(deviceId);
  tikusTertangkap = 0;

  delay(random(0,2000));
  sendHello();
}

void loop() {
  checkLoRa();

  int currentSwitchState = digitalRead(LIMIT_SWITCH_PIN);
  if (currentSwitchState != lastSwitchState) {
    delay(50); // Debounce
    currentSwitchState = digitalRead(LIMIT_SWITCH_PIN);
    if (currentSwitchState != lastSwitchState) {
      lastSwitchState = currentSwitchState;
    }
  }

  // Logika State Machine
  // Tertangkap: Status harus SIAP, dan switch ditekan (HIGH = tidak ditekan menurut asumsi user)
  if (statusTrap == SIAP && currentSwitchState == HIGH) {
    statusTrap = TERTANGKAP;
    trapStartTime = millis();
    tikusTertangkap++;
    Serial.println("Status -> " + statusName(statusTrap));
    kirimStatus();
  }

  // Macet: Jika Tertangkap selama 1 menit tapi switch masih HIGH
  if (statusTrap == TERTANGKAP && currentSwitchState == HIGH && (millis() - trapStartTime > 60000)) {
    statusTrap = MACET;
    Serial.println("Status -> " + statusName(statusTrap));
    kirimStatus();
  }

  // Reset: Ditekan (LOW) selama 5 detik
  if (currentSwitchState == LOW) {
    if (lastResetPress == 0) {
      lastResetPress = millis();
    }
    if (millis() - lastResetPress > 5000 && (statusTrap == TERTANGKAP || statusTrap == MACET)) {
      statusTrap = SIAP;
      Serial.println("Status -> " + statusName(statusTrap) + " (DI-RESET)");
      kirimStatus();
      lastResetPress = millis(); // cegah reset berkali-kali
    }
  } else {
    lastResetPress = 0;
  }
}

void sendHello() {
  LoRa.beginPacket();
  LoRa.print("HELLO|" + deviceId);
  LoRa.endPacket();
}

void checkLoRa() {
  int packetSize = LoRa.parsePacket();
  if (!packetSize) return;

  String msg="";
  while(LoRa.available()) msg+=(char)LoRa.read();

  if (msg == "ACK|" + deviceId) {
    if (statusTrap == PERSIAPAN) {
      statusTrap = SIAP;
      Serial.println("Status -> " + statusName(statusTrap));
      kirimStatus();
    }
  }

  if (msg == "POLL|" + deviceId) {
    kirimStatus();
  }
}

void kirimStatus() {
  int switchState = digitalRead(LIMIT_SWITCH_PIN);

  String payload = "{";
  payload += "\"deviceId\":\"" + deviceId + "\",";
  payload += "\"seqNum\":" + String(seqNum) + ",";
  payload += "\"trapStatus\":\"" + statusName(statusTrap) + "\",";
  payload += "\"limitSwitch\":" + String(switchState) + ",";
  payload += "\"tikusTertangkap\":" + String(tikusTertangkap) + ",";
  payload += "\"batteryPercentage\":" + String(batteryPercentage) + ",";
  payload += "\"message\":\"\",";
  payload += "\"uploadTime\":\"2026-02-08T11:56:15Z\"";
  payload += "}";

  Serial.println("===================================");
  Serial.println("--- Mengirim Data ---");
  printPrettyJSON(payload);
  Serial.println("===================================");

  LoRa.beginPacket();
  LoRa.print(payload);
  LoRa.endPacket();

  seqNum++;
}

void printPrettyJSON(String jsonStr) {
  if (jsonStr.length() < 5) return;
  String content = jsonStr.substring(1, jsonStr.length() - 1);
  int startIdx = 0;
  while (startIdx < content.length()) {
    int commaIdx = content.indexOf(',', startIdx);
    if (commaIdx == -1) commaIdx = content.length();
    String pair = content.substring(startIdx, commaIdx);
    int colonIdx = pair.indexOf(':');
    if (colonIdx != -1) {
      String key = pair.substring(0, colonIdx);
      key.replace("\"", "");
      String val = pair.substring(colonIdx + 1);
      val.replace("\"", "");
      if (key == "message" && val == "") val = "\"\"";
      
      if (key == "deviceId") key = "DeviceId";
      else if (key == "seqNum") key = "SeqNum";
      else if (key == "trapStatus") key = "TrapStatus";
      else if (key == "limitSwitch") key = "LimitSwitch";
      else if (key == "tikusTertangkap") key = "TikusTertangkap";
      else if (key == "batteryPercentage") key = "BatteryPercentage";
      else if (key == "message") key = "Message";
      else if (key == "uploadTime") key = "UploadTime";
      
      while (key.length() < 18) key += " ";
      Serial.println(key + ": " + val);
    }
    startIdx = commaIdx + 1;
  }
}

