# documentation draft:
## first week (1st - 5th of June):
- brainstorming and ideation;
- viability analysis based on difficulty, resources available in the lab, etc;
- finding references, schematics, tutorias;
- wiring and first code draft for testing parts and their functionality.

### project scope
- Smart Drink Reminder Coaster
**Project type:** Digital Fabrication (3D printing + laser cutting + electronics)
**Goal:** A low-cost, compact smart coaster that tracks water intake and reminds you to drink.
**Stack:** Seeed Studio XIAO ESP32C3, VS Code, PlatformIO Plugin, C++.

0. **Idle** — System at complete rest. Wakes up when the container is placed. Menu with option to set the tare for a new container or use a previously saved tare.
0.a **Case A** — Button click to set the tare of a new container.
0.b **Case B** — Select already saved container.
1. **Weigh** — A force-sensing resistor (FSR) under the coaster measures the weight of the bottle.
2. **Detect a lift** — When the weight rises above the tare, code registers that the container has been filled up; when the weight drops below the filled-up threshold, code registers that you've picked up the bottle. 
3. **Measure a drink** — When the bottle is set back down, the weight difference is calculated and saved as consumed volume (ml). 
4. **Remind** — Fires a buzzer service call if no drink has been logged within a configurable interval

### issues
- fsr position (sitting upright on the breadboard) wasn't optimal for usecase
- button wasn't working (i thought it could've been wiring or code, tested both, wasted some time trying to figure it out, only to find out that the component was faulty; changed it for a new one, it was fine after)
- challanges creating the early logic

## second week (8th - 13th of June):
- fixing wiring, components, early code
- once everything was working, started coding the logic
- went pretty far on the logic and functions, but still needed adjusts

### issues
- logic was challenging, i was over complicating it for the components and setup i had;
- back and forth with the code and different approaches to the logic

## thrid week (15th - 18th of June):
- built a paper platform for the sensor to act as a mock coaster
- realised the logic was over complicated and simplified functions

### new scope
- Place a full bottle on the coaster
IDLE → rises → stable → MONITORING
- Take a sip
MONITORING → LIFTED → weight → stable → calculate → log 
- 5 minutes pass without drinking → REMINDER → updateBuzzer() starts pulsing → drink → back to normal drinking flow
- Press the button when you're done
buttonPressed → recordAndResetSession() → prints:
========== SESSION RECORDED ==========
  Duration:   12345.0 s
  Lift Count: 12
  Total Vol:  800.0 counts
  Remaining:  200.0 counts
======================================

### issues
- FSR sensor has too much noise and variance

## fourth week (22nd - 26th of June):
- implement step response sensor
- cheaper, more precise, but made from scratch

### issues
- 