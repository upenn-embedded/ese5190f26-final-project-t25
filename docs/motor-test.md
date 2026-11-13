# Motor test

Default: OFF, 60 cues/min, 100% duty, 150 ms pulse.

## Wiring

![Motor driver circuit](../hardware/electronics/motor/motor_driver.png)

Use PD3 / OC2B (J201-4), a 3.0-3.3 V motor supply, and common ground.

## Run

```sh
pio run -e motor_test
pio run -e motor_test -t upload
pio device monitor -e motor_test
```

Serial: **9600 baud, 8N1, Text/ASCII mode**.

| Command | Action |
| --- | --- |
| `1` / `2` / `3` | 60 / 90 / 120 cues/min |
| `s` / `x` | Start / stop |
| `+` / `-` | Duty +/-10 percentage points (0-100%) |
| `?` | Help and settings |
