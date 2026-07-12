## Adaptive Dual-Transport IoT Telemetry System

A fault-tolerant ESP32-S3 telemetry platform featuring adaptive WiFi/GSM transport selection, persistent local storage, dual-source time synchronization, and MQTT-based cloud telemetry.


## Overview
Reliable telemetry systems must continue acquiring and preserving data even when communication links become unreliable. While many embedded IoT devices depend on a single network interface, practical deployments often require autonomous recovery from connectivity failures without interrupting data acquisition.
This project implements a fault-tolerant telemetry firmware for the ESP32-S3 that supports both WiFi and GSM (SIM7600) communication. The firmware continuously monitors network and MQTT connectivity and automatically migrates between communication transports when repeated connection failures occur, allowing telemetry delivery to resume without manual intervention.
To prevent data loss during network outages, every sensor reading is timestamped and committed to persistent flash storage using LittleFS before cloud publication is attempted. System time is synchronized according to the active communication transport: WiFi deployments obtain time from the Network Time Protocol (NTP), while GSM deployments retrieve network time directly from the SIM7600 modem using the AT+CCLK? command. Both synchronization mechanisms update the ESP32 system clock, providing a common time base for local logging and cloud telemetry.
The firmware integrates communication management, persistent storage, telemetry serialization, runtime diagnostics, and transport-aware time synchronization into a single embedded application. This modular organization enables reliable operation under intermittent network conditions while demonstrating practical embedded systems concepts such as adaptive communication, autonomous recovery, persistent logging, and dual-source time synchronization.


## Project Highlights

* **Adaptive WiFi/GSM communication**
* **Automatic transport failover**
* **Persistent flash-based telemetry logging**
* **Dual-source time synchronization**
* **MQTT telemetry using ThingsBoard**
* **Runtime serial diagnostics**



## Design Objectives

The firmware was developed with an emphasis on reliability, recoverability, and modularity for long-running IoT deployments. The primary design goals were:

* **Provide uninterrupted telemetry** through adaptive WiFi and GSM communication.
* **Preserve sensor data** during network outages using persistent local storage.
* **Maintain a unified system clock** independent of the active communication transport.
* **Minimize manual intervention** through automatic connection recovery and transport switching.
* **Separate responsibilities** (sensing, communication, storage, and timing) to simplify future maintenance and feature expansion.

## Hardware Requirements

The firmware has been developed and tested using the following hardware components:

| Component | Description |
| :--- | :--- |
| **ESP32-S3 Development Board** | Main processing unit with integrated WiFi connectivity |
| **SIM7600 (A7672S-LASC)** | GSM/LTE modem for cellular communication and network time synchronization |
| **DHT11 Sensor** | Digital temperature and humidity sensor |
| **Micro SIM Card** | Active cellular subscription with data services |
| **USB Cable** | Firmware upload and serial debugging |
| **5 V Power Supply** | External power source for the ESP32 and SIM7600 module |



### Hardware Connections

| ESP32-S3 Pin | Connected Device | Function |
|-------------|------------------|----------|
| GPIO 41 | DHT11 | Data |
| GPIO 17 | SIM7600 | UART RX |
| GPIO 18 | SIM7600 | UART TX |
| GPIO 21 | SIM7600 | Modem Power Enable |

Note: Modify the GPIO assignments in the firmware if your hardware configuration differs.


## Software Requirements

### Required Libraries

| Library | Purpose |
|----------|---------|
| TinyGSM | SIM7600 modem interface and GSM/LTE communication |
| PubSubClient | MQTT client for cloud telemetry |
| DHT Sensor Library | DHT11 sensor interface |
| LittleFS | Persistent flash-based data logging |
| Preferences | Non-volatile storage for communication mode |
| WiFi | WiFi networking |
| time | NTP-based time synchronization |
| Wire | I2C support (if required by future peripherals) |


### Cloud Services

* **ThingsBoard Cloud** — MQTT telemetry platform
* **pool.ntp.org** — Network Time Protocol server (Wi-Fi mode)
* **Cellular Network Time (`AT+CCLK?`)** — Time synchronization in GSM mode



## ⚙️ Configuration

Edit these constants at the top of the sketch before flashing:

```cpp
const char* ssid        = "ENTER YOUR SSID";              // Wi-Fi SSID
const char* password    = "ENTER YOUR PASSWORD";          // Wi-Fi password
const char* mqtt_server = "mqtt.thingsboard.cloud";
const char* token       = "ENTER YOUR ACCESS TOKEN";      // ThingsBoard device access token
const char apn[]        = "airtelgprs.com";               // Cellular APN

Other tunables:

```cpp
const unsigned long WIFI_CONNECT_TIMEOUT   = 15000; // ms
const unsigned long MQTT_CONNECT_TIMEOUT   = 10000; // ms
const unsigned long GSM_NETWORK_TIMEOUT    = 15000; // ms
const int           MAX_FAILS_BEFORE_SWITCH = 3;    // consecutive failures before mode switch
```


## System Architecture

```text
[ DHT11 Sensor ] ──> [ Sensor Acquisition ]
                              │
                              ▼
                   [ Time Synchronization ]
                              │
                              ▼
                   [ Telemetry Generation ]
                              │
                     ┌────────┴────────┐
                     ▼                 ▼
             [ LittleFS Storage ]   [ Transport Manager ]
                                               │
                                               ▼
                                      { Active Transport }
                                       ├── (Wi-Fi) ──> [ MQTT over Wi-Fi ] ──┐
                                       └── (GSM)   ──> [ MQTT over GSM ]   ──┴─> [ ThingsBoard Cloud ]

