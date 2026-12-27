# arduino-flash

Blinking the onboard `L` LED (`PB5` / `D13`) on an **ATmega328P** (Arduino Uno/Nano) in bare-metal C using raw register addresses—no Arduino core and no `<avr/io.h>`.

Built to see what actually sits underneath `pinMode()` / `digitalWrite()`, down to the disassembly and Intel HEX flashed onto the chip.

## Registers & Pin

| Register | Data Memory | I/O Address | Bit | Purpose |
| --- | --- | --- | --- | --- |
| `DDRB` | `0x24` | `0x04` | Bit 5 (`0x20`) | Pin direction (`1` = output, `0` = input) |
| `PORTB` | `0x25` | `0x05` | Bit 5 (`0x20`) | Output state (`1` = HIGH, `0` = LOW) |

* `*(volatile uint8_t *)0x24` casts a raw datasheet address to a pointer to an 8-bit hardware register.
* `volatile` appears twice: on the register pointers (so writes aren't dropped or reordered) and on the loop counter `i` (so `-Os` doesn't delete the empty delay loop).

## Code (`main.c`)

```c
// AI assisted code, reviewed and verified by the author.

#include <stdint.h>

// ATmega328P Port B register addresses (Data Memory space)
#define DDRB  (*(volatile uint8_t *)0x24)  // Pin direction (1 = output, 0 = input)
#define PORTB (*(volatile uint8_t *)0x25)  // Pin voltage   (1 = HIGH,   0 = LOW)

// Bit positions:  76543210  (bit 5 = PB5 = Arduino D13 onboard LED)
#define LED_ON   0b00100000  // PB5 = 1 (5V / ON)
#define LED_OFF  0b00000000  // PB5 = 0 (0V / OFF)

void wait(void) {
    // 'volatile' stops the compiler from deleting this empty loop
    for (volatile uint32_t i = 0; i < 200000UL; i++) {
        // Count up to waste time (~0.4 s at 16 MHz)
    }
}

int main(void) {
    // Set PB5 as an output
    DDRB = 0b00100000;

    // Blink forever
    while (1) {
        PORTB = LED_ON;   // LED on
        wait();

        PORTB = LED_OFF;  // LED off
        wait();
    }
}
```

## Build & Flash (Step-by-Step)

These commands use Windows PowerShell with `avr-gcc` 16.1.0 (`ZakKemble.avr-gcc`). On Linux/macOS, the `avr-*` and `avrdude` commands are identical—only installation and serial port names change.

**What you need:** An Arduino Uno or Nano (ATmega328P) and a data USB cable.

### 1. Install & verify the toolchain

```powershell
winget install --id ZakKemble.avr-gcc
```

Close and reopen PowerShell to refresh `PATH`, then confirm all five tools resolve:

```powershell
where.exe avr-gcc avr-objdump avr-objcopy avr-size avrdude
```

*(Ubuntu/Debian: `sudo apt install gcc-avr binutils-avr avr-libc avrdude`.)*

### 2. Clone the repo

```powershell
git clone [https://github.com/Buddhadeb-ss/arduino-flash.git](https://github.com/Buddhadeb-ss/arduino-flash.git)
cd arduino-flash
```

### 3. Compile `main.c` → `main.elf`

```powershell
avr-gcc -mmcu=atmega328p -Os -Wall -Wextra main.c -o main.elf
```

* `-mmcu=atmega328p` — target chip
* `-Os` — optimize for size
* `-Wall -Wextra` — enable extra warnings
* `-o main.elf` — output ELF binary (includes symbol info for inspection)

**Check:** Returns with no errors/warnings and creates `main.elf`.

### 4. (Optional) Check size & disassembly

```powershell
avr-size main.elf
avr-objdump -d main.elf
```

**Check:** `avr-size` reports `228` under `text` (`0` under `data` and `bss`).

### 5. Convert `main.elf` → `main.hex`

The Arduino bootloader expects Intel HEX rather than ELF:

```powershell
avr-objcopy -O ihex -R .eeprom main.elf main.hex
```

* `-O ihex` — output Intel HEX format
* `-R .eeprom` — strip EEPROM (flash program memory only)

