# Final Project

**Team Number:** 25

**Team Name:** GaitSense

| Team Member Name | Email Address                  |
|------------------|--------------------------------|
| Jian Dang        | dang1119@engineering.upenn.edu  |
| Changyuan Lin    | lcy1020@engineering.upenn.edu   |
| Yiyu Lu          | yiyulu@engineering.upenn.edu    |

**GitHub Repository URL:** https://github.com/upenn-embedded/ese5190f26-final-project-t25

**GitHub Pages Website URL:**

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

| ID | Description |
| --- | --- |
| SRS-01 | The system shall provide a calibration procedure that completes within 20 seconds and establishes separate unloaded baselines and contact thresholds for all four FSRs. Recording shall remain disabled until calibration succeeds.<br><br>**Validation method:** Repeat calibration five times, inspect the resulting thresholds, and verify that recording cannot begin before successful calibration. |
| SRS-02 | At slow, normal, and fast comfortable walking speeds, initial-contact and lift-off detection shall each achieve at least 90% precision and recall, with a mean detection latency of no more than 150 ms.<br><br>**Validation method:** Record at least 30 gait cycles per speed. Label reference events from video and compare matched detections, missed events, false events, and timing differences. |
| SRS-03 | The system shall calculate gait-cycle, stance, and swing durations. Mean absolute duration error shall be no more than 100 ms for correctly matched cycles.<br><br>**Validation method:** Compare calculated durations against video-labeled reference intervals. Report event-detection failures separately. |
| SRS-04 | The rhythmic-feedback mode shall provide selectable rates of 60, 90, and 120 cues per minute, with mean cue-interval error within 5% of the selected interval.<br><br>**Validation method:** Measure at least 30 consecutive cue commands at each setting using a logic analyzer and verify that the actuator produces distinct cues. |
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
| HRS-04 | The haptic subsystem shall use an LRA-compatible driver and produce distinguishable cues at all three specified cue rates during simultaneous sensing and display operation.<br><br>**Validation method:** Measure driver operation and confirm cue perception in at least nine of ten randomized cue-present/cue-absent trials for each team member. |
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
| `board` | Set the clock prescaler, initialize peripherals in order, and enable interrupts |
| `timebase` | Generate a 1 ms timebase with Timer1 |
| `uart_log` | Use an interrupt-driven transmit queue; enqueue whole lines and drop a line if the queue is full, without blocking the main loop |
| `twi0` | Run I²C transactions with a 5 ms timeout and recover a stuck bus |
| `lsm6dso` | Identify the sensor, perform a soft reset, verify register writes by reading them back, and read all six axes in a 12-byte burst |
| `imu_service` | Poll for data readiness, publish complete frames with sequence numbers and timestamps, and retry configuration every 1 s after an error |
| `calibration` | Run stationary gyro-bias calibration, started by UART command `c`, and apply the correction to each frame |

Calibration starts with 3 s to settle (`SETTLE`), followed by 5 s of sampling (`COLLECT`). The mean of each gyro axis becomes its bias, and the state changes to `READY`. Calibration fails if any sample on any axis exceeds ±171 LSB (about 3 °/s), or if consecutive samples are more than 20 ms apart. A failed run produces no bias estimate and does not retry automatically.

Resource use:

| Resource | Used | Total | Usage |
| --- | --- | --- | --- |
| Flash | 6128 bytes | 32768 bytes | 18.7% |
| SRAM (static data, excluding the stack) | 488 bytes | 2048 bytes | 23.8% |

#### 1.2 Hardware test results

All results below come from hardware logs. `S` lines contain raw six-axis samples, sequence numbers, timestamps, and validity flags. `B` lines contain corrected angular velocity, output by the firmware every 10 frames. `#K` lines record calibration state changes, and `#E` lines record communication errors. Sequence continuity and sample intervals were checked offline. Timestamps use the MCU's own 1 ms timebase, with no external time reference.

| Test | Procedure | Result | Log |
| --- | --- | --- | --- |
| T1: Startup | Record about 5 s after power-up | All 473 frames were valid, with consecutive sequence numbers 1–473 | [T1](sprint1/evidence/GaitSense_Team25_T1_20261113_101541.log) |
| T2: Continuous recording for 60 s | Record for 60 s after power-up | All 6138 frames were valid, with consecutive sequence numbers. The recording rate was 103.02 Hz (104 Hz nominal). Intervals were 9 / 10 / 11 ms, occurring 1804 / 4329 / 4 times. There were no intervals of 12 ms or longer, indicating no dropped samples | [T2](sprint1/evidence/GaitSense_Team25_T2_20261113_102534.log) |
| T3: Stationary calibration | Secure the module flat and send the calibration command | `SETTLE` → `COLLECT` → `READY`, with 517 samples in the collection window. Bias in Q8 format: 9409 / −7281 / −5085, equivalent to X +0.643, Y −0.498, Z −0.348 °/s. All 113 corrected records output after `READY` matched the firmware formula when recalculated offline | [T3_R1](sprint1/evidence/GaitSense_Team25_T3_R1_20261113_103445.log) |
| T4: Motion rejection | Move the module by hand during collection | Calibration failed with `GYRO_MOTION` when the X-axis reading reached 181 LSB (3.17 °/s). No bias was output, and all `B` lines were marked invalid | [T4_R1](sprint1/evidence/GaitSense_Team25_T4_R1_20261113_104520.log) |
| T5: Disconnection after `READY` | Disconnect and reconnect SDA three times after successful calibration | The interruptions lasted 1.2 s, 1.2 s, and 113 s. Each time, valid data resumed 1.2 s after the last error (1 s retry interval + 200 ms warm-up). Corrected values remained valid after recovery, with calibration ID 1 unchanged. Sequence numbers were consecutive throughout, and all 1212 valid `B` records matched the formula | [T5](sprint1/evidence/GaitSense_Team25_T5_20261113_104718.log) |
| T6: Disconnection during collection | Disconnect SDA during the collection window | After a 5.2 s interruption, the first recovered frame caused calibration to fail with `GAP`. There was no `READY` state or bias output | [T6_R2](sprint1/evidence/GaitSense_Team25_T6_R2_20261113_105909.log) |

