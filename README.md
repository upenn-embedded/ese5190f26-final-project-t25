# Final Project

**Team Number:** 25

**Team Name:** GaitSense

| Team Member Name | Email Address                  |
|------------------|--------------------------------|
| Jian Dang        | dang1119@engineering.upenn.edu  |
| Changyuan Lin    | lcy1020@engineering.upenn.edu   |
| Yiyu Lu          | yiyulu@engineering.upenn.edu    |

**GitHub Repository URL:** https://github.com/upenn-embedded/ese5190f26-final-project-t25


## Repository layout

| Location | Contents |
| --- | --- |
| [firmware/](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/README.md) | Bare-metal C source, drivers, and shared headers |
| [firmware_v7/](firmware_v7/) | Final firmware: MPLAB X project, 16 source files, and the SD card reader script |
| [hardware/](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/hardware/README.md) | FSR and motor circuit diagrams and enclosure CAD sources/exports |
| [docs/resource-map.md](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/docs/resource-map.md) | Pin/peripheral assignments and pending integration decisions |
| [docs/index.html](docs/index.html) | Final report website, served by GitHub Pages together with `docs/assets/` and `docs/data/` |
| [data/](data/) | Recordings grouped by mode; copied Sprint 2 evidence and new UI captures |
| `sprint1/evidence/` | Original Sprint 1 hardware logs |
| `sprint1/assets/` | Sprint 1 plots and presentation images |
| `images/` | Proposal diagrams and reference images |

## Final Project Proposal

### 1. Abstract

This project aims to develop a wearable gait tracker that provides real-time gait information and rhythmic feedback. The system will combine four insole force-sensitive resistors (FSRs) with a foot- or leg-mounted inertial measurement unit (IMU). An ATmega328PB running bare-metal C firmware will filter the sensor signals and use a state machine to combine contact and motion information, detect foot contact and lift-off, and identify stance and swing phases. It will calculate gait-cycle and phase durations, display the results on a local screen, and provide rhythmic cues through a vibration motor and LEDs. Data will also be transmitted to a computer over a serial connection. Walking tests at different speeds will evaluate gait detection accuracy, response latency, and the device’s stability during wear.

The initial prototype will instrument one foot. Measurements will therefore describe the gait cycle of the instrumented side. SPI Flash will support offline event logging so that walking trials can be conducted without a continuous connection to a computer.

### 2. Motivation

Step counts alone give a limited picture of how we walk. They do not show when our feet touch or leave the ground, or how long each foot spends in the stance and swing phases. This information can help people understand their walking habits and may also be useful for those with walking difficulties or undergoing rehabilitation.  By combining pressure and motion sensing, the project explores how complementary information about foot loading and movement can help describe these aspects of gait. Our goal is to make these details easier to observe and understand through a wearable device that is practical for everyday use.

![Gait cycle showing initial contact, lift-off, stance, and swing](images/gait-cycle.webp)

