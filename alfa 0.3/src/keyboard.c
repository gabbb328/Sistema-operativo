#include "keyboard.h"
#include "irq.h"
#include "io.h"
/* Layout italiano semplificato: solo ASCII, cosi' il font 8x8 lo mostra tutto. */
static const char map_norm[128]={
0,27,'1','2','3','4','5','6','7','8','9','0','\'','i','\b',
'\t','q','w','e','r','t','y','u','i','o','p','e','+','\n',
0,'a','s','d','f','g','h','j','k','l','o','a','\\',0,
'u','z','x','c','v','b','n','m',',','.','-',0,'*',0,' ',0};
static const char map_shift[128]={
0,27,'!','"','L','$','%','&','/','(',')','=','?','^','\b',
'\t','Q','W','E','R','T','Y','U','I','O','P','E','*','\n',
0,'A','S','D','F','G','H','J','K','L','O','A','|',0,
'U','Z','X','C','V','B','N','M',';',':','_',0,'*',0,' ',0};
#define QSIZE 128
static volatile char queue[QSIZE];
static volatile int q_head=0,q_tail=0;
static int shift_pressed=0,caps_lock=0,layout_us=0;
void keyboard_set_layout(int us){layout_us=us;}
static void push(char c){int n=(q_head+1)%QSIZE; if(n!=q_tail){queue[q_head]=c;q_head=n;}}
int keyboard_getchar(void){if(q_tail==q_head)return -1; char c=queue[q_tail]; q_tail=(q_tail+1)%QSIZE; return (unsigned char)c;}
static void keyboard_callback(registers_t regs){(void)regs; uint8_t sc=inb(0x60);
 if(sc&0x80){uint8_t r=sc&0x7F; if(r==0x2A||r==0x36)shift_pressed=0; return;}
 if(sc==0x2A||sc==0x36){shift_pressed=1;return;}
 if(sc==0x3A){caps_lock=!caps_lock;return;}
 if(sc==0x3D){push((char)0xF3);return;}
 if(sc>=128)return;
 char c=shift_pressed?map_shift[sc]:map_norm[sc];
 if(layout_us){
  if(sc==0x0C)c=shift_pressed?'_':'-';
  else if(sc==0x0D)c=shift_pressed?'+':'=';
  else if(sc==0x1A)c=shift_pressed?'{':'[';
  else if(sc==0x1B)c=shift_pressed?'}':']';
  else if(sc==0x27)c=shift_pressed?':':';';
  else if(sc==0x28)c=shift_pressed?'\"':'\'';
  else if(sc==0x29)c=shift_pressed?'~':'`';
  else if(sc==0x2B)c=shift_pressed?'|':'\\';
  else if(sc==0x33)c=shift_pressed?'<':',';
  else if(sc==0x34)c=shift_pressed?'>':'.';
  else if(sc==0x35)c=shift_pressed?'?':'/';
 }
 if(caps_lock&&c>='a'&&c<='z')c-=32;
 else if(caps_lock&&shift_pressed&&c>='A'&&c<='Z')c+=32;
 if(c)push(c);}
int keyboard_shift(void){return shift_pressed;}
void init_keyboard(void){shift_pressed=0;caps_lock=0;q_head=q_tail=0;register_interrupt_handler(33,keyboard_callback);}