```

## System Workflow

### 🚀 First Boot / Mode Selection

On first boot (no mode saved in NVS), the device prompts over Serial:

```text
Select Communication Mode
0 = GSM
1 = Wi-Fi
```

Type `0` or `1` in the Serial Monitor (baud **115200**) and press Enter. The choice is saved to flash (`Preferences`) and reused automatically on every subsequent boot — you won't be prompted again unless the stored preference is cleared.

---

## Boot Sequence

```text
[ Power On ]
       │
       ▼
[ Read Saved Mode ] ───(Reads preference from flash NVS)
       │
       ▼
[ Initialize Hardware ] ───(Brings up Wi-Fi or boots SIM7600)
       │
       ▼
[ Synchronize Time ] ───(Fetches NTP over Wi-Fi or CCLK over GSM)
       │
       ▼
  [ Read DHT11 ]     ───(Acquires real-time environment data)
       │
       ▼
[ Store to LittleFS ] ───(Appends reading immediately to log.csv)
       │
       ▼
 [ Publish MQTT ]    ───(Transmits JSON payload to ThingsBoard)
```


### 🔁 Connectivity & Failover Logic

1. **Boot:** The saved mode is brought up (`bringUpMode()`). If it fails, the firmware immediately tries the other mode as a one-time fallback.
2. **Runtime:** Each loop iteration checks the active connection (Wi-Fi+MQTT or GSM+MQTT).
   * On disconnect, it attempts to reconnect.
   * Consecutive failures are counted; after `MAX_FAILS_BEFORE_SWITCH` (default 3) failures, `switchMode()` tears down the current transport and brings up the other one.
   * On a successful switch, the new mode is persisted and the clock is re-synced using the appropriate method (NTP for Wi-Fi, cellular time for GSM).


### Transport Failover

```text
               ┌────────────────────────┐
               ▼                        │
         ┌──────────┐             ┌──────────┐
  ──────>│  Wi-Fi   │────────────>│   GSM    │
         │  Mode    │  Failures   │   Mode   │
         └──────────┘             └──────────┘
               │                        ▲
               └────────────────────────┘
                        Failures

```

### 💾 Local Logging (LittleFS)

A CSV file (`/log.csv`) is created on first boot (if it does not already exist) with the following header:

```text
Year,Month,Day,Hour,Minute,Second,Temperature,Humidity
```
-Each successful acquisition is appended as a new CSV record before cloud publication is attempted, regardless of whether the MQTT publish succeeds — so readings are never lost due to connectivity issues.



### 📡 MQTT Telemetry Payload

Published to ThingsBoard on topic `v1/devices/me/telemetry`:

```json
{
  "temperature": 27.40,
  "humidity": 65.00,
  "hour": 14,
  "minute": 32,
  "second": 10
}
```


### 🖥 Serial Command Interface

Open the Serial Monitor at **115200 baud**. Available commands:

| Command | Description |
|---|---|
| `SHOW` | Print the entire contents of `/log.csv` |
| `CLEAR` | Delete the log file and recreate it with a fresh header |
| `LAST10` | Show the last 10 recorded readings |
| `MODE` | Print the currently active communication mode (GSM/WiFi) |
| `FIND <year> <month> <day> <hour> <minute>` | Search the log for readings matching the given timestamp (minute resolution) |

### 🕒 Time Sync Details

* **Wi-Fi Mode:** System time is synchronized using the Network Time Protocol (NTP) through `configTime()` with `pool.ntp.org` as the upstream time source.
* **GSM Mode:** The firmware retrieves network time from the SIM7600 modem using the `AT+CCLK?` command. The received timestamp is parsed and applied to the ESP32 system clock using `settimeofday()`.
* **Timezone Offset:** The IST offset (`19800` seconds) is hardcoded — change it if deploying outside India, or make it configurable via `Preferences`.

## Applications

This firmware can be adapted for a variety of IoT monitoring applications, including:

* Industrial equipment monitoring
* Environmental sensing
* Smart agriculture
* Warehouse monitoring
* Smart buildings
* Remote telemetry systems

## 🚀 Future Enhancements

The current implementation establishes a robust telemetry framework. Future iterations will focus on improving scalability, storage capacity, and power efficiency through the following enhancements:

* **SD Card Expansion:** Adding an external SD card module to log years of historical environmental data beyond the internal flash memory.
* **Deep Sleep Optimization:** Exploring low-power modes to put the ESP32 to sleep between readings, making the system battery-efficient.
* **Adding More Sensors:** Modifying the code to read multiple sensors at once (like light, soil moisture, or barometric pressure).
* **Automatic Log Rotation:** Delete or rotate the existing `log.csv` file before the LittleFS partition reaches its storage limit, ensuring uninterrupted telemetry logging.



## 👨‍💻 Author

**Imbesat Zehra**  
Bachelor of Technology (Electronics Engineering)  
Aligarh Muslim University  

---

## 📄 License

This framework is open-source software distributed under the terms of the **MIT License**.

---

*Developed as an embedded systems project demonstrating adaptive communication, persistent telemetry logging, and fault-tolerant IoT firmware design using the ESP32-S3 platform.*

