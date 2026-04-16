#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <LittleFS.h>

#include <WiFiMulti.h>
WiFiMulti wifiMulti;

// ========== KONFIGURASI 3 OPSI WIFI ==========
// Guru akan memindai rentetan WiFi ini, kemudian menumpang ke sinyal yang hidup & paling kuat!
#define WIFI_SSID_1 "AGRA"
#define WIFI_PASS_1 "agra2021"

#define WIFI_SSID_2 "Kantin88"
#define WIFI_PASS_2 "Langsunghubungkanajakekantin88"

#define WIFI_SSID_3 "Gilang"
#define WIFI_PASS_3 "1234567890"

// ========== KONFIGURASI FIRESTORE ==========
#define FIRESTORE_PROJECT_ID "biotrap-c07bd"
#define FIRESTORE_API_KEY "AIzaSyDUkABg_nQCoqGat9nHVk49GFdaHg9gGgU"
#define FIRESTORE_COLLECTION "Activity"

#define MAX_FIREBASE_QUEUE 20
String fbQueueMsg[MAX_FIREBASE_QUEUE];
String fbQueueDocId[MAX_FIREBASE_QUEUE];
int fbQueueCount = 0;
int fbQueueHead = 0;
int fbQueueTail = 0;

unsigned long lastFirebaseAttempt = 0;
int fbFailCount = 0;

bool isWifiConnected = false;

#define LORA_SCK 18
#define LORA_MISO 19
#define LORA_MOSI 23
#define LORA_SS 5
#define LORA_RST 14
#define LORA_DIO0 26

#define MAX_NODES 50
#define POLL_TIMEOUT 15000 // Waktu tunggu respon POLL (Diperpanjang menjadi 15 detik merefleksikan lambatnya Long Range SF11)

struct Node {
  String id;
  bool active;
  unsigned long lastSeen;
  unsigned long lastPolled;
  bool hasPendingData;
  unsigned long pendingSince; // Untuk mencatat urutan (antrean FIFO) siasat prioritasi
  int missedSessions;
  String lastStatus;
};

Node nodes[MAX_NODES];
int nodeCount = 0;

bool isPolling = false;
String currentPollingNode = "";
unsigned long pollStartTime = 0;
int currentPollAttempts = 0;
unsigned long lastDrainPollTime = 0;

void setup() {
  Serial.begin(115200);

  if (!LittleFS.begin(true)) {
    Serial.println("Storage LittleFS Gagal dimuat!");
  } else {
    loadNodes();
    loadQueue();
  }

  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  if (!LoRa.begin(433E6)) {
    Serial.println("LoRa gagal");
    while (1);
  }

   // Konfigurasi Maksimal Penetrasi Jarak Jauh:
  LoRa.setSpreadingFactor(11);      // Lebih tinggi = Jarak tempuh ekstra jauh, tahan bising/tembok tebal
  LoRa.setSignalBandwidth(62.5E3);  // Lebih rendah = RX Sensitivitas naik tajam (sangat peka sinyal lemah)
  LoRa.setCodingRate4(8);           // Mode CR 4/8: Toleransi dan koreksi error data tingkat tinggi
  LoRa.setTxPower(20); // Gunakan daya pancar maksimum 20dBm untuk sinyal jarak jauh atau terhalang dinding
  LoRa.enableCrc();

  Serial.println("\nMendaftarkan opsi jaringan WiFi Multi...");
  WiFi.mode(WIFI_STA);
  wifiMulti.addAP(WIFI_SSID_1, WIFI_PASS_1);
  wifiMulti.addAP(WIFI_SSID_2, WIFI_PASS_2);
  wifiMulti.addAP(WIFI_SSID_3, WIFI_PASS_3);
  Serial.println("Memindai dan menghubungkan ke WiFi terkuat...");

  Serial.println("Guru siap");
}

