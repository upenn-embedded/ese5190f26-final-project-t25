#include <avr/io.h>
#include <stdbool.h>
#include <util/atomic.h>
#include "buttons.h"

#define BUTTON_A_PIN  PD2
#define BUTTON_B_PIN  PD5 // 洞洞板上焊在了 PD5（面包板时是 PD4）
#define BOARD_SW0_PIN PB7 // 板载按钮，当作 A 的备用
#define BUTTON_QUEUE_SIZE 8U
#define BUTTON_QUEUE_MASK (BUTTON_QUEUE_SIZE - 1U)

typedef struct {
    uint32_t changed_ms; // 引脚电平最近一次变化的时刻
    uint32_t pressed_ms; // 确认按下的时刻
    bool raw;            // 引脚现在的读数（按下为 true），可能还在抖动
    bool pressed;        // 去抖之后的状态
    bool long_sent;      // 这次按下已经报告过长按
} button_t;

static button_t button_a, button_b;
static volatile bool initialized;
static volatile uint8_t event_head, event_tail;
static volatile uint8_t events[BUTTON_QUEUE_SIZE];

static bool read_a(void)
{
    return !(PIND & (1 << BUTTON_A_PIN)) || !(PINB & (1 << BOARD_SW0_PIN));
}

static bool read_b(void)
{
    return !(PIND & (1 << BUTTON_B_PIN));
}

// 上电时如果按钮已经被按着，把它当成“已经报告过”，松手时不产生事件
static void button_start(button_t *button, bool raw)
{
    button->raw = raw;
    button->pressed = raw;
    button->long_sent = raw;
}

// 返回 0 没有事件，1 短按，2 长按
static uint8_t button_update(button_t *button, bool raw, uint32_t now)
{
    if (raw != button->raw) { // 电平变了：重新计时，等它稳定
        button->raw = raw;
        button->changed_ms = now;
    }
    if (button->pressed != button->raw && (uint32_t)(now - button->changed_ms) >= BUTTON_DEBOUNCE_MS) {
        button->pressed = button->raw; // 稳定了 30 ms，才认这次变化
        if (button->pressed) {
            button->pressed_ms = now;
            button->long_sent = false;
        } else if (!button->long_sent) {
            return 1;
        }
    }
    if (button->pressed && !button->long_sent
        && (uint32_t)(now - button->pressed_ms) >= BUTTON_LONG_PRESS_MS) {
        button->long_sent = true;
        return 2;
    }
    return 0;
}

void buttons_initialize(void)
{
    DDRD &= (uint8_t)~((1 << BUTTON_A_PIN) | (1 << BUTTON_B_PIN));
    PORTD |= (1 << BUTTON_A_PIN) | (1 << BUTTON_B_PIN); // 输入脚的 PORT 位写 1 = 打开内部上拉
    DDRB &= (uint8_t)~(1 << BOARD_SW0_PIN);
    PORTB |= (1 << BOARD_SW0_PIN);
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        button_start(&button_a, read_a());
        button_start(&button_b, read_b());
        event_head = event_tail = 0;
        initialized = true;
    }
}

static void enqueue_event(button_event_t event)
{
    uint8_t next = (uint8_t)((event_head + 1U) & BUTTON_QUEUE_MASK);
    if (next == event_tail) return;
    events[event_head] = (uint8_t)event;
    event_head = next;
}

void buttons_sample(uint32_t now)
{
    if (!initialized) return;
    uint8_t event = button_update(&button_a, read_a(), now);
    if (event != 0U) enqueue_event(event == 1U ? BUTTON_A_SHORT : BUTTON_A_LONG);
    event = button_update(&button_b, read_b(), now);
    if (event != 0U) enqueue_event(event == 1U ? BUTTON_B_SHORT : BUTTON_B_LONG);
}

button_event_t buttons_take_event(void)
{
    if (event_tail == event_head) return BUTTON_NONE;
    button_event_t event = (button_event_t)events[event_tail];
    event_tail = (uint8_t)((event_tail + 1U) & BUTTON_QUEUE_MASK);
    return event;
}
