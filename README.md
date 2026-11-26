# 🌍 Landslide Detection and Monitoring System

An Arduino-based landslide monitoring prototype that monitors rainfall, soil moisture, ground movement, temperature, and atmospheric pressure. It uses sensor-based risk assessment and a Python Streamlit dashboard for real-time monitoring.

## 📌 Project Overview

Landslides can cause significant damage to infrastructure, property, and human life. This project aims to develop a prototype monitoring system that observes environmental and ground-movement parameters and identifies potentially hazardous conditions.

The system collects sensor readings using an Arduino Uno, calculates a risk score, and communicates the data to a laptop-based dashboard.

## ⚙️ Hardware Components

| Component | Purpose |
|---|---|
| Arduino Uno | Main controller |
| Rain Sensor | Rainfall detection |
| Soil Moisture Sensor | Soil moisture monitoring |
| GY-91 (MPU9250) | Acceleration, gyroscope and tilt monitoring |
| GY-91 (BMP280) | Atmospheric pressure and temperature |
| Red LED | Critical alert |
| Green LED | Normal condition |
| Yellow LED | Warning alert |
| Buzzer | Audible alert |

## 🔌 Pin Configuration

| Component | Arduino Pin |
|---|---|
| Rain Sensor (Digital) | D2 |
| Red LED | D3 |
| Green LED | D5 |
| Yellow LED | D6 |
| Buzzer | D7 |
| Soil Moisture Sensor (Analog) | A1 |
| GY-91 SDA | A4 |
| GY-91 SCL | A5 |

## 💻 Software and Technologies

- Arduino C++
- Python
- Streamlit
- Pandas
- PySerial
- Plotly
- Serial Communication

## 🚨 Risk Classification

The system uses sensor readings and a weighted risk-scoring approach to classify conditions.

| Status | Indicator | Description |
|---|---|---|
| LOW RISK | 🟢 Green | Normal monitored conditions |
| WARNING | 🟡 Yellow | Elevated monitored risk |
| CRITICAL | 🔴 Red | High monitored risk |

The warning and critical states use detection confirmation and alert-hold timing to reduce unstable alerts.

## 📊 Dashboard

The Streamlit dashboard receives sensor data through serial communication and displays the monitoring information.

Dashboard features include:
- Real-time sensor readings
- Soil moisture monitoring
- Rainfall status
- Ground tilt monitoring
- Risk score visualization
- Warning and critical status display

## 📁 Project Structure

```text
Landslide-Detection-System/
│
├── Arduino/
│   └── landslide_monitor.ino
│
├── Dashboard/
│   ├── app.py
│   └── requirements.txt
│
├── Images/
│
└── README.md
```

## 🚀 Installation and Setup

### 1. Arduino Setup

1. Open the Arduino IDE.
2. Install the required libraries:
   - MPU9250_asukiaaa
   - Adafruit BMP280 Library
3. Open `Arduino/landslide_monitor.ino`.
4. Select Arduino Uno and the correct COM port.
5. Upload the firmware.

### 2. Python Dashboard Setup

Install Python and run:

```bash
pip install -r Dashboard/requirements.txt
```

Run the dashboard:

```bash
streamlit run Dashboard/app.py
```

Select the correct Arduino serial port in the dashboard.

## 🔮 Future Improvements

- Wireless sensor communication
- Remote monitoring
- Cloud-based data storage
- Historical sensor data analysis
- Improved ground-movement detection
- Machine learning-based risk assessment

## ⚠️ Disclaimer

This project is an experimental academic prototype. Its sensor thresholds and risk classifications are not validated for real-world landslide prediction or public safety warnings. Field testing, geotechnical validation, and professional assessment are required before any safety-critical deployment.

## 👨‍💻 Project Status

Prototype development and testing in progress.