void loop() {
  static unsigned long wifiDisconnectTime = 0;
  // wifiMulti.run() bertindak ganda: Cek status sekaligus lompati opsi WiFi cadangan saat salah satu SSID hilang.
  bool currentWifiState = (wifiMulti.run() == WL_CONNECTED);
  
  if (currentWifiState != isWifiConnected) {
    isWifiConnected = currentWifiState;
    if (isWifiConnected) {
      Serial.print("=== WiFi Terhubung ke: ");
      Serial.print(WiFi.SSID());
      Serial.println(" ===");
      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());

      // Persiapan narik jam aseli (NTP)
      configTime(8 * 3600, 0, "pool.ntp.org", "time.nist.gov"); // Diatur ke zona waktu WITA (UTC+8)
      Serial.println("-> Menyinkronkan jam dengan satelit NTP...");
    } else {
      Serial.println("=== Koneksi WiFi Terputus! ===");
    }
  }
  
  if (!isWifiConnected) {
     if (wifiDisconnectTime == 0) {
         wifiDisconnectTime = millis();
     } else if (millis() - wifiDisconnectTime > 60000) {
         Serial.println("\n-------------------------------------------");
         Serial.println("🤯 [PIKIRAN GURU] Aduh internet mati nyangkut atau nyari sinyal ga dapet-dapet nih...");
         Serial.println("-> Keknya gua perlu tarik napas dulu deh (Auto Reboot ESP32)");
         Serial.println("-------------------------------------------");
         delay(1000);
         ESP.restart();
     }
  } else {
     wifiDisconnectTime = 0;
  }

  checkIncoming();
  processFirebaseQueue();
  
  pollScheduler();
}

String parseCSVToJson(String csv) {
  // Format Ringkas (CSV): deviceId,seqNum,statusInt,limitSwitch,rangeSensor,tikusTertangkap,batteryVoltage,queueIndex
  int c1 = csv.indexOf(','); if (c1 == -1) return csv;
  int c2 = csv.indexOf(',', c1+1);
  int c3 = csv.indexOf(',', c2+1);
  int c4 = csv.indexOf(',', c3+1);
  int c5 = csv.indexOf(',', c4+1);
  int c6 = csv.indexOf(',', c5+1);
  int c7 = csv.indexOf(',', c6+1);
  
  if (c7 == -1) return csv; // Bukan CSV yang valid
  
  String devId = csv.substring(0, c1);
  String seqNum = csv.substring(c1+1, c2);
  String statInt = csv.substring(c2+1, c3);
  String limSw = csv.substring(c3+1, c4);
  String rSens = csv.substring(c4+1, c5);
  String tikus = csv.substring(c5+1, c6);
  String batv = csv.substring(c6+1, c7);
  String qidx = csv.substring(c7+1);
  
  String statName = "UNKNOWN";
  if (statInt == "0") statName = "PERSIAPAN";
  else if (statInt == "1") statName = "SIAP";
  else if (statInt == "2") statName = "TERTANGKAP";
  else if (statInt == "3") statName = "MACET";
  else if (statInt == "4") statName = "WASPADA";
  
  String sensorStatusInfo = (rSens == "-1" || rSens == "65535" || rSens == "0") ? "Sensor Jarak: GAGAL/MATI" : "Sensor Jarak: OKE";
  String augmentedMsg = "Antrean " + qidx + " | " + sensorStatusInfo;
  
  String json = "{\"deviceId\":\"" + devId + "\",";
  json += "\"seqNum\":" + seqNum + ",";
  json += "\"trapStatus\":\"" + statName + "\",";
  json += "\"limitSwitch\":" + limSw + ",";
  json += "\"rangeSensor\":" + rSens + ",";
  json += "\"tikusTertangkap\":" + tikus + ",";
  json += "\"batteryPercentage\":" + batv + ",";
  json += "\"message\":\"" + augmentedMsg + "\"}";
  
  return json;
}

