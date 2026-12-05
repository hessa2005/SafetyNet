#include <Arduino.h>
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <time.h>

// =====================================================
//                       WIFI
// =====================================================

const char* ssid = "wifi";
const char* password = "123456789";

// =====================================================
//                     FIREBASE
// =====================================================

#define FIREBASE_HOST "rfidproject-4de3a-default-rtdb.firebaseio.com"
#define FIREBASE_AUTH "Oy4fcO2Fl1HWX39BIREntX5XpWgEDMdCf321m9jn"

FirebaseData firebaseData;
FirebaseAuth auth;
FirebaseConfig config;

// =====================================================
//                       R200
// =====================================================

HardwareSerial R200Serial(2);

#define RXD2 16
#define TXD2 17

// =====================================================
//                    DEVICE INFO
// =====================================================

String deviceID = "device2";
String deviceLocation = "";

// =====================================================
//                       TIME
// =====================================================

const char* ntpServer = "pool.ntp.org";

// UTC +3
const long gmtOffset_sec = 10800;
const int daylightOffset_sec = 0;

// =====================================================
//                   SEND SETTINGS
// =====================================================

const unsigned long SEND_INTERVAL = 30000;

String lastDetectedEPC = "";

unsigned long lastSendTime = 0;

// =====================================================
//                  WIFI RECONNECT
// =====================================================

unsigned long lastWiFiReconnectAttempt = 0;

const unsigned long WIFI_RECONNECT_INTERVAL = 10000;

// =====================================================
//                    PRINT HEX
// =====================================================

void printHex(uint8_t b)
{
  if (b < 0x10)
  {
    Serial.print("0");
  }

  Serial.print(b, HEX);
  Serial.print(" ");
}

// =====================================================
//                     SEND POLL
// =====================================================

void sendPoll()
{
  uint8_t poll[] =
  {
    0xAA,
    0x00,
    0x22,
    0x00,
    0x00,
    0x22,
    0xDD
  };

  R200Serial.write(
    poll,
    sizeof(poll)
  );
}

// =====================================================
//                    CURRENT TIME
// =====================================================

String getFormattedTime()
{
  struct tm timeinfo;

  if (!getLocalTime(&timeinfo, 2000))
  {
    return "TIME_ERROR";
  }

  char timeString[25];

  strftime(
    timeString,
    sizeof(timeString),
    "%Y-%m-%d %H:%M:%S",
    &timeinfo
  );

  return String(timeString);
}

// =====================================================
//                     CONNECT WIFI
// =====================================================

void connectWiFi()
{
  Serial.println();

  Serial.println(
    "================================"
  );

  Serial.println(
    "CONNECTING TO WIFI"
  );

  Serial.println(
    "================================"
  );

  WiFi.mode(WIFI_STA);

  WiFi.begin(
    ssid,
    password
  );

  unsigned long startAttempt =
    millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - startAttempt < 30000
  )
  {
    delay(500);

    Serial.print(".");
  }

  Serial.println();

  if (
    WiFi.status() == WL_CONNECTED
  )
  {
    Serial.println(
      "WIFI CONNECTED!"
    );

    Serial.print(
      "IP: "
    );

    Serial.println(
      WiFi.localIP()
    );

    Serial.print(
      "RSSI: "
    );

    Serial.println(
      WiFi.RSSI()
    );
  }
  else
  {
    Serial.println(
      "WIFI CONNECTION FAILED."
    );

    Serial.println(
      "R200 will continue working."
    );
  }
}

// =====================================================
//                  MAINTAIN WIFI
// =====================================================

void maintainWiFi()
{
  if (
    WiFi.status() == WL_CONNECTED
  )
  {
    return;
  }

  unsigned long now =
    millis();

  if (
    now - lastWiFiReconnectAttempt <
    WIFI_RECONNECT_INTERVAL
  )
  {
    return;
  }

  lastWiFiReconnectAttempt =
    now;

  Serial.println();

  Serial.println(
    "WiFi disconnected."
  );

  Serial.println(
    "Trying WiFi reconnect..."
  );

  WiFi.reconnect();
}

// =====================================================
//                 FIREBASE SETUP
// =====================================================

void setupFirebase()
{
  Serial.println();

  Serial.println(
    "================================"
  );

  Serial.println(
    "INITIALIZING FIREBASE"
  );

  Serial.println(
    "================================"
  );

  config.host =
    FIREBASE_HOST;

  config.signer.tokens.legacy_token =
    FIREBASE_AUTH;

  Firebase.begin(
    &config,
    &auth
  );

  Firebase.reconnectWiFi(
    true
  );

  Serial.println(
    "Firebase initialization done."
  );
}

