#ifndef ATOM_DRIVERS_H
#define ATOM_DRIVERS_H

#include "types.h"

/* Special key codes */
#define KEY_NONE   0
#define KEY_BACK   '\b'
#define KEY_ENTER  '\n'
#define KEY_TAB    '\t'
#define KEY_ESC    27
#define KEY_UP     0x80
#define KEY_DOWN   0x81
#define KEY_LEFT   0x82
#define KEY_RIGHT  0x83
#define KEY_SUPER  0x84
#define KEY_DEL    0x85

typedef struct {
    int sec, min, hour;
    int day, month, year;
} rtc_time_t;

typedef struct {
    int  x, y;
    bool left;
    bool right;
    bool left_pressed;
    bool left_released;
    bool right_pressed;
    bool moved;
} mouse_state_t;

/* Timer */
void     timer_init(uint32_t hz);
uint64_t timer_ticks(void);
void     timer_sleep_ms(uint32_t ms);

/* RTC */
void     rtc_read(rtc_time_t* t);

/* Keyboard */
void     kbd_init(void);
bool     kbd_has_key(void);
uint8_t  kbd_pop_key(void);

/* Mouse */
void     mouse_init(int screen_w, int screen_h);
void     mouse_get_state(mouse_state_t* out);

/* Power */
void     power_shutdown(void);
void     power_reboot(void);

/* CPU Info */
void     cpu_get_brand(char out[49]);

#endif