void checkIncoming() {
  int packetSize = LoRa.parsePacket();
  if (!packetSize) return;

  String msg = "";
  while (LoRa.available()) msg += (char)LoRa.read();

  if (msg.startsWith("HELLO|")) {
    String id = msg.substring(6);
    registerNode(id);
    sendACK(id);
    Serial.println("Terima pendaftaran dari: " + id);
  } else if (msg.startsWith("HAND|")) {
    String id = msg.substring(5);
    Serial.println("\n-------------------------------------------");
    Serial.println("🙋 [KELAS] Murid " + id + " Tiba-Tiba MENGANGKAT TANGAN!");
    Serial.println("🔔 [PIKIRAN GURU] OKE, saya beri jalur ekspres! Menjadwalkan kuras-instan untuk " + id + ".");
    Serial.println("-------------------------------------------");
    for (int i = 0; i < nodeCount; i++) {
        if (nodes[i].id == id) {
          if (!nodes[i].hasPendingData) nodes[i].pendingSince = millis(); // Ingat detik demi detik masuknya interupsi
          nodes[i].hasPendingData = true; // Langsung picu lampu hijau Priority 1 (Kuras Antrean)
          nodes[i].lastSeen = millis();
          nodes[i].active = true;
          nodes[i].missedSessions = 0;
          saveNodes();
          break;
        }
    }
  } else if ((msg.startsWith("{") && msg.endsWith("}")) || (msg.indexOf(',') > 0 && msg.startsWith("Biotrap"))) { // Wajib JSON atau CSV
    
    // Ekspansi CSV ke JSON (jika formatnya CSV) supaya engine Parser di bawahnya bisa membacanya!
    if (!msg.startsWith("{")) {
       msg = parseCSVToJson(msg);
    }
    
    int idStart = msg.indexOf("\"deviceId\":\"");
    if (idStart > 0) {
      idStart += 12; // length of "deviceId":"
      int idEnd = msg.indexOf("\"", idStart);
      String id = msg.substring(idStart, idEnd);
      
      // Ambil status Trap dari JSON jika ada
      String trapStatus = "?";
      int statusStart = msg.indexOf("\"trapStatus\":\"", idEnd);
      if (statusStart > 0) {
         statusStart += 14;
         int statusEnd = msg.indexOf("\"", statusStart);
         if (statusEnd > statusStart) trapStatus = msg.substring(statusStart, statusEnd);
      }
      
      bool hasMore = false;
      int qPos = msg.indexOf("Antrean ");
      if (qPos != -1) {
         // Ekstrak angka murni setelah kata "Antrean " (mengabaikan embel-embel kalimat sensor)
         int qEnd = msg.indexOf(' ', qPos + 8); 
         if (qEnd == -1 || qEnd > msg.indexOf('"', qPos + 8)) qEnd = msg.indexOf('"', qPos + 8);
         if (qEnd != -1) {
            int qNum = msg.substring(qPos + 8, qEnd).toInt();
            if (qNum > 1) hasMore = true;
         }
      }
      
      for (int i = 0; i < nodeCount; i++) {
        if (nodes[i].id == id) {
          nodes[i].lastSeen = millis();
          nodes[i].active = true;
          nodes[i].missedSessions = 0; // Berhasil merespon, catatan bolos dihapus!
          if (!nodes[i].hasPendingData && hasMore) nodes[i].pendingSince = millis(); // Jika masih ada sisa porsi, antre ulang
          nodes[i].hasPendingData = hasMore;
          if (trapStatus != "?") nodes[i].lastStatus = trapStatus;
          if (isPolling && currentPollingNode == id) {
            isPolling = false; // Karena node ini sudah menjawab POLL!
          }
          saveNodes(); // Simpan memori aktif langsung!
          break;
        }
      }

      int rssiVal = LoRa.packetRssi();
      Serial.println("===================================");
      Serial.print("--- Terima Data Node "); Serial.print(id); Serial.println(" ---");
      printPrettyJSON(msg);
      Serial.println("RSSI              : " + String(rssiVal) + " dBm");
      Serial.println("===================================");
      
      // Sisipkan kekuatan sinyal (Persentase 0-100%) ke dalam JSON payload sebelum masuk Firebase
      int rssiPercent = map(rssiVal, -120, -30, 0, 100);
      if (rssiPercent < 0) rssiPercent = 0;
      if (rssiPercent > 100) rssiPercent = 100;
      msg.replace("}", ",\"signalStrength\":" + String(rssiPercent) + "}");
      
      enqueueFirebase(msg);

      sendACK(id);
    }
  }
}

void saveNodes() {
  File f = LittleFS.open("/nodes.txt", "w");
  if (!f) return;
  for (int i = 0; i < nodeCount; i++) {
    unsigned long deltaSeen = millis() - nodes[i].lastSeen;
    unsigned long deltaPolled = millis() - nodes[i].lastPolled;
    unsigned long deltaPending = millis() - nodes[i].pendingSince;
    f.printf("%s|%d|%lu|%lu|%d|%lu|%d|%s\n", 
      nodes[i].id.c_str(), 
      nodes[i].active ? 1 : 0, 
      deltaSeen, 
      deltaPolled, 
      nodes[i].hasPendingData ? 1 : 0, 
      deltaPending, 
      nodes[i].missedSessions, 
      nodes[i].lastStatus.c_str());
  }
  f.close();
}