**Check:** `dir main.hex` shows `664` bytes on disk (`228` bytes of actual flash data).

### 6. Find your Arduino's port

Run this **before** plugging in the board, then again **after**:

```powershell
[System.IO.Ports.SerialPort]::getportnames()
```

The new port that appears (for example, `COM6`) is your Arduino. *(On Linux, compare `ls /dev/ttyACM* /dev/ttyUSB*`.)*

### 7. Flash the board

Replace `COM6` with your port:

```powershell
avrdude -p atmega328p -c arduino -P COM6 -b 115200 -U flash:w:main.hex:i
```

* `-p atmega328p` — target chip
* `-c arduino` — Arduino serial bootloader protocol
* `-P COM6` — serial port
* `-b 115200` — baud rate
* `-U flash:w:main.hex:i` — write (`w`) Intel HEX (`i`) to `flash`

**Check:** `avrdude` finishes and the onboard **`L` LED** immediately starts blinking:

```text
Reading 228 bytes for flash from input file main.hex
Writing 228 bytes to flash
Writing | ################################################## | 100% 0.05 s
Reading | ################################################## | 100% 0.03 s
228 bytes of flash verified

Avrdude done.  Thank you.
```

**Troubleshooting**
* **Tool not recognized:** Close and reopen PowerShell after installing via WinGet.
* **Port busy / timeout:** Close Arduino IDE's Serial Monitor or any other app holding the port, and re-verify the port in Step 6.
* **Older Nano clone won't sync:** Try `-b 57600` instead of `-b 115200`.

## What Actually Ended Up on the Chip

### Flash Footprint (`avr-size main.elf`)

```text
   text    data     bss     dec     hex filename
    228       0       0     228      e4 main.elf
```

Only **96 bytes** come from `main.c`. The other **132 bytes** are C runtime startup/exit code linked automatically by `avr-gcc` (`crtatmega328p.o` / `avr-libc`):

| Section | Address Range | Size | Source | Purpose |
| --- | --- | --- | --- | --- |
| `<__vectors>` | `0x00–0x67` | 104 B | `avr-libc` | 26 interrupt vectors (`0x00` jumps to reset; rest jump to `<__bad_interrupt>`) |
| `<__ctors_end>` | `0x68–0x6b` | 4 B | `avr-libc` | Zeroes `r1` and clears `SREG` (`0x3f`) |
| `<__init_sp>` | `0x6c–0x73` | 8 B | `avr-libc` | Sets stack pointer to `0x08FF` (top of 2 KB SRAM) |
| `<__call_main>` | `0x74–0x7b` | 8 B | `avr-libc` | Calls `main()`, then jumps to `_exit` |
| `<__bad_interrupt>` | `0x7c–0x7f` | 4 B | `avr-libc` | Jumps back to `0x00` |
| `<wait>` | `0x80–0xcb` | 76 B | `main.c` | 32-bit `volatile` busy-wait up to `200000` (`0x00030D40`) |
| `<main>` | `0xcc–0xdf` | 20 B | `main.c` | Configures `DDRB`, toggles `PORTB` in a loop |
| `<_exit>` / `<__stop_program>` | `0xe0–0xe3` | 4 B | `avr-libc` | `cli` and infinite loop if `main()` ever returns |

### Disassembly Highlights (`avr-objdump -d main.elf`)

```asm
000000cc <main>:
  cc:   80 e2           ldi     r24, 0x20       ; 32
  ce:   84 b9           out     0x04, r24       ; DDRB  (0x24 - 0x20 = 0x04)
  d0:   c0 e2           ldi     r28, 0x20       ; 32

000000d2 <.L5>:
  d2:   c5 b9           out     0x05, r28       ; PORTB = 0x20 (ON)
  d4:   0e 94 40 00     call    0x80            ; wait()
  d8:   15 b8           out     0x05, r1        ; PORTB = 0x00 (OFF, reusing r1)
  da:   0e 94 40 00     call    0x80            ; wait()
  de:   f9 cf           rjmp    .-14            ; loop back to 0xd2
```

