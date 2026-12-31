# Blinking an LED in Blood: 24 bytes on an ATmega328P

*How a repo that started with C and Rust ended up with a third blink — emitted by a Blood program that assembles the firmware itself.*

**December 31, 2026**

---

## Read this first: the 60-second version

**Conclusion:** the blink works and it is tiny. A Blood package emits a **24-byte** ATmega328P image that **matches GNU `as` + `ld` byte for byte** and **blinks on a real board** (~0.40 s per toggle). **The catch:** Blood v0.0.28 has no AVR backend, so those 24 bytes come from an AVR assembler *written in Blood* — not from Blood's compiler.

| If you're asking... | Short answer |
| --- | --- |
| Did someone already do AVR in Blood? | No. Checked upstream issues/PRs, ~1,200 forks, and GitHub search. |
| Can Blood compile for the ATmega328P yet? | No. Only 64-bit OS targets and wasm32; no bare-metal AVR, no `volatile`. |
| What's in the repo? | `blood/main.blood`: 12 AVR instructions, 5 instruction encoders, an Intel HEX writer, and 7 passing tests. |
| Does the output match a real assembler? | Yes. 24 bytes, identical to `avr-as` + `ld`; `avr-objdump` decodes it to the same listing. |
| Does it run on hardware? | Yes. Flashed over `COM6`, flash read back, exact match, LED blinks at ~0.40 s per toggle. |
| How big is it vs. C and Rust? | C 228 B, Rust 206 B, this image **24 B**. Most of the gap is startup code (132 / 112 / 0 B) plus hand-written assembly — not an apples-to-apples compiler comparison. |

**What worked:** Blood as a host build tool; the five instruction encoders; relative branch offsets; Intel HEX checksums; byte-identical output against GNU binutils; real-hardware flash and readback.

**What didn't:** Blood has no AVR backend; Blood failed to link on Windows without MSVC libraries (worked around with WSL); `hex_str` returned lowercase hex (fixed with `.Upper`); unlinked `.o` files showed placeholder branches; flashing left the old sketch in flash after the first 24 bytes (harmless).

**Best next step:** a real AVR backend for Blood — an `avr-unknown-unknown` target built on LLVM's existing AVR backend. **Tracked upstream:** filed as [anomalyco/blood#13508](https://github.com/anomalyco/blood/issues/13508). Smaller follow-ups: grow this package into a reusable assembler, and compare against hand-written `avr-as` and custom-startup C/Rust for a fair size breakdown.

