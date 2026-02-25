#include <Arduino.h>
#include <iostream>
#include <regex>
#include <WiFi.h>
#include <esp_wifi.h>
#include <WiFiUdp.h>

#define RADAR_RX_PIN 16  // RX pin on ESP32 33
#define RADAR_TX_PIN 17  // TX pin on ESP32 32
#define OT2_PIN 27
#define BUFFER_SIZE 256  // Define a buffer size
#define LED_ADDR 2

WiFiServer accessPoint(80);
WiFiUDP udp;
const char* multicastIP = "239.255.255.250";
const uint16_t multicastPort = 4001;
const uint16_t localListenPort = 4002; // any free port
const uint16_t goveePort = 4003;

bool lightConnected = false;
bool hasSentUDPCheck = false;
const char* lightIP = "192.168.4.2";

const char* SSID = "Badezimmer-LOCAL";
const char* PASSWORD = "aBcD4321";

char incomingBuffer[BUFFER_SIZE];  // Buffer to store incoming sensor data
int bufferIndex = 0;               // Index to keep track of buffer position

int DETECTION_RANGE = 200; // The range in cm (±35) to detect people 
bool currentState = false; // Save the current state of the detection

void enter();
void leave();
void sendUDPPacket(const String& json);
bool checkIfInRange(int detected, int lastDifferentMeasurementMillis);
int smoothDistance(int newVal);

bool checkIfInRange(int detected, int lastDifferentMeasurementMillis) {

  if (false && millis() - lastDifferentMeasurementMillis > 30000) {
    if (currentState) leave();
    currentState = false;
    //digitalWrite(LED_ADDR, HIGH);
    //delay(1000);
    //digitalWrite(LED_ADDR, LOW);
    Serial.println("TIMEOUT - LED OFF");
    return false;
  }

  if ((detected <= DETECTION_RANGE && detected >= 0)) {
    if (!currentState) {
      Serial.println("ENTER");
      enter();
    }
    currentState = true;
  } else if (detected > DETECTION_RANGE || detected < 0) {
    if (currentState) {
      Serial.println("LEAVE");
      leave();
    }
    currentState = false;
  }

  return currentState;
}

// Convert a char array of a size to a string
std::string convertToString(char* a, int size)
{
    int i;
    std::string s = "";
    for (i = 0; i < size; i++) {
        s = s + a[i];
    }
    return s;
}

int16_t processDetection(char* buffer) {

  std::string range = convertToString(buffer, BUFFER_SIZE);
  std::string off = "OFF";



  if (range.find(off) != std::string::npos) {
    return 0;
  }

  std::regex numberRegex(R"(\d+)");
  std::sregex_iterator it(range.begin(), range.end(), numberRegex);
  std::sregex_iterator end;
  std::vector<int> numbers;

  while (it != end) {
    numbers.push_back(stoi(it->str()));
    ++it;
  }

  for (int n : numbers) {
    return n;
  }
  return -1;

}

const int RANGE_HISTORY = 5;
int rangeBuffer[RANGE_HISTORY];
int rangeIndex = 0;

int smoothDistance(int newVal) {
  rangeBuffer[rangeIndex] = newVal;
  rangeIndex = (rangeIndex + 1) % RANGE_HISTORY;
  int sum = 0, count = 0;
  for (int i = 0; i < RANGE_HISTORY; i++) {
    if (rangeBuffer[i] > 0) { sum += rangeBuffer[i]; count++; }
  }
  return count > 0 ? sum / count : -1;
}


/**
 * Enter gets called the moment the sensor detects a human in range
 */
void enter() {
  String turnOn = R"({
    "msg": {
      "cmd": "turn",
      "data": {
        "value": 1
      }
    }
  })";
  sendUDPPacket(turnOn);
}
/**
 * Leave gets called the moment the sensor stops detecting a human in range or at all
 */
void leave() {
  String turnOff = R"({
    "msg": {
      "cmd": "turn",
      "data": {
        "value": 0
      }
    }
  })";
  sendUDPPacket(turnOff);
}

void sendUDPPacket(const String& json) {
  udp.beginPacket(lightIP, goveePort);
  udp.print(json);
  udp.endPacket();
}

