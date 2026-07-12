
#define TINY_GSM_MODEM_SIM7600
#define SerialAT modemSerial

#include <LittleFS.h>
#include <Wire.h>


#include <time.h>
#include <sys/time.h>

#include <DHT.h>
#include <Preferences.h>


#include <WiFi.h>

#include <PubSubClient.h>

#include <TinyGsmClient.h>

WiFiClient espClient;
PubSubClient client(espClient);

HardwareSerial modemSerial(2);
TinyGsm modem(modemSerial);
TinyGsmClient gsmClient(modem);
PubSubClient mqtt(gsmClient);
Preferences prefs;


#define DHTPIN 41
#define DHTTYPE DHT11



DHT dht(DHTPIN, DHTTYPE);

int mode = -1;

const char* ssid = "ENTER YOUR SSID";
const char* password = "ENTER YOUR PASSWORD";

const char* mqtt_server = "mqtt.thingsboard.cloud";
const char* token = "ENTER YOUR ACCESS TOKEN";
const char apn[] = "airtelgprs.com";


const unsigned long WIFI_CONNECT_TIMEOUT   = 15000; 
const unsigned long MQTT_CONNECT_TIMEOUT   = 10000; 
const unsigned long GSM_NETWORK_TIMEOUT    = 15000; 
const int           MAX_FAILS_BEFORE_SWITCH = 3;    

int wifiFailCount = 0;
int gsmFailCount  = 0;

struct SearchKey
{
    int year;
    int month;
    int day;
    int hour;
    int minute;

};


void getMode()
{
  Serial.println("Select Communication Mode");
  Serial.println("0 = GSM");
  Serial.println("1 = WiFi");

  while(mode == -1)
  {
    if(Serial.available())
    {
      mode = Serial.parseInt();

      if(mode == 0 || mode == 1)
      {
        Serial.print("Mode Selected: ");
        Serial.println(mode);

        prefs.begin("config", false);
        prefs.putInt("mode", mode);
        prefs.end();

        Serial.println("Mode Saved");
      }
      else
      {
        Serial.println("Invalid Choice");
        mode = -1;
      }
    }
  }
}




bool connectWiFi(unsigned long timeout = WIFI_CONNECT_TIMEOUT)
{
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi...");

  unsigned long start = millis();

  while (WiFi.status() != WL_CONNECTED)
  {
    if (millis() - start > timeout)
    {
      Serial.println();
      Serial.println("WiFi Connect Timeout");
      return false;
    }

    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi Connected");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  return true;
}


bool reconnectWiFiMQTT(unsigned long timeout = MQTT_CONNECT_TIMEOUT)
{
  unsigned long start = millis();

  while (!client.connected())
  {
    if (millis() - start > timeout)
    {
      Serial.println("WiFi MQTT Connect Timeout");
      return false;
    }

    Serial.print("Connecting WiFi MQTT...");

    if(client.connect("ESP32_WIFI", token, NULL))
    {
      Serial.println("Connected");
      return true;
    }
    else
    {
      Serial.print("Failed, rc=");
      Serial.println(client.state());
      delay(2000);
    }
  }

  return true;
}


bool initWiFi()
{
  if (!connectWiFi()) 
  {
    return false;
  }
  

  client.setServer(mqtt_server, 1883);

  return reconnectWiFiMQTT();
}




bool reconnectGSMMQTT(unsigned long timeout = MQTT_CONNECT_TIMEOUT)
{
  if (!modem.isNetworkConnected())
    {
        Serial.println("Network lost...");

        if (!modem.waitForNetwork(GSM_NETWORK_TIMEOUT))
        {
            Serial.println("Network reconnect failed");
            return false;
        }
    }

    
    if (!modem.isGprsConnected())
    {
        Serial.println("GPRS lost...");

        if (!modem.gprsConnect(apn, "", ""))
        {
            Serial.println("GPRS reconnect failed");
            return false;
        }

        Serial.print("IP: ");
        Serial.println(modem.getLocalIP());
    }


  unsigned long start = millis();

  while (!mqtt.connected())
  {
    if (millis() - start > timeout)
    {
      Serial.println("GSM MQTT Connect Timeout");
      return false;
    }

    Serial.print("Connecting GSM MQTT...");

    if(mqtt.connect("ESP32_SIM7600", token, NULL))
    {
      Serial.println("Connected");
      return true;
    }
    else
    {
      Serial.print("Failed, rc=");
      Serial.println(mqtt.state());
      delay(2000);
    }
  }

  return true;
}


bool initGSM()
{
  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);
  delay(3000);


  modemSerial.begin(115200, SERIAL_8N1, 17, 18);

  Serial.println("Starting modem...");
  modem.restart();
  delay(3000);
  Serial.println(modem.getModemInfo());

  
  Serial.println("Waiting for network...");

  if (!modem.waitForNetwork(GSM_NETWORK_TIMEOUT))
  {
    Serial.println("Network Failed");
    return false;
  }

  Serial.println("Network OK");

  Serial.print("Signal: ");
  Serial.println(modem.getSignalQuality());

  Serial.println("Connecting GPRS...");

  if (!modem.gprsConnect(apn, "", ""))
  {
    Serial.println("GPRS Failed");
    return false;
  }

  delay(2000);

  Serial.print("IP: ");
  Serial.println(modem.getLocalIP());

  mqtt.setServer(mqtt_server, 1883);

  return reconnectGSMMQTT();
}




