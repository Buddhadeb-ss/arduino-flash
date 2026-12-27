# arduino-flash

Blinking the onboard `L` LED (`D13` / `PB5`) on an **Arduino Uno or Nano** in plain C—no Arduino IDE, no libraries, and no `<avr/io.h>`. Just two memory addresses from the datasheet and ~30 lines of code.

![Arduino blinking onboard L LED](blink.gif)

## Try It in 4 Steps

You'll need an Arduino Uno or Nano (ATmega328P) and a USB data cable.

### 1. Install the tools
On Windows (PowerShell):
```powershell
winget install --id ZakKemble.avr-gcc
```
Close and reopen PowerShell after installing. *(On Ubuntu/Debian: `sudo apt install gcc-avr binutils-avr avr-libc avrdude`.)*

### 2. Grab the code and build it
```powershell
git clone [https://github.com/Buddhadeb-ss/arduino-flash.git](https://github.com/Buddhadeb-ss/arduino-flash.git)
cd arduino-flash

avr-gcc -mmcu=atmega328p -Os -Wall -Wextra main.c -o main.elf
avr-objcopy -O ihex -R .eeprom main.elf main.hex
```

### 3. Find your board's port
Run this before plugging in your Arduino, then once more after plugging it in—the **new** port that appears (like `COM6`) is your board:
```powershell
[System.IO.Ports.SerialPort]::getportnames()
```
*(On Linux, compare `ls /dev/ttyACM* /dev/ttyUSB*`.)*

### 4. Flash it
Replace `COM6` with your port:
```powershell
avrdude -p atmega328p -c arduino -P COM6 -b 115200 -U flash:w:main.hex:i
```
Done—the onboard **`L` LED** should start blinking right away.

*(Stuck? Close Arduino IDE's Serial Monitor if the port is busy, or try `-b 57600` for older Nano clones.)*

## How It Works

* `0x24` (`DDRB`) sets pin `PB5` (bit 5) as an output.
* `0x25` (`PORTB`) switches that pin between `5V` (ON) and `0V` (OFF).
* `volatile` stops the compiler from optimizing away our hardware writes and empty delay loop.

## The Code (`main.c`)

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

## 3 Cool Things Inside the Build

Run `avr-size main.elf` and `avr-objdump -d main.elf` if you want to peek under the hood:

* **228 bytes total — and more than half isn't mine.** Only **96 bytes** come from `main.c`. Even without any libraries, `avr-gcc` quietly adds **132 bytes** of startup code (`crtatmega328p.o`) to set up the stack and interrupts before calling `main()`.
* **The compiler takes clever shortcuts.** It turns `0x24`/`0x25` into `out 0x04`/`out 0x05` (the faster I/O address range sits `0x20` lower), and reuses the always-zero `r1` register to switch the LED off.
* **`.hex` is just text wrapping.** `main.hex` is 664 bytes on disk, holding the same 228 bytes of machine code plus flash addresses and checksums for `avrdude`.

## What's Next

- [x] Bare-metal C blink (`DDRB` / `PORTB`)
- [ ] Same blink in bare-metal Rust (side-by-side size & assembly comparison)
- [ ] Optional C tweaks: `PINB` (`0x23`) toggle shortcut, hardware timer, custom `-nostartfiles` startup code
