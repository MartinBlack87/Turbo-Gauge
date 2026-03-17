# Digital Turbo Gauge from OBD

## Introduction

At the beginning, I wanted to add a turbocharger boost pressure gauge to my vehicle. I immediately ruled out a mechanical solution where a pressure/vacuum hose is routed through the firewall. I also did not like the idea of installing an additional sensor into the intake (best part is no part), so I started thinking about how to utilize a sensor that is already installed in the vehicle. The most elegant solution turned out to be using a low-cost ELM327 adapter and reading the data via eOBD using a specific PID.


![video](Doc/ezgif.gif)

## Project Goals

- Use LVGL library to create good looking dial gauge
- Establish UART communication between ELM327 and ESP32
- Read PID for intake pressure in short periods
- WiFi OTA for easy updates
- 3D-print enclosure

## Description of HW

- I purchased a ESP32 module with a round 240‑pixel display. On the back side, it has a connector providing access to UART and power supply.
![Board](Doc/board.jpg)

- I then disassembled the ELM327 adapter. It was based on a Bluetooth module powered at 3.3 V, with the Bluetooth interface connected to the main controller via UART.
![ELM327](Doc/bt.jpg)

- I desoldered the Bluetooth module and connected UART and power directly to the ESP32.

![wires](Doc/serial.jpg)

## ELM327 Initialization

ELM327 needs to be properly initialized using AT commands. The following sequence is used:
- AT Z  - Moduel reset
- ATE0  - Echo off, without this ELM always repeat accepted command
- ATS0  - No spaces between bytes so responce is "410C1AF8" instead of "41 0C 1A F8"
- ATSP6 - Set protocol to CAN (500 kbaud) 

## Reading Data

- To read live data we are using Service **01** (Show Current Data) and PID **0B** (Intake Manifold Absolute Pressure).  

- So query sent to the ELM327 is: ``010B``

- Response format is: ``41 (response) 0B (PID) XX (measured value)``
- So recieved data should look like: ``410B78``
- 78 converted from hex to decimal = 120 si absolute intake pressure is 120 kPa

The code is written in a non‑blocking manner: a new query is issued immediately after a response is received.  

Additionally, every 5 seconds the firmware also reads coolant temperature and battery voltage.

> **Note on sampling rate:** effective read rate is about 250–350 ms per sample, which is probably bottleneck for chinese copy of ELM327

## LVGL


To simplify working with the LVGL library, I used **SquareLine Studio** for the UI design.  
The design consists of two images that are converted into C assets:

- `ui_img_pozadi3a_png.c` — the background
- `ui_img_rucicka_knob_png.c` — the needle

The **needle** image is rotated smoothly based on the measured value.

After some iteration, I arrived at a design that I find quite acceptable.  
And of course, it wouldn’t be complete without a giraffe!

![giraffe](Doc/dial.jpg)


## ElegantOTA implementation

- Immediately after boot, the ESP32 operates in Wi‑Fi client mode and attempts to connect to a network with the SSID `ElegantOTA` and the password `12345678`.  
- If the network is found, an OTA update web server is started and its IP address is displayed on the screen.  
- If the network is not found, Wi‑Fi is disabled and the module continues with the normal initialization process.

Thanks to this, a mobile phone can be used as a temporary hotspot to upload new firmware directly in the vehicle, without connecting any cables.


## 3D printed enclosure

Final step was designing a mount for the display and an enclosure for the OBD connector with the ELM327 module.



![3D](Doc/3d.jpg)