#### 1.3 Before and after gyro-bias correction

![Stationary samples before and after bias correction, after READY in T3_R1](sprint1/assets/gyro_bias_T3_R1.png)

The plot uses 1130 stationary samples from T3_R1 after `READY`, covering about 11 s.

| Axis | Raw mean (°/s) | Corrected mean (°/s) |
| --- | --- | --- |
| X | +0.644 | +0.001 |
| Y | −0.500 | −0.002 |
| Z | −0.347 | +0.001 |

Raw values come from the `S` lines in the hardware log. The orange curve and corrected means above were **calculated offline using the firmware formula**. The firmware's own corrected values (`B` lines), output once every 10 frames, are shown as circles. All 113 records match the offline calculation. 

#### 1.4 Lower-leg enclosure CAD

Status: **design complete; not yet printed.**

![Enclosure overview: closed assembly and internal layout](sprint1/assets/cad_overview.png)

![Exploded view](sprint1/assets/cad_exploded.png)

- The main enclosure measures 104 × 96 × 62 mm, or 122 mm wide including the strap lugs.
- It accommodates the full ATmega328PB Xplained Mini board, an IMU mount, TFT, button panel, USB opening, two cable outlets with clamps, and strap lugs. The vibration motor has a separate mount.
- The design has seven printable parts.

CAD models and review PDFs are available in the [CAD folder](sprint1/CAD/enclosure_V2/). A [transparent isometric view](sprint1/assets/cad_transparent_iso.png) is also available.

### 2. Requirement verification status

#### HRS-02 IMU readings: communication and bench response verified

HRS-02 verification covers communication, known-axis motion tests, and signal checks before and after walking. This week, we verified communication and checked the six-axis response on the bench.

#### SRS-06 UART logging: format and continuity verified

SRS-06 requires timestamped records over UART in a documented tabular format, with no missing or malformed records during a five-minute test. This week, we verified the format and continuity at the raw-sample level.

### 3. Overall project status and known issues

The IMU firmware can continuously output six-axis data with sequence numbers and timestamps on the bench, perform stationary bias calibration, and recover automatically after disconnection. It is still a standalone build: FSR, TFT, vibration motor, and Flash functions have not been integrated, and the IMU has not been mounted on the leg. The enclosure remains a CAD design. The gait state machine will combine IMU data with FSR contact information to identify stance and swing. Mounting, axis mapping, walking data, and firmware integration are still needed.

Known issues and risks:

1. **I²C voltage margin has not been measured (HRS-05).** The MCU runs at 5 V, while the bus is pulled up to 3.3 V. The firmware disables the MCU's internal pull-ups to 5 V. Communication currently works, but the margin between the 3.3 V high level and the 5 V MCU's input threshold has not been measured. Level shifting may be needed.
2. **Calibration success while worn is unknown.** The threshold is about 3 °/s. T2 and the first T3 attempt showed that motion on a single axis could exceed this threshold when the module was propped at an angle without being secured. There is no data yet on whether calibration passes reliably while standing with the IMU strapped to the leg.
3. **The selected ranges have not been checked against walking data.** ±500 °/s and ±4 g are initial settings. Hand motion has already driven one gyro axis to full scale. Lower-leg angular velocity and impact acceleration during walking have not yet been measured to check whether these ranges are sufficient.

### 4. Plans for next week

First, measure I²C voltage levels and IMU service timing with an oscilloscope. This comes first because any required level shifting will affect the wiring and enclosure.

Second, temporarily mount the IMU on the lower leg and map the sensor axes to body axes. Photograph the mounting position and orientation, record three motions in known directions, and document how X/Y/Z correspond to forward/backward, left/right, and up/down, including signs.

Third, record standing, leg swings, and slow, normal, and fast walking while wearing the IMU. Save at least one complete log for each condition. Check calibration success while standing and report peak readings on each axis during walking to assess whether ±500 °/s and ±4 g are sufficient.

Fourth, agree on a shared timebase and frame interface with FSR, then combine both into one firmware build. The build should output IMU and FSR data using the same 1 ms timebase. Repeat the 60 s recording after integration, with no dropped IMU samples.

Fifth, implement the first gait state machine. Replay the walking logs from Step 3 offline to produce stance/swing transition events, then verify that live walking produces the same event types over UART.

In parallel, check the actual connector dimensions, then print and test-fit the enclosure.

## Sprint Review #2

### Last week's progress

### Current state of project

### Next week's plan

## MVP Demo

## Final Report

### 1. Video

### 2. Images

### 3. Results

#### 3.1 Software Requirements Specification (SRS) Results

| ID | Description | Validation Outcome |
| --- | --- | --- |

#### 3.2 Hardware Requirements Specification (HRS) Results

| ID | Description | Validation Outcome |
| --- | --- | --- |

### 4. Conclusion


## References

1. Wei, B., Ding, Z., Yi, C., Guo, H., Wang, Z., Zhu, J., and Jiang, F. (2021). [A Novel sEMG-Based Gait Phase-Kinematics-Coupled Predictor and Its Interaction With Exoskeletons](https://doi.org/10.3389/fnbot.2021.704226). *Frontiers in Neurorobotics, 15*, 704226. Figure 1, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
