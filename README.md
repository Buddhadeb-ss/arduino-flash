# arduino-flash

Blinking the onboard `L` LED (`D13` / `PB5`) on an **Arduino Uno or Nano** (ATmega328P) in both **plain C** and **bare-metal Rust**—no Arduino IDE, no libraries, no `<avr/io.h>`, and zero external crates. Just two memory addresses from the datasheet (`0x24` and `0x25`) and a side-by-side comparison of the compiled binaries.

![Arduino blinking onboard L LED](blink.gif)

## Project Structure

```text
arduino-flash/
├── c/
│   └── main.c              (the C blink program)
├── rust/
│   ├── .cargo/
│   │   └── config.toml     (tells Rust which chip to build for)
│   ├── Cargo.toml          (project settings and size optimization)
│   └── src/
│       └── main.rs         (the Rust blink program)
├── blink.gif               (demo of the blinking LED)
├── .gitignore              (keeps generated build files out of Git)
└── README.md               (this guide)
```

## C vs. Rust at a Glance

| What's compared | C | Rust |
| --- | --- | --- |
| Final size on the chip | 228 bytes | 206 bytes (**22 bytes smaller**) |
| RAM used while running | 0 bytes | 0 bytes |
| Extra startup code added automatically | 132 bytes (interrupt list, stack setup, exit code) | 112 bytes (interrupt list and basic reset step) |
| Our actual blink code | 96 bytes | 94 bytes |
| Setting the LED pin as an output | Writes the whole pin register (4 bytes) | Flips just the LED pin bit in one step (2 bytes) |
| Turning the LED on and off | Switches directly between ON and OFF | Checks the pin state, flips it, and writes it back |
| Pause between flips | About 0.45 seconds | About 0.40 seconds |

## Commands

You'll need an Arduino Uno or Nano (ATmega328P) and a USB data cable. Replace `COM6` with your port *(try `-b 57600` for older Nano clones)*.

### 1. Install `avr-gcc` and clone the repo
On Windows (PowerShell):
```powershell
winget install --id ZakKemble.avr-gcc
```
*(Close and reopen PowerShell after installing. On Ubuntu/Debian: `sudo apt install gcc-avr binutils-avr avr-libc avrdude`.)*

```powershell
git clone [https://github.com/Buddhadeb-ss/arduino-flash.git](https://github.com/Buddhadeb-ss/arduino-flash.git)
cd arduino-flash
```

### 2. Find your board's port
Run before and after plugging in the Arduino—the new port is your board:
```powershell
[System.IO.Ports.SerialPort]::getportnames()
```
*(On Linux, compare `ls /dev/ttyACM* /dev/ttyUSB*`.)*

### 3. Build & flash C (`228 B`)
```powershell
cd c
avr-gcc -mmcu=atmega328p -Os -Wall -Wextra main.c -o main.elf
avr-objcopy -O ihex -R .eeprom main.elf main.hex
avrdude -p atmega328p -c arduino -P COM6 -b 115200 -U flash:w:main.hex:i
```

### 4. Build & flash Rust (`206 B`)
On Windows without Visual Studio Build Tools, use the `gnu` nightly toolchain so `compiler_builtins`'s host build script doesn't require `link.exe` *(on Linux/macOS, substitute `nightly`)*:
```powershell
rustup toolchain install nightly-x86_64-pc-windows-gnu
rustup component add rust-src --toolchain nightly-x86_64-pc-windows-gnu

cd ..\rust
rustup override set nightly-x86_64-pc-windows-gnu
cargo build --release
avr-objcopy -O ihex -R .eeprom target\avr-none\release\rust.elf target\avr-none\release\rust.hex
avrdude -p atmega328p -c arduino -P COM6 -b 115200 -U flash:w:target\avr-none\release\rust.hex:i
```

### 5. Inspect sizes and disassembly
From the repo root *(upstream `avr-size` in `avr-gcc 16.1.0` does not support `-C` / `--mcu`)*:
```powershell
avr-size c\main.elf rust\target\avr-none\release\rust.elf
avr-objdump -d c\main.elf
avr-objdump -d rust\target\avr-none\release\rust.elf
```

## How It Works

* `0x24` (`DDRB`) sets pin `PB5` (bit 5) as an output.
* `0x25` (`PORTB`) switches that pin between `5V` (ON) and `0V` (OFF).
* `volatile` (C) and `core::ptr::{read_volatile, write_volatile}` (Rust) stop the compiler from optimizing away hardware writes and the empty delay loop.
