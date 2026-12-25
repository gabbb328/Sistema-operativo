#ifndef KEYBOARD_H
#define KEYBOARD_H
#define KEY_ESC   27
#define KEY_ENTER '\n'
#define KEY_BACK  '\b'
#define KEY_TAB   '\t'
void init_keyboard(void);
int keyboard_getchar(void);
#endif
