#ifndef KEYBOARD_H
#define KEYBOARD_H
#define KEY_ESC   27
#define KEY_ENTER '\n'
#define KEY_BACK  '\b'
#define KEY_TAB   '\t'
#define KEY_F3    0xF3
void init_keyboard(void);
int keyboard_getchar(void);
int keyboard_shift(void);
void keyboard_set_layout(int us);
#endif