// =====================================================
//              READ DEVICE LOCATION
// =====================================================

bool readDeviceLocation()
{
  if (
    WiFi.status() != WL_CONNECTED
  )
  {
    Serial.println(
      "Cannot read location: WiFi offline."
    );

    return false;
  }

  if (
    !Firebase.ready()
  )
  {
    Serial.println(
      "Cannot read location: Firebase not ready."
    );

    return false;
  }

  /*
     IMPORTANT:

     OLD:

     /DeviceLocation/device2

     That returned:

     {"name":"GATE B", ...}

     NEW:

     /DeviceLocation/device2/name

     This returns ONLY:

     GATE B
  */

  String path =
    "/DeviceLocation/" +
    deviceID +
    "/name";

  Serial.print(
    "Reading location from: "
  );

  Serial.println(
    path
  );

  if (
    Firebase.RTDB.getString(
      &firebaseData,
      path
    )
  )
  {
    deviceLocation =
      firebaseData.stringData();

    Serial.print(
      "Device Location = "
    );

    Serial.println(
      deviceLocation
    );

    return true;
  }

  Serial.print(
    "DeviceLocation ERROR: "
  );

  Serial.println(
    firebaseData.errorReason()
  );

  return false;
}

// =====================================================
//              READ HISTORY FIELD
// =====================================================

bool readHistoryRecord(
  String epc,
  String key,
  String &location,
  String &timeValue
)
{
  location = "";
  timeValue = "";

  String locationPath =
    "/History/" +
    epc +
    "/" +
    key +
    "/location";

  String timePath =
    "/History/" +
    epc +
    "/" +
    key +
    "/time";

  // ---------------------------------------------------
  // Read location
  // ---------------------------------------------------

  if (
    !Firebase.RTDB.getString(
      &firebaseData,
      locationPath
    )
  )
  {
    return false;
  }

  location =
    firebaseData.stringData();

  // ---------------------------------------------------
  // Read time
  // ---------------------------------------------------

  if (
    !Firebase.RTDB.getString(
      &firebaseData,
      timePath
    )
  )
  {
    return false;
  }

  timeValue =
    firebaseData.stringData();

  return true;
}

// =====================================================
//               WRITE HISTORY RECORD
// =====================================================

bool writeHistoryRecord(
  String epc,
  String key,
  String location,
  String timeValue
)
{
  FirebaseJson historyJson;

  historyJson.set(
    "location",
    location
  );

  historyJson.set(
    "time",
    timeValue
  );

  String path =
    "/History/" +
    epc +
    "/" +
    key;

  if (
    Firebase.RTDB.setJSON(
      &firebaseData,
      path,
      &historyJson
    )
  )
  {
    return true;
  }

  Serial.print(
    "History "
  );

  Serial.print(
    key
  );

  Serial.print(
    " ERROR: "
  );

  Serial.println(
    firebaseData.errorReason()
  );

  return false;
}

// =====================================================
//             UPDATE LAST 3 HISTORY
// =====================================================

bool updateHistory(
  String epc,
  String newLocation,
  String newTime
)
{
  /*
      FINAL HISTORY STRUCTURE

      A = newest
      B = previous
      C = oldest

      On new record:

      B -> C
      A -> B
      NEW -> A
  */

  String locationA = "";
  String timeA = "";

  String locationB = "";
  String timeB = "";

  bool hasA =
    readHistoryRecord(
      epc,
      "A",
      locationA,
      timeA
    );

  bool hasB =
    readHistoryRecord(
      epc,
      "B",
      locationB,
      timeB
    );

  // ===================================================
  // B -> C
  // ===================================================

  if (hasB)
  {
    Serial.println(
      "Moving History B -> C"
    );

    if (
      !writeHistoryRecord(
        epc,
        "C",
        locationB,
        timeB
      )
    )
    {
      return false;
    }
  }

  // ===================================================
  // A -> B
  // ===================================================

  if (hasA)
  {
    Serial.println(
      "Moving History A -> B"
    );

    if (
      !writeHistoryRecord(
        epc,
        "B",
        locationA,
        timeA
      )
    )
    {
      return false;
    }
  }

  // ===================================================
  // NEW -> A
  // ===================================================

  Serial.println(
    "Saving NEW History -> A"
  );

  if (
    !writeHistoryRecord(
      epc,
      "A",
      newLocation,
      newTime
    )
  )
  {
    return false;
  }

  Serial.println(
    "History updated: A / B / C"
  );

  return true;
}

// =====================================================
//              SEND DATA TO FIREBASE
// =====================================================

