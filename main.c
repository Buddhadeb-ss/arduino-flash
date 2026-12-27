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