void loadNodes() {
  File f = LittleFS.open("/nodes.txt", "r");
  if (!f) return;
  
  Serial.println("Memuat daftar memori kelas dari LittleFS...");
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() > 0 && nodeCount < MAX_NODES) {
      int p1 = line.indexOf('|');
      if (p1 > 0) {
        int p2 = line.indexOf('|', p1 + 1);
        int p3 = line.indexOf('|', p2 + 1);
        int p4 = line.indexOf('|', p3 + 1);
        int p5 = line.indexOf('|', p4 + 1);
        int p6 = line.indexOf('|', p5 + 1);
        int p7 = line.indexOf('|', p6 + 1);
        
        if (p7 > 0) {
          String idStr = line.substring(0, p1);
          bool exists = false;
          for (int i=0; i<nodeCount; i++) if (nodes[i].id == idStr) exists = true;
          
          if (!exists) {
            nodes[nodeCount].id = idStr;
            nodes[nodeCount].active = (line.substring(p1 + 1, p2) == "1");
            nodes[nodeCount].lastSeen = millis() - strtoul(line.substring(p2 + 1, p3).c_str(), NULL, 10);
            nodes[nodeCount].lastPolled = millis() - strtoul(line.substring(p3 + 1, p4).c_str(), NULL, 10);
            nodes[nodeCount].hasPendingData = (line.substring(p4 + 1, p5) == "1");
            nodes[nodeCount].pendingSince = millis() - strtoul(line.substring(p5 + 1, p6).c_str(), NULL, 10);
            nodes[nodeCount].missedSessions = line.substring(p6 + 1, p7).toInt();
            nodes[nodeCount].lastStatus = line.substring(p7 + 1);
            nodeCount++;
            Serial.println(" -> Murid diingat (Lengkap): " + idStr);
          }
        }
      } else {
        String idStr = line;
        bool exists = false;
        for (int i=0; i<nodeCount; i++) if (nodes[i].id == idStr) exists = true;
        if (!exists) {
          nodes[nodeCount].id = idStr;
          nodes[nodeCount].active = false;
          nodes[nodeCount].lastSeen = millis() - 300000;
          nodes[nodeCount].lastPolled = millis() - 300000;
          nodes[nodeCount].hasPendingData = false;
          nodes[nodeCount].pendingSince = 0;
          nodes[nodeCount].missedSessions = 0;
          nodes[nodeCount].lastStatus = "?";
          nodeCount++;
          Serial.println(" -> Murid diingat (Legacy/ID-saja): " + idStr);
        }
      }
    }
  }
  f.close();
}

void saveQueue() {
  File f = LittleFS.open("/fbqueue.txt", "w");
  if (!f) return;
  for (int i=0; i<fbQueueCount; i++) {
    int idx = (fbQueueHead + i) % MAX_FIREBASE_QUEUE;
    f.println(fbQueueDocId[idx]);
    f.println(fbQueueMsg[idx]);
  }
  f.close();
}

void loadQueue() {
  File f = LittleFS.open("/fbqueue.txt", "r");
  if (!f) return;
  fbQueueCount = 0;
  fbQueueHead = 0;
  fbQueueTail = 0;
  while(f.available()) {
    String docId = f.readStringUntil('\n');
    docId.trim();
    if (!f.available()) break;
    String payload = f.readStringUntil('\n');
    payload.trim();
    
    if (docId.length() > 0 && fbQueueCount < MAX_FIREBASE_QUEUE) {
      fbQueueDocId[fbQueueTail] = docId;
      fbQueueMsg[fbQueueTail] = payload;
      fbQueueTail = (fbQueueTail + 1) % MAX_FIREBASE_QUEUE;
      fbQueueCount++;
    }
  }
  f.close();
  if (fbQueueCount > 0) {
     Serial.println("-> Berhasil memulihkan " + String(fbQueueCount) + " antrean Firebase yang tersisa!");
  }
} // spasi pembatas

void registerNode(String id) {
  for (int i=0;i<nodeCount;i++)
    if (nodes[i].id == id) {
      nodes[i].lastSeen = millis();
      nodes[i].active = true;
      nodes[i].missedSessions = 0;
      return;
    }

  if (nodeCount < MAX_NODES) {
    nodes[nodeCount].id = id;
    nodes[nodeCount].active = true;
    nodes[nodeCount].lastSeen = millis() - 300000;
    nodes[nodeCount].lastPolled = millis() - 300000;
    nodes[nodeCount].hasPendingData = false;
    nodes[nodeCount].pendingSince = 0;
    nodes[nodeCount].missedSessions = 0;
    nodes[nodeCount].lastStatus = "?";
    nodeCount++;
    Serial.println("Node baru daftar: " + String(id));
    saveNodes(); // Simpan permanen!
  }
}

void sendACK(String id) {
  LoRa.beginPacket();
  LoRa.print("ACK|" + id);
  LoRa.endPacket();
}

void sendPoll(String id) {
  for(int i=0; i<nodeCount; i++) {
    if(nodes[i].id == id) nodes[i].lastPolled = millis();
  }
  LoRa.beginPacket();
  LoRa.print("POLL|" + id);
  LoRa.endPacket();
}