bool sendToFirebase(
  String epc
)
{
  // ===================================================
  // WiFi CHECK
  // ===================================================

  if (
    WiFi.status() != WL_CONNECTED
  )
  {
    Serial.println();

    Serial.println(
      "Firebase send skipped:"
    );

    Serial.println(
      "WiFi not connected."
    );

    return false;
  }

  // ===================================================
  // FIREBASE CHECK
  // ===================================================

  if (
    !Firebase.ready()
  )
  {
    Serial.println();

    Serial.println(
      "Firebase send skipped:"
    );

    Serial.println(
      "Firebase not ready."
    );

    return false;
  }

  // ===================================================
  // GET DEVICE LOCATION NAME
  // ===================================================

  if (
    !readDeviceLocation()
  )
  {
    Serial.println(
      "Firebase send cancelled:"
    );

    Serial.println(
      "Device location unavailable."
    );

    return false;
  }

  // ===================================================
  // GET CURRENT TIME
  // ===================================================

  String currentTime =
    getFormattedTime();

  Serial.println();

  Serial.println(
    "================================="
  );

  Serial.println(
    "SENDING RFID DATA TO FIREBASE"
  );

  Serial.println(
    "================================="
  );

  Serial.print(
    "EPC      : "
  );

  Serial.println(
    epc
  );

  Serial.print(
    "Location : "
  );

  Serial.println(
    deviceLocation
  );

  Serial.print(
    "Time     : "
  );

  Serial.println(
    currentTime
  );

  // ===================================================
  //                 LAST LOCATION
  // ===================================================

  String lastLocationPath =
    "/LastLocation/" +
    epc;

  FirebaseJson lastLocationJson;

  lastLocationJson.set(
    "childID",
    epc
  );

  /*
      IMPORTANT:

      deviceLocation now contains ONLY:

      GATE B

      Not:

      {"name":"GATE B"}
  */

  lastLocationJson.set(
    "location",
    deviceLocation
  );

  lastLocationJson.set(
    "time",
    currentTime
  );

  bool lastLocationOK =
    false;

  if (
    Firebase.RTDB.setJSON(
      &firebaseData,
      lastLocationPath,
      &lastLocationJson
    )
  )
  {
    Serial.println(
      "LastLocation updated successfully."
    );

    lastLocationOK =
      true;
  }
  else
  {
    Serial.print(
      "LastLocation ERROR: "
    );

    Serial.println(
      firebaseData.errorReason()
    );
  }

  // ===================================================
  //                   HISTORY
  // ===================================================

  bool historyOK =
    updateHistory(
      epc,
      deviceLocation,
      currentTime
    );

  // ===================================================
  // RESULT
  // ===================================================

  Serial.println(
    "================================="
  );

  if (
    lastLocationOK &&
    historyOK
  )
  {
    Serial.println(
      "DATA SENT SUCCESSFULLY"
    );

    Serial.println(
      "================================="
    );

    Serial.println();

    return true;
  }

  Serial.println(
    "DATA SEND INCOMPLETE"
  );

  Serial.println(
    "================================="
  );

  Serial.println();

  return false;
}

// =====================================================
//                   HANDLE EPC
// =====================================================

void handleDetectedEPC(
  String epc
)
{
  unsigned long now =
    millis();

  // ===================================================
  // FIRST EPC
  // ===================================================

  if (
    lastDetectedEPC.length() == 0
  )
  {
    Serial.println(
      "FIRST EPC DETECTION"
    );

    if (
      sendToFirebase(epc)
    )
    {
      lastDetectedEPC =
        epc;

      lastSendTime =
        now;
    }

    return;
  }

  // ===================================================
  // DIFFERENT EPC
  // ===================================================

  if (
    epc != lastDetectedEPC
  )
  {
    Serial.println(
      "NEW EPC DETECTED"
    );

    if (
      sendToFirebase(epc)
    )
    {
      lastDetectedEPC =
        epc;

      lastSendTime =
        now;
    }

    return;
  }

  // ===================================================
  // SAME EPC - 30 SECONDS
  // ===================================================

  if (
    now - lastSendTime >=
    SEND_INTERVAL
  )
  {
    Serial.println(
      "30 SECONDS PASSED"
    );

    if (
      sendToFirebase(epc)
    )
    {
      lastSendTime =
        now;
    }
  }
}

// =====================================================
//                   READ FRAMES
// =====================================================

