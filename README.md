# Qt Serial Plotter

A Qt desktop application for serial-port communication, real-time data plotting, and data import/export.

This project demonstrates desktop tooling for engineers who need to inspect serial data, send commands, and visualize incoming numeric streams.

## Features

- Serial-port configuration
- Open/close serial connection
- Text and hex receive display
- Text and hex send mode
- Repeated send timer
- Real-time plotting from incoming serial data
- Multiple plot curves
- Manual zoom and auto-scroll behavior
- Cursor/tracer support
- Import data from text/CSV
- Save received data as text/CSV
- Export graph as PNG/JPG/PDF
- Persistent UI and serial settings

## Tech Stack

- C++
- Qt 6
- Qt Widgets
- Qt SerialPort
- QCustomPlot
- CMake

## Example Use Cases

- Serial device debugging
- MCU/embedded development data visualization
- Sensor data inspection
- Quick engineering test tools
- CSV/text replay for offline analysis

## Build

Requirements:

- Qt 6.5 or later
- CMake 3.19 or later
- A compatible C++ compiler

```powershell
cmake -S . -B build
cmake --build build --config Release
```

## Portfolio Summary

This project shows that I can build engineering desktop tools with serial communication, real-time plotting, file import/export, and interactive chart behavior.

## Third-Party Notice

This project uses QCustomPlot. Before publishing or using it commercially, check the QCustomPlot license terms and choose the appropriate GPL or commercial licensing path.