void startPolling(String id, bool isDrain) {
  currentPollingNode = id;
  currentPollAttempts = 0;
  isPolling = true;
  pollStartTime = millis();
  
  Serial.println("\n-------------------------------------------");
  if (isDrain) {
    Serial.println("🚨 [PIKIRAN GURU] Menguras data mendesak milik murid " + id + "!");
  } else {
    Serial.println("🗓️ [PIKIRAN GURU] Sudah waktunya absen rutin. Saat ini memanggil murid " + id + ".");
  }
  Serial.println("-> Mengirim pesan panggilan (POLL) ke " + id + "...");
  Serial.println("-------------------------------------------");
  sendPoll(id);
}

void pollScheduler() {
  if (isPolling) {
    if (millis() - pollStartTime > POLL_TIMEOUT) {
      currentPollAttempts++;
      if (currentPollAttempts >= 3) {
        Serial.println("⚠️ [PIKIRAN GURU] Duh, si " + currentPollingNode + " tidak merespons setelah dipanggil 3 kali penuh.");
        for (int i = 0; i < nodeCount; i++) {
          if (nodes[i].id == currentPollingNode) {
            nodes[i].active = false;
            nodes[i].missedSessions++;
          saveNodes();
          
          if (nodes[i].missedSessions >= 3) {
               Serial.println("❌ [PIKIRAN GURU] " + currentPollingNode + " bolos " + String(nodes[i].missedSessions) + " kali. SAYA DROP-OUT DARI KELAS!");
               Serial.println("                 (Membiarkan dia yang berinisiatif kirim HELLO kalau udah sadar) 😤");
            } else {
               Serial.println("📋 [PIKIRAN GURU] Catat Alpha ke-" + String(nodes[i].missedSessions) + " untuknya. Ganti fokus ke murid lain dulu.");
            }
            nodes[i].lastPolled = millis();
            nodes[i].hasPendingData = false;
            break;
          }
        }
        isPolling = false;
      } else {
        Serial.println("🔁 [PIKIRAN GURU] " + currentPollingNode + " belum menjawab (Percobaan " + String(currentPollAttempts + 1) + "). Memanggil ulang...");
        sendPoll(currentPollingNode);
        pollStartTime = millis();
      }
    }
  } else {
    // 1. Prioritas Utama: Murid yang memberi sinyal HAND / Punya sisa data (Antrean FIFO Sejati)
    int oldestPendingIndex = -1;
    unsigned long oldestTime = 0xFFFFFFFF; // Angka maksimal mutlak
    
    for (int i = 0; i < nodeCount; i++) {
      if (nodes[i].hasPendingData && nodes[i].active) {
         if (nodes[i].pendingSince < oldestTime) {
            oldestTime = nodes[i].pendingSince;
            oldestPendingIndex = i;
         }
      }
    }
    
    if (oldestPendingIndex != -1) {
      if (millis() - lastDrainPollTime > 2500) { // Jeda 2.5 detik untuk menghindari tabrakan
        startPolling(nodes[oldestPendingIndex].id, true);
        lastDrainPollTime = millis();
      }
      return; // Prioritas tertinggi: Hanya kerjakan ini, jangan hiraukan absen rutin dulu!
    }
    
    // 2. Prioritas Menengah: Absen Rutin Dinamis (2 - 5 Menit Bergilir)
    // Hitung jumlah murid bermasalah (bolos tapi BELUM DO) yang menyita layar/radio
    int bolosCount = 0;
    for (int i = 0; i < nodeCount; i++) {
       if (nodes[i].missedSessions > 0 && nodes[i].missedSessions < 3) bolosCount++;
    }
    
    // 1 beban murid bolos diekuivalenkan dengan 2 beban antrean Firebase
    int totalBebanKerja = fbQueueCount + (bolosCount * 2);

    unsigned long dynamicInterval = 120000; // Default Kelas Santai: 2 Menit
    String moodGuru = "Lagi Nganggur, ngopi santai ☕";
    
    if (totalBebanKerja >= 10) { dynamicInterval = 300000; moodGuru = "Sibuk Berat! Memproses banyak hal 🥵"; }
    else if (totalBebanKerja >= 5) { dynamicInterval = 240000; moodGuru = "Lumayan repot narik data 💻"; }
    else if (totalBebanKerja > 0) { dynamicInterval = 180000; moodGuru = "Ada beberapa kerjaan normal 📝"; }
    
    // Suara hati/Curhat interval setiap 15 detik ke layar (hanya saat tidak memanggil)
    static unsigned long lastCurhatTime = 0;
    if (millis() - lastCurhatTime > 15000 && !isPolling) {
       lastCurhatTime = millis();
       
       struct NS { String id; String status; long tl; String badge; };
       NS s[MAX_NODES];
       int sCount = 0;
       
       for (int i=0; i<nodeCount; i++) {
         String st = nodes[i].lastStatus;
         if (st == "") st = "?";
         
         if (nodes[i].missedSessions >= 3) {
           s[sCount++] = {nodes[i].id, st, 999999, "❌ DO"};
         } else if (nodes[i].hasPendingData) {
           s[sCount++] = {nodes[i].id, st, 0, "🔥 Kuras"};
         } else if (!nodes[i].active && nodes[i].missedSessions > 0) {
           long diff = millis() - nodes[i].lastPolled;
           long tl = (diff > 30000) ? 0 : (30000 - diff) / 1000;
           s[sCount++] = {nodes[i].id, st, tl, "🔴 Bandel " + String(nodes[i].missedSessions)};
         } else {
           unsigned long myInterval = dynamicInterval;
           String badge = "🟢 Disiplin";
           if (st != "SIAP" && st != "?") {
               badge = "👀 Waspada";
           }
           
           unsigned long compInterval = (myInterval > 5000) ? (myInterval - 5000) : 1000;
           
           long diffSeen = millis() - nodes[i].lastSeen;
           long tlSeen = (diffSeen > myInterval) ? 0 : (myInterval - diffSeen) / 1000;
           
           long diffPolled = millis() - nodes[i].lastPolled;
           long tlPolled = (diffPolled > compInterval) ? 0 : (compInterval - diffPolled) / 1000;
           
           // Prediksi real adalah nilai sisa terlama di antara kedua constraint di atas
           long tl = (tlSeen > tlPolled) ? tlSeen : tlPolled;
           
           s[sCount++] = {nodes[i].id, st, tl, badge};
         }
       }
       
       // Bubble sortBy tl (ASC)
       for (int i=0; i<sCount-1; i++) {
         for (int j=0; j<sCount-i-1; j++) {
           if (s[j].tl > s[j+1].tl) {
             NS t = s[j]; s[j] = s[j+1]; s[j+1] = t;
           }
         }
       }
       
       Serial.println("\n-------------------------------------------");
       Serial.println("🧠 [PIKIRAN GURU SECARA BERKALA]");
       Serial.println("   Mood Saat Ini      : " + moodGuru);
       Serial.println("   Antrean Firestore  : " + String(fbQueueCount) + " Tiket");
       Serial.println("   Murid Membandel    : " + String(bolosCount) + " Anak (DO tdk dihitung)");
       Serial.println("   Interval Rutin     : " + String(dynamicInterval / 60000) + " Menit");
       Serial.println("   -------------------------------------------------");
       Serial.println("   📋 PREDIKSI JADWAL PANGGILAN KELAS:");
       for (int k=0; k<sCount; k++) {
         if (s[k].tl == 999999) {
            Serial.printf("      %d. %-12s | %-12s | [%-11s] -> Dicoret dari Jadwal\n", k+1, s[k].id.c_str(), s[k].status.c_str(), s[k].badge.c_str());
         } else if (s[k].tl == 0) {
            Serial.printf("      %d. %-12s | %-12s | [%-11s] -> SEGERA DIPANGGIL\n", k+1, s[k].id.c_str(), s[k].status.c_str(), s[k].badge.c_str());
         } else {
            Serial.printf("      %d. %-12s | %-12s | [%-11s] -> ± %ld detik lagi\n", k+1, s[k].id.c_str(), s[k].status.c_str(), s[k].badge.c_str(), s[k].tl);
         }
       }
       Serial.println("-------------------------------------------");
    }
    
    for (int i = 0; i < nodeCount; i++) {
      if (nodes[i].missedSessions < 3) { // Hanya menyapa murid yang belum DI-DROP
        unsigned long myInterval = dynamicInterval;
        if (nodes[i].lastStatus != "SIAP" && nodes[i].lastStatus != "?") {
             myInterval = dynamicInterval; // Mengandalkan Angkat Tangan, tak usah hiperaktif diabsen
        }
        
        unsigned long compInterval = (myInterval > 5000) ? (myInterval - 5000) : 1000;

        if ((millis() - nodes[i].lastSeen > myInterval) && (millis() - nodes[i].lastPolled > compInterval)) {
          startPolling(nodes[i].id, false);
          return;
        }
      }
    }
    
    // 3. Waktu Luang: Patroli Khusus (Super Prioritas di saat nganggur)
    for (int i = 0; i < nodeCount; i++) {
      if (nodes[i].active && (nodes[i].lastStatus == "WASPADA" || nodes[i].lastStatus == "TERTANGKAP")) {
        // Jeda patroli tiap 30 detik untuk memastikan status kejadian terbaru
        if (millis() - nodes[i].lastPolled > 30000) {
          Serial.println("\n-------------------------------------------");
          Serial.println("👀 [PIKIRAN GURU] Mumpung lagi ada waktu luang, mari lakukan Patroli Cepat...");
          Serial.println("-> Memantau kondisi " + nodes[i].lastStatus + " pada murid (" + nodes[i].id + ") secara berkala.");
          Serial.println("-------------------------------------------");
          startPolling(nodes[i].id, false);
          return;
        }
      }
    }

    // 4. Waktu Luang (Guru Nganggur): Iseng Memanggil Murid Bolos
    for (int i = 0; i < nodeCount; i++) {
      if (!nodes[i].active && nodes[i].missedSessions > 0 && nodes[i].missedSessions < 3) {
        // Jeda iseng tiap 30 detik untuk ngabsen ulang secara bergantian
        if (millis() - nodes[i].lastPolled > 30000) {
          Serial.println("\n-------------------------------------------");
          Serial.println("🕵️ [PIKIRAN GURU] Mumpung lagi ada waktu luang sebentar...");
          Serial.println("-> Coba periksa iseng deh si murid Alpha (" + nodes[i].id + "), siapa tau udah bangkit.");
          Serial.println("-------------------------------------------");
          startPolling(nodes[i].id, false);
          return;
        }
      }
    }
  }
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
      else if (key == "rangeSensor") key = "RangeSensor";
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

String extractJsonValue(String json, String key) {
  String searchKey = "\"" + key + "\":";
  int startIdx = json.indexOf(searchKey);
  if (startIdx == -1) return "0";
  startIdx += searchKey.length();
  
  if (json.charAt(startIdx) == '"') {
    startIdx++;
    int endIdx = json.indexOf("\"", startIdx);
    return json.substring(startIdx, endIdx);
  } else {
    int endIdx = json.indexOf(",", startIdx);
    if (endIdx == -1) endIdx = json.indexOf("}", startIdx);
    return json.substring(startIdx, endIdx);
  }
}

String getEpochTimeStr() {
  time_t now;
  time(&now);
  if (now < 1000000000) return "1000049048"; // Placeholder kalau mentok NTP belum konek
  return String(now);
}

String getIsoTimeStr() {
  time_t now;
  time(&now);
  if (now < 1000000000) return "2026-02-08T11:56:15+08:00";
  struct tm timeinfo;
  localtime_r(&now, &timeinfo); // Mengambil waktu lokal (WITA)
  char buffer[35];
  strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S+08:00", &timeinfo);
  return String(buffer);
}

String createFirestorePayload(String msg, String currentEpoch, String currentIso) {
  String deviceId = extractJsonValue(msg, "deviceId");
  String seqNum = extractJsonValue(msg, "seqNum");
  
  String trapStatusRaw = extractJsonValue(msg, "trapStatus");
  String trapStatus = trapStatusRaw;
  if (trapStatus.length() > 0) {
    trapStatus.toLowerCase(); // Jadi huruf kecil semua
    String firstChar = String(trapStatus.charAt(0));
    firstChar.toUpperCase();  // Huruf pertama dibesarkan
    trapStatus = firstChar + trapStatus.substring(1); // Contoh: "Siap", "Persiapan"
  }
  
  String limitSwitch = extractJsonValue(msg, "limitSwitch");
  String rangeSensor = extractJsonValue(msg, "rangeSensor");
  String tikusTertangkap = extractJsonValue(msg, "tikusTertangkap");
  String batteryPercentage = extractJsonValue(msg, "batteryPercentage");
  String message = extractJsonValue(msg, "message");
  String signalStrength = extractJsonValue(msg, "signalStrength");

  String fPayload = "{\"fields\":{";
  fPayload += "\"batteryPercentage\":{\"integerValue\":\"" + String(batteryPercentage.toInt()) + "\"},";
  fPayload += "\"deviceId\":{\"stringValue\":\"" + deviceId + "\"},";
  fPayload += "\"lastUpdate\":{\"integerValue\":\"" + currentEpoch + "\"},";
  fPayload += "\"limitSwitch\":{\"integerValue\":\"" + limitSwitch + "\"},";
  fPayload += "\"message\":{\"stringValue\":\"" + message + "\"},";
  if (signalStrength != "0" && signalStrength != "") {
    fPayload += "\"signalStrength\":{\"integerValue\":\"" + signalStrength + "\"},";
  }
  fPayload += "\"rangeSensor\":{\"integerValue\":\"" + rangeSensor + "\"},";
  fPayload += "\"seqNum\":{\"integerValue\":\"" + seqNum + "\"},";
  fPayload += "\"tikusTertangkap\":{\"integerValue\":\"" + tikusTertangkap + "\"},";
  fPayload += "\"tikusTime\":{\"integerValue\":\"0\"},";
  fPayload += "\"trapStatus\":{\"stringValue\":\"" + trapStatus + "\"},";
  fPayload += "\"uploadTime\":{\"stringValue\":\"" + currentIso + "\"},";
  fPayload += "\"uploadTimeEpoch\":{\"integerValue\":\"" + currentEpoch + "\"}";
  fPayload += "}}";
  return fPayload;
}

void enqueueFirebase(String msg) {
  if (fbQueueCount >= MAX_FIREBASE_QUEUE) {
    Serial.println("Antrean Firebase Penuh! Data terbuang.");
    return;
  }
  
  String currentEpoch = getEpochTimeStr();
  String currentIso = getIsoTimeStr();

  String deviceId = extractJsonValue(msg, "deviceId");
  String seqNum = extractJsonValue(msg, "seqNum");
  String docId = deviceId + "_" + currentEpoch + "_" + seqNum;

  fbQueueMsg[fbQueueTail] = createFirestorePayload(msg, currentEpoch, currentIso);
  fbQueueDocId[fbQueueTail] = docId;
  fbQueueTail = (fbQueueTail + 1) % MAX_FIREBASE_QUEUE;
  fbQueueCount++;
  saveQueue();
  
  Serial.println(">>> Data dimasukkan ke antrean Firebase. (Sisa: " + String(fbQueueCount) + ")");
}

void processFirebaseQueue() {
  if (WiFi.status() != WL_CONNECTED) {
    if (fbFailCount == -1) fbFailCount = 0; // Hindari print terus-terusan bila diinginkan
    return;
  }

  static unsigned long lastDebugPrint = 0;
  if (fbQueueCount > 0 && (millis() - lastDebugPrint > 5000)) {
    lastDebugPrint = millis();
    Serial.println("[DEBUG] WiFi OK | Sisa Antrean=" + String(fbQueueCount) + " | Jeda Timer=" + String(millis() - lastFirebaseAttempt) + "ms");
  }

  if (fbQueueCount > 0 && (millis() - lastFirebaseAttempt > 2000)) {
    lastFirebaseAttempt = millis();

    String docId = fbQueueDocId[fbQueueHead];
    String payload = fbQueueMsg[fbQueueHead];

    String url = "https://firestore.googleapis.com/v1/projects/" + String(FIRESTORE_PROJECT_ID) + "/databases/(default)/documents/" + String(FIRESTORE_COLLECTION) + "/" + docId;
    if (String(FIRESTORE_API_KEY) != "") {
      url += "?key=" + String(FIRESTORE_API_KEY);
    }

    WiFiClientSecure client;
    client.setInsecure(); // abaikan sertifikat SSL

    HTTPClient http;
    http.begin(client, url);
    http.addHeader("Content-Type", "application/json");

    Serial.println("-> Memulai Firebase Upload untuk: " + docId + "...");
    
    int httpResponseCode = http.PATCH(payload); // menggunakan method PATCH (create or replace document mode Firestore)
    String responseBody = http.getString();
    
    if (httpResponseCode == 200 || httpResponseCode == 201 || httpResponseCode == 400) {
      if (httpResponseCode == 400) {
        Serial.println("Firestore Upload Gagal (Error 400 - Format Usang). Data dibuang dari antrean!");
      } else {
        Serial.println("Firestore Upload Sukses (" + String(httpResponseCode) + ")");
      }
      
      fbQueueHead = (fbQueueHead + 1) % MAX_FIREBASE_QUEUE;
      fbQueueCount--;
      fbFailCount = 0;
      saveQueue();
    } else {
      Serial.print("Firestore Upload Gagal: ");
      Serial.print(httpResponseCode);
      Serial.print(" | ");
      Serial.println(responseBody);
      
      fbFailCount++;
      if (fbFailCount >= 10) {
        Serial.println("\n-------------------------------------------");
        Serial.println("🤯 [PIKIRAN GURU] Aduh server Firebase nolak 10 kali berturut-turut!");
        Serial.println("-> Keknya gua perlu tarik napas dulu deh (Auto Reboot ESP32)");
        Serial.println("-------------------------------------------");
        delay(1000);
        ESP.restart();
      }
    }
    http.end();
  }
}