void readFrames()
{
  unsigned long start =
    millis();

  while (
    millis() - start <
    1000
  )
  {
    if (
      !R200Serial.available()
    )
    {
      continue;
    }

    uint8_t buffer[64];

    int len =
      0;

    // =================================================
    // WAIT FOR AA
    // =================================================

    uint8_t b =
      R200Serial.read();

    if (
      b != 0xAA
    )
    {
      continue;
    }

    buffer[len++] =
      b;

    // =================================================
    // READ REST OF FRAME
    // =================================================

    unsigned long timeout =
      millis();

    while (
      millis() - timeout <
      100
    )
    {
      if (
        R200Serial.available()
      )
      {
        b =
          R200Serial.read();

        if (
          len <
          sizeof(buffer)
        )
        {
          buffer[len++] =
            b;
        }

        timeout =
          millis();

        if (
          b == 0xDD
        )
        {
          break;
        }
      }
    }

    // =================================================
    // RAW FRAME
    // =================================================

    Serial.print(
      "RAW FRAME: "
    );

    for (
      int i = 0;
      i < len;
      i++
    )
    {
      printHex(
        buffer[i]
      );
    }

    Serial.println();

    // =================================================
    // MINIMUM FRAME
    // =================================================

    if (
      len < 7
    )
    {
      continue;
    }

    // =================================================
    // CHECK R200 NOTIFICATION 0x22
    // =================================================

    if (
      buffer[1] != 0x02 ||
      buffer[2] != 0x22
    )
    {
      continue;
    }

    uint8_t paramLen =
      buffer[4];

    Serial.print(
      "Parameter Length: "
    );

    Serial.println(
      paramLen
    );

    /*
       RSSI = 1 byte
       PC   = 2 bytes
       EPC  = variable
       CRC  = 2 bytes

       EPC length = paramLen - 5
    */

    if (
      paramLen < 5
    )
    {
      continue;
    }

    int epcLength =
      paramLen - 5;

    if (
      epcLength <= 0 ||
      epcLength > 32
    )
    {
      Serial.println(
        "Invalid EPC length."
      );

      continue;
    }

    if (
      8 + epcLength >
      len
    )
    {
      Serial.println(
        "Incomplete EPC frame."
      );

      continue;
    }

    // =================================================
    // EXTRACT EPC
    // =================================================

    String epc =
      "";

    for (
      int i = 0;
      i < epcLength;
      i++
    )
    {
      uint8_t epcByte =
        buffer[8 + i];

      if (
        epcByte < 0x10
      )
      {
        epc +=
          "0";
      }

      epc +=
        String(
          epcByte,
          HEX
        );
    }

    epc.toUpperCase();

    // =================================================
    // TAG DETECTED
    // =================================================

    Serial.println();

    Serial.println(
      "-----------------------------"
    );

    Serial.println(
      "TAG DETECTED!"
    );

    Serial.print(
      "EPC: "
    );

    Serial.println(
      epc
    );

    Serial.println(
      "-----------------------------"
    );

    // =================================================
    // HANDLE FIREBASE
    // =================================================

    handleDetectedEPC(
      epc
    );
  }
}

// =====================================================
//                       SETUP
// =====================================================

void setup()
{
  Serial.begin(
    115200
  );

  delay(
    1000
  );

  Serial.println();

  Serial.println(
    "================================"
  );

  Serial.println(
    "R200 + FIREBASE RFID SYSTEM"
  );

  Serial.println(
    "================================"
  );

  // ===================================================
  // WIFI
  // ===================================================

  connectWiFi();

  // ===================================================
  // NTP
  // ===================================================

  if (
    WiFi.status() ==
    WL_CONNECTED
  )
  {
    Serial.println();

    Serial.println(
      "Configuring NTP..."
    );

    configTime(
      gmtOffset_sec,
      daylightOffset_sec,
      ntpServer
    );

    Serial.println(
      "NTP configured."
    );
  }

  // ===================================================
  // FIREBASE
  // ===================================================

  setupFirebase();

  // ===================================================
  // R200
  // ===================================================

  Serial.println();

  Serial.println(
    "Starting R200 UART..."
  );

  R200Serial.begin(
    115200,
    SERIAL_8N1,
    RXD2,
    TXD2
  );

  delay(
    1000
  );

  Serial.println(
    "R200 UART started."
  );

  Serial.println(
    "RX = GPIO16"
  );

  Serial.println(
    "TX = GPIO17"
  );

  // ===================================================
  // CLEAR OLD R200 UART DATA
  // ===================================================

  while (
    R200Serial.available()
  )
  {
    R200Serial.read();
  }

  Serial.println();

  Serial.println(
    "SYSTEM READY"
  );

  Serial.println();
}

// =====================================================
//                        LOOP
// =====================================================

void loop()
{
  // ===================================================
  // WIFI
  // ===================================================

  maintainWiFi();

  // ===================================================
  // R200
  // ===================================================

  Serial.println(
    "Scanning..."
  );

  while (
    R200Serial.available()
  )
  {
    R200Serial.read();
  }

  sendPoll();

  readFrames();

  delay(
    500
  );
}