*Gait-cycle reference diagram. Source: [Wei et al. (2021), Fig. 1](https://doi.org/10.3389/fnbot.2021.704226), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Our prototype focuses on initial contact, lift-off, and stance/swing timing.*

### 3. System Block Diagram

![System block diagram of the wearable gait tracker](images/system-block-diagram.png)

The project will cover three course topics: signal conditioning and filtering, timers, and interrupts. Voltage-divider circuits and filtering will condition the FSR signals for reliable contact detection. A hardware timer will provide the time base for periodic sensor acquisition, gait-event timestamps, and rhythmic feedback. Timer interrupts will update timing counters and flag scheduled tasks, while the main loop will handle sensor processing, gait-state transitions, display updates, and data logging.

### 4. Design Sketches

![Insole sensor placement and lower-leg wearable layout](images/design-sketches.png)

The device will use a soft insole with four FSRs under the heel, medial and lateral forefoot, and big toe. Cables will run along the insole edges and exit at the heel, connecting to a main unit containing the ATmega328PB, IMU, display, LEDs, and control buttons. The unit will be strapped to the lower leg, with thigh mounting considered as an alternative. A separate vibration motor will attach to the strap, and an external supply will provide power. The enclosure and mounts may be 3D printed, with dimensions and placement refined through prototype testing. IMU detection logic will be adjusted and validated for the final mounting location.

The initial design will prioritize lower-leg mounting. This provides a defined location for the IMU and keeps the electronics outside the shoe. Alternative mounting locations will be evaluated only if they improve comfort or signal quality, since moving the IMU changes the measured motion.

Critical mechanical features will include:

1. Thin protective layers over the FSRs without placing rigid electronics beneath the foot.
2. Strain relief at the heel cable exit and enclosure connectors.
3. Secure straps that limit enclosure movement during walking.
4. A vibration-actuator mount that maintains contact with the wearer.
5. Accessible buttons and a readable display.
6. A removable enclosure lid for programming, inspection, and repair.

The enclosure and strap mounts will be 3D printed if facilities are available. Insole layers and padding can be cut using hand tools. Soldering will be required for the prototyping board and connectors; laser cutting is optional.

### 5. Software Requirements Specification (SRS)

**5.1 Definitions, Abbreviations**

A gait cycle is defined as the interval between consecutive initial-contact events of the instrumented foot. Stance extends from initial contact to final lift-off, and swing extends from lift-off to the next initial contact.

**5.2 Functionality**

**MVP acceptance revision (25 Nov 2026).** SRS-04 and HRS-04 below use functional rhythm selection, start/stop, and direct cue perception as the MVP acceptance criteria, with the implemented ERM motor and MOSFET driver. The original 5% interval-error limit with 30 measured intervals per rate, and the randomized nine-of-ten perception protocol, are replaced for MVP acceptance. Quantitative cue timing is optional further characterization. Other requirements and historical sprint results are unchanged.

| ID | Description |
| --- | --- |
| SRS-01 | The system shall provide a calibration procedure that completes within 20 seconds and establishes separate unloaded baselines and contact thresholds for all four FSRs. Recording shall remain disabled until calibration succeeds.<br><br>**Validation method:** Repeat calibration five times, inspect the resulting thresholds, and verify that recording cannot begin before successful calibration. |
| SRS-02 | At slow, normal, and fast comfortable walking speeds, initial-contact and lift-off detection shall each achieve at least 90% precision and recall, with a mean detection latency of no more than 150 ms.<br><br>**Validation method:** Record at least 30 gait cycles per speed. Label reference events from video and compare matched detections, missed events, false events, and timing differences. |
| SRS-03 | The system shall calculate gait-cycle, stance, and swing durations. Mean absolute duration error shall be no more than 100 ms for correctly matched cycles.<br><br>**Validation method:** Compare calculated durations against video-labeled reference intervals. Report event-detection failures separately. |
| SRS-04 | The rhythmic-feedback mode shall provide selectable target rates including 60, 90, and 120 cues per minute, repeated vibration cues, and user-controlled start/stop. The MVP extends selection to 60–180 steps/min in increments of 10.<br><br>**Validation method:** Change the target cadence, observe corresponding changes in the vibration rhythm, and repeatedly start/stop cues while the display and IMU status remain active. Acceptance is functional; a quantitative interval-error measurement is not required. |
| SRS-05 | The TFT shall update operating state and available gait measurements at least twice per second. Debounced controls shall support calibration, start/stop, and cue-setting changes without restarting the firmware.<br><br>**Validation method:** Observe display-update timing and apply repeated button presses while checking state transitions and acquisition continuity. |
| SRS-06 | The system shall transmit timestamped gait-event and phase-duration records over UART in a documented tabular format, with no missing or malformed records during a five-minute normal-operation test.<br><br>**Validation method:** Capture the serial output and compare record counts and contents with the corresponding internal or stored event records. |
| SRS-07 | The system shall store at least ten minutes of gait-event and phase-duration records in SPI Flash and support their retrieval after recording stops. Memory-full conditions shall be indicated rather than silently overwriting unread data.<br><br>**Validation method:** Perform a ten-minute logging trial, retrieve the records, compare their contents with a simultaneous serial capture, and test the memory-full response. |

### 6. Hardware Requirements Specification (HRS)

**6.1 Definitions, Abbreviations**

- **FSR:** force-sensitive resistor.
- **IMU:** inertial measurement unit.

**6.2 Functionality**

| ID | Description |
| --- | --- |
| HRS-01 | The insole shall contain four independently readable FSR channels at the heel, medial forefoot, lateral forefoot, and big toe. Each mounted sensor shall produce distinguishable unloaded and loaded signals, separated by at least five times its measured unloaded noise standard deviation.<br><br>**Validation method:** Measure repeated unloaded and loaded readings for each assembled sensor and calculate signal separation relative to noise. |
| HRS-02 | The IMU shall be securely mounted in a documented orientation and provide readable three-axis acceleration and angular-velocity measurements during walking.<br><br>**Validation method:** Verify communication, perform known-axis motion tests, and inspect signals before and after a walking trial. |
| HRS-03 | The TFT and SPI Flash shall each communicate reliably with the MCU, using independent chip-select signals if they share a bus.<br><br>**Validation method:** Capture SPI transactions and verify display updates and Flash read/write operations while both devices are connected. |
| HRS-04 | The haptic subsystem shall use an ERM coin motor with an IRLB3813 MOSFET driver and produce clearly perceptible cues during simultaneous sensing and display operation.<br><br>**Validation method:** Directly feel the motor during repeated operation at the tested cadence settings and confirm that each vibration is clearly perceived. Record the operator observation alongside the functional demonstration. |
| HRS-05 | All supply rails and interface voltages shall remain within the selected components’ documented operating limits, including during simultaneous display and haptic activity.<br><br>**Validation method:** Review exact module specifications and measure supply rails and bus levels with an oscilloscope under the maximum planned load. |
| HRS-06 | The complete system shall operate continuously for at least 30 minutes using the selected wearable supply without unexpected resets or power-bank shutdown.<br><br>**Validation method:** Run an endurance test with active acquisition, periodic haptic cues, display updates, and logging. |
| HRS-07 | The lower-leg main unit, including its enclosure and attached electronics, shall weigh no more than 250 g and remain secured during a 100-cycle walking trial.<br><br>**Validation method:** Weigh the assembly and compare its position and strap security before and after walking. |
| HRS-08 | Sensor leads and external connectors shall remain electrically continuous after the walking trial, with no exposed conductors or rigid components in the underfoot load path.<br><br>**Validation method:** Inspect mounting and insulation before and after walking, check continuity, and examine recorded signals for connection interruptions. |

### 7. Bill of Materials (BOM)

The project will reuse the existing ATmega328PB development board, LSM6DSO IMU, and TFT display for sensing, processing, and local display. Additional components include four FSRs for contact and unloading detection, an LRA with a compatible driver for rhythmic feedback, and SPI Flash for storing gait-event and phase-duration records.

Supporting hardware includes a soldered prototyping board, voltage-divider resistors, filter capacitors, detachable connectors, and flexible wiring. Power regulation and level translation will be included where required. A custom enclosure, insole layers, padding, straps, and mounting hardware will protect and secure the device. LEDs, buttons, and resistors are expected to come from laboratory stock.

The current estimated additional cost is **\$54.87**. This excludes pending items such as insole materials and straps. Component models, quantities, and purchasing links are listed in the [ESE5190 \- Team 25 \- Gait Tracker BOM \- Google Sheets](https://docs.google.com/spreadsheets/d/1aCBsHW2DZVdWdAOgQpqk_JCOgR90vSgBCDS1A-j-FGU/edit?gid=253149064#gid=253149064) .

### 8. Final Demo Goals

One of our team members will wear the instrumented insole and lower-leg unit. The demonstration will begin with calibration and a short explanation of the sensor locations and displayed measurements.

The live sequence will demonstrate:

1. Standing and unloading the instrumented foot to show contact-state changes.
2. Walking in place or along a short clear path while displaying gait-cycle, stance, and swing durations.
3. Changing the rhythmic-cue rate and demonstrating vibration and LED feedback.
4. Recording a short untethered session to Flash.
5. Connecting the device to a computer and retrieving the recorded data.

The setup will require suitable footwear, a table, a charged wearable power supply, and a clear indoor walking area. Cables and the power supply will be secured to the wearer. A team member will operate the computer while another explains the system and its validation results.

A short demonstration sequence will be repeatable throughout the assigned showcase period. Bench tests and prerecorded walking trials will provide supporting evidence for accuracy, timing, and endurance measurements that cannot be fully repeated during each demonstration.

### 9. Sprint Planning

The team will develop and validate the sensing, feedback, and mechanical subsystems in parallel, followed by early integration into a single firmware build. Before the parts-ordering meeting, we will confirm the system architecture, component choices, supply requirements, mounting location, and validation targets. This stage will produce an updated BOM, a preliminary wiring plan, and agreed interfaces between subsystems.

During Sprint 1, we will bring up the four FSR channels, establish IMU communication, and test the TFT display and LRA driver independently. We will also begin prototyping the insole and strap mounts. By the end of this sprint, each subsystem should demonstrate basic functionality, with recorded sensor traces and verification of at least one software and one hardware requirement.

During Sprint 2, we will integrate calibration, contact and gait-phase detection, display updates, rhythmic cues, and basic data logging. The MVP will demonstrate these core functions in a wearable prototype using a single firmware build. Preliminary walking trials will provide evidence of integrated operation and identify issues requiring further development.

After the MVP, we will tune gait detection for the final IMU mounting location, complete Flash-data retrieval, and improve the enclosure, wiring, and sensor mounting. Walking tests at different speeds will evaluate detection accuracy and system stability. Before the final demonstration, we will complete requirement validation, resolve remaining failures, organize supporting measurements, and rehearse a repeatable demonstration sequence.

Work will be divided among three primary roles. One member will focus on FSR acquisition, analog conditioning, calibration, and contact detection. A second member will handle IMU acquisition, sensor combination, the gait state machine, and phase-duration calculations. The third member will focus on the TFT interface, haptic scheduling, serial communication, Flash logging, and coordination of mechanical integration. All members will contribute to power and wiring review, subsystem integration, walking tests, documentation, and presentation.

Each subsystem will have a primary owner and another member who reviews its interface and implementation. Specific assignments will be finalized together, and everyone will understand the overall firmware architecture. The team will meet twice weekly and use Friday laboratory time for integration, measurements, and questions. Each sprint review will document completed work, test evidence, unresolved issues, and next-week tasks with assigned owners and clear completion criteria. At least one software and one hardware requirement will be checked during each sprint.

The main technical risks are FSR response under walking loads, sensitivity to IMU mounting, interference from haptic vibration, and competition between acquisition, display, and storage operations. These risks will be tested early. In particular, walking trials with haptic feedback enabled and disabled will help determine whether actuator vibration affects gait classification.

Planned milestones (functionality to be achieved):

| Milestone | Functionality Achieved | Distribution of Work |
| ---------- | ---------------------- | -------------------- |
| Sprint #1 | Bring up the four FSR channels and IMU communication; test the TFT and LRA driver independently; begin insole and strap prototypes; record sensor traces and verify at least one SRS and one HRS. | The FSR, IMU, and interface/logging owners lead their respective subsystems, with interface review by another member. All members contribute to power and wiring review and mechanical integration. |
| Sprint #2 | Integrate calibration, contact and gait-phase detection, display updates, rhythmic cues, and basic data logging; check at least one SRS and one HRS. | Subsystem owners integrate their implementations into a single firmware build. All members contribute to integration, walking tests, and documentation. |
| MVP Demo | Demonstrate the core functions in a wearable prototype using a single firmware build; collect preliminary walking-trial evidence and identify remaining issues. | All members contribute to integrated testing, demonstration, and documentation. |
| Final Demo | Tune detection for the final IMU location, complete Flash-data retrieval, refine the enclosure and wiring, validate requirements at different walking speeds, and rehearse a repeatable demonstration. | Subsystem owners complete their respective functions. All members contribute to validation, evidence organization, documentation, and presentation. |

## Sprint Review #1

### 1. Progress over the past week

#### 1.1 IMU firmware

The firmware is bare-metal C on the ATmega328PB. It reads three-axis acceleration and angular velocity from the LSM6DSO over I²C at 100 kHz, with settings of 104 Hz, ±4 g, and ±500 °/s. Logs are sent over UART at 250000 baud. The main loop uses no blocking delays and runs the following sequence:

Handle UART commands and calibration state → poll the IMU → correct the bias in new frames → output logs.

| Module | Role |
| --- | --- |
| [board](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/board.c) | Set the clock prescaler, initialize peripherals in order, and enable interrupts |
| [timebase](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/timebase.c) | Generate a 1 ms timebase with Timer1 |
| [uart_log](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/uart_log.c) | Use an interrupt-driven transmit queue; enqueue whole lines and drop a line if the queue is full, without blocking the main loop |
| [twi0](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/twi0.c) | Run I²C transactions with a 5 ms timeout and recover a stuck bus |
| [lsm6dso](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/lsm6dso.c) | Identify the sensor, perform a soft reset, verify register writes by reading them back, and read all six axes in a 12-byte burst |
| [imu_service](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/imu_service.c) | Poll for data readiness, publish complete frames with sequence numbers and timestamps, and retry configuration every 1 s after an error |
| [calibration](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/calibration.c) | Run stationary gyro-bias calibration, started by UART command `c`, and apply the correction to each frame |

Calibration starts with 3 s to settle (`SETTLE`), followed by 5 s of sampling (`COLLECT`). The mean of each gyro axis becomes its bias, and the state changes to `READY`. Calibration fails if any sample on any axis exceeds ±171 LSB (about 3 °/s), or if consecutive samples are more than 20 ms apart. A failed run produces no bias estimate and does not retry automatically.

#### 1.2 Hardware test results

All results below come from hardware logs. `S` lines contain raw six-axis samples, sequence numbers, timestamps, and validity flags. `B` lines contain corrected angular velocity, output by the firmware every 10 frames. `#K` lines record calibration state changes, and `#E` lines record communication errors. Sequence continuity and sample intervals were checked offline. Timestamps use the MCU's own 1 ms timebase, with no external time reference.

| Test | Procedure | Result | Log |
| --- | --- | --- | --- |
| T1: Startup | Record about 5 s after power-up | All 473 frames were valid, with consecutive sequence numbers 1–473 | [T1](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint1/evidence/GaitSense_Team25_T1_20261113_101541.log) |
| T2: Continuous recording for 60 s | Record for 60 s after power-up | All 6138 frames were valid, with consecutive sequence numbers. The recording rate was 103.02 Hz (104 Hz nominal). Intervals were 9 / 10 / 11 ms, occurring 1804 / 4329 / 4 times. There were no intervals of 12 ms or longer, indicating no dropped samples | [T2](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint1/evidence/GaitSense_Team25_T2_20261113_102534.log) |
| T3: Stationary calibration | Secure the module flat and send the calibration command | `SETTLE` → `COLLECT` → `READY`, with 517 samples in the collection window. Bias in Q8 format: 9409 / −7281 / −5085, equivalent to X +0.643, Y −0.498, Z −0.348 °/s. All 113 corrected records output after `READY` matched the firmware formula when recalculated offline | [T3_R1](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint1/evidence/GaitSense_Team25_T3_R1_20261113_103445.log) |
| T4: Motion rejection | Move the module by hand during collection | Calibration failed with `GYRO_MOTION` when the X-axis reading reached 181 LSB (3.17 °/s). No bias was output, and all `B` lines were marked invalid | [T4_R1](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint1/evidence/GaitSense_Team25_T4_R1_20261113_104520.log) |
| T5: Disconnection after `READY` | Disconnect and reconnect SDA three times after successful calibration | The interruptions lasted 1.2 s, 1.2 s, and 113 s. Each time, valid data resumed 1.2 s after the last error (1 s retry interval + 200 ms warm-up). Corrected values remained valid after recovery, with calibration ID 1 unchanged. Sequence numbers were consecutive throughout, and all 1212 valid `B` records matched the formula | [T5](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint1/evidence/GaitSense_Team25_T5_20261113_104718.log) |
| T6: Disconnection during collection | Disconnect SDA during the collection window | After a 5.2 s interruption, the first recovered frame caused calibration to fail with `GAP`. There was no `READY` state or bias output | [T6_R2](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint1/evidence/GaitSense_Team25_T6_R2_20261113_105909.log) |

#### 1.3 Before and after gyro-bias correction

![Stationary samples before and after bias correction, after READY in T3_R1](sprint1/assets/gyro_bias_T3_R1.png)

The plot uses 1130 stationary samples from T3_R1 after `READY`, covering about 11 s.

| Axis | Raw mean (°/s) | Corrected mean (°/s) |
| --- | --- | --- |
| X | +0.644 | +0.001 |
| Y | −0.500 | −0.002 |
| Z | −0.347 | +0.001 |

Raw values come from the `S` lines in the hardware log. The orange curve and corrected means above were calculated offline using the firmware formula. The firmware's own corrected values (`B` lines), output once every 10 frames, are shown as circles. All 113 records match the offline calculation.

#### 1.4 Lower-leg enclosure CAD

**Status.** Design complete; not yet printed.

![Enclosure overview: closed assembly and internal layout](sprint1/assets/cad_overview.png)

![Exploded view](sprint1/assets/cad_exploded.png)

- The main enclosure measures 104 × 96 × 62 mm, or 122 mm wide including the strap lugs.
- It accommodates the full ATmega328PB Xplained Mini board, an IMU mount, TFT, button panel, USB opening, two cable outlets with clamps, and strap lugs. The vibration motor has a separate mount.
- The design has seven printable parts.

CAD models and review PDFs are available in the [CAD folder](https://github.com/upenn-embedded/ese5190f26-final-project-t25/tree/main/hardware/mechanical/enclosure_v2). A [transparent isometric view](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint1/assets/cad_transparent_iso.png) is also available.

#### 1.5 FSR front end and bring-up firmware

**Status.** Circuit designed and test firmware written; not yet tested with sensors. The GHF-10 force sensors have not been delivered.

**Circuit.** Each FSR is one half of a voltage divider. The sensor connects the 5 V rail (AVcc) to the ADC node, and a fixed 68 kΩ resistor connects the node to ground. The 68 kΩ value comes from the measurement circuit in the GHF10-500N datasheet. A 100 nF capacitor from the node to ground is planned as a filter. The node voltage rises with force:

V<sub>ADC</sub> = 5 V × 68 kΩ / (R<sub>FSR</sub> + 68 kΩ)

An unloaded sensor is close to an open circuit, so the expected unloaded reading is near 0.

![FSR front-end circuit: one insole, four channels](hardware/electronics/fsr/frontend.png)

| Channel | MCU pin | Planned insole position |
| --- | --- | --- |
| FSR1 | PC0 / ADC0 | Heel |
| FSR2 | PC1 / ADC1 | Medial forefoot |
| FSR3 | PC2 / ADC2 | Lateral forefoot |
| FSR4 | PC3 / ADC3 | Big toe |

**Bring-up firmware.** The test build is bare-metal C on the ATmega328PB, separate from the IMU build. Its only job is to show that all four channels can be read. Source: [FSR bring-up application](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/main.c).

| Item | Setting |
| --- | --- |
| ADC reference | AVcc (5 V), 10-bit result, about 4.9 mV per LSB |
| ADC clock | 16 MHz / 128 = 125 kHz; one conversion takes 13 ADC clocks, about 104 µs |
| Channels | ADC0–ADC3, read one after another by polling; digital input buffers on PC0–PC3 disabled |
| Output | UART at 9600 baud, transmit only, one line every 200 ms |
| Line format | `FSR1:<0–1023>  FSR2:<0–1023>  FSR3:<0–1023>  FSR4:<0–1023>` |

This build uses a blocking 200 ms delay and prints about 5 lines per second. That is enough to check wiring and sensor response by hand. It is too slow for gait events and will be replaced before integration (see plans).

**Test procedure for when the sensors arrive.**

| Test | Procedure | Pass condition |
| --- | --- | --- |
| F1: Unloaded reading | Record 60 s with nothing on the sensors | All four channels read near 0 and stay stable |
| F2: Loaded response | Press each sensor in turn by hand, then by standing on it | The pressed channel rises clearly and returns after release |
| F3: Channel independence | Press one sensor at a time | The other three channels do not follow |
| F4: Signal separation (HRS-01) | Record repeated unloaded and loaded readings for each sensor | Loaded mean minus unloaded mean is at least 5 × the unloaded standard deviation |
| F5: Load sweep | Place one sensor on a scale and press it through a 10 mm pad. Increase the load from 0 lb in steps of about 10 lb up to the sensor's rated 110 lb (500 N), holding each step for a few seconds. Convert the ADC reading to volts and subtract the unloaded voltage to get ΔV | ΔV rises with every load step. A plot of weight (lb) against ΔV (V) is saved for each sensor |

#### 1.6 Vibration motor

We replaced the planned LRA setup with a compact ERM coin motor (Adafruit 1201) for a smaller, simpler haptic implementation. An IRLB3813 MOSFET drives the motor from PD3 / OC2B (J201-4), with a common MCU/motor ground. The circuit includes a flyback diode, gate resistors, motor suppression, and supply decoupling capacitors.

![Vibration motor driver circuit](hardware/electronics/motor/motor_driver.png)

The standalone `motor_test` firmware uses Timer2 for 976.56 Hz PWM, Timer0 for a 1 ms cue scheduler, and USART0 at 9600 baud. Each cue lasts 150 ms. Start/stop, 60/90/120 cues/min, duty adjustment in 10-percentage-point steps (0–100%), and status commands all passed bench testing. Cue intervals were measured with an oscilloscope; mean interval error meets the SRS-04 limit of 5%.

Firmware: [motor driver](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/motor.c) · [driver interface](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/include/motor.h) · [test application](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/motor_test.c) · [board configuration](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/include/board_config.h). See the [test guide](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/docs/motor-test.md) for wiring and serial commands.

#### 1.7 Requirement verification status

**HRS-02 IMU readings: communication and bench response verified.** HRS-02 verification covers communication, known-axis motion tests, and signal checks before and after walking. This week, we verified communication and checked the six-axis response on the bench.

**SRS-06 UART logging: format and continuity verified.** SRS-06 requires timestamped records over UART in a documented tabular format, with no missing or malformed records during a five-minute test. This week, we verified the format and continuity at the raw-sample level.

**HRS-01 FSR channels: not yet verified.** HRS-01 requires four independently readable FSR channels, with loaded and unloaded signals separated by at least five times the unloaded noise standard deviation. This week, the divider circuit and the four-channel read-out firmware were prepared. No measurement has been made, because the sensors have not arrived. Tests F1–F4 above will be run on delivery.

**SRS-04 Rhythmic feedback: passed in standalone testing.** All three cue rates work with mean interval error within 5%.

**HRS-04 Haptic subsystem: partially verified.** The ERM driver works on the bench, replacing the proposed LRA setup. In the bench perception test, every vibration cue was clearly felt at duty cycles above 20%.

### 2. Overall project status and known issues

The IMU firmware can continuously output six-axis data with sequence numbers and timestamps on the bench, perform stationary bias calibration, and recover automatically after disconnection. It is still a standalone build: FSR, TFT, vibration motor, and Flash functions have not been integrated, and the IMU has not been mounted on the leg. The enclosure remains a CAD design. The gait state machine will combine IMU data with FSR contact information to identify stance and swing. Mounting, axis mapping, walking data, and firmware integration are still needed.

Motor hardware and standalone firmware are working. The TFT, SPI Flash, power-supply components, and spare components have not yet arrived. Next steps are shared timing/UART integration, vibration-interference checks, and supply measurements under combined load.

**Known issues and risks.**

1. **I²C voltage margin has not been measured (HRS-05).** The MCU runs at 5 V, while the bus is pulled up to 3.3 V. The firmware disables the MCU's internal pull-ups to 5 V. Communication currently works, but the margin between the 3.3 V high level and the 5 V MCU's input threshold has not been measured. Level shifting may be needed.
2. **Calibration success while worn is unknown.** The threshold is about 3 °/s. T2 and the first T3 attempt showed that motion on a single axis could exceed this threshold when the module was propped at an angle without being secured. There is no data yet on whether calibration passes reliably while standing with the IMU strapped to the leg.
3. **The selected ranges have not been checked against walking data.** ±500 °/s and ±4 g are initial settings. Hand motion has already driven one gyro axis to full scale. Lower-leg angular velocity and impact acceleration during walking have not yet been measured to check whether these ranges are sufficient.

**FSR status.** The front-end circuit is designed and the four-channel test firmware is written, but nothing has been measured with real sensors. The FSR code is a separate build from the IMU firmware. It uses a different baud rate (9600 instead of 250000) and a blocking delay instead of the shared 1 ms timebase.

1. **Sensors not delivered.** Eight GHF-10 sensors are on order. All FSR results, including HRS-01, depend on their arrival.
2. **High source impedance at the ADC.** The divider's source impedance can reach 68 kΩ, while the ATmega ADC is specified for sources of about 10 kΩ or less. The 100 nF capacitor at each node is intended to cover this. The effect on readings and on crosstalk between channels has not been measured.
3. **Divider rail must match the ADC reference.** The firmware uses AVcc (5 V) as the reference. If the dividers were powered from 3.3 V, the top third of the ADC range would be unused.
4. **Sensor response under walking loads is unknown.** The GHF-10 is rated for 0–500 N. Whether its output is distinguishable at light contact and does not saturate at heel strike has to be measured on the insole.
5. **Pin budget for a second insole.** The current build reads four channels, enough for one insole. PC4 and PC5 are in use by I²C for the IMU, which leaves ADC0–ADC3 and ADC6–ADC7 as free analog inputs. Reading eight sensors would need an analog multiplexer or an external ADC. No decision has been made.

### 3. Plans for next week

Assignments and time estimates are provisional; estimates exclude parts-delivery and printing time.

| Task | Estimate | Owner | Goal |
| --- | --- | --- | --- |
| Validate the wearable IMU | 4–6 h | Changyuan Lin | Check bus levels, mount and map the IMU, and record calibration and walking data |
| Bring up and calibrate the FSRs | 4–6 h | Jian Dang | Verify four-channel response and signal separation; implement baseline calibration |
| Integrate sensing and gait detection | 6–8 h | Jian Dang | Combine IMU/FSR acquisition on a shared timebase and output stance/swing events |
| Integrate and validate motor feedback | 3–4 h | Yiyu Lu | Update the ERM documentation and check cues, perception, interference, and supply rails with sensing/display active |
| Print and fit the enclosure | 2–3 h | Yiyu Lu | Check component fit, connectors, and wearable mounting |

## Sprint Review #2

### 1. Planning

#### Current state of project

##### Hardware and blockers

- **TFT, Flash, wearable power:** work not started.
- **Insoles and straps:** awaiting delivery; final assembly pending. The earlier IMU photo shows the test setup.
- **Integration:** sensing/display/motor coexistence untested; spares and enclosure status unconfirmed.

#### Next week's plan

Assignments and time estimates are provisional.

| Task | Estimate | Owner | Goal |
| --- | --- | --- | --- |
| Record a video-referenced walking trial | 3–4 h | Changyuan Lin | At least 30 cycles at each of three speeds with synchronized video; report precision, recall, latency (SRS-02) and duration error (SRS-03) |
| Validate the shared build with connected sensors | 4–6 h | Yiyu Lu | Record at least 5 min with eight FSRs and IMU, check continuity and gait outputs, and compare motor OFF/ON operation |
| Add the FSR contact signal to the detector | 4–6 h | Changyuan Lin, Jian Dang | Use contact to report toe-off within 150 ms and to detect soft landings |
| Measure the FSR load–ADC relationship (F5) | 3–4 h | Jian Dang | Apply known loads with a fixed contact area, record each sensor's ADC values, and fit a mapping for load estimation |
| Mount, wire, and calibrate both insoles | 3–4 h | Jian Dang, Yiyu Lu | Install the FSRs in the insoles, complete wiring with the strapped IMU, and verify all eight unloaded baselines and loaded responses |
| Record FSR walking data | 3–4 h | Jian Dang, Yiyu Lu | Run the `fsr_gait` build while walking at three speeds; check saturation at heel strike and tune the contact thresholds |

### 2. HRS Verification

#### Last week's progress

##### IMU mounting and axes

The LSM6DSO breakout lies flat on an elastic strap worn just above the left ankle, on the outer side of the leg, with its Qwiic connector pointing up.

![IMU on an elastic strap above the left ankle (left) and the breakout with its printed axis marking (right)](sprint2/assets/imu_mounting_and_axes.jpg)

| Sensor axis | Direction when worn | Role in gait detection | How it was checked |
| --- | --- | --- | --- |
| +x | Up, along the shank | Not used | Reads +0.93 g to +0.99 g while seated with the foot on the floor |
| +y | Forward, toward the toes | `ay` shows a positive spike at heel strike | Follows from the printed axis marking and the mounting above |
| +z | Outward, away from the leg | `gz` is the shank flexion rate, negative while the leg swings forward | Flexing the leg by hand and the walking data both show rotation mainly on this axis, with the expected sign |

The strap is fitted by hand for each session. While seated, the x axis was 10° to 23° from vertical, and the direction of gravity in the sensor frame differed by up to 28° between sessions. This includes differences in sitting posture as well as in how the strap was fitted. Detection worked in every recorded session without adjusting for it.

##### FSR front end: bring-up with real sensors

The GHF-10 sensors arrived this week. The left insole's four channels (heel, medial forefoot, lateral forefoot, big toe) were wired on a breadboard to PC0–PC3 with the Sprint 1 divider: FSR from 5 V to the ADC node, 68 kΩ to ground, 100 nF to ground. They were read with the `fsr_bringup` build ([main.c](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/main.c)).

| Test | Procedure | Result | Log |
| --- | --- | --- | --- |
| F1: Unloaded reading | Nothing on the sensors | All four channels read 0 in every unloaded sample: 180 samples in two windows, 42 s in total | [press test](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/fsr/press_test.log) |
| F2: Loaded response | Press each sensor by hand; stand on one leg on the loose sensors | Each pressed channel rose to 500–650 and returned to 0 after release. Standing on one leg, the maximum readings were 661 (heel), 218 (medial forefoot), 596 (lateral forefoot), and 648 (big toe) | [press test](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/fsr/press_test.log) · [single-leg stance](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/fsr/single_leg_stance.log) |
| F3: Channel independence | Press one sensor at a time | The other three channels stayed at 0 throughout, including the channel read immediately after the pressed one | [press test](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/fsr/press_test.log) |
| F4: Signal separation (HRS-01) | One steady hand press per sensor, about 16 s each, plus unloaded windows | Passed on all four channels; see the table below | [press test](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/fsr/press_test.log) |

![One hand press per sensor; shaded areas are the unloaded windows used for the baseline](sprint2/assets/fsr_press_test.png)

| Sensor | Loaded mean | Loaded SD | Unloaded mean / SD | Separation |
| --- | --- | --- | --- | --- |
| Heel (ADC0) | 536 | 66 | 0 / 0 | 536 |
| Medial forefoot (ADC1) | 495 | 48 | 0 / 0 | 495 |
| Lateral forefoot (ADC2) | 591 | 67 | 0 / 0 | 591 |
| Big toe (ADC3) | 520 | 26 | 0 / 0 | 520 |

Separation is (loaded mean − unloaded mean) divided by the unloaded SD. The unloaded readings were always 0, so a noise floor of 1 LSB was used in place of the measured SD. HRS-01 requires at least 5.

The recording differed from the planned procedure: each sensor was pressed once rather than three times, and the unloaded data came from two windows totalling 42 s rather than one continuous 60 s window. The bring-up build samples every 233 ms rather than 200 ms, because each line takes about 33 ms to print at 9600 baud before the 200 ms delay starts.

Observations from these recordings:

- **Release tail.** After a sensor is unloaded, its reading takes about 0.5–1 s to return to 0, for example 634 → 203 → 118 → 38 → 20 → 7 → 0 at 233 ms intervals. The 100 nF filter cannot explain this (68 kΩ × 100 nF ≈ 7 ms), so it comes from the sensor's own recovery.
- **Medial forefoot reads low when standing.** Pressed by hand, it reaches the same range as the other three sensors, so the low reading while standing is due to where it sits under the foot or how the weight was distributed, not to the sensor.
- **Headroom.** Standing on one leg stayed below 670. A hard finger press reached about 960 of 1023, so heel strike while walking may approach saturation.

##### ADC channels for eight FSRs

The ATmega328PB has eight ADC inputs. ADC0–5 (PC0–PC5) are on header J203. ADC6/7 (PE2/PE3) are not on any header; they are only reachable through grid holes H5 and G5 (ATmega328PB Xplained Mini user guide DS50002660B, section 4.3.5). PC4/PC5 were also the IMU's I²C lines. The alternatives considered were:

| Option | FSRs | Hardware change | Firmware change |
| --- | --- | --- | --- |
| Keep the IMU on PC4/PC5 | 6 | Wires on grid holes H5/G5 | None |
| Move the IMU to TWI1 (PE0/PE1, grid holes J5/I5) | 8 | Four wires on grid holes | Port the TWI0 driver to TWI1 |
| 74HC4051 8:1 multiplexer into one ADC input | 8 | One extra chip, 3 GPIOs for channel select | Select the channel before each read |

**Implemented:** the TWI1 option now assigns IMU SDA/SCL to PE0/PE1, freeing ADC0–7 for FSRs. Motor PWM stays on PD3/Timer2 without a sensor pin conflict ([resource map](docs/resource-map.md)).

PE2 and PE3 also connect to the board's QTouch pads through 100 kΩ resistors (user guide section 4.4.3). On revision 3 boards, PC3 also connects to one of these pads. The pads are isolated copper and do not load the divider, but touching them may add noise.

#### FSR

The four channels intended for the left insole passed bench tests F1–F4; HRS-01 remains partially verified because the sensors are not installed in the insole. The gait module for both insoles is written and checked on the PC, but has not run on hardware with all eight sensors.

**Known issues.**

1. **Eight-channel hardware validation remains pending.** The TWI1 allocation above is implemented; all eight connected FSRs still need baseline and loaded-response checks in the shared build.
2. **Load is linear for now.** `fsr.c` uses load = ADC reading − baseline. The FSR divider is not linear in force (the curve flattens at higher loads), so the load shares are only approximate until the measured force–voltage function replaces this. The datasheet plot gives about 0.4 V at 140 lb, while our readings at hand or single-leg loads already reach 2.4–3.2 V. The plot appears to be off by a factor of 10, or was measured under different conditions; the F5 load sweep will settle this.
3. **No walking data.** Thresholds (40/20 above baseline, 1/4 and 1/8 of the peak) were chosen from bench presses and simulation. Heel-strike saturation and the low medial-forefoot reading have not been checked while walking.

#### Requirement verification

| Requirement | Status | Remaining validation |
| --- | --- | --- |
| **HRS-01 — FSR channels** | **Partial:** four-channel bench tests passed | Test mounted sensors: loaded/unloaded separation ≥5× unloaded noise SD |
| **HRS-02 — IMU** | **Partial:** [acquisition and orientation checked](#imu-mounting-and-axes); final mounting pending | Secure the final mount; repeat axis/communication checks and compare pre/post-walk signals |

### 3. SRS Verification

#### IMU firmware: from bench logger to on-board gait detection

In Sprint 1 the IMU firmware (v0.4.0) logged raw samples on the bench. The standalone firmware reads the IMU while it is worn above the ankle (v0.6.1) and reports gait events and cycle durations in real time.

| Change | Detail |
| --- | --- |
| Acquisition ([imu_service](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/imu_service.c), [lsm6dso](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/lsm6dso.c)) | The sensor FIFO is read in stream mode instead of polling for data readiness. Ranges were widened from ±4 g and ±500 °/s to ±8 g and ±1000 °/s. The rate is still 104 Hz |
| Gait detection ([gait_detect](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/gait_detect.c)) | A state machine processes each frame as it arrives, using integer arithmetic on raw `gz` (shank flexion rate) and `ay` (impact axis) |
| Output | `G` lines report toe-off, mid-swing peak, and heel strike. `P` lines report cycle, stance, and swing durations |
| Capture tools ([original CLI](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/2d95a6e/tools/gs_capture.py), [checker](tools/check_capture.py)) | The original PC script recorded timed, labeled segments and checked sample rate, sequence continuity, clipping, and calibration quality. It has since been replaced by the UI described below |

Output formats: `G,kind,t_ms,value_raw,detected_ms` and `P,t_ms,cycle_ms,stance_ms,swing_ms`.

Firmware: [application](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu_bringup.c) · [gait detector](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/gait_detect.c) · [detector interface](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/include/gait_detect.h) · [IMU service](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/imu_service.c) · [LSM6DSO driver](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/lsm6dso.c) · [calibration](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/imu/calibration.c) · [UART log](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/drivers/uart_log.c).

#### Walking data

One team member walked with the IMU mounted this way at metronome rates of 60, 80, and 100 steps/min, ten straight passes per rate with U-turns between them. The three walking segments lasted 187 s, 139 s, and 131 s.

- The sample rate was 103.02 Hz in every walking segment, with no missing frames and no communication errors.
- No axis clipped. The largest readings were 4.44 g and 549 °/s.
- Calibration was done seated with the foot on the floor. The bias matched the stationary segments before and after walking to within 0.05 °/s.

Logs: [60 steps/min](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_220509/walk_slow.log) · [80 steps/min](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_220509/walk_normal.log) · [100 steps/min](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_220509/walk_fast.log) · [calibration](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_220509/cal.log) · [stationary before](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_220509/static_pre.log) · [stationary after](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_220509/static_post.log) · [full session](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_220509/session.log).

![One gait cycle at 80 steps/min, with the features used for detection](sprint2/assets/gait_cycle_annotated.png)

The detector uses three features of each cycle:

| Event | Rule | Reported |
| --- | --- | --- |
| Mid-swing peak | `gz` falls below −100 °/s; the peak is its minimum | When `gz` has recovered to half the minimum |
| Heel strike | First `ay` spike above 0.5 g after the mid-swing peak | One sample (about 10 ms) after the top of the spike |
| Toe-off | Last `gz` maximum before the swing | When the swing starts, on average 160–220 ms after the event |

The toe-off and heel-strike positions are IMU-derived candidates. They have not yet been compared with video.

A cycle runs from one heel strike to the next and is split at the toe-off between them. No cycle is reported across a heel strike that was not detected, an interval longer than 5 s, or an interval more than 1.5 times the previous one. This excludes pauses and turns.

![Straight passes and turns at the three rates: shank flexion rate and rotation about the shank axis](sprint2/assets/gait_passes_and_turns.png)

Each 32 s window shows straight passes separated by U-turns. During a turn the swing pattern on `gz` pauses and `gx` shows a burst of rotation about the shank axis. The detector does not use `gx`; turns are excluded by the interval rule above.

#### Detection results

The detector was first written as an offline prototype and run on the recorded logs.

| Metronome (steps/min) | Target cycle (ms) | Measured cycle, mean (ms) | Cycles | Stance share |
| --- | --- | --- | --- | --- |
| 60 | 2000 | 1990 | 60 | 63% |
| 80 | 1500 | 1516 | 50 | 59% |
| 100 | 1200 | 1212 | 50 | 57% |

The mean cycle is within 16 ms of the metronome at all three rates. The metronome checks cycle duration only; it does not check the timing of individual events.

![Mean and standard deviation of all steady strides at the three rates](sprint2/assets/gait_speed_overlay.png)

Strides repeat closely within each rate. Both peaks grow with cadence, and even at 60 steps/min the mean peaks (−199 dps, 1.4 g) are well clear of the detection thresholds (−100 dps, 0.5 g), so one set of thresholds serves all three rates.

#### Firmware verification

The prototype was ported to C and checked against it in two steps.

| Step | Procedure | Result | Log |
| --- | --- | --- | --- |
| Simulator | Run the C module in the MPLAB ATmega328PB simulator on four windows of recorded frames | All 259 records (205 events and 54 cycles) matched the prototype | Not saved |
| Hardware | Flash v0.6.1, calibrate, record 30 s stationary and two walking passes, then replay the prototype on the logged `S` lines | 13068 frames with none missing. No output while stationary. All 43 events and 10 cycles matched the prototype | [session](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/sprint2/evidence/run_20261119_234707/session.log) |

In the hardware test the reported cycles ranged from 1436 to 1573 ms, with a stance share of 54–62%. The board was flashed with an MPLAB X (XC8) build of these sources.

#### FSR gait module

[fsr.c](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/fsr.c) ([interface](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/include/fsr.h)) reads eight FSRs, four per insole. Each foot is ordered heel, medial forefoot, lateral forefoot, big toe. Left foot: ADC0–3 (PC0–PC3). Right foot: ADC4–7 (PC4, PC5, PE2, PE3). The interface has three functions: `fsr_init()`, `fsr_calibrate()`, and `fsr_update()`, which is called every 10 ms. The standalone test application is [fsr_main.c](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/main/firmware/src/fsr_main.c), in the `fsr_gait` environment.

| Function | Method |
| --- | --- |
| Calibration | 100 samples over 1 s with both feet off the ground. The mean of each channel is its baseline. Calibration fails if any baseline is above 100 (loaded or unconnected) |
| Load | **Linear for now:** load = ADC reading − baseline, in ADC counts. All shares and thresholds use this value. It will be replaced by the measured force–voltage function |
| Load shares | Left foot's share of both feet, and each sensor's share of its own foot |
| Contact | Initial contact: any sensor of the foot at least 40 above baseline. Lift-off: every sensor below 20 above baseline, or the foot's total load below 1/4 of this step's peak. A change must hold for 3 consecutive samples, and the event is stamped at the first of them |
| Release tail | After a lift-off, a new contact must rise above the lowest swing load by 1/8 of the previous step's peak |
| Gait cycle | Cycle, stance, and swing durations per foot, from one initial contact to the next. Cycles longer than 3 s are ignored |

Each channel is converted twice and the first result discarded, so that the 68 kΩ source settles after the ADC multiplexer switches channels. F3 showed no crosstalk without this step, so it is a precaution.

Verification so far:

| Check | Result |
| --- | --- |
| AVR build | Compiles for the ATmega328PB with `-Wextra -Werror`; about 4.1 KB of flash |
| Bench log replay | The press-test log, resampled to 10 ms and run through `fsr_update()` on a PC, gives four contacts and four lift-offs, one per press. The release tails produce no extra contacts |
| Simulated walking | Synthetic data for both feet with release tails and noise, at cycles of 0.9, 1.1, and 1.4 s (24 contacts and 24 lift-offs each): no missed or extra events, with every event within 50 ms of its true time |
| Hardware | Flashed. Calibration fails because ADC4–7 are not connected yet and their inputs float |

The simulated data only checks the logic. It says nothing about accuracy on real walking.

#### UI and data capture improvements

The [shared acquisition firmware](https://github.com/upenn-embedded/ese5190f26-final-project-t25/blob/2a6521c/firmware/src/merged_main.c) acquires eight FSR ADC channels and IMU data on a shared timebase, sends raw samples at 250000 baud, and controls the motor. Calibration and gait calculations run on the [PC](tools/host_processing.py). The [UI](tools/gs_dashboard.py) adds serial-port/baud selection, calibration and motor controls, multiple live plots, manually selected activity labels, and duration-based automatic recording stop. Start/Stop controls file saving while connected preview continues ([usage](docs/dashboard.md)).

The default save location follows the repository: `data/<mode>/run_<timestamp>/`. `raw_serial.log` stores received data; `session.log` also stores corrected gyro data, IMU events (`G`) and durations (`P`), and FSR contact states/per-foot durations (`HF`). During stillness, samples continue but normally no new IMU cycles appear; FSR durations stay at zero or retain the last completed cycle. Modes cover slow/normal/fast walking, stairs up/down, stationary before/after walking, single-leg stance, presses, calibration, and free activity. File meanings and validity rules are in the [data guide](docs/data.md).

Original [Sprint 2 evidence](sprint2/evidence/) is retained, with categorized copies in [data/](data/). Full sessions can overlap individual segments and should not be counted as independent trials.

#### IMU and gait detection

The IMU path now works end to end on its own: the board samples the worn sensor, detects toe-off and heel strike, and sends cycle, stance, and swing durations over UART. Cycle durations agree with a metronome, and the board's output matches the offline prototype. Event timing has not been checked against video. The shared build now combines FSR/IMU acquisition and motor control with PC processing; TFT integration and fusion of the separate gait estimates remain pending.

**Known issues.**

1. **No video reference.** Toe-off and heel-strike times come from the IMU alone. Detection accuracy (SRS-02) and stance and swing error (SRS-03) cannot be stated until events are labeled from video.
2. **Toe-off is reported late.** A toe-off is confirmed only when the swing starts, 160–220 ms after the event on average. This exceeds the 150 ms limit in SRS-02. Reporting earlier from the IMU alone would cause false events while standing or turning, so this needs the FSR contact signal.
3. **Soft landings are missed.** The step that ends each pass, where the foot is set down beside the other, produced no impact spike: 2 of 72 swings at 60 steps/min and 6 of 66 at 80 steps/min had no heel strike. No cycle is reported for these steps. This also needs the FSR.
4. **Final mounting is unfinished.** The earlier walking tests used the manually fitted strap shown above. The required insoles and straps have not arrived, and the complete wearable assembly is still pending.

#### Requirement verification

| Requirement | Status | Remaining validation |
| --- | --- | --- |
| **SRS-02 — Gait events** | **Not passed:** delayed/missed events; no video reference | Video-label ≥30 cycles per speed (slow/normal/fast). Each event type at each speed: precision/recall ≥90%, mean latency ≤150 ms |
| **SRS-03 — Phase durations** | **Partial:** calculated and logged; accuracy unverified | Against video: mean absolute error ≤100 ms for each duration (cycle/stance/swing); report event failures separately |
| **SRS-06 — Event logging** | **Unverified:** five-minute test pending; events now computed on PC | Resolve scope below; under the current requirement, verify ≥5 min of timestamped UART event/duration records against source records, with no missing/malformed entries |

#### Changes and follow-up

PC-side processing and pre-calibration raw recording differ from SRS-06 and SRS-01; requirement revisions remain pending. ERM replaced LRA in Sprint 1. Delivery delays and unfinished tests are pending work, not requirement changes; acceptance criteria remain unchanged.

Next: complete assembly and reference testing. No software requirement is fully verified this sprint.

## MVP Demo

**Summary.** The IMU, FSR insole, TFT display, buttons, and ERM vibration motor run together in MVPdemo. The board samples the insole and shank-mounted IMU, calibrates both, detects gait events, shows the results on the TFT, and provides rhythmic cues at the selected cadence. It works without a PC; PC mode adds timestamped records, plots, and computer analysis. The right insole, wearable power supply, and enclosure are not finished.

| Subsystem | MVP status |
| --- | --- |
| Left insole, 4 FSRs (heel, medial forefoot, lateral forefoot, big toe) | Mounted and working |
| Right insole, 4 FSRs | Not built; ADC4–7 are reserved for it and already sampled by the firmware |
| IMU (LSM6DSO) above the left ankle | Working, on TWI1 (PE0/PE1) |
| TFT display (1.8" ST7735R) with two buttons | Working, six pages including Mode and Pacing |
| PC dashboard (serial capture, live plots, labeled recordings) | Working |
| ERM vibration motor | Passed functional and direct-perception checks; selectable rhythms and start/stop demonstrated |
| Wearable power supply | Not done; powered over USB |
| Enclosure | Not printed; electronics on the bench |
| SPI Flash logging | Not started |

### 1. System block diagram and hardware

![GaitSense MVP block diagram](mvp/assets/block_diagram_mvp.png)

*Solid blocks work in the MVP; dashed blocks are planned.*

- **FSR front end.** Each GHF-10 forms a divider with a fixed 68 kΩ resistor, and a 100 nF capacitor at each ADC node filters the signal. The node voltage rises with force and is read by the 10-bit ADC against AVcc (5 V). The sensors are taped to the insole with Kapton tape; the leads run along the insole edge and leave at the heel.
- **IMU.** The LSM6DSO sits on an elastic strap just above the left ankle and is read over TWI1 (PE0 SDA, PE1 SCL, 100 kHz). Moving it off TWI0 freed PC4/PC5, so all eight ADC inputs are available for FSRs: ADC0–3 for the left insole, ADC4–7 for the right.
- **Display.** Adafruit 358 (1.8" ST7735R, 160 × 128) on SPI0: PB3 MOSI, PB5 SCK, PB2 CS, PB0 DC, PB1 RST, PD6 backlight.
- **Buttons.** A on PD2 (the on-board button PB7 also acts as A) and B on PD5, both active low with internal pull-ups. A changes pages; on Pacing, B changes the target cadence or starts/stops vibration.
- **Vibration motor.** The ERM coin motor uses the [IRLB3813 MOSFET circuit](hardware/electronics/motor/motor_driver.png), controlled by PD3 / OC2B (J201-4). Its 3.0–3.3 V supply shares ground with the MCU; the driver includes a flyback diode, gate resistors and decoupling. Timer1 schedules the cue intervals and Timer2 controls electrical PWM.
- **PC link.** USART0 (PD0/PD1) at 250000 baud through the on-board debugger's USB port. UART output is enabled in PC mode and disabled in Standalone.
- **Power.** USB 5 V for now.

Full pin table: [resource map](docs/resource-map.md).

<img src="mvp/assets/system_overview.jpg" width="520" alt="The three parts of the MVP on the bench: the main unit, the IMU on its elastic strap, and the left insole with four FSRs">

*The three parts of the MVP: the main unit (Xplained Mini, TFT and two buttons on one perfboard), the LSM6DSO on its elastic strap, and the left insole with four FSRs.*

| | |
| :---: | :---: |
| <img src="mvp/assets/left_insole.jpg" width="250" alt="Left insole with four FSRs"> | <img src="mvp/assets/fsr_channel_circuit.png" width="380" alt="One FSR channel: the sensor and a 68 kΩ resistor form a divider between 5 V and ground, with 100 nF at the ADC node"> |
| Left insole with four FSRs | One FSR channel; all four are the same |
| <img src="sprint2/assets/imu_mounting_and_axes.jpg" width="400" alt="IMU on an elastic strap above the left ankle, and the breakout with its printed axis marking"> | <img src="mvp/assets/display_and_buttons.jpg" width="330" alt="The TFT showing the Sensor page, with the two buttons below it on the perfboard"> |
| IMU as worn (left) and the breakout with its printed axes (right) | TFT and the two buttons on the main unit |

### 2. Firmware

The firmware is bare-metal C for the ATmega328PB. Sensor processing, LCD updates, and motor scheduling run on the board. Standalone is the power-on mode; connecting the dashboard requests PC mode and enables additional computer analysis. Losing the PC heartbeat for 3 s returns to Standalone without resetting calibration, statistics, or motor settings.

#### Application logic

**Main loop.** [MVPdemo_main.c](firmware/src/MVPdemo_main.c) is a cooperative loop. After hardware initialization, each pass does the following:

1. **Commands and buttons.** Take serial bytes and button events from their queues. Debouncing takes 30 ms and a long press takes 800 ms. `c` starts gyro calibration, `f` starts FSR zeroing, `x` aborts and stops the motor; `s/m` start/stop cues and `1/2/3` select 60/90/120 cues/min. Pacing adds 10-step increments up to 180. Calibration stops cues and blocks start/rate/duty changes until it ends.
2. **Runtime mode.** Handle Standalone/PC selection and the 3 s heartbeat timeout.
3. **FSR sampling.** Read all eight ADC channels every 10 ms in the single-IMU build or every 5 ms in the dual-IMU build. Update baseline, contact, and per-foot cycles on every scan. Both builds report FSR data to the PC at about 100 Hz.
4. **IMU processing.** Drain the FIFO independently of UART capacity, update gyro calibration, and detect gait events after calibration succeeds. Invalid or discontinuous input breaks an unfinished cycle.
5. **Calibration and PC output.** Service calibration deadlines and, in PC mode, send configuration, samples, gait results and motor status. Full UART queues drop output records instead of blocking sensor processing.
6. **UI service.** Draw at most one small piece of the screen (one character or up to 640 pixels), then return to acquisition.

The **Timer1 interrupt** advances the shared 1 ms clock and calls `motor_cue_tick()` independently of the main loop. Each selected interval starts a 150 ms pulse; the interrupt ends the pulse while sensor processing and drawing continue. **Timer2** generates the approximately 977 Hz PWM carrier on PD3. FSR and IMU records share the same `t_ms` clock.

![One pass of the main loop](mvp/assets/fw_main_loop.png)

*The cooperative main loop and the independent Timer1 motor scheduler. [Diagram source](tools/render_mvp_diagrams.py).*

![Data paths on the board](mvp/assets/fw_data_flow.png)

*The IMU, force, and vibration-control paths. Calibration commands stop cues through the application control interface. [Diagram source](tools/render_mvp_diagrams.py).*

**Modules.**

| Module | Role |
| --- | --- |
| [timebase.c](firmware/src/drivers/timebase.c) | Timer1 compare interrupt for the 1 ms clock, motor cue scheduling, and 5 ms button sampling |
| [uart_log.c](firmware/src/drivers/uart_log.c) | Interrupt-driven receive and transmit queues. Commands are queued by byte and outgoing records by line. Discarded bytes and lines are counted |
| [twi.c](firmware/src/drivers/twi.c), [lsm6dso.c](firmware/src/drivers/lsm6dso.c) | I²C on TWI1 with timeouts and bus recovery; LSM6DSO setup at 104 Hz, ±8 g, ±1000 °/s |
| [imu_service.c](firmware/src/imu/imu_service.c) | Reads the IMU FIFO in small batches, pairs gyro and accelerometer words into timestamped frames, and reconfigures the sensor after errors |
| [calibration.c](firmware/src/imu/calibration.c) | Gyro-bias calibration: 3 s settle, 5 s collect, fails if any axis moves more than 3 °/s |
| [gait_detect.c](firmware/src/imu/gait_detect.c) | IMU gait state machine (below) |
| [fsr.c](firmware/src/fsr.c) | FSR sampling, zeroing, contact detection, and per-foot durations |
| [st7735.c](firmware/src/display/st7735.c) | TFT driver with only two drawing calls, a small rectangle and one character, so no call takes long |
| [ui.c](firmware/src/display/ui.c) | Six-page interface, including runtime-mode and vibration controls |
| [buttons.c](firmware/src/display/buttons.c) | Debouncing and short/long press detection |
| [motor_cue.c](firmware/src/motor_cue.c) | 1 ms cue scheduler, cadence selection, start/stop, and `#M` status |
| [motor.c](firmware/src/drivers/motor.c) | Timer2 PWM on PD3; electrical duty and output OFF |
| [runtime_mode.c](firmware/src/runtime_mode.c) | Standalone/PC selection, UART output enable, and heartbeat timeout |

**IMU gait detection** ([gait_detect.c](firmware/src/imu/gait_detect.c)) uses the shank flexion rate `gz` and the impact axis `ay`:

| State | Leaves when | Reports |
| --- | --- | --- |
| IDLE | `gz` drops below −100 °/s | Toe-off, at the last `gz` maximum before the drop |
| SWING | `gz` recovers to half its minimum | Mid-swing peak |
| LANDING | an `ay` spike above 0.5 g has passed its top, or 400 ms pass with no spike | Heel strike, or a missed landing |

A cycle runs from one heel strike to the next and is split at the toe-off between them. Cycles are not reported across a missed heel strike, an interval over 5 s, or an interval more than 1.5 times the previous one. In PC mode, events go out as `G` lines and cycles as `P` lines; both are also calculated in Standalone.

![State machine of the IMU gait detector](mvp/assets/gait_state_machine.png)

*The three states of the detector. The dashed line is a landing with no spike.*

**How the rules were chosen.** The thresholds come from the Sprint 2 walking recordings at 60, 80 and 100 steps/min ([data and figures](#walking-data)). Even at the slowest rate, the mean swing peak (−199 °/s) and heel-strike spike (1.4 g) are two to three times the thresholds, so one pair serves all three rates. The rules were first written as a [Python prototype](mvp/evidence/prototype/gait_detect.py) under the MCU's limits (integers only, one sample at a time, no look-ahead), and the C port matched it record for record. The figures below are drawn from the logs by [make_gait_figures.py](mvp/evidence/make_gait_figures.py).

![Shank flexion rate at the three cadences: straight passes and turns](mvp/assets/gait_fig1_passes.png)

*Shank flexion rate at the three cadences: every forward swing of the leg gives one deep negative peak.*

![One gait cycle at 80 steps/min with the three features the detector uses](mvp/assets/gait_fig2_cycle.png)

*One gait cycle at 80 steps/min with the three features the detector uses.*

![Mean stride at the three cadences with the detection thresholds](mvp/assets/gait_fig3_speeds.png)

*Mean stride at the three cadences against the detection thresholds.*

![Output of the detector prototype on 15 s of the 80 steps/min log](mvp/assets/gait_fig4_detected.png)

*Detector output on 15 s of the 80 steps/min log. The `ay` bump before the first swing is ignored, and the soft last step is counted as missed. Whole recordings with every detected event marked: [60](mvp/evidence/prototype/out/run_20261119_220509_walk_slow_check.png) · [80](mvp/evidence/prototype/out/run_20261119_220509_walk_normal_check.png) · [100](mvp/evidence/prototype/out/run_20261119_220509_walk_fast_check.png) steps/min.*

**FSR contact detection** ([fsr.c](firmware/src/fsr.c)):

- **Zeroing:** 100 samples over 1 s with the foot off the ground; the mean of each channel is its baseline. It fails if any baseline is above 100. Zeroing runs in the background, and gait updates start only after it succeeds.
- **Load:** the ADC reading minus the baseline. This is linear for now and will be replaced by the measured load function.
- **Contact:** any sensor at least 40 counts above baseline starts a contact. Lift-off is when every sensor is below 20, or the foot's total load falls under 1/4 of that step's peak. A change must hold for 3 samples (30 ms).
- **Release tail:** after a lift-off, a new contact must rise 1/8 of the previous peak above the lowest swing load. This stops the FSR's slow release from starting false steps.
- **Durations:** cycle, stance, and swing per foot.

<img src="mvp/assets/fsr_contact_schematic.png" width="560" alt="Schematic of the total load during one step: contact is detected on the rise, and lift-off when the load falls to a quarter of the peak">

*Schematic of one step: lift-off is declared at 1/4 of the peak, before the slow release tail ends.*

In PC mode, each `F` line carries the eight raw readings, the zeroing state, both contact states, and both feet's last cycle, stance, and swing.

The IMU and FSR detectors run independently on the board; combining them into one gait estimate is the next step.

**Display.** Six pages; A short press cycles Live → Stats → Sensor → FSR → Mode → Pacing. A long press rotates the screen 180°.

| Page | Shows | B short / long press |
| --- | --- | --- |
| Live | Stance or swing phase, strides, steps/min, last cycle, and stance share (IMU) | Start/stop statistics / reset |
| Stats | Strides, cycles, mean cycle, mean stance share, missed landings | Start/stop statistics / reset |
| Sensor | IMU calibration state and progress, sample rate, error count, live `gz` and `ay` | Start / abort gyro calibration |
| FSR | Four readings per foot, contact state per foot, last cycle and stance share per foot | Start / abort FSR zeroing |
| Mode | Standalone or PC mode, UART state | Toggle mode / select Standalone |
| Pacing | Target cadence, cue frequency, electrical duty, motor ON/OFF | Increase by 10 steps/min (180 wraps to 60) / start or stop motor |

The screen redraws only characters that changed. Live values are rechecked every 200 ms, and new events appear on the next pass.

#### Critical drivers

Drivers use direct register access. Sensor I/O, button actions, and small display updates run in the main loop. The Timer1 interrupt maintains time, schedules motor pulses, and samples and debounces the buttons every 5 ms. UART interrupts queue received command bytes and drain outgoing records. Timer2 generates PWM in hardware. Motor settings shared with Timer1 are updated atomically.

**I²C** ([twi.c](firmware/src/drivers/twi.c)). 100 kHz on TWI1 (`TWBR = 72`). Each step writes the control register, waits for `TWINT` and checks the status code. A transfer has a 5 ms deadline; on a timeout the peripheral is re-initialized. If the IMU holds SDA low after an MCU reset, the driver clocks SCL up to 9 times and sends a stop.

![I²C read sequence with the expected status codes](mvp/assets/i2c_read_sequence.png)

**IMU acquisition** ([imu_service.c](firmware/src/imu/imu_service.c), [lsm6dso.c](firmware/src/drivers/lsm6dso.c)). The LSM6DSO batches gyro and accelerometer samples in its FIFO at 104 Hz. A gyro word and an accelerometer word with the same tag counter form a frame. The firmware checks FIFO status before reading up to four 7-byte words in one I²C transaction and estimates sample time from the measured 9.707 ms sample period. The dual-IMU build alternates which port goes first on each pass. A counter mismatch drops the incomplete pair, a FIFO overrun resets that FIFO, and a 100 ms stall triggers sensor reconfiguration after 1 s.

![Pairing FIFO words into timestamped frames](mvp/assets/imu_fifo_frames.png)

**ADC** ([adc.c](firmware/src/drivers/adc.c)). AVcc reference and a 125 kHz clock, about 0.1 ms per conversion. Each channel is converted twice and the first result is dropped, because the sampling capacitor still holds the previous channel's voltage.

**Motor PWM** ([motor.c](firmware/src/drivers/motor.c)). Timer2 Fast PWM uses a divide-by-64 prescaler and TOP = 255: 16 MHz / 64 / 256 = 976.56 Hz. A 0% setting disconnects PWM and drives PD3 low; 100% drives it high during each cue. Intermediate settings control the electrical duty. The scheduler gates this output for 150 ms per cue, without a blocking delay.

#### Vibration motor

[motor_cue.c](firmware/src/motor_cue.c) maintains the cue interval, pulse phase, electrical duty, and run state. The motor starts OFF at 60 steps/min. Changing the target while stopped leaves it stopped; changing it while running starts a fresh cue at the new interval. The application checks the calibration interlock before accepting rate or start commands. In PC mode, `#M` records report run state, period, pulse width, and duty; Standalone runs the same scheduler with UART output disabled.

The LCD **Pacing** page selects 60–180 steps/min in increments of 10, with one cue per step. The corresponding intervals range from 1000 to 333 ms (rounded to the nearest millisecond); 60, 90 and 120 steps/min use 1000, 667 and 500 ms. This is a target cadence, not a measurement of walking speed. B short changes the target, wrapping from 180 to 60; B long starts or stops the motor. The screen shows the target, cue frequency, electrical duty and ON/OFF state. Cues continue when changing pages and work without a PC. Starting calibration stops the motor and blocks restart until calibration ends.

The [55 s motor demonstration](mvp/assets/video_vibration_motor.mp4) shows repeated rate changes, the 180-to-60 wrap, and start/stop control while `IMU OK` remains displayed and the session timer continues. In the direct-perception check, the operator confirmed that every vibration was clearly felt, with no missed cues reported.

### 3. Demo

1. **Power up and put it on.** Plug in USB, strap on the IMU and put on the insole. The Live page shows `IMU OK`.
2. **Zero the FSRs.** FSR page, left foot off the ground, press B. After about 1 s the page shows `Ready`.
3. **Calibrate the gyro.** Sensor page, press B and keep the shank still for 8 s, until the page shows `Ready` and the bias.
4. **Press down while standing.** FSR page: load the heel, then the toes. The readings rise and the state switches between `L Down` and `L Up`.
5. **Walk a straight line.** Live page: the phase switches between Stance and Swing, and the stride count, steps/min, last cycle and stance share update.
6. **Read the summary.** The Stats page gives the stride count, mean cycle and mean stance share. To capture and plot on a PC, connect the dashboard at 250000 baud; it requests PC mode while the on-board calculations continue.
7. **Select vibration cues.** Short-press A to reach Pacing. Short-press B to choose a target cadence, then hold B for about 800 ms to start. Change the rate while it runs, and hold B again to stop. The display and IMU acquisition continue without restarting the firmware.

Screens during calibration and walking:

| | |
| --- | --- |
| ![Sensor page while collecting for gyro calibration](mvp/assets/screen_cal_collect.jpg) | ![Sensor page after calibration, showing the bias](mvp/assets/screen_cal_ready.jpg) |
| Sensor page, collecting | Sensor page, calibration done |
| ![Live page while walking](mvp/assets/screen_live.jpg) | ![Stats page after the walk](mvp/assets/screen_stats.jpg) |
| Live page while walking | Stats page after the walk |

Videos (earlier clips have no sound; click to open):

| | |
| --- | --- |
| [![Video: gyro calibration, first attempt rejected, second succeeds](mvp/assets/video_gyro_calibration_retry.jpg)](mvp/assets/video_gyro_calibration_retry.mp4) | [![Video: walking with the Live page on screen](mvp/assets/video_walk_live_page.jpg)](mvp/assets/video_walk_live_page.mp4) |
| Gyro calibration: the first attempt is rejected because the board moved, the second succeeds (27 s) | Walking with the Live page, then the Stats and Sensor pages (15 s) |
| [![Video: FSR zeroing five times in a row](mvp/assets/video_fsr_zeroing_x5.jpg)](mvp/assets/video_fsr_zeroing_x5.mp4) | [![Video: gyro calibration five times in a row](mvp/assets/video_gyro_calibration_x5.jpg)](mvp/assets/video_gyro_calibration_x5.mp4) |
| FSR zeroing five times in a row, about 1 s each (18 s). The R column is the right-foot inputs, which are not connected yet | Gyro calibration five times in a row, 8 s each, with the same bias every time (47 s) |
| [![Video: every function still works after 33 minutes of continuous running](mvp/assets/video_run_33min.jpg)](mvp/assets/video_run_33min.mp4) | [![Video: LCD-selectable vibration periods and motor start/stop](mvp/assets/video_vibration_motor.jpg)](mvp/assets/video_vibration_motor.mp4) |
| After 33 minutes of continuous running on USB power: the run timer goes from 32:21 to 33:22 while the gyro calibration, the FSR page and the Live page are exercised (63 s) | Vibration motor: change the target cadence on Pacing, wrap from 180 to 60 steps/min, and start/stop the motor while the TFT and IMU remain active (55 s, original audio) |

### 4. Software requirements (SRS)

| ID | Status | Completed for the MVP | Still open |
| --- | --- | --- | --- |
| SRS-01 Calibration | **Done** | FSR zeroing takes 1 s and gyro calibration 8 s (limit 20 s). Each was run five times in a row and succeeded every time ([FSR](mvp/assets/video_fsr_zeroing_x5.mp4), [gyro](mvp/assets/video_gyro_calibration_x5.mp4)), with the same gyro bias each time (0.54, −0.35, −0.22 °/s). The five calibrations in the walking logs also took 8.0 s each. Contact detection starts only after zeroing | |
| SRS-02 Event detection | **Partly done** | Toe-off, mid-swing peak and heel strike are detected on the board in real time. On 160 cycles at 60, 80 and 100 steps/min, a heel strike was found for 190 of 198 swings (96%) and confirmed about 10 ms after the spike. Three earlier sessions give 469 of 479 swings (98%) with the same thresholds. Four minutes with the leg kept still, in six recordings, gave no events, and the board's records are identical to the offline prototype's | Precision and recall against video. Toe-off latency is 158–219 ms against the 150 ms limit; the FSR contact signal will shorten it |
| SRS-03 Phase durations | **Partly done** | Cycle, stance and swing are computed on the board from the IMU and from the FSR insole. The mean IMU cycle is within 16 ms of the metronome at all three rates | Stance and swing error against video |
| SRS-04 Rhythmic cues | **Passed** | Against the revised MVP criterion: LCD-selectable rhythms, repeated cadence changes, wraparound, and motor start/stop work with the TFT and IMU status active ([video](mvp/assets/video_vibration_motor.mp4)). Each vibration was clearly felt in the operator's direct-perception check | None for MVP acceptance; quantitative interval-error measurement is optional |
| SRS-05 TFT and controls | **Passed** | Six pages; live values refresh every 200 ms (5 per second, 2 required). The existing videos verify page changes, start/stop, reset and both calibrations. The [motor video](mvp/assets/video_vibration_motor.mp4) adds repeated cue-setting changes and motor start/stop without restarting the firmware; the run timer continues and IMU status stays OK | |
| SRS-06 UART records | **Partly done** | Timestamped `F`, `G` and `P` records at 250000 baud with a dropped-line counter; the PC dashboard captures and plots them. A Sprint 2 capture has 66,718 frames in a row (10.8 minutes) with no missing or malformed line, and all 43 `G` and 10 `P` records of another capture match the PC recomputation. In four recordings of 25–30 s, the shared build streams IMU frames and eight ADC channels with no missing, dropped or malformed record | Five-minute test with the MVP build |
| SRS-07 Flash logging | **Not started** | | SPI Flash storage and retrieval |

**How the data was collected.** One team member walked with the IMU strapped above the left ankle. The board sent every frame over UART, and the PC saved one log per segment (calibration, stationary, each walking speed). Gait events come from the board's own `G` and `P` lines where the build had the detector, and otherwise from the [detector prototype](mvp/evidence/prototype/gait_detect.py) run on the logged frames. `python mvp/evidence/check_evidence.py` recomputes all the log-based numbers in sections 4 and 5 ([saved output](mvp/evidence/results.txt), [list of files](mvp/evidence/README.md)).

| Recording | How it was collected | Outcome |
| --- | --- | --- |
| [Metronome session](sprint2/evidence/run_20261119_220509/)<br>IMU logger v0.5.1<br>SRS-02, 03, 06 | Seated calibration, 30 s stationary, ten straight passes each at 60, 80 and 100 steps/min, 30 s stationary | 198 swings, 190 heel strikes, 160 cycles. Mean cycle 1990, 1516 and 1212 ms against 2000, 1500 and 1200 ms. No event while stationary. [Event tables, cycle tables and check plots](mvp/evidence/prototype/out/) |
| [On-board session](sprint2/evidence/run_20261119_234707/session.log)<br>v0.6.1 with the detector<br>SRS-02, 03, 06 | Seated calibration, 30 s stationary, two walking passes | 43 `G` and 10 `P` records, the same as the prototype's on the 13,068 logged frames. None while stationary |
| [Three earlier sessions](mvp/evidence/sessions/)<br>IMU logger v0.5.1<br>SRS-02 | 12 minutes of slow, normal and fast walking on two days, and 160 s stationary | 479 swings, 469 heel strikes (98%), 398 cycles with the same thresholds. No event while stationary |
| [Eight-channel stream](data/)<br>shared build v0.6.1<br>SRS-06 | Four dashboard recordings of 25–30 s (`run_20261120_*`) with the ADC inputs open | IMU at 103.0 Hz and ADC at 100.0 Hz. No missing, dropped or malformed record |
| [Videos](#3-demo)<br>SRS-01, 04, 05 | Phone video of the screen and motor | FSR zeroing 5 of 5 in about 1 s. Gyro calibration 5 of 5 in 8 s with the same bias. One calibration rejected after movement, then accepted. Motor cadence changes, wraparound, and start/stop while the display and IMU status remain active |

### 5. Hardware requirements (HRS)

| ID | Status | Completed for the MVP | Still open |
| --- | --- | --- | --- |
| HRS-01 FSR channels | **Done for the left insole** | Four GHF-10 sensors on the left insole, read independently on ADC0–3. Bench tests F1–F4 passed on all four: unloaded 0, loaded 495–591 counts, no crosstalk (separation 495–591; 5 required) | Repeat on the mounted insole; right insole |
| HRS-02 IMU | **Done** | Strapped above the left ankle with documented, checked axes. Walking data at three speeds was read at 103 Hz with no missing frames | Final mount in the enclosure |
| HRS-03 TFT and Flash on SPI | **TFT done** | The TFT works on SPI0 at 8 MHz with six pages | SPI Flash |
| HRS-04 Haptics | **Passed** | The ERM motor and IRLB3813 driver meet the revised MVP requirement. Operator confirmation on 25 Nov 2026: every vibration was clearly perceived during the direct-perception check, with no missed cues reported. Functional operation with the TFT and IMU status active is shown in the [video](mvp/assets/video_vibration_motor.mp4) | None for MVP acceptance |
| HRS-05 Supply limits | **Partly done** | Runs from USB 5 V with all modules working and no I²C errors in the walking logs; a level shifter for the IMU is on order | Measure rails and bus levels under load |
| HRS-06 30 min on wearable supply | **Done on USB power** | Ran 33 minutes on USB power without a reset; gyro calibration, the FSR readings and gait detection all still worked at the end ([video](mvp/assets/video_run_33min.mp4)) | Wearable supply |
| HRS-07 Main unit ≤ 250 g, secure | **Partly done** | Main unit assembled on one perfboard; enclosure designed in CAD | Print, weigh, wear test |
| HRS-08 Leads and connectors | **Partly done** | Insole leads taped along the edge, leaving at the heel | Continuity check after walking |

**How the data was collected.** Bench logs for the sensors, the walking logs of section 4 for the IMU on the leg, and video for the long run.

| Recording | How it was collected | Outcome |
| --- | --- | --- |
| [FSR press test](sprint2/evidence/fsr/press_test.log), [single-leg stance](sprint2/evidence/fsr/single_leg_stance.log)<br>`fsr_bringup`<br>HRS-01 | Four sensors on the bench, each pressed once by hand for 13–17 s, with unloaded time before and after. Then standing on one leg on the loose sensors | Unloaded: every channel reads 0 in all 180 samples. Pressed: mean 495–591 counts, and the other three channels stay at 0. Standing: up to 661 counts |
| [IMU bench tests T1–T6](sprint1/evidence/)<br>IMU logger v0.4.0<br>HRS-02 | Start-up, 60 s of continuous frames, calibration, motion during calibration, SDA pulled out and put back | 6138 frames in a row at 103.02 Hz. Calibration is rejected after motion and after a bus dropout |
| [Axis check](mvp/evidence/sessions/run_20261117_205507/session.log)<br>IMU logger v0.5.1<br>HRS-02 | IMU strapped on, lower leg flexed and extended a few times | Rotation is almost all about z: RMS 29.7 °/s against 4.5 and 3.7 °/s about x and y. x reads +0.95 g |
| Walking logs of section 4<br>HRS-02, 05 | As in section 4 | 103.0 Hz in all 12 walking logs, with no `#E` line. 11 logs have every sequence number; one has a cut-off line (9 frames) |
| [33-minute run](mvp/assets/video_run_33min.mp4)<br>MVP build<br>HRS-06 | Board left running on USB power; video of the 33rd minute | No reset. Gyro calibration, FSR readings and gait detection still work |
| [Vibration motor](mvp/assets/video_vibration_motor.mp4)<br>SRS-04, HRS-04 | Bench video of cadence changes and start/stop with TFT and IMU active; direct-perception result confirmed by the operator on 25 Nov 2026 | Passed revised MVP rhythm-control and perception checks: every vibration was clearly felt. Supply measurements remain under HRS-05 |

### 6. Remaining elements

- **Right insole:** mount four more FSRs on ADC4–7 and repeat F1–F4.
- **Power:** choose the wearable supply, check the rails under load, and run the 30-minute test.
- **Enclosure:** print the Sprint 1 CAD, fit the board, TFT, and IMU, and weigh the unit.
- **FSR load function:** measure load against ADC reading (F5) and replace the linear load in `fsr.c`.
- **Detector fusion:** use FSR contact to time toe-off and catch soft landings the IMU misses.
- **Flash logging:** connect the SPI Flash and add record storage and retrieval.

### 7. Riskiest part remaining

**Wearable integration in the remaining time:** the right insole, power, and enclosure are all unbuilt, and event timing has not been checked against video.

De-risking plan:

1. Choose and measure the power supply first, since HRS-05/06 depend on it and the enclosure must fit it.
2. Record a video-referenced walking trial with the left foot now, so SRS-02/03 can be measured while the remaining hardware is finished.
3. Build the right insole the same way as the left one; the firmware already samples ADC4–7.
4. Print the enclosure early enough for one revision.

## Final Report

**Website:** <https://upenn-embedded.github.io/ese5190f26-final-project-t25/>

GaitSense is a wearable gait tracker for both feet. Two shank-mounted IMUs and two pressure-sensing insoles feed one ATmega328PB running bare-metal C. The device shows gait phase and foot pressure on a TFT, cues walking rhythm with a vibration motor, and records every sample to an SD card. The final firmware is in [firmware_v7/](firmware_v7/) and replaces the MVP build described above. The website carries the same report, with playable videos, the interface pages and the firmware structure.

![Block diagram of the final system](docs/assets/system_diagram.png)

| Part | Final device |
| --- | --- |
| Motion sensing | Two LSM6DSO IMUs, one above each ankle, behind a PCA9546A I²C multiplexer on TWI1 (PE0/PE1); 104 Hz, read from each sensor's FIFO |
| Pressure sensing | Eight GHF-10 FSRs, four per insole, each in a divider with 68 kΩ on ADC0–7; 100 Hz |
| Display and controls | 1.8" ST7735R TFT with six pages and an interpolated pressure map; two buttons |
| Haptics | ERM coin motor through an IRLB3813 MOSFET on PD3 / OC2B; 60–180 cues/min in steps of 10 |
| Recording | microSD slot on the display board, on the same SPI bus as the TFT (card output on PB4, chip select on PD4); one 32-byte record every 10 ms, read on a PC with [read_sd_card.py](firmware_v7/read_sd_card.py) |
| Firmware | One build runs every function: 25,097 of 32,768 bytes of flash and 1,464 of 2,048 bytes of RAM |

### 1. Video

<a href="docs/assets/demo.mp4"><img src="docs/assets/demo.jpg" width="640" alt="Demo video of GaitSense"></a>

*Demo video, 2 min 10 s. It has no sound; every part is captioned. Select the image to open it, or play it on the [website](https://upenn-embedded.github.io/ese5190f26-final-project-t25/#video).*

| Time | Part | Shows |
| --- | --- | --- |
| 0:03 | How it is worn | Insoles in the shoes, an IMU strap above each ankle, cables up to the main unit |
| 0:16 | Interface tour | Statistics, recording, pressure readings, pressure map, then calibrating both IMUs |
| 1:16 | Walk test | A short walk; the Live page counts the strides of each leg |
| 1:27 | Foot pressure | Eight readings and foot contact while standing |
| 1:33 | Cadence cue | Vibration motor running while the target is stepped from 60 to 160 per minute |
| 2:01 | Recording | Samples written to the SD card at 100 per second, none lost |

### 2. Images

<img src="docs/assets/hardware_wide.jpg" width="640" alt="The complete device laid out: two insoles, two IMU straps, the main unit and the vibration motor">

*The complete device: two insoles with four pressure sensors each, two IMU straps, the main unit, and the vibration motor on its lead.*

| | | |
| :---: | :---: | :---: |
| <img src="docs/assets/photo_unit.jpg" width="250" alt="Front of the main unit"> | <img src="docs/assets/map_device.jpg" width="250" alt="Pressure map on the device"> | <img src="docs/assets/worn.jpg" width="160" alt="Main unit held at the waist with the harness running down both legs"> |
| Main unit: printed enclosure with the display, two buttons and strap lugs | In use: pressure map with both feet on the ground | Worn: the cable harness runs from the main unit down each leg |
| <img src="docs/assets/photo_insoles.jpg" width="250" alt="Two insoles with four force sensors each"> | <img src="docs/assets/photo_imus.jpg" width="250" alt="Two elastic straps, each with an IMU breakout"> | <img src="docs/assets/photo_ankle.jpg" width="220" alt="IMU strap worn above the ankle"> |
| Insoles: flat sensors under the heel, both sides of the forefoot and the big toe; nothing rigid under the foot | IMU straps: one 6-axis sensor on each elastic strap | Sensor position: just above the ankle, on the outer side of the leg (single-leg prototype) |
| <img src="docs/assets/photo_inside.jpg" width="250" alt="Opened main unit seen from above, with the lid beside it"> | <img src="docs/assets/photo_fsr_board.jpg" width="250" alt="Divider board with eight resistors, eight capacitors and two socket strips"> | <img src="docs/assets/photo_mux.jpg" width="250" alt="PCA9546A multiplexer board with its cables plugged in"> |
| Inside the main unit, lid open: Xplained Mini, divider board and I²C multiplexer in the base; display, microSD slot and buttons on the lid | Divider board: one 68 kΩ resistor and one 100 nF filter capacitor per pressure sensor; sensor leads and ADC wires plug into the sockets | I²C multiplexer: PCA9546A breakout; each IMU plugs into its own channel, so two identical sensors share one bus |
| <img src="docs/assets/photo_board.jpg" width="230" alt="Xplained Mini board, display and buttons on perfboard"> | <img src="docs/assets/cad_exploded.jpg" width="200" alt="Exploded CAD view of the enclosure"> | |
| Electronics: Xplained Mini board, display and buttons on perfboard at the MVP stage; the same board and display are inside the final unit | Enclosure design: lid, button cover, display, board and base with strap lugs. The IMU drawn inside moved to the ankle straps | |

### 3. Results

Four of the seven software requirements and four of the eight hardware requirements are met with data, and four more are met in part. The two tables below give the outcome for every requirement, each followed by its evidence.

- **Works as specified:** calibration, cycle timing, the cadence cue, the display and the controls; pressure and motion sensing, the shared SPI bus and the haptic cue.
- **Gait detection:** a heel strike is found for 96–98 % of swings, each cycle is timed within a mean of 30–83 ms of a metronome at three cadences, and 256 s of standing still produce no event.
- **Recording:** 84 s recorded on the device were read back from the SD card as 8,404 records, with none lost.

Evidence tagged Sprint 1, Sprint 2 or MVP comes from the single-IMU builds of November, whose logs are in this repository. The final build adds the second IMU and SD recording, lowers the gait thresholds from −100 °/s and 0.5 g to −60 °/s and 0.3 g so that slower steps are detected as well, and moves data output from the serial link to the SD card.

#### 3.1 Software Requirements Specification (SRS) Results

| ID | Description | Validation Outcome |
| --- | --- | --- |
| SRS-01 | Calibration within 20 s, with a separate zero for every FSR; no measurement before calibration succeeds | **Met.** Insole zeroing and gyro calibration were each run five times in a row on video: 1 s and 8 s, 5 of 5 each, with the same gyro bias every time. Residual bias after correction is at most 0.002 °/s over 1,130 stationary samples. A calibration with motion is rejected. Contact and gait detection stay off until calibration succeeds, and every SD record carries the zeroing state. |
| SRS-02 | Initial contact and lift-off with at least 90 % precision and recall and at most 150 ms mean latency, at slow, normal and fast walking | **Partly met.** Metronome walking at 60, 80 and 100 steps/min, ten straight passes each (457 s), with every IMU frame logged and run through the detector; a filmed walk and an SD recording on the final device. A heel strike was found for 190 of 198 swings (96 %), confirmed 10 ms after the spike; 469 of 479 (98 %) in three earlier sessions. No event in 256 s of standing still. The IMU confirms toe-off 158–219 ms after the event. On the final device the insole flags lift-off 20 ms after the load falls and contact 49 ms after it rises, on average. On video the Live page counts the strides of both legs as they are taken (demo video, 1:16). |
| SRS-03 | Cycle, stance and swing durations with a mean absolute error of at most 100 ms | **Met.** In the same recordings every cycle was compared with the metronome period: the mean absolute error is 83, 49 and 30 ms at periods of 2000, 1500 and 1200 ms (60, 50 and 50 cycles), inside the 100 ms limit at every rate. The mean cycles are 1990, 1516 and 1212 ms. Stance share is 63, 59 and 57 %, shrinking as cadence rises. |
| SRS-04 | Selectable cue rates including 60, 90 and 120 per minute, started and stopped by the user (functional acceptance since the MVP review) | **Met.** 13 rates from 60 to 180 per minute in steps of 10. Rate changes, wrap-around and start/stop work while sensing and display continue (demo video, 1:33). Each cue is a 150 ms pulse timed by the 1 ms interrupt. |
| SRS-05 | Display updates at least twice per second; debounced buttons run calibration, start/stop and cue settings without a restart | **Met.** Live values are rechecked every 200 ms, five times per second. Buttons are sampled every 5 ms in the timer interrupt, with a 30 ms debounce and an 800 ms long press. Page changes, both calibrations, cue settings and recording run from one power-up (demo video, 0:16). |
| SRS-06 | Timestamped records over UART for five minutes with none missing or malformed | **Replaced.** Met on the Sprint 2 build: 66,718 consecutive frames (10.8 min) with none missing or malformed. The final build has no UART; removing it freed about 7 KB of flash for the SD recorder, which now carries the data. |
| SRS-07 | Store at least ten minutes of records and retrieve them afterwards; indicate a full memory | **Partly met.** An SD card took the place of SPI flash. 84 s were recorded on the device and read back on a PC with `read_sd_card.py`: 8,404 records, none lost. Ten minutes of records take 1.9 MB of the card. A failed write stops the recording with an error on screen. |

**SRS-01: calibration repeated five times.** Each calibration was run five times in a row and filmed. All ten runs succeed: about 1 s per zeroing and 8 s per gyro calibration, against a 20 s limit, and the gyro bias is the same each time (0.54, −0.35, −0.22 °/s). The final build calibrates both IMUs in the same 8 s.

| | | |
| :---: | :---: | :---: |
| <a href="docs/assets/ev_gyro_cal_x5.mp4"><img src="docs/assets/ev_gyro_cal_x5.jpg" width="260" alt="Video: gyro calibration five times in a row"></a> | <a href="docs/assets/ev_fsr_zero_x5.mp4"><img src="docs/assets/ev_fsr_zero_x5.jpg" width="260" alt="Video: insole zeroing five times in a row"></a> | <img src="docs/assets/ev_gyro_bias.png" width="280" alt="Stationary gyro signal on three axes before and after bias correction"> |
| MVP build. Gyro calibration × 5: settle 3 s, collect 5 s, then Ready with the bias shown (video, 47 s) | MVP build. Insole zeroing × 5, about 1 s each (video, 18 s) | Sprint 1 log. Stationary means of +0.644, −0.500 and −0.347 °/s become +0.001, −0.002 and +0.001 °/s after correction |

**SRS-02 and SRS-03: gait events and cycle time against a metronome.** One team member walked ten straight passes at each of three metronome rates with the IMU above the ankle. The board streamed every frame at 103 Hz with none missing. The counts below come from the detector's reference implementation run on those frames; on a separate recording the firmware's own output matched it record for record (43 events, 10 cycles).

| | |
| :---: | :---: |
| <img src="docs/assets/ev_gait_detected.png" width="440" alt="Fifteen seconds of shank rate and acceleration with detected toe-off, mid-swing peak and heel strike marked"> | <img src="docs/assets/ev_gait_speeds.png" width="330" alt="Mean stride at three cadences against the detection thresholds"> |
| Sprint 2 logs. Detector output on 15 s at 80 steps/min: the early bump with no swing before it is ignored; the soft last step has no spike and is counted as missed | Sprint 2 logs. Mean stride at the three cadences: even the slowest peaks (−199 °/s, 1.4 g) are about twice the thresholds used here |

| Metronome | Swings | Heel strikes | Cycles | Target | Mean cycle | Mean abs. error | Stance share | Toe-off confirmed after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 60 steps/min | 72 | 70 | 60 | 2000 ms | 1990 ms | 83 ms | 63 % | 219 ms |
| 80 steps/min | 66 | 60 | 50 | 1500 ms | 1516 ms | 49 ms | 59 % | 183 ms |
| 100 steps/min | 60 | 60 | 50 | 1200 ms | 1212 ms | 30 ms | 57 % | 158 ms |

Data: [walking logs](sprint2/evidence/run_20261119_220509/) · [recomputed numbers](mvp/evidence/results.txt) · [the script that recomputes them](mvp/evidence/check_evidence.py) · [cycle tables](mvp/evidence/prototype/out/)

**SRS-07: a recording read back from the card.** A test recording made on the final build, with the right-side sensors exercised by hand, was read on a PC from the card's raw sectors. Every record is there. The presses before zeroing at 22.3 s raise no contact flag and those after it do, which also shows the calibration interlock of SRS-01.

<img src="docs/assets/ev_sd_recording.png" width="700" alt="Four stacked plots from the recording: pressure channels with contact flags, shank rate with swing flags, acceleration, and the time between consecutive records">

*Final build. 84 seconds from the SD card: pressure channels with contact flags, shank rate with swing flags, acceleration, and the spacing of consecutive records.*

| Duration | Records read back | Records lost | Mean spacing | Spacing range | Exactly 10 ms apart | Size on the card |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 84.0 s | 8,404 | 0 | 10.0 ms | 7–14 ms | 88 % | 269 KB |

In the same recording the contact flag follows the pressure after 49 ms on average and the lift-off flag follows the load after 20 ms, over eight presses.

Data: [the CSV](docs/data/gaitsense_001_20261203_165111.csv) · [read_sd_card.py](firmware_v7/read_sd_card.py). On the device: the Record page at 2:01 in the demo video.

#### 3.2 Hardware Requirements Specification (HRS) Results

| ID | Description | Validation Outcome |
| --- | --- | --- |
| HRS-01 | Four independently readable FSRs per insole; loaded and unloaded readings at least five noise standard deviations apart | **Met.** Each of four sensors was pressed for 13–17 s on the bench, with 42 s of unloaded data. The unloaded reading is 0 in all 180 samples; pressed means are 495–591 counts, while the other three channels stay at 0. With a 1-count noise floor the separation is at least 495, against 5 required. In an SD recording the right insole's channels also read 0 unloaded and peak at 714–792. |
| HRS-02 | IMU mounted in a documented orientation, giving three-axis acceleration and angular rate during walking | **Met.** A known-axis flexion test, then 12 walking logs checked for rate, gaps, bus errors and clipping. x points up the shank (+0.95 g) and rotation is about z. 103 Hz in every log with no bus error. Peaks of 4.44 g and 549 °/s sit inside the ±8 g and ±1000 °/s ranges. The final unit reads two IMUs at 102 and 103 Hz with 0 errors. |
| HRS-03 | Display and storage communicate reliably on one SPI bus with separate chip selects | **Met.** Display (chip select PB2) and SD card (PD4) share clock and data lines. 8,404 records were written with the screen live and read back intact. An SD card stands in for SPI flash. |
| HRS-04 | ERM coin motor with a MOSFET driver; cues clearly felt while sensing and display run | **Met.** With the display and IMU active, the operator felt every cue at the tested rates and none was missed (25 November). The motor is driven by Timer2 PWM on PD3 through an IRLB3813 with a flyback diode. |
| HRS-05 | All supply rails and bus levels within component limits under full load | **Not measured.** In operation there was no I²C error in any walking log and no reset in the 33-minute run. |
| HRS-06 | 30 minutes of continuous operation on the wearable supply without a reset | **Partly met.** 33 minutes without a reset on USB power, with calibration, pressure readings and gait detection still working at the end (video of the 33rd minute). |
| HRS-07 | Main unit of at most 250 g that stays secure through a 100-cycle walk | **Not measured.** The main unit has not been weighed. Its printed enclosure has strap lugs for mounting. |
| HRS-08 | Leads stay continuous after walking; nothing rigid or exposed under the foot | **Partly met.** Only the flat sensors and their taped leads lie under the foot, and all eight channels read on the assembled device (demo video, 1:27). |

**HRS-01: each pressure channel, pressed in turn.** Four sensors were wired to ADC0–ADC3 through the 68 kΩ dividers and pressed one at a time. An unloaded channel reads exactly 0, so the measured noise is zero and one count is used as the floor.

<img src="docs/assets/ev_fsr_press.png" width="560" alt="Four panels, one per sensor: each reading rises to about 500 to 600 counts while its sensor is pressed and is zero otherwise">

*Sprint 2 bench. One press per sensor; shaded bands are the unloaded windows, and no channel moves when another is pressed.*

| Sensor | Pressed mean | SD | Unloaded | Others |
| --- | ---: | ---: | ---: | ---: |
| Heel | 536 | 66 | 0 | 0 |
| Medial forefoot | 495 | 48 | 0 | 0 |
| Lateral forefoot | 591 | 67 | 0 | 0 |
| Big toe | 520 | 26 | 0 | 0 |

ADC counts, 0–1023. "Others" is the largest reading on the three sensors not being pressed. Standing on one leg on the loose sensors gave up to 661 counts. Data: [press test log](sprint2/evidence/fsr/press_test.log) · [single-leg stance log](sprint2/evidence/fsr/single_leg_stance.log)

**HRS-02: IMU orientation and signal quality while walking.** The breakout lies flat on a strap just above the ankle, on the outer side of the leg. Each axis was checked against a known motion before the walking logs were recorded. The swing and heel-strike signals themselves are shown under SRS-02 above.

<img src="docs/assets/photo_imu_axes.jpg" width="300" alt="The IMU breakout on its elastic strap, with the x, y and z axes printed on the board">

| Axis | When worn | Check |
| --- | --- | --- |
| +x | Up, along the shank | Reads +0.95 g with the leg upright |
| +y | Forward, toward the toes | Positive spike at heel strike |
| +z | Outward, away from the leg | Flexing the leg: 29.7 °/s RMS on z, against 4.5 and 3.7 on x and y |

| Sample rate in 12 walking logs | Bus errors while walking | Largest readings | Configured ranges |
| ---: | ---: | ---: | ---: |
| 103 Hz | 0 | 4.44 g, 549 °/s | ±8 g, ±1000 °/s |

Data: [recomputed numbers, sections 1, 8 and 9](mvp/evidence/results.txt)

**HRS-03, HRS-04 and HRS-06: bus sharing, haptics and endurance on video.** Three behaviours that are easier to show than to plot: the display staying live while the card is written, the motor following the selected cadence, and the board still working after 33 minutes.

| | | |
| :---: | :---: | :---: |
| <a href="docs/assets/record.mp4"><img src="docs/assets/record.jpg" width="260" alt="Video: the Record page while recording to the SD card"></a> | <a href="docs/assets/ev_motor.mp4"><img src="docs/assets/ev_motor.jpg" width="260" alt="Video: vibration motor at different cadence settings"></a> | <a href="docs/assets/ev_run_33min.mp4"><img src="docs/assets/ev_run_33min.jpg" width="260" alt="Video: the board after 33 minutes of continuous running"></a> |
| Final build. HRS-03: the Record page counts saved kilobytes while sectors go to the card; lost stays 0 (video, 6 s) | MVP build. HRS-04: rate changes, the wrap from 180 to 60 and start/stop, with display and IMU active (video with sound, 55 s) | MVP build. HRS-06: the run timer passes 33:00 while calibration, pressure and gait pages are exercised (video, 63 s) |

### 4. Conclusion

GaitSense ended as a complete instrument: one firmware image that senses both legs, shows the result, cues the wearer and logs the data.

**What went well, and what we are proud of**

- Both feet, live display, cue and logging fit in 25.1 KB of flash and 1.46 KB of RAM.
- One cooperative loop with a 1 ms interrupt kept every function responsive without an RTOS.
- We are proudest of the pressure map: a smooth footprint interpolated on the device from four sensors per foot.

**What we learned**

- Budget flash and RAM before adding features. The serial link and the recorder together would have filled about 99 % of the 32 KB, so one had to go.
- On a single loop, every driver must return within milliseconds. Not waiting became the rule for I²C, the display and the SD card alike.
- Set thresholds from recorded data. The ones taken from walking logs held at all three cadences.

**What changed from the proposal**

- One foot became two: a second IMU behind an I²C multiplexer, with I²C moved to the second bus to free all eight ADC inputs.
- SPI flash became the SD slot on the display, the LRA became an ERM coin motor, and the LED cue was dropped.
- The serial link and PC dashboard left the final build to make room for the recorder.

**Obstacles we did not expect**

- The pressure sensors release slowly, over 0.5–1 s, which created false contacts until lift-off was tied to a quarter of each step's peak.
- A foot set down softly gives no heel-strike spike, so the IMU alone missed 8 of 198 steps.
- Eight analog inputs collided with the default I²C pins, and standing loads alone saturate the pressure map's colour scale.

**What we would do differently**

- Film every walking trial from the first sprint, so that event timing can be checked against video as well as a metronome.
- Freeze the mechanical design sooner, to leave more time for mounting and power measurements.
- Keep a debug channel or pick a larger MCU: once the UART was gone, tuning could only be done from the screen and the card.

**Next steps**

- Tune the thresholds from SD recordings and add a minimum-cycle check.
- Fuse the two detectors: use pressure contact to time toe-off and to catch soft landings.
- Raise the map's full scale fourfold and refine the lift-off rule.
- Belt-mount the unit, strap the harness, cover the IMUs and add I²C bus recovery.
- Add Power Management system, Replace the power bank.

## References

1. Wei, B., Ding, Z., Yi, C., Guo, H., Wang, Z., Zhu, J., and Jiang, F. (2021). [A Novel sEMG-Based Gait Phase-Kinematics-Coupled Predictor and Its Interaction With Exoskeletons](https://doi.org/10.3389/fnbot.2021.704226). *Frontiers in Neurorobotics, 15*, 704226. Figure 1, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