void saveMode()
{
  prefs.begin("config", false);
  prefs.putInt("mode", mode);
  prefs.end();
}



bool bringUpMode(int m)
{
  if (m == 0)
  {
    return initGSM();
  }
  else
  {
    return initWiFi();
  }
}



void switchMode()
{
  int newMode = (mode == 0) ? 1 : 0;

  Serial.print("Switching communication mode to: ");
  Serial.println(newMode == 0 ? "GSM" : "WiFi");

 
  if (mode == 0)
  {
    mqtt.disconnect();
    modem.gprsDisconnect();
  }
  else
  {
    client.disconnect();
    WiFi.disconnect();
    delay(500);
  }

  bool ok = bringUpMode(newMode);

  if (ok)
  {
    mode = newMode;
    saveMode();

    if (mode == 0)
    {
    SyncTimeUsingCellular();
    }
    
    else
    {
    SyncTimeUsingNTP();
    }
    wifiFailCount = 0;
    gsmFailCount  = 0;
    Serial.println("Switch successful");
  }
  else
  {
    Serial.println("Switch target also failed, staying on previous mode and will retry");
  }
}




void createLogFile()
{
    if(!LittleFS.exists("/log.csv"))
    {
        File file =
        LittleFS.open("/log.csv", FILE_WRITE);

        if(file)
        {
            file.println(
            "Year,Month,Day,Hour,Minute,Second,Temperature,Humidity");

            file.close();

            Serial.println("Log File Created");
        }
    }
}


void saveReadingToFile(
    float temperature,
    float humidity,
    struct tm now)
{
    File file =
    LittleFS.open("/log.csv", FILE_APPEND);

    if(!file)
    {
        Serial.println("Open Failed");
        return;
    }

    file.print(now.tm_year + 1900);
    file.print(",");

    file.print(now.tm_mon + 1);
    file.print(",");

    file.print(now.tm_mday);
    file.print(",");

    file.print(now.tm_hour);
    file.print(",");

    file.print(now.tm_min);
    file.print(",");

    file.print(now.tm_sec);
    file.print(",");

    file.print(temperature);
    file.print(",");

    file.println(humidity);

    file.close();

    Serial.println("Saved To File");
}


void showFile()
{
    File file = LittleFS.open("/log.csv");

    if(!file)
    {
        Serial.println("Cannot Open File");
        return;
    }

    while(file.available())
    {
        Serial.write(file.read());
    }

    file.close();
}


