# arduino-flash

Blinking the onboard `L` LED (`D13` / `PB5`) on an **Arduino Uno or Nano** (ATmega328P) in **plain C**, **bare-metal Rust**, and a **Blood** package that emits the smallest possible image—no Arduino IDE, no libraries, no `<avr/io.h>`, and zero external crates. Just two memory addresses from the datasheet (`0x24` and `0x25`) and a side-by-side comparison of the compiled binaries.

> **Blood has no AVR backend yet.** As of v0.0.28, `blood build` only targets 64-bit operating systems and wasm32, so Blood cannot compile directly to the ATmega328P. The `blood/` package is a tiny AVR assembler *written in Blood*: it encodes the 12 instructions itself and writes `blink.hex`, which `avrdude` flashes like any other image. See [step 5 under Commands](#5-build--flash-blood-24-b).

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
├── blood/
│   ├── main.blood          (the blink as a tiny AVR assembler in Blood)
│   └── package.blood       (Blood package settings)
├── blog/
│   └── blinking-an-led-in-blood.md  (write-up: what worked, what didn't, next steps)
├── blink.gif               (demo of the blinking LED)
├── .gitignore              (keeps generated build files out of Git)
└── README.md               (this guide)
```

## C vs. Rust vs. Blood at a Glance

| What's compared | C | Rust | Blood (emitted image) |
| --- | --- | --- | --- |
| Final size on the chip | 228 bytes | 206 bytes (**22 bytes smaller**) | **24 bytes** (12 instructions) |
| RAM used while running | 0 bytes | 0 bytes | 0 bytes |
| Extra startup code added automatically | 132 bytes (interrupt list, stack setup, exit code) | 112 bytes (interrupt list and basic reset step) | **0 bytes** (starts at the reset vector, no runtime) |
| Our actual blink code | 96 bytes | 94 bytes | 24 bytes (everything, delay loops included) |
| Setting the LED pin as an output | Writes the whole pin register (4 bytes) | Flips just the LED pin bit in one step (2 bytes) | `sbi DDRB, 5` (2 bytes, one instruction) |
| Turning the LED on and off | Switches directly between ON and OFF | Checks the pin state, flips it, and writes it back | `sbi PINB, 5` — writing 1 to PINB5 toggles PORTB5 in hardware (2 bytes) |
| Pause between flips | About 0.45 seconds | About 0.40 seconds | 404 ms (6,462,823 cycles at 16 MHz) |

> **How the Blood column is different:** Blood 0.0.28 cannot compile to AVR, so the Blood numbers are not compiler output from Blood source. `blood/main.blood` holds the blink as an AVR assembly listing plus instruction encoders, and running it writes `blink.hex`. GNU `as` + `ld` (`avr-gcc -mmcu=atmega328p -nostdlib -nostartfiles`) assemble the same listing to the same 24 bytes, and `blink.hex` matches them byte for byte. The C and Rust sizes include the startup code their toolchains link in; the Blood-emitted image has none.
>
> **Verified on real hardware:** the 24-byte image was flashed to an ATmega328P board (USB-SERIAL CH340 on `COM6`) and read back from flash byte-for-byte identical; the onboard LED blinks at ~0.4 s per toggle. Full write-up: [blog/blinking-an-led-in-blood.md](blog/blinking-an-led-in-blood.md).
>
> **Upstream request:** a real AVR target for Blood is tracked in [anomalyco/blood#13508](https://github.com/anomalyco/blood/issues/13508).

## Commands

You'll need an Arduino Uno or Nano (ATmega328P) and a USB data cable. Replace `COM6` with your port *(try `-b 57600` for older Nano clones)*.

### 1. Install `avr-gcc` and clone the repo
On Windows (PowerShell):
```powershell
winget install --id ZakKemble.avr-gcc
```
*(Close and reopen PowerShell after installing. On Ubuntu/Debian: `sudo apt install gcc-avr binutils-avr avr-libc avrdude`.)*

```powershell
git clone https://github.com/Buddhadeb-ss/arduino-flash.git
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

### 5. Build & flash Blood (`24 B`)
Blood v0.0.28 has no AVR target, so the `blood/` package is a small AVR assembler written in Blood that emits the blink itself. Blood runs on Linux, macOS or WSL2 and needs Clang 16+ (see the [Blood install guide](https://blood-lang.org)):
```sh
# in WSL2, Linux or macOS, from your clone's blood/ folder
curl -fsSL https://blood-lang.org/install.sh | sh
export PATH="$HOME/.blood/bin:$PATH"

cd arduino-flash/blood
blood test    # checks every instruction encoding, the 24 bytes and the Intel HEX records
blood run     # writes blink.hex: 24 bytes, 404 ms per toggle at 16 MHz
```
Flash the generated `blood/blink.hex` with the same `avrdude` command as above:
```powershell
avrdude -p atmega328p -c arduino -P COM6 -b 115200 -U flash:w:blood\blink.hex:i
```
*(From WSL2 or Linux, `blink.hex` sits in `blood/`; use `-U flash:w:blink.hex:i` there. For a standalone generator, `blood build blood.main -o blink` builds `./blink`, which writes `blink.hex` into the current folder.)*

What the real hardware run showed:
```text
avrdude: Reading 24 bytes for flash from input file blood\blink.hex
avrdude: Writing 24 bytes to flash
Writing | ################################################## | 100% 0.03s
Reading | ################################################## | 100% 0.01s
avrdude: 24 bytes of flash verified
```
Reading the chip's flash back (`avrdude ... -U flash:r:board.hex:i`) confirmed that addresses `0x0000`–`0x0017` hold exactly `25 9A 1D 9A 21 E2 1F EF 0F EF 0A 95 F1 F7 1A 95 D9 F7 2A 95 C1 F7 F5 CF`. Only those 24 bytes get written, so the rest of the flash still holds whichever sketch was there before — harmless, because the blink sits at the reset vector and loops forever without reading anything else. A full chip erase over ISP clears the leftovers if you want a truly empty part.

### 6. Inspect sizes and disassembly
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
* The Blood-emitted image uses the I/O-space addresses of the same registers, which `sbi` reaches directly: `0x04` (`DDRB`) and `0x03` (`PINB`). Writing `1` to `PINB5` makes the hardware toggle `PORTB5`, so one 2-byte instruction flips the LED.
* It starts at the reset vector (`0x0000`) with no startup code or runtime; interrupts stay disabled after reset. Three nested countdown loops (`r18 = 33`, `r17 = 255`, `r16 = 255`) busy-wait **6,462,823 cycles** per toggle — **0.4039 s** at 16 MHz.
* The 24 bytes decode to the listing in `blood/main.blood` and match what GNU `as` + `ld` produce for that listing byte for byte. `blood test` pins down every encoder, the full 24 bytes and the Intel HEX checksums.
* On hardware the image was written over the Arduino bootloader (`avrdude -c arduino`, 115200 baud), read back from flash, and matched byte for byte; the LED toggles every **~0.40 s**. The rest of the flash still contains the previous sketch, which the blink never touches.

## How Everything Connects (C vs. Rust vs. Blood)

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

    subgraph B_Side["Blood Path (no AVR backend yet)"]
        direction TB
        B1["<b>1. The Blink as AVR Assembly</b><br/>blood/main.blood<br/>A tiny AVR assembler written in Blood:<br/>12 instructions + encoders, no runtime"]
        B2["<b>2. Verify with Blood</b><br/>blood test checks the encodings,<br/>the 24 bytes and the HEX checksum"]
        B3["<b>3. Blood Writes the Image</b><br/>12 instructions → 24 bytes<br/>blink.hex (Intel HEX)<br/>Starts at reset vector, no startup code"]
        B1 --> B2 --> B3
    end

    subgraph Shared["Upload and Run on the Arduino"]
        direction TB
        H1["<b>6. Upload over USB</b><br/>avrdude sends the .hex file over USB<br/>and writes it into the chip's memory"]
        H2["<b>7. Runs on the ATmega328P</b><br/>Power-on reset sets up the memory stack automatically<br/>(that is why Rust works without extra stack setup)<br/>Turns pin 13 into an output and flips it ON and OFF forever"]
        H1 --> H2
    end

    C5 --> H1
    R5 --> H1
    B3 --> H1
```