**Read on** for the full story with code and dead ends. Or jump straight to [What worked](#what-worked), [What didn't](#what-didnt), or [What could come next](#what-could-come-next).

---

## The repo before this

[`arduino-flash`](https://github.com/Buddhadeb-ss/arduino-flash) is a small study in "how small can a blink get?" on an Arduino Uno / Nano (ATmega328P):

| | C | Bare-metal Rust |
| --- | --- | --- |
| Total flash | 228 bytes | 206 bytes |
| Startup code linked in | 132 bytes | 112 bytes |
| The blink itself | 96 bytes | 94 bytes |
| Delay per flip | ~0.45 s | ~0.40 s |

Both programs talk to the same two registers from the datasheet:

- `0x24` (`DDRB`) — set `PB5` as an output.
- `0x25` (`PORTB`) — drive `PB5` high or low.

C uses `volatile` writes and an empty delay loop; Rust uses `no_std`, `read_volatile` / `write_volatile`, and `#[link_section = ".init9"]` so the linker keeps `main` and places it after the runtime's reset step.

The natural next question was: **what does the same thing look like in Blood?**

Blood is Anomaly's systems language ([`anomalyco/blood`](https://github.com/anomalyco/blood), MIT, v0.0.28 at the time of writing). It is deliberately low-level and explicit — no hidden runtime magic — which makes it an interesting candidate for bare-metal code.

## First: did anyone already do this?

Before writing anything, I checked whether someone already had an AVR backend or bare-metal AVR examples in Blood:

- **Issues and PRs** in `anomalyco/blood` for AVR, ATmega, ATtiny, Arduino and `avr-gcc`: nothing. The related bare-metal work upstream is for other architectures — x86_64 (`#2225`), RISC-V 32 (`#4598`), Cortex-M (`#12207`), ESP32/ESP8266 Xtensa (`#3561`, `#12012`), MIPS32 (`#12551`), and freestanding targets in general (`#3502`).
- **Forks:** I scanned all ~1,200 forks. The interesting ones are `mel0k1/bleed` (freestanding native x86_64/arm64, no libc), `ajokela/blood-z80` (Z80), `jasontally/blood` (ESP32-S3) and `youngBano/blood-mips32` (MIPS32). None touch AVR.
- **Global GitHub search** for Blood + AVR: zero results.

So the field was empty. That's good news for originality, and bad news for how much support I could expect from the toolchain.

## The obstacle: Blood does not speak AVR

Blood 0.0.28 targets 64-bit operating systems (Linux, macOS, Windows, BSDs) and `wasm32`. There is no 8-bit backend, no AVR machine profile, no bare-metal AVR mode, no `volatile` in the language, and no `avr` string anywhere in the target list.

That means "write a blink in Blood and run `blood build`" is simply not possible today. There were two honest options:

1. **Stop and write about the gap.** Useful, but not a blinking LED.
2. **Use Blood for what it can do today:** write a program in Blood that *produces* the AVR firmware, and be completely transparent that this is a Blood-written assembler/emitter, not Blood compiler output.

I picked option 2. The `blood/` directory in the repo is a small Blood package that holds the blink as an AVR assembly listing, encodes every AVR instruction itself, resolves branch offsets, and writes `blink.hex` — an Intel HEX image that `avrdude` flashes just like GCC's or Rust's output.

## What the hardware actually needs

The AVR reset vector is at address `0x0000`. Our program starts there directly: **no vector table, no startup code, no runtime, interrupts stay disabled after reset**. That alone puts a floor on how small the image can be, and explains most of the size gap:

- C's 228 bytes include 132 bytes of compiler-provided startup (interrupt vectors, stack setup, exit handling).
- Rust's 206 bytes include 112 bytes (vector table plus a basic reset step).
- The hand-written AVR program just starts doing its thing at word 0.

That is a real distinction, but it's not a fair "compiler quality" comparison: C or Rust could also drop their startup with a hand-written `crt0` and a linker script. Keep that in mind when reading the size table.

### The 12-instruction blink

The listing is 12 AVR instructions = 24 bytes:

| Word | Bytes | Instruction | What it does |
| --- | --- | --- | --- |
| 0 | `25 9A` | `sbi DDRB, 5` | `PB5` (D13) as an output |
| 1 | `1D 9A` | `loop: sbi PINB, 5` | write 1 to `PINB5` → hardware toggles `PORTB5` (the LED) |
| 2 | `21 E2` | `ldi r18, 33` | outer delay count |
| 3 | `1F EF` | `outer: ldi r17, 255` | |
| 4 | `0F EF` | `mid: ldi r16, 255` | |
| 5 | `0A 95` | `inner: dec r16` | |
| 6 | `F1 F7` | `brne inner` | |
| 7 | `1A 95` | `dec r17` | |
| 8 | `D9 F7` | `brne mid` | |
| 9 | `2A 95` | `dec r18` | |
| 10 | `C1 F7` | `brne outer` | |
| 11 | `F5 CF` | `rjmp loop` | |

Two details make it small:

- **`sbi PINB, 5` toggles the LED in one instruction.** On AVR, writing a 1 to a bit in `PINx` flips the corresponding `PORTx` bit. The C and Rust versions read the output register, flip a bit in software, and write it back; here the hardware does it for us.
- **The registers are in I/O space.** `DDRB` and `PINB` are at I/O addresses `0x04` and `0x03`, reachable directly by `sbi`; the data-memory addresses C and Rust use (`0x24`, `0x23`) need a different sequence.

The delay is three nested countdown loops: 33 × 255 × 255 decrements with branch overhead. Counted exactly, that's **6,462,823 CPU cycles per toggle** — **0.4039 s at 16 MHz**, or ~404 ms. (Full on-off cycle is about 0.8 s.)

## Making Blood emit it

The Blood package (`blood/main.blood`) does five things:

1. **Encodes each instruction** from its bit layout:

   ```text
   sbi  = 0x9A00 | (io << 3) | bit
   ldi  = 0xE000 | ((k & 0xF0) << 4) | ((reg - 16) << 4) | (k & 0x0F)
   dec  = 0x940A | (reg << 4)
   brne = 0xF401 | ((offset & 0x7F) << 3)
   rjmp = 0xC000 | (offset & 0xFFF)
   ```

2. **Resolves branch offsets** the AVR way: relative to the *next* instruction, in 16-bit words. `brne inner` from word 6 to word 5 is offset −2; `rjmp loop` from word 11 to word 1 is offset −11. Negative offsets use wrapping arithmetic and are masked to the instruction's immediate field.
3. **Packs words little-endian** (low byte first) into the 24-byte flash image.
4. **Writes Intel HEX:** 16-byte data records, an 8-byte tail record, and the standard `:00000001FF` end-of-file record. Each record ends with a checksum: the two's complement of the sum of its bytes.
5. **Tests itself.** Seven `test` blocks cover every encoder, the exact 24 bytes, the HEX records/checksum and the cycle count.

A small Blood detail worth remembering: `std.enc.hex_str` emits **lowercase** hex, which made my first test run fail against the uppercase reference records. The fix was one call: `std.enc.hex_str_in(rec, .Upper)`. After that:

```text
$ blood check
ok: check
$ blood test
ok listed=0 picked=7 executed=1 passed=7 failed=0 skipped=0 refused=0 cached=6
```

`blood run` writes `blood/blink.hex`:

```text
:10000000259A1D9A21E21FEF0FEF0A95F1F71A9535
:08001000D9F72A95C1F7F5CFDD
:00000001FF
```

That's 84 bytes of ASCII HEX, encoding a 24-byte binary image.

## Verifying it before it touches a chip

Three independent checks:

1. **GNU `as` + `ld` comparison.** I assembled the same listing with `avr-gcc -mmcu=atmega328p -nostdlib -nostartfiles -Wl,-Ttext=0x0` and compared the raw `.text` bytes. Identical to Blood's output:

   ```text
   25 9A 1D 9A 21 E2 1F EF 0F EF 0A 95 F1 F7 1A 95 D9 F7 2A 95 C1 F7 F5 CF
   ```

   One gotcha along the way: compiling the `.S` file only to an object (`avr-gcc -c`) leaves branch relocations unresolved, so `objdump` shows placeholder encodings (`01 F4`, `00 C0`). Only after linking do they resolve to `F7F1`, `F7D9`, `F7C1`, `CFF5` — the values the Blood tests assert.

2. **Disassembly check.** `avr-objcopy` converted the Blood HEX to a binary; `avr-objdump -D -b binary -m avr` decoded it back to the exact 12-instruction listing above.

3. **Cycle simulation.** A small instruction-level simulation of the blink counted **6,462,823** cycles between consecutive `sbi PINB, 5` toggles, matching the formula in `cycles_per_toggle()`. At 16 MHz that's 403.9 ms.

## Flashing it to a real board

When the board was plugged in, it showed up as `COM6`, `USB-SERIAL CH340` — the usual USB-serial chip on Uno/Nano clones. (`COM4` and `COM5` were Bluetooth ports.) I flashed from Windows with:

```powershell
avrdude -p atmega328p -c arduino -P COM6 -b 115200 -U flash:w:blood\blink.hex:i
```

```text
avrdude: Reading 24 bytes for flash from input file blood\blink.hex
avrdude: Writing 24 bytes to flash
Writing | ################################################## | 100% 0.03s
Reading | ################################################## | 100% 0.01s
avrdude: 24 bytes of flash verified
```

Then I read the flash back off the chip and compared it with what Blood had generated:

```text
bank0..23 on chip : 25-9A-1D-9A-21-E2-1F-EF-0F-EF-0A-95-F1-F7-1A-95-D9-F7-2A-95-C1-F7-F5-CF
Blood blink.hex   : 25-9A-1D-9A-21-E2-1F-EF-0F-EF-0A-95-F1-F7-1A-95-D9-F7-2A-95-C1-F7-F5-CF
exact match       : True
```

The board's LED blinks at roughly 0.4 s per toggle.

One honest detail from the readback: only the first 24 bytes were programmed, so the rest of the flash (from `0x0020` upward) still holds the sketch that was on the board before — the old interrupt-jump table, some code and string tables. It has no effect: the CPU starts at `0x0000`, our code never jumps outside the first 12 words, and the final `rjmp` keeps it in the loop forever. A full chip erase over ISP would clear the leftovers, but it isn't needed for correctness.

## What worked

- **Blood as a host tool.** `blood check`, `blood test` and `blood run` worked smoothly in WSL2 (Ubuntu 24.04, Clang 18), and `blood build blood.main -o blink` produced a standalone generator too.
- **Hand encoding AVR instructions.** Five tiny formulas plus a relative-offset helper were enough for the whole program.
- **Cross-checking against GNU binutils.** Byte-for-byte equality with `avr-as`/`ld`, and `avr-objdump` decoding it to the intended listing, gave high confidence before flashing.
- **The toggle trick.** `sbi PINB, 5` keeps the "set the pin as output" and "flip the LED" parts to 2 bytes each.
- **Real hardware confirmation.** Flash, verify, read back, compare: exact match, and the LED blinks.
- **Tests inside Blood.** The package's own test suite pins down every instruction word, the Intel HEX checksum, and the timing arithmetic, so a regression can't silently change the firmware.

## What didn't

- **Blood has no AVR backend.** No 8-bit target, no bare-metal mode, no `volatile`. So the 24 bytes are not Blood compiler output; Blood is the *host program that assembles* them. The README and the comparison table say this explicitly rather than implying Blood compiled the blink. Filed upstream as [anomalyco/blood#13508](https://github.com/anomalyco/blood/issues/13508).
- **Blood on Windows natively.** I installed Blood and LLVM 23 on Windows, but `blood test` failed at the link step: the MSVC CRT and Windows SDK libraries (`kernel32.lib`, `ucrt.lib`, …) were missing, and I didn't have admin rights to install Visual Studio Build Tools. WSL was the workaround.
- **`std.enc.hex_str` is lowercase.** Intel HEX convention is uppercase, and my expected strings were uppercase; the first `blood test` run failed (6 passed, 1 failed) until I switched to `std.enc.hex_str_in(rec, .Upper)`.
- **Unlinked object files have placeholder branches.** Checking a `.o` with `objdump` initially looked like my `brne`/`rjmp` offsets were wrong; they were just relocations awaiting the linker.
- **The comparison is not apples-to-apples.** The 24-byte number wins partly because it has no startup code, no interrupt vectors and no runtime — not because Blood out-optimizes GCC. A hand-written `avr-as` file (or C/Rust with custom startup) would land at the same 24 bytes. The blog headline "24 bytes in Blood" should always carry that asterisk.
- **Hardware only at the end.** Until the board was plugged in, the only visible ports were Bluetooth COM ports; I could only verify the image statically until then.
- **Flash is not fully clean.** As noted above, avrdude wrote 24 bytes and left the old sketch in place after `0x0020`.

## What could come next

1. **A real AVR backend for Blood** — the big one. Even a minimal `avr-unknown-unknown` / ATmega328P target with `volatile`-style MMIO, interrupt vectors and a startup stub would let people write this blink in Blood source and have `blood build` produce the HEX directly. LLVM already has an AVR backend, so piggybacking on it is the pragmatic path; hand-writing AVR codegen would be much more work. Tracked upstream: [anomalyco/blood#13508](https://github.com/anomalyco/blood/issues/13508).
2. **Grow the assembler package into a small reusable library.** Add labels as named constants, directives (constants, data tables, `.org`), and more instructions (`out`, `in`, `sbiw`, `mov`, `add`, …). Then the same Blood package could assemble blink variants for ATtiny13/85, ATmega2560 and friends.
3. **Make the size comparison fair.** Write:
   - the same blink in pure `avr-as` assembly (expected: 24 bytes — proves the floor),
   - C and Rust versions with a hand-written `crt0` and no startup files (expected: close to 24 bytes),
   - the same programs with the normal startup (current 228 / 206 bytes).

   That turns the table into a clean breakdown of "language/payload" vs "startup cost".
4. **Try a timer-based blink.** Use a hardware timer interrupt or sleep mode instead of nested loops; it would change both code size and power draw, and could shave bytes in a different way. A nice follow-up experiment.
5. **Add a real on-board demo capture** (GIF/video of the actual board blinking) and a CI job that installs Blood in Linux, runs `blood test`, and checks that the emitted HEX still matches the reference bytes with `avr-objcopy`.
6. **Talk to the Blood community.** The AVR target request is filed as [anomalyco/blood#13508](https://github.com/anomalyco/blood/issues/13508); share this assembler workaround in the related upstream discussions (freestanding targets, bare-metal support). If a real AVR target ever lands, the Blood package here can be replaced by a normal compiler build.

## Reproduce it

```sh
# In WSL2 / Linux / macOS, with Blood on PATH and Clang 16+
cd blood
blood test     # 7/7 pass
blood run      # writes blink.hex
```

```powershell
avrdude -p atmega328p -c arduino -P COM6 -b 115200 -U flash:w:blood\blink.hex:i
```

Repo: [github.com/Buddhadeb-ss/arduino-flash](https://github.com/Buddhadeb-ss/arduino-flash)

---

*Bottom line: the blink is 24 bytes, it is reproducible from Blood, it matches GNU binutils bit for bit, and it runs on a real ATmega328P. What it is not — yet — is Blood compiler output. The gap between those two statements is the honest state of AVR support in Blood, and closing it is the next interesting project.*