* **Data vs. I/O space:** `-Os` lowers `0x24`/`0x25` into `out 0x04`/`out 0x05` because AVR's `out` instruction addresses I/O space, offset by `-0x20` from Data Memory.
* **Zero-register reuse:** To turn the LED off, it reuses `r1` (cleared at boot via `eor r1, r1`) instead of loading `0`.
* **Wait loop check:** `.L2` compares `i` byte-by-byte against `0x40`, `0x0D`, `0x03`, `0x00`—little-endian `0x00030D40` (`200000`).

### Inside `main.hex` (Intel HEX)

`main.hex` holds 14 data lines of 16 bytes, 1 line of 4 bytes (`14 × 16 + 4 = 228` bytes), and an end-of-file record:

```text
:1000D000C0E2C5B90E94400015B80E944000F9CFA7
:0400E000F894FFCFC2
:00000001FF
```

Blink loop line breakdown: `:` (start) · `10` (16 bytes) · `00D0` (flash address) · `00` (data record) · `C0E2 C5B9 0E944000 15B8 0E944000 F9CF` (machine code from `0xd0`–`0xdf`) · `A7` (checksum).

## Key Takeaways

* **Pins are just memory addresses.**
  Functions like `pinMode()` and `digitalWrite()` feel like magic in Arduino, but underneath they are just reading and writing specific numbered spots inside the chip. Setting bit 5 at `0x24` (`DDRB`) tells the ATmega328P to make pin `PB5` an output, and writing to `0x25` (`PORTB`) literally switches the pin voltage between `5V` and `0V`.

* **Writing bare-metal C doesn't mean your code runs first.**
  Even though `main.c` didn't include `<avr/io.h>` or any Arduino libraries, `main.c` only accounts for **96 bytes** (`wait` + `main`) of the **228-byte** program. Behind the scenes, `avr-gcc` quietly linked in **132 bytes** of startup and safety code (`crtatmega328p.o`). When the chip powers on, it runs that hidden setup first—catching interrupts, zeroing the `r1` register, setting the stack pointer to `0x08FF` (the top of SRAM), and only then calling `main()`. To write truly everything from zero, you have to turn that off with `-nostartfiles` or `-nostdlib`.

* **The compiler translates your numbers into hardware shortcuts.**
  Reading `avr-objdump` next to the datasheet shows two clever tricks the `-Os` optimizer used:
  1. Even though `main.c` wrote to `0x24` and `0x25`, the assembly uses `out 0x04` and `out 0x05`. That's because the AVR `out` instruction works in a smaller, faster **I/O address space** that sits `0x20` lower than Data Memory (`0x24 - 0x20 = 0x04`, `0x25 - 0x20 = 0x05`).
  2. To turn the LED off, the compiler didn't waste an instruction loading `0` into a register—it reused `r1` (`out 0x05, r1`), because the startup code already cleared `r1` to `0` at boot with `eor r1, r1`.

* **`volatile` keeps the optimizer from breaking hardware code.**
  With `-Os`, the compiler tries to shrink your code by removing anything that looks pointless. On `DDRB` and `PORTB`, `volatile` warns the compiler that those addresses are wired to physical pins—not normal RAM—so every write must stay exactly where you put it. On the loop counter `i` inside `wait()`, `volatile` forces the chip to actually count up to `200000`; without it, the compiler would see an empty loop that does nothing useful and delete the whole delay, leaving the LED blinking too fast for your eyes to see.

* **The `.hex` file is just plain-text wrapping around your machine code.**
  `main.hex` takes **664 bytes** on disk, even though the program is only **228 bytes** inside the chip. That extra size is just formatting: each line is readable hex text containing a byte count, a flash address (like `0x00D0`), the exact instruction bytes from `avr-objdump`, and a checksum byte so `avrdude` can spot corrupted data while uploading. Stripping that wrapper leaves the 14 lines of 16 bytes plus 1 line of 4 bytes (`14 × 16 + 4 = 228`), matching `avr-size` byte for byte.

## Roadmap

- [x] Bare-metal C blink (`DDRB` / `PORTB`) with disassembly & Intel HEX breakdown
- [ ] Bare-metal Rust edition driving the same `0x24` / `0x25` registers (size & disassembly comparison vs. C)
- [ ] Optional C experiments: `PINB` (`0x23`) toggle shortcut, hardware timer delay, custom `-nostartfiles` startup code
