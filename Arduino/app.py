import csv
from collections import deque

import pandas as pd
import streamlit as st
import serial
import serial.tools.list_ports
from streamlit_autorefresh import st_autorefresh

st.set_page_config(page_title="Landslide Monitoring", page_icon="⛰️", layout="wide")

COLUMNS = [
    "ms", "rain", "soil_raw", "soil_pct", "acc_x", "acc_y", "acc_z",
    "gyro_x", "gyro_y", "gyro_z", "temp_c", "pressure_hpa", "altitude_m",
    "tilt_change_deg", "rain_score", "soil_score", "movement_score",
    "risk_score", "votes", "status"
]

st.title("⛰️ Landslide Early-Warning Monitor")
st.caption("Arduino Uno · GY-91 · Rain sensor · Soil moisture")

# Keep the serial object in this Streamlit session, not in st.cache_resource.
if "serial_conn" not in st.session_state:
    st.session_state.serial_conn = None
if "connected_port" not in st.session_state:
    st.session_state.connected_port = None
if "history" not in st.session_state:
    st.session_state.history = deque(maxlen=500)
if "last_row" not in st.session_state:
    st.session_state.last_row = None
if "connection_message" not in st.session_state:
    st.session_state.connection_message = "Not connected"

def close_serial():
    conn = st.session_state.get("serial_conn")
    if conn is not None:
        try:
            conn.close()
        except Exception:
            pass
    st.session_state.serial_conn = None
    st.session_state.connected_port = None

def parse_data_line(line):
    line = line.strip()
    if not line or line.startswith("#") or line.startswith("ms,"):
        return None
    try:
        values = next(csv.reader([line]))
        if len(values) != len(COLUMNS):
            return None
        row = dict(zip(COLUMNS, values))
        for key in COLUMNS:
            if key != "status":
                row[key] = float(row[key])
        row["status"] = str(row["status"])
        return row
    except (ValueError, csv.Error, StopIteration):
        return None

with st.sidebar:
    st.header("Connection")
    detected_ports = [p.device for p in serial.tools.list_ports.comports()]
    default_port = st.session_state.connected_port or (detected_ports[0] if detected_ports else "COM15")
    if detected_ports:
        selected_port = st.selectbox(
            "Arduino serial port",
            options=detected_ports,
            index=detected_ports.index(default_port) if default_port in detected_ports else 0,
            key="port_select"
        )
    else:
        selected_port = st.text_input("Arduino serial port", value=default_port, key="port_text")
    baud = st.selectbox("Baud rate", [9600, 115200], index=0, key="baud_select")
    connect_clicked = st.button("Connect / reconnect", use_container_width=True)
    disconnect_clicked = st.button("Disconnect", use_container_width=True)
    st.caption("Close Arduino IDE Serial Monitor before connecting.")
    st.divider()
    st.header("Dashboard")
    history_size = st.slider("Graph history (samples)", 20, 500, 120, 20)

if disconnect_clicked:
    close_serial()
    st.session_state.connection_message = "Disconnected"

if connect_clicked:
    close_serial()
    try:
        # Opening an Uno serial port normally resets the board. Give it time to boot.
        st.session_state.serial_conn = serial.Serial(
            selected_port.strip(), int(baud), timeout=0.1
        )
        st.session_state.connected_port = selected_port.strip()
        st.session_state.connection_message = f"Connected to {selected_port}; waiting for Arduino data..."
        st.session_state.history.clear()
        st.session_state.last_row = None
    except Exception as exc:
        close_serial()
        st.session_state.connection_message = f"Could not open {selected_port}: {exc}"

# If user changes the selected port while connected, close the old connection.
if st.session_state.serial_conn is not None and st.session_state.connected_port != selected_port:
    close_serial()
    st.session_state.connection_message = "Port selection changed. Click Connect / reconnect."

# Read only bytes already received; don't block the Streamlit rerun.
conn = st.session_state.serial_conn
if conn is not None:
    try:
        lines_read = 0
        while conn.in_waiting and lines_read < 100:
            raw = conn.readline().decode("utf-8", errors="ignore")
            parsed = parse_data_line(raw)
            if parsed:
                st.session_state.last_row = parsed
                st.session_state.history.append(parsed)
            lines_read += 1
        if st.session_state.last_row is not None:
            st.session_state.connection_message = f"Connected to {st.session_state.connected_port} — receiving data"
    except Exception as exc:
        close_serial()
        st.session_state.connection_message = f"Serial read failed: {exc}"

message = st.session_state.connection_message
if st.session_state.serial_conn is not None:
    st.success(message)
elif "Could not" in message or "failed" in message.lower():
    st.error(message)
else:
    st.info(message)

row = st.session_state.last_row

if row:
    status = row["status"]
    risk = row["risk_score"]
    if status == "CRITICAL":
        st.error("CRITICAL — Prototype alert. Investigate the test site.")
    elif status == "WARNING":
        st.warning("WARNING — Unusual readings detected. Check the sensor site.")
    else:
        st.success("LOW RISK — No configured warning threshold currently exceeded.")

    c1, c2, c3, c4 = st.columns(4)
    c1.metric("Risk score", f'{risk:.1f} / 100')
    c2.metric("Consensus votes", f'{int(row["votes"])} / 3')
    c3.metric("Rain indicator", f'{row["rain_score"]:.0f} / 100',
              help="Digital wet/dry indicator score, not rainfall percentage.")
    c4.metric("Soil moisture", f'{row["soil_pct"]:.1f}%')
    st.progress(max(0.0, min(1.0, risk / 100.0)))

    st.subheader("Environmental readings")
    a, b, c, d = st.columns(4)
    a.metric("Temperature", f'{row["temp_c"]:.2f} °C')
    b.metric("Pressure", f'{row["pressure_hpa"]:.2f} hPa')
    c.metric("Tilt change", f'{row["tilt_change_deg"]:.2f}°')
    d.metric("Soil raw ADC", f'{int(row["soil_raw"])}')

    st.subheader("Anomaly component scores")
    score_df = pd.DataFrame({
        "Indicator": ["Rain", "Soil moisture", "Ground movement"],
        "Score": [row["rain_score"], row["soil_score"], row["movement_score"]]
    })
    st.bar_chart(score_df, x="Indicator", y="Score")

    st.subheader("Inertial sensor readings")
    x1, x2, x3 = st.columns(3)
    x1.metric("Accelerometer X", f'{row["acc_x"]:.3f}')
    x2.metric("Accelerometer Y", f'{row["acc_y"]:.3f}')
    x3.metric("Accelerometer Z", f'{row["acc_z"]:.3f}')
    y1, y2, y3 = st.columns(3)
    y1.metric("Gyroscope X", f'{row["gyro_x"]:.3f}')
    y2.metric("Gyroscope Y", f'{row["gyro_y"]:.3f}')
    y3.metric("Gyroscope Z", f'{row["gyro_z"]:.3f}')

    hist = pd.DataFrame(list(st.session_state.history)[-history_size:])
    if not hist.empty:
        hist["sample"] = range(len(hist))
        st.subheader("Recent risk and sensor trends")
        st.line_chart(hist, x="sample", y=["risk_score", "soil_score", "movement_score", "rain_score"])
        st.subheader("Recent data")
        st.dataframe(hist.tail(15), use_container_width=True, hide_index=True)
else:
    st.warning("No sensor data received yet. Connect the Arduino and wait for the first CSV row.")
    st.code("Expected CSV columns: " + ",".join(COLUMNS))

st.caption("Prototype only: threshold outputs are not a certified landslide forecast or evacuation decision.")
st_autorefresh(interval=1000, key="landslide_refresh")
