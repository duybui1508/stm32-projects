# STM32 Projects — Bluetooth RC Car and Peripheral Exercises

STM32F103C8T6 (Blue Pill) projects written in C with STM32CubeMX / HAL and STM32CubeIDE, simulated in Proteus before building the hardware.

## Main project: Bluetooth RC Car — `learn/STM32_RC_Car`

A 2WD car driven from a phone. A joystick web page ([rc_joystick](https://github.com/duybui1508/rc_joystick), Web Bluetooth) sends commands over BLE to a BT05 module, and the STM32 drives two DC motors through an L298N.

**Features**
- Proportional speed and steering: command `J<left>,<right>` sets each wheel from -100 to 100 %, applied as PWM on TIM3 (ENA/ENB).
- Fail-safe: the car stops if no joystick command arrives for 0.5 s.
- Horn: 1 kHz PWM buzzer on TIM4, switched off automatically after 2 s without a refresh.
- Headlight with 3 modes (auto / on / off). Auto mode reads a photoresistor on ADC1 every 100 ms with hysteresis (on below 800, off above 1100) so the light does not flicker.
- Status messages sent back to the phone over UART.

| Command | Action |
| --- | --- |
| `J<l>,<r>` | Set left and right wheel speed (%) |
| `S` | Stop |
| `C` / `X` | Horn on / off |
| `D` | Cycle headlight mode |

**Hardware:** STM32F103C8T6, L298N, BT05 (BLE, UART2 9600 baud), 2 TT gear motors, buzzer, photoresistor, LED, 2×18650 cells.

**Proteus simulation:** `Car_project.pdsprj`

## Exercises — `learn/`

| Folder | What it does |
| --- | --- |
| `adc` | Reads 5 push buttons on one ADC pin through a resistor ladder and shows the button number on a 7-segment LED |
| `i2c` | Reads a DS1621 temperature sensor over I2C and prints it on a 16×2 HD44780 LCD (Proteus: `learn/i2c.pdsprj`) |

## Build

Each project keeps its CubeMX configuration (`.ioc`), user code (`Core/`) and linker script. Open the `.ioc` in STM32CubeIDE (File → New → STM32 Project from an Existing STM32CubeMX Configuration File), let it generate the HAL `Drivers/`, then build.
