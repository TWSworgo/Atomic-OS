#include "hid.h"

static void h_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = 0;
}

void hid_init(hid_state_t *st) {
    if (!st) return;
    h_zero(st, sizeof(*st));
}

int hid_push_event(hid_state_t *st, const hid_event_t *evt) {
    if (!st || !evt) return -1;
    uint32_t next = (st->head + 1U) % HID_EVENT_QUEUE_SIZE;
    if (next == st->tail) return -1; /* Queue full */
    st->events[st->head] = *evt;
    st->head = next;
    return 0;
}

int hid_pop_event(hid_state_t *st, hid_event_t *out_evt) {
    if (!st || !out_evt) return 0;
    if (st->tail == st->head) return 0;
    *out_evt = st->events[st->tail];
    st->tail = (st->tail + 1U) % HID_EVENT_QUEUE_SIZE;
    return 1;
}

static int key_in_array(uint8_t key, const uint8_t arr[6]) {
    if (key == 0) return 0;
    for (int i = 0; i < 6; i++) {
        if (arr[i] == key) return 1;
    }
    return 0;
}

void hid_process_kbd_report(hid_state_t *st, const uint8_t report[8]) {
    if (!st || !report) return;
    uint8_t modifiers = report[0];
    const uint8_t *cur = &report[2];

    /* Released keys */
    for (int i = 0; i < 6; i++) {
        uint8_t pk = st->prev_keys[i];
        if (pk != 0 && !key_in_array(pk, cur)) {
            hid_event_t e;
            h_zero(&e, sizeof(e));
            e.type      = HID_EVT_KEY_UP;
            e.keycode   = pk;
            e.modifiers = modifiers;
            hid_push_event(st, &e);
        }
    }

    /* Newly pressed keys */
    for (int i = 0; i < 6; i++) {
        uint8_t ck = cur[i];
        if (ck != 0 && !key_in_array(ck, st->prev_keys)) {
            hid_event_t e;
            h_zero(&e, sizeof(e));
            e.type      = HID_EVT_KEY_DOWN;
            e.keycode   = ck;
            e.modifiers = modifiers;
            hid_push_event(st, &e);
        }
    }

    for (int i = 0; i < 6; i++) {
        st->prev_keys[i] = cur[i];
    }
}

void hid_process_mouse_report(hid_state_t *st, const uint8_t report[4]) {
    if (!st || !report) return;
    uint8_t buttons = report[0];
    int8_t  dx      = (int8_t)report[1];
    int8_t  dy      = (int8_t)report[2];
    int8_t  wheel   = (int8_t)report[3];

    if (dx != 0 || dy != 0 || wheel != 0) {
        hid_event_t e;
        h_zero(&e, sizeof(e));
        e.type    = HID_EVT_MOUSE_MOVE;
        e.buttons = buttons;
        e.dx      = dx;
        e.dy      = dy;
        e.wheel   = wheel;
        hid_push_event(st, &e);
    }

    uint8_t changed = (uint8_t)(buttons ^ st->prev_buttons);
    for (uint8_t b = 0; b < 3; b++) {
        uint8_t mask = (uint8_t)(1U << b);
        if (changed & mask) {
            hid_event_t e;
            h_zero(&e, sizeof(e));
            e.type    = (buttons & mask) ? HID_EVT_MOUSE_BTN_DOWN : HID_EVT_MOUSE_BTN_UP;
            e.buttons = mask;
            hid_push_event(st, &e);
        }
    }

    st->prev_buttons = buttons;
}