void findReadings(SearchKey key)
{
    File file = LittleFS.open("/log.csv");

    if(!file)
    {
        Serial.println("Cannot Open File");
        return;
    }

    file.readStringUntil('\n');

    bool found = false;

    while(file.available())
    {
        String line = file.readStringUntil('\n');

        int year, month, day;
        int hour, minute, second;
        float temperature, humidity;

        int result = sscanf(
            line.c_str(),
            "%d,%d,%d,%d,%d,%d,%f,%f",
            &year,
            &month,
            &day,
            &hour,
            &minute,
            &second,
            &temperature,
            &humidity
        );

        if(result == 8)
        {
            if(year == key.year &&
               month == key.month &&
               day == key.day &&
               hour == key.hour &&
               minute == key.minute)
            {
                found = true;

                Serial.print(hour);
                Serial.print(":");
                Serial.print(minute);
                Serial.print(":");
                Serial.print(second);

                Serial.print("  Temperature=");
                Serial.print(temperature);

                Serial.print("  Humidity=");
                Serial.println(humidity);
            }
        }
    }

    if(!found)
    {
        Serial.println("No Readings Found");
    }

    file.close();
}


void ShowLast10Readings() {

  File file = LittleFS.open("/log.csv");

  if(!file) {
    Serial.println("Cannot open file");
    return;
  }

   String lines[10];
   int count = 0;

   file.readStringUntil('\n'); // Skip header

    while(file.available())
    {
        lines[count % 10] =
        file.readStringUntil('\n');

        count++;
    }

    file.close();

    if(count == 0)
    {
        Serial.println("No Data Found");
        return;
    }

    Serial.println("LAST 10 READINGS");

    int start;

    if(count >= 10)
    {
    start = count - 10;
    }

    else
    {

    start = 0;
    }

    int totalToPrint;

if(count >= 10)
{
    totalToPrint = 10;
}
else
{
    totalToPrint = count;
}

for(int i = 0; i < totalToPrint; i++)
{
    int index = (start + i) % 10;

    Serial.println(lines[index]);
}
}

bool SyncTimeUsingNTP()
{
      Serial.println("Synchronizing time using NTP...");

    configTime(19800, 0, "pool.ntp.org");

    struct tm timeinfo;

    for (int i = 0; i < 10; i++)
    {
        if (getLocalTime(&timeinfo))
        {
            Serial.println("NTP Time Sync Successful");
            Serial.println(&timeinfo, "%d/%m/%Y %H:%M:%S");
            return true;
        }

        delay(1000);
    }

    Serial.println("NTP Time Sync Failed");
    return false;


}


bool SyncTimeUsingCellular()
{
    Serial.println("Synchronizing time using GSM...");

    
    SerialAT.println("AT+CCLK?");

    String response = "";

    unsigned long start = millis();

    while (millis() - start < 3000)
    {
        while (SerialAT.available())
        {
            char c = SerialAT.read();
            response += c;
        }
    }

    Serial.println(response);

    int year, month, day;
    int hour, minute, second;

    if (sscanf(response.c_str(),
               "\r\n+CCLK: \"%d/%d/%d,%d:%d:%d",
               &year,
               &month,
               &day,
               &hour,
               &minute,
               &second) != 6)
    {
        Serial.println("Failed to parse GSM time");
        return false;
    }

   struct tm gsmTime = {0};

    gsmTime.tm_year = year + 2000 - 1900;
    gsmTime.tm_mon  = month - 1;
    gsmTime.tm_mday = day;

    gsmTime.tm_hour = hour;
    gsmTime.tm_min  = minute;
    gsmTime.tm_sec  = second;

    time_t unixTime = mktime(&gsmTime);

    struct timeval tv;

    tv.tv_sec = unixTime;
    tv.tv_usec = 0;

    settimeofday(&tv, NULL);

    Serial.println("GSM Time Sync Successful");

    struct tm now;

    if (getLocalTime(&now))
    {
        Serial.println(&now, "%d/%m/%Y %H:%M:%S");
    }

    return true;
}
 



void setup() {

  Serial.begin(115200);
  delay(1000);

  if(!LittleFS.begin(true))
{
    Serial.println("LittleFS Mount Failed");
    return;
}

Serial.println("LittleFS Mounted");


  prefs.begin("config", false);

  mode = prefs.getInt("mode", -1);

  prefs.end();

  if(mode == -1)
  {
  getMode();
  }

  else
  {
  Serial.print("Saved Mode = ");
  Serial.println(mode);
  }


  Wire.begin();

  dht.begin();
  createLogFile();


  
  bool connected = bringUpMode(mode);

  if (!connected)
  {
    Serial.println("Primary mode failed, trying the other mode...");

    int fallback = (mode == 0) ? 1 : 0;
    connected = bringUpMode(fallback);

    if (connected)
    {
      mode = fallback;
      Serial.print("Fallback succeeded, now using: ");
      Serial.println(mode == 0 ? "GSM" : "WiFi");
    }
    else
    {
      Serial.println("Both modes failed at boot, will keep retrying in loop()");
    }
  }

  if (mode == 0) 
  {
    SyncTimeUsingCellular();
  } 
  else 
  {
    SyncTimeUsingNTP();
  }

 
  saveMode();
}



