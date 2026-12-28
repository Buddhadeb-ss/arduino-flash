#![no_std]
#![no_main]

use core::panic::PanicInfo;
use core::ptr::{read_volatile, write_volatile};

const DDRB: *mut u8 = 0x24 as *mut u8;
const PORTB: *mut u8 = 0x25 as *mut u8;
const LED_PIN: u8 = 1 << 5; // PB5 (digital pin 13)

fn delay(cycles: u32) {
    let mut i: u32 = 0;
    while i < cycles {
        let _ = unsafe { read_volatile(&i) };
        i += 1;
    }
}

#[unsafe(no_mangle)]
#[unsafe(link_section = ".init9")]
pub extern "C" fn main() -> ! {
    unsafe {
        let ddrb = read_volatile(DDRB);
        write_volatile(DDRB, ddrb | LED_PIN);

        loop {
            let portb = read_volatile(PORTB);
            write_volatile(PORTB, portb ^ LED_PIN);
            delay(200_000);
        }
    }
}

#[panic_handler]
fn panic(_info: &PanicInfo) -> ! {
    loop {}
}
