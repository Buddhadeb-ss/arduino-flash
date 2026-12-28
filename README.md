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

## How Everything Connects (C vs. Rust)

```mermaid
flowchart TB
    subgraph C_Side["C Path"]
        direction TB
        C1["<b>1. Your Code</b><br/>c/main.c<br/>Sets pin 13 as an output and blinks it<br/>No config files or extra libraries"]
        C2["<b>2. Translate to Chip Instructions</b><br/>avr-gcc compiles main.c<br/>Keeps the pause loop as a separate step"]
        C3["<b>3. Add Automatic Setup</b><br/>Adds 132 bytes of standard startup code<br/>(interrupt list, memory stack setup, exit stop)"]
        C4["<b>4. Finished C Program</b><br/>main.elf — 228 bytes total<br/>132 bytes setup + 96 bytes blink code<br/>Uses 0 bytes of RAM"]
        C5["<b>5. Pack for Upload</b><br/>avr-objcopy wraps the program into main.hex<br/>(adds memory addresses and error checks)"]
        C1 --> C2 --> C3 --> C4 --> C5
    end

    subgraph R_Side["Rust Path"]
        direction TB
        R1["<b>1. Your Code and Settings</b><br/>rust/src/main.rs (no standard library)<br/>Cargo.toml and config.toml choose the chip<br/>and tell Rust to keep the program tiny"]
        R2["<b>2. Translate to Chip Instructions</b><br/>cargo build --release builds Rust's tiny core<br/>Merges the pause loop right inside main"]
        R3["<b>3. Add Setup and Trim Unused Code</b><br/>Adds 112 bytes of basic startup code<br/>(interrupt list and reset step only)<br/>No memory stack setup or exit stop added"]
        RTrap["<b>Why the .init9 tag matters</b><br/>Without it, cleanup thinks main is unused<br/>and deletes it — leaving 112 bytes that<br/>just restart the board forever"]
        R4["<b>4. Finished Rust Program</b><br/>rust.elf — 206 bytes total<br/>112 bytes setup + 94 bytes blink code<br/>Uses 0 bytes of RAM"]
        R5["<b>5. Pack for Upload</b><br/>avr-objcopy wraps the program into rust.hex<br/>(adds memory addresses and error checks)"]
        R1 --> R2 --> R3 --> R4 --> R5
        R3 -. "without .init9" .-> RTrap
    end

    subgraph Shared["Upload and Run on the Arduino"]
        direction TB
        H1["<b>6. Upload over USB</b><br/>avrdude sends either .hex file over USB<br/>and writes it into the chip's memory"]
        H2["<b>7. Runs on the ATmega328P</b><br/>Power-on reset sets up the memory stack automatically<br/>(that is why Rust works without extra stack setup)<br/>Turns pin 13 into an output and flips it ON and OFF forever"]
        H1 --> H2
    end

    C5 --> H1
    R5 --> H1
```