void display_connected_devices()
{
    wifi_sta_list_t wifi_sta_list;
    tcpip_adapter_sta_list_t adapter_sta_list;
    esp_wifi_ap_get_sta_list(&wifi_sta_list);
    tcpip_adapter_get_sta_list(&wifi_sta_list, &adapter_sta_list);

    if (adapter_sta_list.num > 0) {
      //Serial.println("-----------");
      lightConnected = true;
    } else lightConnected = false;
    for (uint8_t i = 0; i < adapter_sta_list.num; i++)
    {
        tcpip_adapter_sta_info_t station = adapter_sta_list.sta[i];
        Serial.print((String)"[+] Device " + i + " | MAC : ");
        Serial.printf("%02X:%02X:%02X:%02X:%02X:%02X", station.mac[0], station.mac[1], station.mac[2], station.mac[3], station.mac[4], station.mac[5]);
    }
}


void setup() {
  pinMode(LED_ADDR, OUTPUT);
  digitalWrite(LED_ADDR, HIGH);
  Serial.begin(115200);                                          
  Serial2.begin(115200, SERIAL_8N1, RADAR_RX_PIN, RADAR_TX_PIN);  
  delay(200);
  // Connect to Wi-Fi network with SSID and password
  Serial.print("Setting AP (Access Point)…");
  // Remove the password parameter, if you want the AP (Access Point) to be open
  WiFi.softAP(SSID, PASSWORD);

  IPAddress IP = WiFi.softAPIP();
  Serial.print("AP IP address: ");
  Serial.println(IP);

  accessPoint.begin();

  if (!udp.begin(localListenPort)) {
    Serial.println("UDP begin failed");
    while (1) delay(1000);
  }
  Serial.printf("Listening locally on port %u\n", localListenPort);
  digitalWrite(LED_ADDR, LOW);
}

bool startReading = true;
int packetInterval = 0;
int lastMeasurement = -1;
int lastDifferentMeasurement = 0;
void loop() {
  /*
  display_connected_devices();

  const char* scanMsg = "{\"msg\":{\"cmd\":\"scan\",\"data\":{\"account_topic\":\"reserve\"}}}";

  // Send the scan to the multicast address/port
  Serial.println("Sending scan multicast...");
  udp.beginPacket(multicastIP, multicastPort);
  udp.write((const uint8_t*)scanMsg, strlen(scanMsg));
  udp.endPacket();

  int packetSize = udp.parsePacket();
  if (packetSize) {
    // a packet arrived — print remote IP + payload
    IPAddress remote = udp.remoteIP();
    uint16_t remotePort = udp.remotePort();
    Serial.printf("Got packet from %s:%u  size=%d\n", remote.toString().c_str(), remotePort, packetSize);

    char buffer[512];
    int len = udp.read(buffer, sizeof(buffer)-1);
    if (len > 0) {
      buffer[len] = 0;
      Serial.println("Payload:");
      Serial.println(buffer);
    }
    // now you have the remote IP to use for further UDP commands
  }
    */

  startReading = true;
  if (Serial2.available()) {
    //Serial.println(Serial2.available());
    while (Serial2.available() && startReading) {
      char incomingByte = Serial2.read();  // Read a byte

      if (incomingByte == '\n') {          // If newline character is detected, terminate the string and process the message
        incomingBuffer[bufferIndex] = '\0';
        
        
        int rawDistance = processDetection(incomingBuffer);
        int distance = smoothDistance(rawDistance);
        
        bool detected = checkIfInRange(distance, lastDifferentMeasurement);

        Serial.printf("Distance: %i\n", distance);

        //if (detected) digitalWrite(LED_ADDR, HIGH);
        //else digitalWrite(LED_ADDR, LOW);
        
        bufferIndex = 0;  // Reset buffer index for the next message
        startReading = false;
      } else {  // Add the byte to the buffer if there's space
        if (bufferIndex < BUFFER_SIZE - 1) {
          incomingBuffer[bufferIndex++] = incomingByte;
        }
      }
    }
  }

  // x-second interval to re-send udp packets for failsafe
  if (millis() - packetInterval > 5000) {
    if (currentState) enter();
    else leave();
    packetInterval = millis();
    Serial.printf("PACKET INTERVAL - SEND %i\n", currentState);
  }
}