void loop() {

  if(Serial.available())
{
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();

    if(cmd == "SHOW")
    {
        showFile();
    }

    else if(cmd == "CLEAR")
    {
        LittleFS.remove("/log.csv");

        createLogFile();

        Serial.println("Log Cleared");
    }

    else if(cmd == "LAST10")
    {
      ShowLast10Readings();
    }

    else if(cmd == "MODE")
    {
        Serial.print("Current Mode: ");
        Serial.println(mode == 0 ? "GSM" : "WiFi");
    }

    else if(cmd.startsWith("FIND"))
{
    SearchKey key;

    int count = sscanf(
        cmd.c_str(),
        "FIND %d %d %d %d %d",
        &key.year,
        &key.month,
        &key.day,
        &key.hour,
        &key.minute
    );

    if(count == 5)
    {
        findReadings(key);
    }
    else
    {
        Serial.println(
        "Use: FIND year month day hour minute");
    }
}
    }


 

  if(mode == 0)
  {
    mqtt.loop();

    if(!mqtt.connected())
    {
       Serial.println("GSM MQTT disconnected, attempting reconnect...");

       if (reconnectGSMMQTT())
       {
         gsmFailCount = 0;
       }
       else
       {
         gsmFailCount++;
         Serial.print("GSM reconnect failed (");
         Serial.print(gsmFailCount);
         Serial.print("/");
         Serial.print(MAX_FAILS_BEFORE_SWITCH);
         Serial.println(")");

         if (gsmFailCount >= MAX_FAILS_BEFORE_SWITCH)
         {
           switchMode();
         }

         return; 
       }
    }
  }
  else
  {
    bool linkOk = true;

    if(WiFi.status() != WL_CONNECTED)
    {
      Serial.println("WiFi disconnected, attempting reconnect...");
      linkOk = connectWiFi(MQTT_CONNECT_TIMEOUT);
    }

   if(linkOk && !client.connected())
   {
      linkOk = reconnectWiFiMQTT();
   }

   if (!linkOk)
   {
     wifiFailCount++;
     Serial.print("WiFi reconnect failed (");
     Serial.print(wifiFailCount);
     Serial.print("/");
     Serial.print(MAX_FAILS_BEFORE_SWITCH);
     Serial.println(")");

     if (wifiFailCount >= MAX_FAILS_BEFORE_SWITCH)
     {
       switchMode();
     }

     return; 
   }
   else
   {
     wifiFailCount = 0;
   }

    client.loop();
  }

  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  if(isnan(temperature) || isnan(humidity))
  {
    Serial.println("DHT Read Failed");
    delay(1000);
    return;
  }

  struct tm now;

  if (!getLocalTime(&now))
  {
    Serial.println("Time not available");
    return;
  }

  saveReadingToFile(
    temperature,
    humidity,
    now);

  String payload = "{";
  payload += "\"temperature\":";
  payload += String(temperature);
  payload += ",";
  payload += "\"humidity\":";
  payload += String(humidity);
  payload += ",";
  payload += "\"hour\":";
  payload += String(now.tm_hour);
  payload += ",";
  payload += "\"minute\":";
  payload += String(now.tm_min);
  payload += ",";
  payload += "\"second\":";
  payload += String(now.tm_sec);
  payload += "}";

  Serial.println(payload);

  bool sent = false;

  if(mode == 0)
  {
    sent = mqtt.publish(
            "v1/devices/me/telemetry",
            payload.c_str());
  }
  else
  {
    sent = client.publish(
            "v1/devices/me/telemetry",
            payload.c_str());
  }

  if(sent)
  {
    Serial.println("Data Sent");
  }
  else
  {
    Serial.println("Publish Failed");
  }


  delay(5000);
}
