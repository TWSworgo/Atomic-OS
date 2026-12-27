#ifndef ATOM_DRIVERS_HID_H
#define ATOM_DRIVERS_HID_H

#include <stdint.h>
#include <stddef.h>

#define HID_EVENT_QUEUE_SIZE    64

typedef enum {
    HID_EVT_NONE = 0,
    HID_EVT_KEY_DOWN,
    HID_EVT_KEY_UP,
    HID_EVT_MOUSE_MOVE,
    HID_EVT_MOUSE_BTN_DOWN,
    HID_EVT_MOUSE_BTN_UP
} hid_event_type_t;

typedef struct {
    hid_event_type_t type;
    uint8_t          keycode;
    uint8_t          modifiers;
    uint8_t          buttons;
    int8_t           dx;
    int8_t           dy;
    int8_t           wheel;
} hid_event_t;

typedef struct {
    hid_event_t events[HID_EVENT_QUEUE_SIZE];
    uint32_t    head;
    uint32_t    tail;
    uint8_t     prev_keys[6];
    uint8_t     prev_buttons;
} hid_state_t;

void hid_init(hid_state_t *st);
int  hid_push_event(hid_state_t *st, const hid_event_t *evt);
int  hid_pop_event(hid_state_t *st, hid_event_t *out_evt);
void hid_process_kbd_report(hid_state_t *st, const uint8_t report[8]);
void hid_process_mouse_report(hid_state_t *st, const uint8_t report[4]);

#endif /* ATOM_DRIVERS_HID_H */
