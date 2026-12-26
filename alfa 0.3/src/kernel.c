/* Grafite OS alfa 0.3
 * Kernel x86_64 da zero: desktop stile macOS, window manager e app interne.
 * Le app esterne (Linux/Windows/macOS) arriveranno con processi, filesystem
 * e caricatori ELF/PE/Mach-O: vedi ROADMAP.md nella radice della repo. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "gdt.h"
#include "idt.h"
#include "pic.h"
#include "keyboard.h"
#include "multiboot.h"
#include "paging.h"
#include "drivers.h"
#include "net.h"
#include "compat.h"
#include "proc.h"
#include "fat.h"
#include "kmalloc.h"
#include "mouse.h"
#include "font.h"
#include "io.h"
#include "serial.h"
#include "timer.h"

#define OS_NAME "Grafite OS"
#define OS_VERSION "alfa 0.3"

/* Il compilatore puo' emettere chiamate a queste funzioni anche freestanding. */
void *memcpy(void *d,const void *s,size_t n){uint8_t*dd=d;const uint8_t*ss=s;while(n--)*dd++=*ss++;return d;}
void *memset(void *d,int v,size_t n){uint8_t*dd=d;while(n--)*dd++=(uint8_t)v;return d;}
size_t strlen(const char*s){size_t n=0;while(s[n])n++;return n;}

/* ---------- stringhe ---------- */
static int s_len(const char*s){int n=0;while(s[n])n++;return n;}
static void s_copy(char*d,const char*s,int max){int i=0;for(;i<max-1&&s[i];i++)d[i]=s[i];d[i]=0;}
static int s_eq(const char*a,const char*b){while(*a&&*b){if(*a!=*b)return 0;a++;b++;}return *a==*b;}
static int s_starts(const char*s,const char*p){while(*p){if(*s!=*p)return 0;s++;p++;}return 1;}
static void s_cat(char*d,const char*s,int max){int n=s_len(d);int i=0;while(s[i]&&n<max-1)d[n++]=s[i++];d[n]=0;}
static void fmt_int(char*out,int v){char tmp[16];int i=0,n=0;if(v<0){out[n++]='-';v=-v;}if(!v)tmp[i++]='0';while(v){tmp[i++]='0'+v%10;v/=10;}while(i)out[n++]=tmp[--i];out[n]=0;}
static void fmt_uint(char*out,uint32_t v){char tmp[16];int i=0,n=0;if(!v)tmp[i++]='0';while(v){tmp[i++]='0'+v%10;v/=10;}while(i)out[n++]=tmp[--i];out[n]=0;}
static void fmt_2(char*out,int v){out[0]='0'+(v/10)%10;out[1]='0'+v%10;out[2]=0;}

/* ---------- framebuffer ---------- */
static uint32_t *front=0,*back=0,*bg=0;
static int W=1024,H=768,pitch_px=1024;
static uint32_t ram_kb=0;

#define C_WHITE 0xFFFFFF
#define C_BLACK 0x000000
#define C_TEXT 0xE8EDF2
#define C_MUTED 0x9AA7B4
#define C_PANEL 0x1B2027
#define C_PANEL2 0x232A33
#define C_BORDER 0x39434F
#define C_WIN 0x20262F
#define C_TITLE 0x171C23
#define C_RED 0xFF5F57
#define C_YELLOW 0xFFBD2E
#define C_GREEN 0x28CA41

typedef struct{uint32_t top,bottom,blob1,blob2,accent;} Theme;
static const Theme themes[4]={
 {0x1B2A4A,0x0B0F1A,0x2E5AAC,0x7A3FF2,0x388BFD}, /* Grafite */
 {0x0B3B4F,0x06131C,0x0E7C86,0x1B9AAA,0x22B8CF}, /* Oceano */
 {0x4A1E3C,0x160A18,0xC94F6D,0xF2994A,0xF2784B}, /* Tramonto */
 {0x123524,0x07130D,0x1E7A4C,0x7FB069,0x3FA46A}, /* Foresta */
};
static const char *theme_names[4]={"Grafite","Oceano","Tramonto","Foresta"};
static int theme_idx=0;
static int accent_idx=-1; /* -1 = colore del tema */
static const uint32_t accent_colors[5]={0x2E9BE6,0x34C759,0xFF9F0A,0xFF6482,0x5E5CE6};
static uint32_t accent(void){return accent_idx>=0?accent_colors[accent_idx]:themes[theme_idx].accent;}
static int brightness=100,volume_level=60,dock_magnify=1,desktop_widgets=1;
static int lock_widgets=1,lock_method=0,font_style=0,server_autostart=1;
static int widget_app=-1;
static int control_open=0,expose_open=0,media_pos=30;

static void px(uint32_t*fb,int x,int y,uint32_t c){if(x>=0&&x<W&&y>=0&&y<H)fb[y*W+x]=c;}
static uint32_t blend(uint32_t dst,uint32_t src,int a){
 int r=((int)(dst>>16&255)*(255-a)+(int)(src>>16&255)*a)/255;
 int g=((int)(dst>>8&255)*(255-a)+(int)(src>>8&255)*a)/255;
 int b=((int)(dst&255)*(255-a)+(int)(src&255)*a)/255;
 return (r<<16)|(g<<8)|b;
}
static void rect(uint32_t*fb,int x,int y,int w,int h,uint32_t c){
 for(int j=0;j<h;j++)for(int i=0;i<w;i++)px(fb,x+i,y+j,c);
}
static void rect_alpha(uint32_t*fb,int x,int y,int w,int h,uint32_t c,int a){
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){int X=x+i,Y=y+j;if(X>=0&&X<W&&Y>=0&&Y<H)fb[Y*W+X]=blend(fb[Y*W+X],c,a);}
}
static void rrect(uint32_t*fb,int x,int y,int w,int h,int r,uint32_t c){
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){
  int dx=0,dy=0,corner=0;
  if(i<r&&j<r){dx=r-i-1;dy=r-j-1;corner=1;}
  else if(i>=w-r&&j<r){dx=i-(w-r);dy=r-j-1;corner=1;}
  else if(i<r&&j>=h-r){dx=r-i-1;dy=j-(h-r);corner=1;}
  else if(i>=w-r&&j>=h-r){dx=i-(w-r);dy=j-(h-r);corner=1;}
  if(!corner||dx*dx+dy*dy<=r*r)px(fb,x+i,y+j,c);
 }
}
static void circle(uint32_t*fb,int cx,int cy,int r,uint32_t c){
 for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++)if(i*i+j*j<=r*r)px(fb,cx+i,cy+j,c);
}
static void circle_alpha(uint32_t*fb,int cx,int cy,int r,uint32_t c,int a){
 for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++)if(i*i+j*j<=r*r){int X=cx+i,Y=cy+j;if(X>=0&&X<W&&Y>=0&&Y<H)fb[Y*W+X]=blend(fb[Y*W+X],c,a);}
}
static void hline(uint32_t*fb,int x,int y,int w,uint32_t c){rect(fb,x,y,w,1,c);}
static void vline(uint32_t*fb,int x,int y,int h,uint32_t c){rect(fb,x,y,1,h,c);}

static void draw_char(uint32_t*fb,char ch,int x,int y,uint32_t fg,int scale){
 unsigned char c=(unsigned char)ch; if(c>=128)c='?';
 char*g=font8x8_basic[c];
 for(int j=0;j<8;j++)for(int i=0;i<8;i++)if((g[j]>>i)&1) /* font8x8: bit 0 = pixel piu' a sinistra */
  rect(fb,x+i*scale,y+j*scale,scale,scale,fg);
}
static void text(uint32_t*fb,const char*s,int x,int y,uint32_t fg){
 int ox=x;while(*s){if(*s=='\n'){x=ox;y+=11;}else{draw_char(fb,*s,x,y,fg,1);x+=8;}s++;}
}
static void text_big(uint32_t*fb,const char*s,int x,int y,uint32_t fg){
 while(*s){draw_char(fb,*s,x,y,fg,2);x+=16;s++;}
}
static void text_center(uint32_t*fb,const char*s,int cx,int y,uint32_t fg){
 text(fb,s,cx-s_len(s)*4,y,fg);
}
static void text_big_center(uint32_t*fb,const char*s,int cx,int y,uint32_t fg){
 text_big(fb,s,cx-s_len(s)*8,y,fg);
}
static void text_bold(uint32_t*fb,const char*s,int x,int y,uint32_t fg){
 text(fb,s,x,y,fg);text(fb,s,x+1,y,fg);
}

static void render_wallpaper(void){
 const Theme*t=&themes[theme_idx];
 for(int y=0;y<H;y++){
  uint32_t c=blend(t->top,t->bottom,H>1?(y*255)/(H-1):0);
  for(int x=0;x<W;x++)bg[y*W+x]=c;
 }
 circle_alpha(bg,W*3/4,H/4,H/2,t->blob1,90);
 circle_alpha(bg,W/5,H*3/4,H/2,t->blob2,80);
 circle_alpha(bg,W/2,H/2,H/3,t->blob1,45);
}
static void flip(void){
 for(int y=0;y<H;y++)for(int x=0;x<W;x++)front[y*pitch_px+x]=back[y*W+x];
}
static void draw_cursor(int x,int y){
 static const char*cur[16]={
 "X...............","XX..............","XWX.............","XWWX............",
 "XWWWX...........","XWWWWX..........","XWWWWWX.........","XWWWWWWX........",
 "XWWWWWWWX.......","XWWWWXXXXX......","XWWXWWX.........","XWX.XWWX........",
 "XX..XWWX........","X....XWWX.......",".....XWWX.......","......XXX......."};
 for(int j=0;j<16;j++)for(int i=0;i<16;i++){
  if(cur[j][i]=='X')px(back,x+i,y+j,C_BLACK);
  else if(cur[j][i]=='W')px(back,x+i,y+j,C_WHITE);
 }
}

void kernel_panic(uint32_t int_no,uint32_t err,uint32_t eip){
 if(!front||!back)return;
 rect(back,0,0,W,H,0x1A0D12);
 text_big(back,"Grafite OS si e' fermato",60,70,C_WHITE);
 char line[96];char num[16];
 s_copy(line,"Eccezione CPU ",96);fmt_uint(num,int_no);s_cat(line,num,96);
 s_cat(line,"  errore ",96);fmt_uint(num,err);s_cat(line,num,96);
 s_cat(line,"  EIP ",96);fmt_uint(num,eip);s_cat(line,num,96);
 text(back,line,60,120,C_MUTED);
 text(back,"Dettagli inviati sulla porta seriale. Riavvia la macchina virtuale.",60,145,C_MUTED);
 flip();
}

/* ---------- orologio RTC ---------- */
static uint8_t rtc_reg(int r){outb(0x70,r);return inb(0x71);}
static int bcd(uint8_t v){return ((v>>4)*10)+(v&15);}
static void rtc_now(int*h,int*m,int*s,int*day,int*mon,int*year){
 while(rtc_reg(0x0A)&0x80){}
 uint8_t regB=rtc_reg(0x0B);
 int binary=(regB&0x04)!=0; int h24=(regB&0x02)!=0;
 uint8_t rh=rtc_reg(0x04),rm=rtc_reg(0x02),rs=rtc_reg(0x00);
 uint8_t rd=rtc_reg(0x07),rmon=rtc_reg(0x08),ry=rtc_reg(0x09);
 if(binary){*h=rh;*m=rm;*s=rs;*day=rd;*mon=rmon;*year=2000+ry;}
 else{*h=bcd(rh&0x7F);*m=bcd(rm);*s=bcd(rs);*day=bcd(rd);*mon=bcd(rmon);*year=2000+bcd(ry);}
 if(!h24){int pm=(rh&0x80)!=0;if(pm&&*h<12)*h+=12;if(!pm&&*h==12)*h=0;}
}
static void clock_string(char*out,int with_seconds){
 int h,m,s,d,mo,y;rtc_now(&h,&m,&s,&d,&mo,&y);
 char a[4],b[4],c[4];fmt_2(a,h);fmt_2(b,m);fmt_2(c,s);
 s_copy(out,a,16);s_cat(out,":",16);s_cat(out,b,16);
 if(with_seconds){s_cat(out,":",16);s_cat(out,c,16);}
}
static void date_string(char*out){
 int h,m,s,d,mo,y;rtc_now(&h,&m,&s,&d,&mo,&y);
 char a[4],b[4],c[8];fmt_2(a,d);fmt_2(b,mo);fmt_int(c,y);
 s_copy(out,a,16);s_cat(out,"/",16);s_cat(out,b,16);s_cat(out,"/",16);s_cat(out,c,16);
}

/* ---------- app e finestre ---------- */
enum{APP_FINDER=0,APP_TERMINAL,APP_NOTES,APP_CALC,APP_MONITOR,APP_SECURITY,APP_EMU,APP_BROWSER,APP_REMOTE,APP_CONNECT,APP_DEV,APP_SETTINGS,APP_INFO,APP_COUNT};
static const char*app_names[APP_COUNT]={"Finder","Terminale","Note","Calcolatrice","Monitor","Sicurezza","Emulatore","Browser","Remoto","Connect","Sviluppo","Impostazioni","Info"};
static const uint32_t app_colors[APP_COUNT]={0x2E9BE6,0x22272E,0xF5C542,0xFF9F0A,0x34C759,0xFF453A,0xBF5AF2,0x0A84FF,0xFF6482,0x30D158,0x1F6FEB,0x8E8E93,0x5E5CE6};

typedef struct{int x,y,w,h,open,minimized,maximized,px,py,pw,ph;} Window;
static Window wins[APP_COUNT];
static int zorder[APP_COUNT]; /* dal basso verso l'alto */
static int focused_app=-1;
static int menu_open=0;
static char username[32]=""; static char password[32]="";
static int os_state=0; /* 0 setup, 1 desktop, 2 blocco */
static int setup_step=0;
static int setup_lang=0,setup_kbd=0,setup_tz=0; /* 0 IT,1 EN / 0 IT,1 US / fuso */
static char edit_buf[64]=""; static int edit_len=0;
static char auth_msg[64]="";

static void bring_front(int app){
 int pos=-1;for(int i=0;i<APP_COUNT;i++)if(zorder[i]==app)pos=i;
 if(pos<0)return;
 for(int i=pos;i<APP_COUNT-1;i++)zorder[i]=zorder[i+1];
 zorder[APP_COUNT-1]=app; focused_app=app;
}
static void open_app(int app){
 if(!wins[app].open||wins[app].minimized)
  serial_write("[app] apro "),serial_write(app_names[app]),serial_write("\n");
 wins[app].open=1;wins[app].minimized=0;bring_front(app);
}
static void refocus(void){
 focused_app=-1;
 for(int i=APP_COUNT-1;i>=0;i--){int a=zorder[i];if(wins[a].open&&!wins[a].minimized){focused_app=a;break;}}
}
static void init_windows(void){
 for(int i=0;i<APP_COUNT;i++){zorder[i]=i;wins[i].open=0;wins[i].minimized=0;wins[i].maximized=0;}
 wins[APP_FINDER]=(Window){56,58,580,384,1,0,0,0,0,0,0};
 wins[APP_TERMINAL]=(Window){462,356,504,302,1,0,0,0,0,0,0};
 wins[APP_NOTES]=(Window){150,110,480,340,0,0,0,0,0,0,0};
 wins[APP_CALC]=(Window){640,110,300,392,0,0,0,0,0,0,0};
 wins[APP_MONITOR]=(Window){560,84,400,330,0,0,0,0,0,0,0};
 wins[APP_SECURITY]=(Window){252,84,520,392,0,0,0,0,0,0,0};
 wins[APP_EMU]=(Window){240,70,544,430,0,0,0,0,0,0,0};
 wins[APP_BROWSER]=(Window){180,64,640,440,0,0,0,0,0,0,0};
 wins[APP_REMOTE]=(Window){220,54,600,470,0,0,0,0,0,0,0};
 wins[APP_CONNECT]=(Window){190,54,640,470,0,0,0,0,0,0,0};
 wins[APP_DEV]=(Window){170,54,680,470,0,0,0,0,0,0,0};
 wins[APP_SETTINGS]=(Window){280,54,460,500,0,0,0,0,0,0,0};
 wins[APP_INFO]=(Window){330,130,380,330,0,0,0,0,0,0,0};
 bring_front(APP_TERMINAL);
}

/* Finder: filesystem in memoria, primo passo verso un vero filesystem. */
static int finder_folder=0;
static const char*finder_side[6]={"Recenti","Applicazioni","Documenti","Download","Sistema","Cestino"};
static const char*finder_files[6][10]={
 {"Leggimi.txt","Roadmap.txt","Grafite OS alfa 0.3","Terminale",0,0,0,0,0,0},
 {"Finder","Terminale","Note","Calcolatrice","Monitor","Sicurezza","Emulatore","Browser","Remoto","Connect"},
 {"Leggimi.txt","Roadmap.txt","Idee.txt",0,0,0,0,0,0,0},
 {"Grafite.ch8","Gioco.nds","Gioco.3ds","Gioco.gba","Gioco.gb","Gioco.nes","AppEsterna.app","Programma.exe","AppLinux.elf",0},
 {"kernel.bin","driver: tastiera PS/2","driver: mouse PS/2","driver: framebuffer","firewall: attivo","privacy: no tracciamento","emulatore: CHIP-8 attivo","server remoto: IP da DHCP","core DS/3DS: in arrivo",0},
 {"Vecchia nota.txt","Screenshot.png",0,0,0,0,0,0,0,0},
};

/* Terminale */
#define TERM_LINES 16
static char term_lines[TERM_LINES][76]; static int term_count=0;
static char term_input[64]=""; static int term_len=0;
static void term_print(const char*s){
 if(term_count<TERM_LINES){s_copy(term_lines[term_count++],s,76);}
 else{for(int i=1;i<TERM_LINES;i++)s_copy(term_lines[i-1],term_lines[i],76);
      s_copy(term_lines[TERM_LINES-1],s,76);}
}
void term_print_user(const char*s,int len){
 char buf[76];int o=0;
 for(int i=0;i<len;i++){
  if(s[i]=='\n'||o>=74){buf[o]=0;if(o)term_print(buf);o=0;}
  else if(s[i]>=32&&s[i]<127)buf[o++]=s[i];
 }
 buf[o]=0;if(o)term_print(buf);
 serial_write("[user] ");for(int i=0;i<len;i++){char c[2]={s[i],0};serial_write(c);}
}
static void term_init(void){
 term_count=0;term_len=0;term_input[0]=0;
 term_print("Grafite OS alfa 0.3 - Terminale");
 term_print("Scrivi 'aiuto' per i comandi disponibili.");
 term_print("");
}
/* Note */
static char note_text[1024]="Idee per Grafite OS\n\n- desktop stile macOS\n- app Linux, Windows e Mac\n  passo passo, senza scorciatoie\n";
static int note_len=0;

/* ---------- disegno app ---------- */

/* Icone disegnate per ogni app (niente lettere): coordinate in % del lato. */
static void icon_rect(int ix,int iy,int sz,int a,int b,int w,int h,uint32_t c){
 rect(back,ix+sz*a/100,iy+sz*b/100,sz*w/100>0?sz*w/100:1,sz*h/100>0?sz*h/100:1,c);
}
static void icon_dot(int ix,int iy,int sz,int a,int b,int r,uint32_t c){
 circle(back,ix+sz*a/100,iy+sz*b/100,sz*r/100>0?sz*r/100:1,c);
}
static void draw_app_icon(int app,int ix,int iy,int sz){
 uint32_t wht=C_WHITE,dark=0x1B2027;
 switch(app){
  case APP_FINDER: /* faccina stile Finder */
   icon_dot(ix,iy,sz,35,38,6,dark);icon_dot(ix,iy,sz,65,38,6,dark);
   icon_rect(ix,iy,sz,48,42,4,22,dark);
   for(int i=0;i<5;i++)icon_rect(ix,iy,sz,30+i*9,68+(i==0||i==4?-6:0),7,6,dark);
   break;
  case APP_TERMINAL: /* >_ */
   for(int i=0;i<5;i++){icon_rect(ix,iy,sz,22+i*6,26+i*5,8,7,0x7EE787);
                        icon_rect(ix,iy,sz,22+i*6,66-i*5,8,7,0x7EE787);}
   icon_rect(ix,iy,sz,56,68,22,7,wht);
   break;
  case APP_NOTES: /* foglio con righe */
   icon_rect(ix,iy,sz,28,16,44,68,wht);
   icon_rect(ix,iy,sz,58,16,14,14,0xF5C542);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,36,38+i*12,28-(i==3?10:0),5,0x8E8E93);
   break;
  case APP_CALC: /* display e tastierino */
   icon_rect(ix,iy,sz,22,14,56,20,dark);
   icon_rect(ix,iy,sz,58,19,14,10,0x7EE787);
   for(int r=0;r<3;r++)for(int c=0;c<3;c++)
    icon_dot(ix,iy,sz,32+c*18,50+r*16,6,wht);
   break;
  case APP_MONITOR: /* battito */
   icon_rect(ix,iy,sz,14,52,16,6,wht);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,30+i*5,48-i*9,7,8,wht);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,50+i*5,22+i*11,7,8,wht);
   icon_rect(ix,iy,sz,70,52,16,6,wht);
   break;
  case APP_SECURITY: /* scudo con spunta */
   {const int sw[6]={52,52,50,44,32,16};
    for(int i=0;i<6;i++)icon_rect(ix,iy,sz,50-sw[i]/2,12+i*12,sw[i],12,wht);}
   for(int i=0;i<3;i++)icon_rect(ix,iy,sz,34+i*7,44+i*7,9,8,0xFF453A);
   for(int i=0;i<4;i++)icon_rect(ix,iy,sz,52+i*6,58-i*9,9,8,0xFF453A);
   break;
  case APP_EMU: /* gamepad */
   rrect(back,ix+sz*14/100,iy+sz*30/100,sz*72/100,sz*42/100,sz*18/100,wht);
   icon_rect(ix,iy,sz,28,44,16,7,dark);icon_rect(ix,iy,sz,32,38,7,20,dark);
   icon_dot(ix,iy,sz,66,42,6,0xFF453A);icon_dot(ix,iy,sz,78,54,6,0x2E9BE6);
   icon_dot(ix,iy,sz,54,54,6,0x34C759);icon_dot(ix,iy,sz,66,64,6,0xF5C542);
   break;
  case APP_BROWSER: /* bussola */
   icon_dot(ix,iy,sz,50,50,34,wht);
   icon_dot(ix,iy,sz,50,50,27,0x0A84FF);
   for(int i=0;i<4;i++){icon_rect(ix,iy,sz,46+i*3,26+i*6,8,7,0xFF453A);
                        icon_rect(ix,iy,sz,46-i*3,52+i*5,8,7,wht);}
   icon_dot(ix,iy,sz,50,50,5,dark);
   break;
  case APP_REMOTE: /* telefono con segnale */
   icon_rect(ix,iy,sz,34,14,32,72,dark);
   icon_rect(ix,iy,sz,38,22,24,48,0xFF6482);
   icon_dot(ix,iy,sz,50,78,4,wht);
   icon_dot(ix,iy,sz,78,28,5,wht);icon_dot(ix,iy,sz,86,20,4,wht);
   break;
  case APP_CONNECT: /* anelli collegati */
   icon_dot(ix,iy,sz,36,50,20,wht);icon_dot(ix,iy,sz,36,50,13,0x30D158);
   icon_dot(ix,iy,sz,64,50,20,wht);icon_dot(ix,iy,sz,64,50,13,0x30D158);
   break;
  case APP_DEV: /* </> */
   for(int i=0;i<4;i++){
    icon_rect(ix,iy,sz,18+i*6,34+i*7,10,8,wht);
    icon_rect(ix,iy,sz,18+i*6,58-i*7,10,8,wht);
    icon_rect(ix,iy,sz,72-i*6,34+i*7,10,8,wht);
    icon_rect(ix,iy,sz,72-i*6,58-i*7,10,8,wht);
   }
   for(int i=0;i<5;i++)icon_rect(ix,iy,sz,52-i*3,24+i*11,7,10,0x7EE787);
   break;
  case APP_SETTINGS: /* ingranaggio */
   for(int i=0;i<8;i++){
    int a=i*45;int dx=0,dy=0;
    if(a==0){dx=30;}else if(a==45){dx=21;dy=21;}else if(a==90){dy=30;}
    else if(a==135){dx=-21;dy=21;}else if(a==180){dx=-30;}
    else if(a==225){dx=-21;dy=-21;}else if(a==270){dy=-30;}else{dx=21;dy=-21;}
    icon_rect(ix,iy,sz,44+dx,44+dy,12,12,wht);
   }
   icon_dot(ix,iy,sz,50,50,24,wht);
   icon_dot(ix,iy,sz,50,50,11,app_colors[APP_SETTINGS]);
   break;
  default: /* Info: cerchio con i */
   icon_dot(ix,iy,sz,50,50,34,wht);
   icon_dot(ix,iy,sz,50,50,27,app_colors[APP_INFO]);
   icon_dot(ix,iy,sz,50,34,6,wht);
   icon_rect(ix,iy,sz,46,46,8,26,wht);
   break;
 }
}

static int s_ends(const char*s,const char*suf);
/* App/giochi scaricati: l'icona viene trasformata nello stile Grafite
   (quadrato arrotondato, simbolo bianco, colore per tipo di file). */
static void draw_file_icon(const char*name,int ix,int iy,int sz){
 uint32_t bg=0x3A4656;int kind=0; /* 0 file 1 gioco 2 mac 3 win 4 linux 5 testo 6 bin */
 if(s_ends(name,".ch8")){bg=0xFF9F0A;kind=1;}
 else if(s_ends(name,".nds")){bg=0xFF453A;kind=1;}
 else if(s_ends(name,".3ds")||s_ends(name,".cia")){bg=0x00C7BE;kind=1;}
 else if(s_ends(name,".gba")){bg=0xBF5AF2;kind=1;}
 else if(s_ends(name,".gb")||s_ends(name,".gbc")){bg=0x34C759;kind=1;}
 else if(s_ends(name,".nes")||s_ends(name,".sfc")||s_ends(name,".smc")){bg=0x8E8E93;kind=1;}
 else if(s_ends(name,".iso")||s_ends(name,".cue")){bg=0x5E5CE6;kind=1;}
 else if(s_ends(name,".app")||s_ends(name,".dmg")){bg=0x2E9BE6;kind=2;}
 else if(s_ends(name,".exe")||s_ends(name,".msi")){bg=0x0A84FF;kind=3;}
 else if(s_ends(name,".elf")||s_ends(name,".AppImage")){bg=0xFF9F0A;kind=4;}
 else if(s_ends(name,".txt")||s_ends(name,".md")){bg=0xF2F2F7;kind=5;}
 else if(s_ends(name,".bin")){bg=0x48484A;kind=6;}
 rrect(back,ix,iy,sz,sz,sz/4,bg);
 rect_alpha(back,ix+sz/8,iy+sz/10,sz*3/4,sz/5,C_WHITE,55);
 if(kind==1){ /* gamepad */
  rrect(back,ix+sz*14/100,iy+sz*30/100,sz*72/100,sz*42/100,sz*18/100,C_WHITE);
  icon_rect(ix,iy,sz,28,44,16,7,0x1B2027);icon_rect(ix,iy,sz,32,38,7,20,0x1B2027);
  icon_dot(ix,iy,sz,70,46,7,bg);icon_dot(ix,iy,sz,58,58,7,bg);
 }else if(kind==2){ /* finestra Mac */
  icon_rect(ix,iy,sz,22,24,56,52,C_WHITE);
  icon_dot(ix,iy,sz,32,34,5,0xFF453A);icon_dot(ix,iy,sz,46,34,5,0xF5C542);
  icon_rect(ix,iy,sz,30,50,40,6,0x2E9BE6);icon_rect(ix,iy,sz,30,62,28,6,0x8E8E93);
 }else if(kind==3){ /* quattro riquadri Windows */
  icon_rect(ix,iy,sz,24,24,24,24,C_WHITE);icon_rect(ix,iy,sz,52,24,24,24,C_WHITE);
  icon_rect(ix,iy,sz,24,52,24,24,C_WHITE);icon_rect(ix,iy,sz,52,52,24,24,C_WHITE);
 }else if(kind==4){ /* pinguino stilizzato */
  icon_dot(ix,iy,sz,50,52,30,0x1B2027);
  icon_dot(ix,iy,sz,50,60,18,C_WHITE);
  icon_dot(ix,iy,sz,42,40,5,C_WHITE);icon_dot(ix,iy,sz,58,40,5,C_WHITE);
  icon_rect(ix,iy,sz,44,48,12,6,0xFF9F0A);
 }else if(kind==5){
  for(int i=0;i<4;i++)icon_rect(ix,iy,sz,28,26+i*14,44-(i==3?14:0),6,0x8E8E93);
 }else if(kind==6){ /* chip */
  icon_rect(ix,iy,sz,30,30,40,40,C_WHITE);
  icon_rect(ix,iy,sz,42,42,16,16,0x48484A);
  for(int i=0;i<3;i++){icon_rect(ix,iy,sz,34+i*14,16,6,14,C_WHITE);
                       icon_rect(ix,iy,sz,34+i*14,70,6,14,C_WHITE);}
 }else{
  icon_rect(ix,iy,sz,28,20,44,60,C_WHITE);
  icon_rect(ix,iy,sz,28,20,44,10,0x8E8E93);
 }
}
static void app_finder(Window*w){
 int x=w->x,y=w->y+30;
 rect(back,x,y,150,w->h-30,0x1A2029); vline(back,x+150,y,w->h-30,C_BORDER);
 text(back,"Preferiti",x+14,y+14,C_MUTED);
 for(int i=0;i<6;i++){
  int iy=y+36+i*34;
  if(i==finder_folder)rrect(back,x+8,iy-5,134,26,6,accent());
  text(back,finder_side[i],x+16,iy,i==finder_folder?C_WHITE:C_TEXT);
 }
 text_bold(back,finder_side[finder_folder],x+170,y+14,C_TEXT);
 for(int i=0;i<10&&finder_files[finder_folder][i];i++){
  int iy=y+44+i*32;
  if(finder_folder==1){
   rrect(back,x+170,iy,34,26,6,app_colors[i]);
   draw_app_icon(i,x+174,iy,26);
  }else draw_file_icon(finder_files[finder_folder][i],x+174,iy,26);
  text(back,finder_files[finder_folder][i],x+216,iy+9,C_TEXT);
 }
 text(back,"Filesystem in memoria (alfa)",x+170,y+w->h-52,C_MUTED);
}
static void app_terminal(Window*w){
 int x=w->x+12,y=w->y+42;
 rect(back,w->x+6,w->y+36,w->w-12,w->h-42,0x0D1117);
 for(int i=0;i<term_count;i++)text(back,term_lines[i],x,y+i*13,0xC9D1D9);
 char prompt[96];s_copy(prompt,username[0]?username:"utente",96);s_cat(prompt,"@grafite ~ % ",96);
 s_cat(prompt,term_input,96);
 int py=y+term_count*13; if(py>w->y+w->h-24)py=w->y+w->h-24;
 text(back,prompt,x,py,0x7EE787);
 if((timer_ticks()/50)%2==0)rect(back,x+s_len(prompt)*8+2,py,7,9,0x7EE787);
}
static void app_notes(Window*w){
 int x=w->x+16,y=w->y+46,maxchars=(w->w-32)/8;
 rect(back,w->x+8,w->y+38,w->w-16,w->h-46,0xFFF8DC);
 int cx=x,cy=y;
 for(int i=0;i<note_len;i++){
  char c=note_text[i];
  if(c=='\n'||cx>x+(maxchars-1)*8){cx=x;cy+=13;if(c=='\n')continue;}
  if(cy>w->y+w->h-24)break;
  draw_char(back,c,cx,cy,0x222222,1);cx+=8;
 }
 if((timer_ticks()/50)%2==0)rect(back,cx,cy,2,10,accent());
}
static void bar(int x,int y,int w,int pct,uint32_t c){
 if(pct<0)pct=0;
 if(pct>100)pct=100;
 rrect(back,x,y,w,12,6,C_BORDER); if(pct>0)rrect(back,x,y,w*pct/100,12,6,c);
}

/* Calcolatrice vera, interi */
static int calc_value=0,calc_acc=0,calc_fresh=1;
static char calc_op=0;
static void calc_apply(void){
 if(calc_op=='+')calc_acc+=calc_value;
 else if(calc_op=='-')calc_acc-=calc_value;
 else if(calc_op=='*')calc_acc*=calc_value;
 else if(calc_op=='/')calc_acc=calc_value?calc_acc/calc_value:0;
 else calc_acc=calc_value;
}
static void calc_key(char c){
 if(c>='0'&&c<='9'){
  if(calc_fresh){calc_value=0;calc_fresh=0;}
  if(calc_value<100000000)calc_value=calc_value*10+(c-'0');
 }else if(c=='+'||c=='-'||c=='*'||c=='/'){
  if(!calc_fresh)calc_apply();
  calc_value=calc_acc;calc_op=c;calc_fresh=1;
 }else if(c=='='){
  calc_apply();calc_value=calc_acc;calc_op=0;calc_fresh=1;
 }else if(c=='C'){
  calc_value=0;calc_acc=0;calc_op=0;calc_fresh=1;
 }
}
static const char*calc_rows[4]={"789/","456*","123-","0C+="};
static void app_calc(Window*w){
 int x=w->x+18,y=w->y+48;char num[16];
 rrect(back,x,y,w->w-36,52,10,0x0D1117);
 fmt_int(num,calc_value);
 text_big(back,num,x+w->w-36-s_len(num)*16-14,y+16,C_WHITE);
 if(calc_op){char o[2]={calc_op,0};text(back,o,x+12,y+20,C_MUTED);}
 for(int r=0;r<4;r++)for(int c=0;c<4;c++){
  int bx=x+c*68,by=y+66+r*56;
  char label[2]={calc_rows[r][c],0};
  int hov=(mouse_x>=bx&&mouse_x<bx+60&&mouse_y>=by&&mouse_y<by+48);
  rrect(back,bx,by,60,48,10,hov?blend(accent(),C_WHITE,40):0x2A323E);
  text_big_center(back,label,bx+30,by+16,C_WHITE);
 }
}
static void app_monitor(Window*w){
 int x=w->x+18,y=w->y+48;char line[96],num[16];
 text_bold(back,"Sistema",x,y,C_TEXT);y+=22;
 s_copy(line,"Grafite OS ",96);s_cat(line,OS_VERSION,96);s_cat(line," - x86 32 bit",96);
 text(back,line,x,y,C_MUTED);y+=18;
 fmt_int(num,W);s_copy(line,"Schermo ",96);s_cat(line,num,96);s_cat(line,"x",96);
 fmt_int(num,H);s_cat(line,num,96);text(back,line,x,y,C_MUTED);y+=18;
 fmt_uint(num,ram_kb/1024);s_copy(line,"RAM rilevata: ",96);s_cat(line,num,96);s_cat(line," MB",96);
 text(back,line,x,y,C_MUTED);y+=26;
 text_bold(back,"Memoria kernel",x,y,C_TEXT);y+=20;
 uint32_t used=kmalloc_used(),total=kmalloc_total();
 bar(x,y,w->w-36,total?(int)(used*100/total):0,accent());y+=20;
 fmt_uint(num,used/1024);s_copy(line,num,96);s_cat(line," KB usati su ",96);
 fmt_uint(num,total/1024);s_cat(line,num,96);s_cat(line," KB",96);
 text(back,line,x,y,C_MUTED);y+=26;
 text_bold(back,"Attivita'",x,y,C_TEXT);y+=20;
 fmt_uint(num,timer_seconds());s_copy(line,"Tempo di accensione: ",96);s_cat(line,num,96);s_cat(line," s",96);
 text(back,line,x,y,C_MUTED);y+=18;
 int open=0;for(int i=0;i<APP_COUNT;i++)if(wins[i].open)open++;
 fmt_int(num,open);s_copy(line,"App aperte: ",96);s_cat(line,num,96);
 text(back,line,x,y,C_MUTED);y+=26;
 text_bold(back,"Compatibilita' app",x,y,C_TEXT);y+=20;
 text(back,"Linux ELF: in arrivo (processi)",x,y,C_MUTED);y+=16;
 text(back,"Windows PE: in arrivo",x,y,C_MUTED);y+=16;
 text(back,"macOS Mach-O: in arrivo",x,y,C_MUTED);
}
static void button(int x,int y,int w,int h,const char*label,int hover){
 rrect(back,x,y,w,h,8,hover?blend(accent(),C_WHITE,40):accent());
 text_center(back,label,x+w/2,y+(h-8)/2,C_WHITE);
}

/* Centro Sicurezza difensivo: firewall, password, scansione file in
   memoria con esempi didattici di file travestiti (icona JPG, nome di
   sistema) messi in quarantena. Nessuna funzione offensiva. */
static int firewall_on=1;
static int scan_done=0;
static int password_score(void){
 int len=s_len(password),score=len*8,digit=0,upper=0,lower=0,sym=0;
 for(int i=0;i<len;i++){char c=password[i];
  if(c>='0'&&c<='9')digit=1;
  else if(c>='A'&&c<='Z')upper=1;
  else if(c>='a'&&c<='z')lower=1;
  else sym=1;}
 score+=(digit+upper+lower+sym)*12;
 if(len>=12)score+=16;
 return score>100?100:score;
}
static void run_scan(void){
 scan_done=1;
 serial_write("[sicurezza] scansione completata: 2 file sospetti in quarantena (esempi)\n");
}
static void app_security(Window*w){
 int x=w->x+18,y=w->y+48;char line[96],num[16];
 circle(back,x+16,y+14,16,firewall_on?0x34C759:0xFF453A);
 text_bold(back,"!",x+13,y+10,C_WHITE);
 text_bold(back,firewall_on?"Protezione attiva":"Attenzione: firewall spento",x+44,y+2,C_TEXT);
 text(back,"Centro Sicurezza difensivo di Grafite OS",x+44,y+20,C_MUTED);
 y+=48;
 text_bold(back,"Firewall",x,y,C_TEXT);
 text(back,firewall_on?"Attivo: connessioni in entrata bloccate":"Disattivo",x,y+18,firewall_on?C_MUTED:0xFF9F0A);
 int hov=(mouse_x>w->x+w->w-148&&mouse_x<w->x+w->w-18&&mouse_y>y&&mouse_y<y+34);
 button(w->x+w->w-148,y,130,34,firewall_on?"Disattiva":"Attiva",hov);
 y+=52;
 text_bold(back,"Password",x,y,C_TEXT);
 int sc=password_score();
 bar(x,y+20,220,sc,sc>=70?0x34C759:(sc>=40?0xF5C542:0xFF453A));
 fmt_int(num,sc);s_copy(line,sc>=70?"Forte (":(sc>=40?"Media (":"Debole ("),96);s_cat(line,num,96);s_cat(line,"/100)",96);
 text(back,line,x+232,y+22,C_MUTED);
 y+=52;
 text_bold(back,"Rete e porte",x,y,C_TEXT);
 text(back,"Nessun driver di rete, nessuna porta in ascolto",x,y+18,C_MUTED);
 y+=48;
 text_bold(back,"Scansione file",x,y,C_TEXT);
 int hov2=(mouse_x>w->x+w->w-168&&mouse_x<w->x+w->w-18&&mouse_y>y-6&&mouse_y<y+28);
 button(w->x+w->w-168,y-6,150,34,"Avvia scansione",hov2);
 y+=24;
 if(!scan_done){
  text(back,"Controlla nomi di sistema finti e icone travestite.",x,y,C_MUTED);
 }else{
  text(back,"Leggimi.txt, Roadmap.txt, kernel.bin: puliti",x,y,0x7EE787);y+=17;
  text(back,"Server.exe (icona JPG): SOSPETTO, in quarantena",x,y,0xFF9F0A);y+=17;
  text(back,"svchost.exe (nome di sistema): SOSPETTO, quarantena",x,y,0xFF9F0A);y+=17;
  text(back,"Esempi didattici: nessun file vero e' stato eseguito.",x,y,C_MUTED);
 }
}

/* Emulatore nativo: associazione per estensione e doppio click nel Finder.
   Core giocabile oggi: CHIP-8. Gli altri formati vengono riconosciuti e
   il core arriva passo passo (GB, NES, GBA, DS, 3DS): niente giochi finti. */
static char emu_rom[48]="Grafite.ch8";
static const char*emu_console="CHIP-8";
static int emu_supported=1,emu_controller=1;
static uint8_t chip_mem[4096],chip_v[16],chip_gfx[64*32],chip_keys[16];
static uint16_t chip_i=0,chip_pc=0x200,chip_stack[16];
static int chip_sp=0,chip_delay=0,chip_sound=0,emu_started=0;
static const uint8_t chip_rom[]={
 0x00,0xE0,0x60,0x05,0x61,0x05,0xA2,0x30,0xD0,0x15,0x64,0xFF,
 0x74,0xFF,0x34,0x00,0x12,0x0C,0xD0,0x15,0x70,0x01,0x30,0x3C,
 0x12,0x1C,0x60,0x00,0x71,0x01,0x31,0x1B,0x12,0x08,0x61,0x00,
 0x12,0x08,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
 0xF0,0x90,0x90,0x90,0xF0};
static const uint8_t chip_font[80]={
 0xF0,0x90,0x90,0x90,0xF0,0x20,0x60,0x20,0x20,0x70,0xF0,0x10,0xF0,0x80,0xF0,
 0xF0,0x10,0xF0,0x10,0xF0,0x90,0x90,0xF0,0x10,0x10,0xF0,0x80,0xF0,0x10,0xF0,
 0xF0,0x80,0xF0,0x90,0xF0,0xF0,0x10,0x20,0x40,0x40,0xF0,0x90,0xF0,0x90,0xF0,
 0xF0,0x90,0xF0,0x10,0xF0,0xF0,0x90,0xF0,0x90,0x90,0xE0,0x90,0xE0,0x90,0xE0,
 0xF0,0x80,0x80,0x80,0xF0,0xE0,0x90,0x90,0x90,0xE0,0xF0,0x80,0xF0,0x80,0xF0,
 0xF0,0x80,0xF0,0x80,0x80};
int s_ends(const char*s,const char*suf){
 int a=s_len(s),b=s_len(suf);if(b>a)return 0;
 for(int i=0;i<b;i++){char ca=s[a-b+i],cb=suf[i];
  if(ca>='A'&&ca<='Z')ca+=32;
  if(cb>='A'&&cb<='Z')cb+=32;
  if(ca!=cb)return 0;}
 return 1;
}
static void chip_reset(void){
 for(int i=0;i<4096;i++)chip_mem[i]=0;
 for(int i=0;i<80;i++)chip_mem[i]=chip_font[i];
 for(unsigned i=0;i<sizeof(chip_rom);i++)chip_mem[0x200+i]=chip_rom[i];
 for(int i=0;i<16;i++){chip_v[i]=0;chip_keys[i]=0;}
 for(int i=0;i<64*32;i++)chip_gfx[i]=0;
 chip_i=0;chip_pc=0x200;chip_sp=0;chip_delay=0;chip_sound=0;emu_started=1;
}
static void emu_open_rom(const char*name){
 s_copy(emu_rom,name,48);emu_supported=0;
 if(s_ends(name,".ch8")){emu_console="CHIP-8";emu_supported=1;chip_reset();}
 else if(s_ends(name,".gb")||s_ends(name,".gbc"))emu_console="Game Boy / Color";
 else if(s_ends(name,".gba"))emu_console="Game Boy Advance";
 else if(s_ends(name,".nds"))emu_console="Nintendo DS";
 else if(s_ends(name,".3ds")||s_ends(name,".cia"))emu_console="Nintendo 3DS";
 else if(s_ends(name,".nes"))emu_console="NES";
 else if(s_ends(name,".sfc")||s_ends(name,".smc"))emu_console="Super Nintendo";
 else if(s_ends(name,".iso")||s_ends(name,".cue"))emu_console="Disco console";
 else emu_console="Formato sconosciuto";
 serial_write("[emulatore] ");serial_write(emu_rom);serial_write(" -> ");
 serial_write(emu_console);serial_write(emu_supported?" (core attivo)\n":" (core in arrivo)\n");
 open_app(APP_EMU);
}
static void chip_step(void){
 uint16_t op=(chip_mem[chip_pc]<<8)|chip_mem[chip_pc+1];
 int x=(op>>8)&15,y=(op>>4)&15,n=op&15,nn=op&255,nnn=op&4095;
 chip_pc+=2;
 switch(op&0xF000){
  case 0x0000:
   if(op==0x00E0)for(int i=0;i<64*32;i++)chip_gfx[i]=0;
   else if(op==0x00EE&&chip_sp>0)chip_pc=chip_stack[--chip_sp];
   break;
  case 0x1000:chip_pc=nnn;break;
  case 0x2000:if(chip_sp<16)chip_stack[chip_sp++]=chip_pc;chip_pc=nnn;break;
  case 0x3000:if(chip_v[x]==nn)chip_pc+=2;break;
  case 0x4000:if(chip_v[x]!=nn)chip_pc+=2;break;
  case 0x5000:if(chip_v[x]==chip_v[y])chip_pc+=2;break;
  case 0x6000:chip_v[x]=nn;break;
  case 0x7000:chip_v[x]+=nn;break;
  case 0x8000:
   if(n==0)chip_v[x]=chip_v[y];
   else if(n==1)chip_v[x]|=chip_v[y];
   else if(n==2)chip_v[x]&=chip_v[y];
   else if(n==3)chip_v[x]^=chip_v[y];
   else if(n==4){int r=chip_v[x]+chip_v[y];chip_v[15]=r>255;chip_v[x]=r;}
   else if(n==5){chip_v[15]=chip_v[x]>=chip_v[y];chip_v[x]-=chip_v[y];}
   else if(n==6){chip_v[15]=chip_v[x]&1;chip_v[x]>>=1;}
   else if(n==7){chip_v[15]=chip_v[y]>=chip_v[x];chip_v[x]=chip_v[y]-chip_v[x];}
   else if(n==0xE){chip_v[15]=(chip_v[x]>>7)&1;chip_v[x]<<=1;}
   break;
  case 0x9000:if(chip_v[x]!=chip_v[y])chip_pc+=2;break;
  case 0xA000:chip_i=nnn;break;
  case 0xB000:chip_pc=nnn+chip_v[0];break;
  case 0xC000:chip_v[x]=(uint8_t)(timer_ticks()&nn);break;
  case 0xD000:{
   chip_v[15]=0;
   for(int row=0;row<n;row++){
    uint8_t bits=chip_mem[chip_i+row];
    for(int col=0;col<8;col++)if(bits&(0x80>>col)){
     int px=(chip_v[x]+col)%64,py=(chip_v[y]+row)%32;
     if(chip_gfx[py*64+px])chip_v[15]=1;
     chip_gfx[py*64+px]^=1;
    }
   }
   break;}
  case 0xE000:
   if(nn==0x9E&&chip_keys[chip_v[x]&15])chip_pc+=2;
   else if(nn==0xA1&&!chip_keys[chip_v[x]&15])chip_pc+=2;
   break;
  case 0xF000:
   if(nn==0x07)chip_v[x]=chip_delay;
   else if(nn==0x15)chip_delay=chip_v[x];
   else if(nn==0x18)chip_sound=chip_v[x];
   else if(nn==0x1E)chip_i+=chip_v[x];
   else if(nn==0x29)chip_i=(chip_v[x]&15)*5;
   else if(nn==0x33){chip_mem[chip_i]=chip_v[x]/100;chip_mem[chip_i+1]=(chip_v[x]/10)%10;chip_mem[chip_i+2]=chip_v[x]%10;}
   else if(nn==0x55)for(int i=0;i<=x;i++)chip_mem[chip_i+i]=chip_v[i];
   else if(nn==0x65)for(int i=0;i<=x;i++)chip_v[i]=chip_mem[chip_i+i];
   break;
 }
}
static void app_emu(Window*w){
 int x=w->x+18,y=w->y+48;char line[96];
 s_copy(line,emu_rom,96);s_cat(line,"  -  ",96);s_cat(line,emu_console,96);
 draw_file_icon(emu_rom,x,y-8,32);
 text_bold(back,line,x+42,y,C_TEXT);y+=32;
 if(emu_supported){
  if(!emu_started)chip_reset();
  for(int i=0;i<12;i++)chip_step();
  if(chip_delay>0)chip_delay--;
  if(chip_sound>0)chip_sound--;
  int sx=x+12,sy=y,scale=7;
  rrect(back,sx-8,sy-8,64*scale+16,32*scale+16,10,0x0D1117);
  for(int py=0;py<32;py++)for(int px=0;px<64;px++)
   if(chip_gfx[py*64+px])rect(back,sx+px*scale,sy+py*scale,scale-1,scale-1,0x7EE787);
  y+=32*scale+24;
  text(back,"Core CHIP-8 attivo. Tasti: 1234 QWER ASDF ZXCV",x,y,C_MUTED);
  if(emu_controller){
   int cx=x+70,cy=y+34;
   rrect(back,cx-58,cy-8,300,64,24,0x2A323E);
   text(back,"+",cx-34,cy+16,C_WHITE);
   const char*btns="ABXY";const uint32_t bc[4]={0xFF453A,0xF5C542,0x2E9BE6,0x34C759};
   for(int i=0;i<4;i++){
    circle(back,cx+150+(i%2)*44,cy+8+(i/2)*30,13,bc[i]);
    char lab[2]={btns[i],0};text_center(back,lab,cx+150+(i%2)*44,cy+4+(i/2)*30,C_WHITE);
   }
   text(back,"Controller remoto: i tasti arrivano dal server",cx-44,cy+62,C_MUTED);
  }
 }else{
  text(back,"Formato riconosciuto dal sistema.",x,y,C_TEXT);y+=22;
  text(back,"Il core di questa console non e' ancora pronto:",x,y,C_MUTED);y+=18;
  text(back,"arriva passo passo, senza giochi finti.",x,y,C_MUTED);y+=30;
  text_bold(back,"Ordine dei core",x,y,C_TEXT);y+=22;
  text(back,"CHIP-8 attivo  ->  Game Boy  ->  NES  ->  GBA",x,y,C_MUTED);y+=18;
  text(back,"->  Nintendo DS  ->  Nintendo 3DS",x,y,C_MUTED);y+=30;
  text(back,"Prova ora Grafite.ch8 in Download con doppio click.",x,y,0x7EE787);
 }
}

static char browser_url[64]="grafite://home";static int browser_len=14;
static char browser_page[8192];static int browser_page_len=0;
static void browser_fetch(void){
 browser_page_len=0;browser_page[0]=0;
 const char*u=browser_url;
 if(s_starts(u,"http://"))u+=7;
 char host[64];int hi=0;
 while(u[hi]&&u[hi]!='/'&&hi<63){host[hi]=u[hi];hi++;}
 host[hi]=0;
 const char*path=u[hi]=='/'?u+hi:"/";
 int n=net_http_get(host,path,browser_page,sizeof(browser_page)-1);
 if(n>0){browser_page_len=n;}
 else s_copy(browser_page,"Errore di rete: controlla IP e indirizzo (solo http, niente https)",sizeof(browser_page));
}
static void app_browser(Window*w){
 int x=w->x+18,y=w->y+44;
 rrect(back,x,y,w->w-36,34,9,0x0D1117);
 text(back,browser_url,x+12,y+11,C_TEXT);
 text(back,"Invio per andare",x+w->w-150,y+11,C_MUTED);
 y+=52;
 if(s_eq(browser_url,"grafite://home")){
  text_bold(back,"Grafite Home",x,y,C_TEXT);y+=28;
  text(back,"Pagine interne, senza tracciamento.",x,y,C_MUTED);y+=30;
  const char*links[4]={"grafite://download  -  giochi e app","grafite://sicurezza  -  Centro Sicurezza","grafite://info  -  Info su Grafite","grafite://server  -  server remoto"};
  for(int i=0;i<4;i++){text(back,links[i],x,y,0x5AC8FA);y+=24;}
  y+=10;
  text(back,"Rete e1000 attiva con DHCP.",x,y,C_MUTED);y+=18;
  text(back,"TCP/IP, DNS e HTTP attivi: prova http://example.com",x,y,C_MUTED);
 }else if(s_eq(browser_url,"grafite://server")){
  text_bold(back,"Server remoto Grafite",x,y,C_TEXT);y+=28;
  text(back,server_autostart?"Avvio automatico: attivo":"Avvio automatico: spento",x,y,C_TEXT);y+=24;
  text(back,"Indirizzo: in attesa del driver di rete",x,y,C_MUTED);y+=24;
  text(back,"Quando la rete sara' attiva, l'IP comparira'",x,y,C_MUTED);y+=18;
  text(back,"nella barra in alto e collegandoti vedrai",x,y,C_MUTED);y+=18;
  text(back,"schermo e controller stile Steam Deck.",x,y,C_MUTED);
 }else if(s_eq(browser_url,"grafite://sicurezza")){
  text_bold(back,"Centro Sicurezza",x,y,C_TEXT);y+=28;
  text(back,firewall_on?"Firewall attivo":"Firewall spento",x,y,C_TEXT);y+=24;
  text(back,"Apri l'app Sicurezza per scansione e password.",x,y,C_MUTED);
 }else if(s_eq(browser_url,"grafite://download")){
  text_bold(back,"Download",x,y,C_TEXT);y+=28;
  text(back,"Giochi console e app esterne nel Finder,",x,y,C_MUTED);y+=18;
  text(back,"doppio click per aprire con l'icona Grafite.",x,y,C_MUTED);
 }else if(s_eq(browser_url,"grafite://info")){
  text_bold(back,"Grafite OS alfa 0.3",x,y,C_TEXT);y+=28;
  text(back,"Desktop stile macOS, OS da zero.",x,y,C_MUTED);y+=18;
  text(back,"Niente pubblicita', account o tracciamento.",x,y,C_MUTED);
 }else if(browser_page[0]){
  /* testo pagina: salta header HTTP e tag HTML semplici */
  const char*q=browser_page;
  const char*body=q;
  for(int i=0;q[i]&&q[i+1]&&q[i+2]&&q[i+3];i++)
   if(q[i]=='\r'&&q[i+1]=='\n'&&q[i+2]=='\r'&&q[i+3]=='\n'){body=q+i+4;break;}
  int col=0,lines=0,in_tag=0;
  char line[80];int lo=0;
  for(int i=0;body[i]&&lines<18;i++){
   char c=body[i];
   if(c=='<'){in_tag=1;continue;}
   if(c=='>'){in_tag=0;continue;}
   if(in_tag)continue;
   if(c=='\n'||c=='\r'||col>=72){
    line[lo]=0;
    if(lo>0){text(back,line,x,y,C_TEXT);y+=17;lines++;}
    lo=0;col=0;
    if(c=='\n'||c=='\r')continue;
   }
   if(c>=32&&c<127){line[lo++]=c;col++;}
  }
  line[lo]=0;if(lo&&lines<18)text(back,line,x,y,C_TEXT);
 }else{
  text_bold(back,"Internet vero attivo",x,y,C_TEXT);y+=28;
  text(back,"Scrivi un indirizzo http e premi Invio,",x,y,C_MUTED);y+=18;
  text(back,"esempio: http://example.com",x,y,0x5AC8FA);y+=24;
  text(back,"HTTPS non ancora supportato.",x,y,C_MUTED);
 }
}

static int remote_timer=0;
static void app_remote(Window*w){
 int x=w->x+18,y=w->y+44;
 /* telefono */
 int px=x,py=y,pw=240,ph=380;
 rrect(back,px,py,pw,ph,28,0x11161D);
 rrect(back,px+8,py+8,pw-16,ph-16,22,0x2A1A12);
 char clk[16];clock_string(clk,0);
 text_big_center(back,clk,px+pw/2,py+26,C_WHITE);
 text_center(back,"Controlla Grafite",px+pw/2,py+54,C_WHITE);
 text_center(back,"dal telefono",px+pw/2,py+70,C_MUTED);
 /* launcher app */
 for(int i=0;i<APP_COUNT;i++){
  int gx=px+24+(i%4)*52,gy=py+96+(i/4)*58;
  rrect(back,gx,gy,42,42,11,app_colors[i]);
  draw_app_icon(i,gx,gy,42);
 }
 int wy=py+96+3*58+6;
 rrect(back,px+20,wy,pw-40,44,12,0x1B2027);
 text(back,"Agente Dino: pronto",px+32,wy+8,C_TEXT);
 char line[64],num[16];fmt_int(num,remote_timer);
 s_copy(line,"Timer ",64);s_cat(line,num,64);s_cat(line,"s   Musica: nessuna",64);
 text(back,line,px+32,wy+26,C_MUTED);
 /* pannello destro */
 int rx=x+270;
 text_bold(back,"Grafite Remoto",rx,y,C_TEXT);
 text(back,"Server automatico all'avvio",rx,y+26,server_autostart?0x7EE787:C_MUTED);
 text(back,"Indirizzo nella barra in alto:",rx,y+52,C_MUTED);
 {char ips[24],line2[48];net_ip_string(ips);s_copy(line2,"http://",48);s_cat(line2,ips,48);s_cat(line2,":8080",48);text_bold(back,line2,rx,y+72,C_TEXT);}
 text(back,"Con il driver di rete l'IP sara' vero",rx,y+96,C_MUTED);
 text(back,"e dal telefono potrai:",rx,y+122,C_TEXT);
 const char*feats[6]={"- avviare le app (launcher)","- dock nascosta e widget",
  "- timer, musica, stato agente","- manopole di controllo",
  "- slider ai bordi: volume/luminosita'","- controller stile Steam Deck"};
 for(int i=0;i<6;i++)text(back,feats[i],rx,y+146+i*22,C_MUTED);
 text(back,"Tocca un'icona nel telefono:",rx,y+292,C_TEXT);
 text(back,"l'app si apre davvero in Grafite.",rx,y+312,C_MUTED);
}

static int connect_clip=1,connect_screen=1,connect_files=1,connect_notif=1;
static void app_connect(Window*w){
 int x=w->x+18,y=w->y+44;
 text_bold(back,"Grafite Connect",x,y,C_TEXT);
 text(back,"Come iPhone e Mac, ma per tutti i dispositivi",x,y+22,C_MUTED);
 /* codice pairing con motivo QR */
 int qx=x,qy=y+56,qs=150;
 rrect(back,qx,qy,qs,qs,12,C_WHITE);
 uint32_t seed=0x47A17E;
 for(int i=0;i<15;i++)for(int j=0;j<15;j++){
  seed=seed*1103515245+12345;
  if((seed>>16)&1)rect(back,qx+10+i*9,qy+10+j*9,8,8,C_BLACK);
 }
 rect(back,qx+10,qy+10,27,27,C_BLACK);rect(back,qx+16,qy+16,15,15,C_WHITE);
 rect(back,qx+qs-37,qy+10,27,27,C_BLACK);rect(back,qx+qs-31,qy+16,15,15,C_WHITE);
 rect(back,qx+10,qy+qs-37,27,27,C_BLACK);rect(back,qx+16,qy+qs-31,15,15,C_WHITE);
 text_bold(back,"Codice: 472 913",qx,qy+qs+14,C_TEXT);
 {char ips[24],line2[48];net_ip_string(ips);s_copy(line2,ips,48);s_cat(line2,":8080/connect",48);text(back,line2,qx,qy+qs+36,C_MUTED);}
 int rx=x+190;
 text_bold(back,"Dispositivi",rx,y+56,C_TEXT);
 const char*devs[4]={"iPhone - app Grafite Connect","Android - APK Grafite Connect",
  "Mac - app Grafite Connect","Windows - app Grafite Connect"};
 for(int i=0;i<4;i++){
  circle(back,rx+8,y+86+i*30,5,0x8E8E93);
  text(back,devs[i],rx+22,y+82+i*30,C_TEXT);
 }
 text(back,"In attesa del driver di rete per il pairing vero",rx,y+212,C_MUTED);
 text_bold(back,"Condivisione",rx,y+244,C_TEXT);
 const char*togs[4]={"Copia e incolla universale","Condivisione schermo",
  "File e foto (AirDrop stile)","Notifiche e Handoff"};
 int vals[4]={connect_clip,connect_screen,connect_files,connect_notif};
 for(int i=0;i<4;i++){
  int ty=y+272+i*34;
  text(back,togs[i],rx,ty+3,C_TEXT);
  rrect(back,rx+330,ty,44,20,10,vals[i]?0x34C759:0x48484A);
  circle(back,rx+330+(vals[i]?34:10),ty+10,8,C_WHITE);
 }
}

/* Ambienti sviluppatore: scelti allo startup, installati in Grafite. */
static const char*dev_names[8]={"Web (Node, npm, VS Code)","Python (pip, venv)",
 "Java (JDK, Maven, Gradle)","C/C++ (gcc, clang, make, CMake)",
 "Rust (cargo, rustup)","Go (go, moduli)","Mobile (Android SDK, Flutter)",
 "Giochi (emulatori, Godot, Unity)"};
static int dev_selected=0xFF,dev_installed=0,dev_installing=0,dev_progress=0;
static void app_dev(Window*w){
 int x=w->x+18,y=w->y+44;
 text_bold(back,"Ambienti sviluppatore",x,y,C_TEXT);
 text(back,"Tutte le app e gli strumenti per programmare",x,y+22,C_MUTED);
 for(int i=0;i<8;i++){
  int ry=y+56+i*38;
  rrect(back,x,ry,w->w-36,32,9,0x1A2029);
  circle(back,x+18,ry+16,8,(dev_installed>>i&1)?0x34C759:0x48484A);
  text(back,dev_names[i],x+36,ry+11,C_TEXT);
  text(back,(dev_installed>>i&1)?"Installato":"Non installato",
       x+w->w-170,ry+11,(dev_installed>>i&1)?0x7EE787:C_MUTED);
 }
 int by=y+56+8*38+8;
 button(x,by,190,36,"Installa tutto",0);
 button(x+206,by,230,36,"Scegli allo startup",0);
 if(dev_installing){
  bar(x,by+48,w->w-36,dev_progress,accent());
 }
}
static void app_settings(Window*w){
 int x=w->x+18,y=w->y+48;
 text_bold(back,"Sfondo",x,y,C_TEXT);y+=22;
 for(int i=0;i<4;i++){
  int sx=x+i*96;
  rrect(back,sx,y,84,54,8,themes[i].top);
  circle_alpha(back,sx+62,y+16,22,themes[i].blob1,140);
  circle_alpha(back,sx+20,y+42,18,themes[i].blob2,140);
  if(i==theme_idx){hline(back,sx,y+58,84,accent());hline(back,sx,y+59,84,accent());}
  text_center(back,theme_names[i],sx+42,y+64,i==theme_idx?C_TEXT:C_MUTED);
 }
 y+=96;
 text_bold(back,"Utente",x,y,C_TEXT);y+=22;
 char line[96];s_copy(line,"Nome: ",96);s_cat(line,username,96);text(back,line,x,y,C_MUTED);y+=18;
 text(back,"Password: impostata nel setup",x,y,C_MUTED);y+=30;
 int hov=(mouse_x>x&&mouse_x<x+150&&mouse_y>y&&mouse_y<y+34);
 button(x,y,150,34,"Blocca schermo",hov);
 int hov2=(mouse_x>x+166&&mouse_x<x+316&&mouse_y>y&&mouse_y<y+34);
 button(x+166,y,150,34,"Info su Grafite",hov2);
 y+=50;
 text_bold(back,"Colore accento",x,y,C_TEXT);
 for(int i=0;i<5;i++){
  circle(back,x+12+i*44,y+32,12,accent_colors[i]);
  if(i==accent_idx)circle(back,x+12+i*44,y+32,4,C_WHITE);
 }
 text(back,"Tema",x+236,y+28,accent_idx<0?C_TEXT:C_MUTED);
 y+=58;
 text_bold(back,"Personalizzazione",x,y,C_TEXT);y+=22;
 const char*togs[6]={"Magnification dock","Widget sul desktop","Widget schermata di blocco",
  "Server remoto automatico","Blocco con PIN (off = password)","Stile testo grande"};
 int vals[6]={dock_magnify,desktop_widgets,lock_widgets,server_autostart,lock_method,font_style};
 for(int i=0;i<6;i++){
  text(back,togs[i],x,y+3,C_TEXT);
  int tx=x+360;
  rrect(back,tx,y,44,20,10,vals[i]?0x34C759:0x48484A);
  circle(back,tx+(vals[i]?34:10),y+10,8,C_WHITE);
  y+=24;
 }
 text(back,"Impronta digitale: non disponibile su questa macchina",x,y+2,C_MUTED);
}
static void app_info(Window*w){
 int cx=w->x+w->w/2,y=w->y+52;
 circle(back,cx,y+34,36,accent());
 text_big_center(back,"G",cx,y+26,C_WHITE);
 text_big_center(back,OS_NAME,cx,y+88,C_TEXT);
 text_center(back,OS_VERSION,cx,y+116,C_MUTED);
 char line[96],num[16];
 fmt_int(num,W);s_copy(line,"Schermo ",96);s_cat(line,num,96);s_cat(line,"x",96);
 fmt_int(num,H);s_cat(line,num,96);s_cat(line," - kernel x86 32 bit",96);
 text_center(back,line,cx,y+146,C_MUTED);
 text_center(back,"Niente pubblicita', account o tracciamento.",cx,y+168,C_MUTED);
 text_center(back,"App Linux / Windows / Mac:",cx,y+196,C_TEXT);
 text_center(back,"processi e caricatori in arrivo,",cx,y+212,C_MUTED);
 text_center(back,"un passo alla volta (ROADMAP.md).",cx,y+228,C_MUTED);
}
static void draw_app_content(int app,Window*w){
 switch(app){
  case APP_FINDER:app_finder(w);break;
  case APP_TERMINAL:app_terminal(w);break;
  case APP_NOTES:app_notes(w);break;
  case APP_CALC:app_calc(w);break;
  case APP_MONITOR:app_monitor(w);break;
  case APP_SECURITY:app_security(w);break;
  case APP_EMU:app_emu(w);break;
  case APP_BROWSER:app_browser(w);break;
  case APP_REMOTE:app_remote(w);break;
  case APP_CONNECT:app_connect(w);break;
  case APP_DEV:app_dev(w);break;
  case APP_SETTINGS:app_settings(w);break;
  case APP_INFO:app_info(w);break;
 }
}
static void draw_window(int app){
 Window*w=&wins[app]; if(!w->open||w->minimized)return;
 rect_alpha(back,w->x+7,w->y+9,w->w,w->h,C_BLACK,110);
 rrect(back,w->x,w->y,w->w,w->h,12,C_WIN);
 rrect(back,w->x,w->y,w->w,30,12,app==focused_app?C_TITLE:0x14181F);
 rect(back,w->x,w->y+18,w->w,12,app==focused_app?C_TITLE:0x14181F);
 hline(back,w->x,w->y+30,w->w,C_BORDER);
 circle(back,w->x+16,w->y+15,6,C_RED);
 circle(back,w->x+36,w->y+15,6,C_YELLOW);
 circle(back,w->x+56,w->y+15,6,C_GREEN);
 if(mouse_x>w->x+8&&mouse_x<w->x+64&&mouse_y>w->y+6&&mouse_y<w->y+24){
  text_center(back,"x",w->x+16,w->y+11,0x7A1F1A);
  text_center(back,"-",w->x+36,w->y+11,0x7A5A00);
  text_center(back,"+",w->x+56,w->y+11,0x14532D);
 }
 text_center(back,app_names[app],w->x+w->w/2,w->y+11,app==focused_app?C_TEXT:C_MUTED);
 draw_app_content(app,w);
}

/* ---------- desktop, barra menu, dock ---------- */
#define MENUBAR_H 28
#define DOCK_H 68
static int dock_geom(int*dx,int*dy,int*dw){
 int item=56;int dwv=(APP_COUNT+3)*item+24;
 *dx=W/2-dwv/2;*dy=H-DOCK_H-8;*dw=dwv;return item;
}
static int dock_icon_at(int mx,int my){
 int dx,dy,dw;int item=dock_geom(&dx,&dy,&dw);
 if(my<dy||my>dy+DOCK_H)return -1;
 for(int i=0;i<APP_COUNT+3;i++){
  int ix=dx+8+i*item+(i>=APP_COUNT?8:0);
  if(mx>=ix&&mx<ix+48)return i;
 }
 return -1;
}
static void draw_dock(void){
 int dx,dy,dw;int item=dock_geom(&dx,&dy,&dw);
 rect_alpha(back,dx,dy,dw,DOCK_H,0x11161D,205);
 rrect(back,dx,dy,dw,DOCK_H,16,blend(0x1B2027,C_WHITE,10));
 hline(back,dx+14,dy,dw-28,0x4A5564);
 int hov=dock_icon_at(mouse_x,mouse_y);
 vline(back,dx+8+APP_COUNT*item+2,dy+10,DOCK_H-20,0x4A5564);
 for(int i=0;i<APP_COUNT+3;i++){
  int sz=46;
  if(dock_magnify){if(i==hov)sz=56;else if(i==hov-1||i==hov+1)sz=51;}
  int ix=dx+8+i*item+(i>=APP_COUNT?8:0)+(48-sz)/2;
  int iy=dy+8+(46-sz);
  rect_alpha(back,ix+3,iy+4,sz,sz,C_BLACK,90);
  if(i<APP_COUNT){
   rrect(back,ix,iy,sz,sz,12,app_colors[i]);
   rect_alpha(back,ix+5,iy+4,sz-10,10,C_WHITE,55);
   draw_app_icon(i,ix,iy,sz);
   if(wins[i].open)circle(back,dx+8+i*item+24,dy+DOCK_H-6,2,C_WHITE);
  }else if(i<APP_COUNT+2){ /* cartella nel dock */
   rrect(back,ix,iy+8,sz,sz-14,8,0x2E9BE6);
   rrect(back,ix,iy+2,sz/2,12,6,0x5AC8FA);
   rect_alpha(back,ix+4,iy+12,sz-8,8,C_WHITE,60);
  }else{ /* cestino */
   rrect(back,ix+6,iy+10,sz-12,sz-14,6,0xC7C7CC);
   rect(back,ix+2,iy+6,sz-4,5,0x8E8E93);
   for(int k=0;k<3;k++)vline(back,ix+14+k*10,iy+16,sz-24,0x636366);
  }
  if(i==hov&&widget_app<0){
   const char*nm=i<APP_COUNT?app_names[i]:(i==APP_COUNT?"Documenti":i==APP_COUNT+1?"Download":"Cestino");
   int tw=s_len(nm)*8+16;int cx=dx+8+i*item+(i>=APP_COUNT?8:0)+24;
   rrect(back,cx-tw/2,dy-30,tw,22,6,0x11161D);
   text_center(back,nm,cx,dy-23,C_WHITE);
  }
 }
}
static void draw_menubar(void){
 rect_alpha(back,0,0,W,MENUBAR_H,0x11161D,215);
 hline(back,0,MENUBAR_H,W,0x39434F);
 circle(back,18,14,8,accent());text_center(back,"G",18,10,C_WHITE);
 text_bold(back,OS_NAME,34,10,C_WHITE);
 const char*app=focused_app>=0?app_names[focused_app]:"Finder";
 text_bold(back,app,118,10,C_TEXT);
 text(back,"File    Modifica    Vista    Aiuto",118+s_len(app)*8+26,10,C_MUTED);
 char clk[16],dat[16];clock_string(clk,0);date_string(dat);
 /* server remoto + IP vero da DHCP */
 circle(back,W-452,14,5,net_ready()?0x34C759:0x8E8E93);
 {char ips[24];net_ip_string(ips);text(back,ips,W-442,10,C_MUTED);}
 /* wifi spento */
 for(int i=0;i<3;i++)circle(back,W-372,18-i*5,2,C_MUTED);
 /* batteria: nessuna in QEMU, alimentazione AC */
 rrect(back,W-352,8,26,13,3,0x48484A);rect(back,W-349,11,16,7,0x34C759);
 rect(back,W-325,12,3,5,0x8E8E93);
 /* volume */
 rect(back,W-308,11,5,7,C_TEXT);
 for(int i=0;i<3;i++)rect(back,W-300+i*3,9+i*2,2,11-i*4,C_TEXT);
 /* luminosita' */
 circle(back,W-272,14,5,0xF5C542);
 for(int i=0;i<4;i++){rect(back,W-274,3,4,4,0xF5C542);rect(back,W-274,21,4,4,0xF5C542);
  rect(back,W-283,12,4,4,0xF5C542);rect(back,W-261,12,4,4,0xF5C542);}
 char right[64];s_copy(right,dat,64);s_cat(right,"  ",64);s_cat(right,clk,64);
 text(back,right,W-s_len(right)*8-14,10,C_TEXT);
 if(menu_open){
  rrect(back,8,MENUBAR_H+4,220,104,10,0x1B2027);
  hline(back,8,MENUBAR_H+4,220,C_BORDER);
  text(back,"Info su Grafite OS",24,MENUBAR_H+18,C_TEXT);
  text(back,"Blocca schermo",24,MENUBAR_H+48,C_TEXT);
  text(back,"Riavvia...",24,MENUBAR_H+78,C_TEXT);
 }
}
static int dice_value=6;
static void roll_dice(void){
 dice_value=(int)(timer_ticks()%6)+1;
 serial_write("[widget] dado: ");char n[4];fmt_int(n,dice_value);serial_write(n);serial_write("\n");
}
static void draw_widget(void){
 int x=24,y=H-196;
 rect_alpha(back,x,y,154,96,C_BLACK,90);
 rrect(back,x,y,154,96,14,0x1B2027);
 text(back,"Widget dado",x+14,y+12,C_MUTED);
 char num[4];fmt_int(num,dice_value);
 rrect(back,x+14,y+32,44,44,10,accent());
 text_big_center(back,num,x+36,y+46,C_WHITE);
 text(back,"Clicca per",x+70,y+40,C_TEXT);
 text(back,"tirare",x+70,y+56,C_TEXT);
}
static void draw_desktop_icons(void){
 const char*names[2]={"Grafite HD","Documenti"};
 for(int i=0;i<2;i++){
  int x=W-96,y=48+i*92;
  rrect(back,x+14,y,44,36,8,i==0?0x9AA7B4:0x2E9BE6);
  rect_alpha(back,x+18,y+4,36,8,C_WHITE,60);
  text_center(back,names[i],x+36,y+44,C_WHITE);
 }
}

/* Widget nel dock per ogni app: passa il mouse sull'icona e il widget
   si apre sopra il dock con dati veri e azioni rapide. */
static void lock_screen(void);
static int widget_pinned=-1,calc_focus=0,calc_copied=0;
static char calc_input[48]="9.99*2";static int calc_len=6;
static char clipboard[64]="";
static const char*widget_btn[APP_COUNT][2]={
 {"Download","Applicazioni"},{"Apri","Aiuto"},{"Apri","Nuova nota"},
 {"Copia","Apri app"},{"Apri Monitor","Blocca"},{"Firewall on/off","Scansione"},
 {"Gioca CHIP-8","Download"},{"Apri Browser","Download"},{"Apri Remoto","Server"},{"Apri Connect","Copia appunti"},{"Apri Sviluppo","Installa tutto"},{"Sfondo successivo","Accento successivo"},
 {"Apri Info","Blocca schermo"}};
/* valutazione con decimali, valori in centesimi */
static const char*eval_p;static int eval_err;
static int eval_expr(void);
static int eval_factor(void){
 while(*eval_p==' ')eval_p++;
 if(*eval_p=='('){eval_p++;int v=eval_expr();if(*eval_p==')')eval_p++;return v;}
 if(*eval_p=='-'){eval_p++;return -eval_factor();}
 if(*eval_p=='+'){eval_p++;return eval_factor();}
 int v=0,any=0;
 while(*eval_p>='0'&&*eval_p<='9'){v=v*10+(*eval_p-'0');eval_p++;any=1;}
 v*=100;
 if(*eval_p=='.'||*eval_p==','){
  eval_p++;int scale=10;
  while(*eval_p>='0'&&*eval_p<='9'){if(scale>=1)v+=(*eval_p-'0')*scale;scale/=10;eval_p++;any=1;}
 }
 if(!any)eval_err=1;
 return v;
}
static int eval_term(void){
 int v=eval_factor();
 for(;;){while(*eval_p==' ')eval_p++;
  if(*eval_p=='*'){eval_p++;v=v*eval_factor()/100;}
  else if(*eval_p=='/'){eval_p++;int d=eval_factor();v=d?v*100/d:0;if(!d)eval_err=1;}
  else return v;}
}
static int eval_expr(void){
 int v=eval_term();
 for(;;){while(*eval_p==' ')eval_p++;
  if(*eval_p=='+'){eval_p++;v+=eval_term();}
  else if(*eval_p=='-'){eval_p++;v-=eval_term();}
  else return v;}
}
static void fmt_money(char*out,int cents){
 char a[16],b[4];int neg=cents<0;if(neg)cents=-cents;
 fmt_int(a,cents/100);fmt_2(b,cents%100);
 s_copy(out,neg?"-":"",32);s_cat(out,a,32);s_cat(out,".",32);s_cat(out,b,32);
 if(b[1]=='0'){int l=s_len(out);out[l-1]=0;if(b[0]=='0')out[l-2]=0;}
}
static int widget_geom(int app,int*x,int*y,int*w,int*h){
 int dx,dy,dw;dock_geom(&dx,&dy,&dw);
 *w=320;*h=168;
 int cx=dx+8+app*56+24;
 *x=cx-*w/2;if(*x<8)*x=8;if(*x+*w>W-8)*x=W-*w-8;
 *y=dy-*h-14;
 return 1;
}
static void widget_action(int app,int btn){
 switch(app){
  case APP_FINDER:finder_folder=btn?1:3;open_app(APP_FINDER);break;
  case APP_TERMINAL:open_app(APP_TERMINAL);if(btn)term_print("aiuto info app apri data dado download");break;
  case APP_NOTES:if(btn){note_len=0;note_text[0]=0;}open_app(APP_NOTES);break;
  case APP_CALC:
   if(btn)open_app(APP_CALC);
   else{eval_p=calc_input;eval_err=0;int v=eval_expr();
        if(!eval_err){fmt_money(clipboard,v);calc_copied=1;}}
   break;
  case APP_MONITOR:if(btn)lock_screen();else open_app(APP_MONITOR);break;
  case APP_SECURITY:
   if(btn){scan_done=1;serial_write("[sicurezza] scansione dal widget\n");}
   else firewall_on=!firewall_on;
   break;
  case APP_EMU:
   if(btn){finder_folder=3;open_app(APP_FINDER);}
   else emu_open_rom("Grafite.ch8");
   break;
  case APP_BROWSER:
   if(btn){finder_folder=3;open_app(APP_FINDER);}else open_app(APP_BROWSER);
   break;
  case APP_REMOTE:open_app(APP_REMOTE);break;
  case APP_CONNECT:open_app(APP_CONNECT);break;
  case APP_DEV:open_app(APP_DEV);break;
  case APP_SETTINGS:
   if(btn){accent_idx=(accent_idx+1)%5;}
   else{theme_idx=(theme_idx+1)%4;render_wallpaper();}
   break;
  default:if(btn)lock_screen();else open_app(APP_INFO);break;
 }
}
static void draw_dock_widget(void){
 int hov=dock_icon_at(mouse_x,mouse_y);
 if(widget_pinned>=0)widget_app=widget_pinned;
 else if(hov>=0&&hov<APP_COUNT)widget_app=hov;
 else if(widget_app>=0){
  int x,y,w,h;widget_geom(widget_app,&x,&y,&w,&h);
  if(!(mouse_x>=x&&mouse_x<x+w&&mouse_y>=y&&mouse_y<y+h+14)){widget_app=-1;calc_focus=0;}
 }
 if(widget_app<0)return;
 int app=widget_app,x,y,w,h;widget_geom(app,&x,&y,&w,&h);
 rect_alpha(back,x+4,y+6,w,h,C_BLACK,110);
 rrect(back,x,y,w,h,16,0x1B2027);
 hline(back,x+14,y,w-28,0x4A5564);
 rrect(back,x+14,y+12,36,36,10,app_colors[app]);
 draw_app_icon(app,x+14,y+12,36);
 text_bold(back,app_names[app],x+60,y+16,C_TEXT);
 text(back,"Widget dock",x+60,y+32,C_MUTED);
 int cy=y+58;char line[96],num[32];
 switch(app){
  case APP_FINDER:
   text(back,"Recenti: Leggimi.txt, Roadmap.txt",x+16,cy,C_TEXT);
   text(back,"Download: giochi e app esterne",x+16,cy+20,C_MUTED);break;
  case APP_TERMINAL:
   text(back,term_count?term_lines[term_count-1]:"Terminale pronto",x+16,cy,0x7EE787);
   text(back,"Comandi: aiuto, app, dado, download",x+16,cy+20,C_MUTED);break;
  case APP_NOTES:{
   char first[40];int i=0;while(note_text[i]&&note_text[i]!='\n'&&i<38){first[i]=note_text[i];i++;}first[i]=0;
   text(back,first[0]?first:"Nota vuota",x+16,cy,C_TEXT);
   fmt_int(num,note_len);s_copy(line,num,96);s_cat(line," caratteri",96);
   text(back,line,x+16,cy+20,C_MUTED);break;}
  case APP_CALC:{
   rrect(back,x+16,cy,w-32,34,8,0x0D1117);
   text(back,calc_input[0]?calc_input:"Calcola...",x+26,cy+12,calc_input[0]?C_TEXT:C_MUTED);
   eval_p=calc_input;eval_err=0;int v=calc_input[0]?eval_expr():0;
   if(calc_input[0]&&!eval_err){fmt_money(num,v);
    s_copy(line,"= ",96);s_cat(line,num,96);
    if(calc_copied)s_cat(line,"   Copiato",96);
    text_bold(back,line,x+16,cy+42,0x7EE787);}
   else text(back,"Scrivi: 9.99*2  poi Copia",x+16,cy+42,C_MUTED);
   break;}
  case APP_MONITOR:{
   fmt_int(num,(int)(timer_ticks()/100/60));
   s_copy(line,"Acceso da ",96);s_cat(line,num,96);s_cat(line," min",96);
   text(back,line,x+16,cy,C_TEXT);
   int used=(int)kmalloc_used(),total=(int)kmalloc_total();
   bar(x+16,cy+22,w-32,total?used*100/total:0,accent());
   break;}
  case APP_SECURITY:
   text(back,firewall_on?"Firewall attivo":"Firewall SPENTO",x+16,cy,firewall_on?0x7EE787:0xFF453A);
   fmt_int(num,password_score());s_copy(line,"Password ",96);s_cat(line,num,96);s_cat(line,"/100",96);
   if(scan_done)s_cat(line,"  -  scansione fatta",96);
   text(back,line,x+16,cy+20,C_MUTED);break;
  case APP_EMU:
   s_copy(line,emu_rom,96);s_cat(line," - ",96);s_cat(line,emu_console,96);
   text(back,line,x+16,cy,C_TEXT);
   text(back,"Doppio click in Download per giocare",x+16,cy+20,C_MUTED);break;
  case APP_BROWSER:
   text(back,"grafite://home",x+16,cy,C_TEXT);
   text(back,"Internet con il driver di rete (alfa 0.3)",x+16,cy+20,C_MUTED);break;
  case APP_REMOTE:
   text(back,"Controlla Grafite dal telefono",x+16,cy,C_TEXT);
   {char ips[24],line2[48];net_ip_string(ips);s_copy(line2,"IP: ",48);s_cat(line2,ips,48);text(back,line2,x+16,cy+20,C_MUTED);}break;
  case APP_CONNECT:
   text(back,"iPhone, Android, Mac, Windows",x+16,cy,C_TEXT);
   text(back,"Appunti e schermo condivisi",x+16,cy+20,C_MUTED);break;
  case APP_DEV:
   text(back,"Ambienti sviluppatore",x+16,cy,C_TEXT);
   text(back,"Web, Python, Java, C, Rust, Go, mobile",x+16,cy+20,C_MUTED);break;
  case APP_SETTINGS:
   s_copy(line,"Sfondo: ",96);s_cat(line,theme_names[theme_idx],96);
   text(back,line,x+16,cy,C_TEXT);
   text(back,"Accento: tocca il pulsante per cambiarlo",x+16,cy+20,C_MUTED);break;
  default:
   text(back,"Grafite OS alfa 0.3",x+16,cy,C_TEXT);
   text(back,"Niente pubblicita', account o tracciamento",x+16,cy+20,C_MUTED);break;
 }
 int by=y+h-44;
 for(int i=0;i<2;i++){
  int bx=x+14+i*150;
  int hovb=(mouse_x>=bx&&mouse_x<bx+140&&mouse_y>=by&&mouse_y<by+32);
  rrect(back,bx,by,140,32,9,hovb?blend(accent(),C_WHITE,35):accent());
  text_center(back,widget_btn[app][i],bx+70,by+11,C_WHITE);
 }
}

static void draw_control_center(void){
 if(!control_open)return;
 int x=W-330,y=MENUBAR_H+8,w=314,h=292;
 rect_alpha(back,x+4,y+6,w,h,C_BLACK,110);
 rrect(back,x,y,w,h,16,0x1B2027);
 text_bold(back,"Centro Controllo",x+16,y+14,C_TEXT);
 char line[96],num[16];
 s_copy(line,"Utente: ",96);s_cat(line,username,96);
 text(back,line,x+16,y+36,C_MUTED);
 const char*labels[2]={"Luminosita'","Volume"};
 int vals[2]={brightness,volume_level};
 for(int i=0;i<2;i++){
  int sy=y+66+i*52;
  text(back,labels[i],x+16,sy,C_TEXT);
  fmt_int(num,vals[i]);s_copy(line,num,96);s_cat(line,"%",96);
  text(back,line,x+w-56,sy,C_MUTED);
  rrect(back,x+16,sy+20,w-32,10,5,0x48484A);
  rrect(back,x+16,sy+20,(w-32)*vals[i]/100,10,5,accent());
  circle(back,x+16+(w-32)*vals[i]/100,sy+25,9,C_WHITE);
 }
 const char*togs[3]={"Server remoto automatico","Magnification dock","Widget desktop"};
 int tv[3]={server_autostart,dock_magnify,desktop_widgets};
 for(int i=0;i<3;i++){
  int sy=y+176+i*34;
  text(back,togs[i],x+16,sy+3,C_TEXT);
  rrect(back,x+w-60,sy,44,20,10,tv[i]?0x34C759:0x48484A);
  circle(back,x+w-60+(tv[i]?34:10),sy+10,8,C_WHITE);
 }
 {char ips[24],line2[64];net_ip_string(ips);s_copy(line2,"IP server: ",64);s_cat(line2,ips,64);text(back,line2,x+16,y+h-24,C_MUTED);}
}
static void draw_expose(void){
 if(!expose_open)return;
 rect_alpha(back,0,0,W,H,C_BLACK,170);
 text_big_center(back,"Finestre",W/2,54,C_WHITE);
 int n=0;for(int i=0;i<APP_COUNT;i++)if(wins[i].open&&!wins[i].minimized)n++;
 int cols=n>4?4:(n?n:1);int tw=210,th=150;
 int sx=W/2-cols*tw/2,sy=110;int idx=0;
 for(int i=0;i<APP_COUNT;i++){
  if(!wins[i].open||wins[i].minimized)continue;
  int x=sx+(idx%cols)*tw,y=sy+(idx/cols)*(th+16);
  rrect(back,x+8,y,tw-16,th,14,0x1B2027);
  rrect(back,x+24,y+16,44,44,11,app_colors[i]);
  draw_app_icon(i,x+24,y+16,44);
  text_bold(back,app_names[i],x+80,y+30,C_TEXT);
  text(back,"Clicca per aprire",x+24,y+84,C_MUTED);
  idx++;
 }
 if(n==0)text_center(back,"Nessuna finestra aperta",W/2,160,C_MUTED);
 text_center(back,"Esc per chiudere",W/2,H-110,C_MUTED);
}
static void apply_brightness(void){
 if(brightness<100)rect_alpha(back,0,0,W,H,C_BLACK,(100-brightness)*2>170?170:(100-brightness)*2);
}

/* Widget AI nativo: puntino bianco sul bordo, si espande con animazione
   e mostra token, spesa stimata e budget per ogni modello AI. */
static int ai_open=0,ai_anim=0;
static const char*ai_models[4]={"Muse","ChatGPT","Gemini","Copilot"};
static const uint32_t ai_colors[4]={0xD97757,0x10A37F,0x4285F4,0x5E5CE6};
static int ai_tokens[4]={0,0,0,0};
static int ai_budget_cents[4]={500,500,300,300};
static void draw_ai_widget(void){
 if(ai_open&&ai_anim<100)ai_anim+=8;
 if(!ai_open&&ai_anim>0)ai_anim-=8;
 if(ai_anim>100)ai_anim=100;
 if(ai_anim<0)ai_anim=0;
 int cx=W-16,cy=H/2;
 if(ai_anim==0){
  circle(back,cx,cy,7,C_WHITE);
  circle(back,cx,cy,3,accent());
  return;
 }
 int t=ai_anim;
 int w=24+(320-24)*t/100,h=24+(318-24)*t/100;
 int x=W-16-w,y=cy-h/2;
 rect_alpha(back,x+4,y+6,w,h,C_BLACK,110);
 rrect(back,x,y,w,h,22,0x1B2027);
 if(t<70)return;
 text_bold(back,"AI oggi",x+18,y+16,C_TEXT);
 text(back,"Token, spesa e budget",x+18,y+34,C_MUTED);
 int total=0,spent=0;
 for(int i=0;i<4;i++){
  int ry=y+62+i*54;
  circle(back,x+28,ry+16,15,0x2A323E);
  {int cents0=ai_tokens[i]*3/1000;
   int pct0=ai_budget_cents[i]?cents0*100/ai_budget_cents[i]:0;
   if(pct0>100)pct0=100;
   for(int a=0;a<pct0*36/100;a++){
    int ang=a*10;int dx=0,dy=0;
    /* punti su cerchio approssimati per quadranti */
    int q=ang/90,r=ang%90;
    int u=r*15/90,v=15-u;
    if(q==0){dx=u;dy=-v;}else if(q==1){dx=v;dy=u;}
    else if(q==2){dx=-u;dy=v;}else{dx=-v;dy=-u;}
    circle(back,x+28+dx,ry+16+dy,3,ai_colors[i]);
   }
   char pc[16];fmt_int(pc,pct0);char pl[20];s_copy(pl,pc,20);s_cat(pl,"%",20);
   text_center(back,pl,x+28,ry+12,C_WHITE);
  }
  text_bold(back,ai_models[i],x+54,ry,C_TEXT);
  char line[96],num[24];
  fmt_int(num,ai_tokens[i]);
  s_copy(line,num,96);s_cat(line," token  ",96);
  int cents=ai_tokens[i]*3/1000; /* stima 3 cent ogni 1000 token */
  char money[32];fmt_money(money,cents);
  s_cat(line,money,96);s_cat(line," euro",96);
  text(back,line,x+54,ry+18,C_MUTED);
  int pct=ai_budget_cents[i]?cents*100/ai_budget_cents[i]:0;
  bar(x+54,ry+36,w-78,pct>100?100:pct,ai_colors[i]);
  total+=ai_tokens[i];spent+=cents;
 }
 char line[96],num[24],money[32];
 fmt_int(num,total);fmt_money(money,spent);
 s_copy(line,"Totale ",96);s_cat(line,num,96);s_cat(line," token - ",96);
 s_cat(line,money,96);s_cat(line," euro stimati",96);
 text(back,line,x+18,y+h-42,C_TEXT);
 text(back,"Contatori locali: account AI in arrivo",x+18,y+h-22,C_MUTED);
}
static void draw_desktop(void){
 memcpy(back,bg,W*H*4);
 draw_desktop_icons();
 if(desktop_widgets){
  draw_widget();
  int x=24,y=H-298;char clk2[16],dat2[16];clock_string(clk2,0);date_string(dat2);
  rect_alpha(back,x,y,154,84,C_BLACK,90);rrect(back,x,y,154,84,14,0x1B2027);
  text_big(back,clk2,x+16,y+14,C_WHITE);
  text(back,dat2,x+16,y+44,C_MUTED);
  text(back,server_autostart?"Server: auto":"Server: spento",x+16,y+62,0x7EE787);
 }
 for(int i=0;i<APP_COUNT;i++)draw_window(zorder[i]);
 draw_menubar();
 draw_dock();
 draw_dock_widget();
 if(dev_installing){
  dev_progress+=4;
  if(dev_progress>=100){dev_progress=100;dev_installing=0;dev_installed=dev_selected;
   serial_write("[sviluppo] ambienti installati\n");}
 }
 draw_control_center();
 draw_ai_widget();
 draw_expose();
 apply_brightness();
 draw_cursor(mouse_x,mouse_y);
 flip();
}

/* ---------- setup e blocco ---------- */
static void draw_auth(void){
 memcpy(back,bg,W*H*4);
 if(os_state==3){
  rect_alpha(back,0,0,W,H,C_BLACK,110);
  int bw=640,bh=560,bx=W/2-bw/2,by=H/2-bh/2;
  rrect(back,bx,by,bw,bh,18,C_WIN);
  text_big_center(back,"Cosa vuoi usare?",W/2,by+28,C_TEXT);
  text_center(back,"Scegli gli ambienti sviluppatore: Grafite li installa per te",
              W/2,by+62,C_MUTED);
  for(int i=0;i<8;i++){
   int ry=by+92+i*44;
   int sel=(dev_selected>>i&1);
   rrect(back,bx+40,ry,bw-80,36,10,sel?blend(accent(),C_BLACK,55):0x1A2029);
   rrect(back,bx+56,ry+9,18,18,5,sel?accent():0x48484A);
   if(sel)text_center(back,"v",bx+65,ry+13,C_WHITE);
   char line[96];char num[4];fmt_int(num,i+1);
   s_copy(line,num,96);s_cat(line,"  ",96);s_cat(line,dev_names[i],96);
   text(back,line,bx+88,ry+13,C_TEXT);
   if(dev_installed>>i&1)text(back,"Installato",bx+bw-150,ry+13,0x7EE787);
  }
  int btnx=W/2-110,btny=by+bh-64;
  button(btnx,btny,220,40,dev_installing?"Installazione...":"Installa e continua",0);
  if(dev_installing)bar(bx+40,btny-24,bw-80,dev_progress,accent());
  text_center(back,"Tasti 1-8 per scegliere, A = tutto, Invio per installare",
              W/2,by+bh-18,C_MUTED);
  apply_brightness();draw_cursor(mouse_x,mouse_y);flip();return;
 }
 rect_alpha(back,0,0,W,H,C_BLACK,120);
 int bw=440,bh=340,bx=W/2-bw/2,by=H/2-bh/2;
 rect_alpha(back,bx+8,by+10,bw,bh,C_BLACK,120);
 rrect(back,bx,by,bw,bh,16,C_WIN);
 circle(back,W/2,by+58,34,accent());
 text_big_center(back,"G",W/2,by+50,C_WHITE);
 text_big_center(back,OS_NAME,W/2,by+108,C_TEXT);
 if(os_state==0)
  text_center(back,setup_step==0?"Benvenuto in Grafite OS: lingua":
   setup_step==1?"Layout di tastiera":
   setup_step==2?"Come ti chiami? Nome utente":
   setup_step==3?"Scegli una password":"Fuso orario",W/2,by+140,C_MUTED);
 else{
  char line[64];s_copy(line,"Ciao, ",64);s_cat(line,username,64);
  text_center(back,line,W/2,by+140,C_MUTED);
 }
 if(os_state==0&&setup_step<2){
  const char*opts[2];
  if(setup_step==0){opts[0]="1  Italiano";opts[1]="2  English";}
  else{opts[0]="1  Tastiera italiana";opts[1]="2  Tastiera US";}
  int sel=setup_step==0?setup_lang:setup_kbd;
  for(int i=0;i<2;i++){
   int oy=by+168+i*48;
   rrect(back,bx+50,oy,bw-100,40,10,i==sel?blend(accent(),C_BLACK,55):0x1A2029);
   text(back,opts[i],bx+70,oy+15,C_TEXT);
   if(i==sel)text(back,"v",bx+bw-84,oy+15,0x7EE787);
  }
  int btnx2=W/2-70,btny2=by+bh-64;
  button(btnx2,btny2,140,38,"Avanti",0);
  char clk2[16];clock_string(clk2,1);
  text_center(back,clk2,W/2,by-42,C_WHITE);
  text_center(back,"Passo di installazione: tasti 1-2 e Invio",W/2,by+bh-18,C_MUTED);
  apply_brightness();draw_cursor(mouse_x,mouse_y);flip();return;
 }
 if(os_state==0&&setup_step==4){
  const char*zones[3]={"1  Roma (Europe/Rome)","2  Londra (Europe/London)","3  New York (America/New_York)"};
  for(int i=0;i<3;i++){
   int oy=by+160+i*44;
   rrect(back,bx+50,oy,bw-100,36,10,i==setup_tz?blend(accent(),C_BLACK,55):0x1A2029);
   text(back,zones[i],bx+70,oy+13,C_TEXT);
   if(i==setup_tz)text(back,"v",bx+bw-84,oy+13,0x7EE787);
  }
  button(W/2-70,by+bh-64,140,38,"Avanti",0);
  text_center(back,"Fuso orario: tasti 1-3 e Invio",W/2,by+bh-18,C_MUTED);
  apply_brightness();draw_cursor(mouse_x,mouse_y);flip();return;
 }
 int ix=bx+50,iy=by+168,iw=bw-100;
 rrect(back,ix,iy,iw,38,9,0x0D1117);
 hline(back,ix,iy,iw,accent());hline(back,ix,iy+37,iw,C_BORDER);
 char shown[64]="";
 if(os_state==2||(os_state==0&&setup_step==3)){
  for(int i=0;i<edit_len&&i<40;i++){shown[i]='*';shown[i+1]=0;}
 }else s_copy(shown,edit_buf,64);
 text(back,shown,ix+12,iy+15,C_TEXT);
 if((timer_ticks()/50)%2==0)rect(back,ix+12+s_len(shown)*8+2,iy+9,2,20,accent());
 if(auth_msg[0])text_center(back,auth_msg,W/2,iy+50,C_RED);
 int btnx=W/2-70,btny=by+bh-64;
 int hov=(mouse_x>btnx&&mouse_x<btnx+140&&mouse_y>btny&&mouse_y<btny+38);
 button(btnx,btny,140,38,os_state==2?"Accedi":"Avanti",hov);
 char clk[16];clock_string(clk,1);
 text_center(back,clk,W/2,by-42,C_WHITE);
 if(os_state==2&&lock_widgets){
  char dat[16];date_string(dat);
  rrect(back,36,54,190,96,14,0x1B2027);
  text_big(back,clk,52,70,C_WHITE);text(back,dat,52,104,C_MUTED);
  text(back,server_autostart?"Server: auto":"Server: spento",52,124,0x7EE787);
  rrect(back,W-226,54,190,96,14,0x1B2027);
  text_bold(back,"Sicurezza",W-210,70,C_TEXT);
  text(back,firewall_on?"Firewall attivo":"Firewall spento",W-210,94,firewall_on?0x7EE787:0xFF453A);
  char num[16];fmt_int(num,password_score());
  char line[64];s_copy(line,"Password ",64);s_cat(line,num,64);s_cat(line,"/100",64);
  text(back,line,W-210,114,C_MUTED);
  rrect(back,36,H-150,190,96,14,0x1B2027);
  text_bold(back,"Widget dado",52,H-134,C_TEXT);
  char dn[4];fmt_int(dn,dice_value);text_big(back,dn,52,H-112,accent());
 }
 if(os_state==2&&lock_method){
  int kx=W/2+250,ky=by+30;
  text_center(back,"PIN",kx+66,ky-22,C_WHITE);
  const char*keys="123456789C0<";
  for(int i=0;i<12;i++){
   int x=kx+(i%3)*48,y=ky+(i/3)*48;
   rrect(back,x,y,42,42,10,0x2A323E);
   char lab[2]={keys[i],0};text_big_center(back,lab,x+21,y+13,C_WHITE);
  }
  text_center(back,"Impronta: non disponibile",kx+66,ky+206,C_MUTED);
 }
 apply_brightness();
 draw_cursor(mouse_x,mouse_y);
 flip();
}
static void auth_submit(void){
 auth_msg[0]=0;
 if(os_state==0&&setup_step<2){setup_step++;}
 else if(os_state==0&&setup_step==2){
  if(edit_len==0){s_copy(auth_msg,"Scrivi un nome utente",64);return;}
  s_copy(username,edit_buf,32);edit_len=0;edit_buf[0]=0;setup_step=3;
 }else if(os_state==0&&setup_step==3){
  s_copy(password,edit_buf,32);edit_len=0;edit_buf[0]=0;setup_step=4;
 }else if(os_state==0&&setup_step==4){
  keyboard_set_layout(setup_kbd);
  os_state=3;serial_write("[setup] lingua=");serial_write(setup_lang?"en":"it");
  serial_write(" tastiera=");serial_write(setup_kbd?"us":"it");
  serial_write(" fuso=");serial_write_dec(setup_tz);
  serial_write(" utente=");serial_write(username);serial_write("\n");
 }else if(os_state==2){
  int ok=s_eq(edit_buf,password)||(lock_method&&s_eq(edit_buf,"1234"));
  if(ok){edit_len=0;edit_buf[0]=0;os_state=1;serial_write("[desktop] sbloccato\n");}
  else{s_copy(auth_msg,lock_method?"PIN sbagliato, riprova":"Password sbagliata, riprova",64);edit_len=0;edit_buf[0]=0;}
 }
}
static void lock_screen(void){
 os_state=2;edit_len=0;edit_buf[0]=0;auth_msg[0]=0;menu_open=0;
 serial_write("[desktop] schermo bloccato\n");
}
static void reboot(void){
 serial_write("[sistema] riavvio\n");
 uint8_t good=0x02;int t=100000;
 while(good&0x02&&t--)good=inb(0x64);
 outb(0x64,0xFE);
 for(;;)asm volatile("cli; hlt");
}

/* ---------- comandi terminale ---------- */
static void term_command(char*cmd){
 char line[96],num[16];
 if(s_eq(cmd,""))return;
 if(s_eq(cmd,"aiuto")){
  term_print("aiuto  info  app  apri <app>  data  echo <testo>");
  term_print("compat  sicurezza  scansione  firewall on/off");
  term_print("pulisci  blocca  riavvia");
 }else if(s_eq(cmd,"info")){
  s_copy(line,OS_NAME,96);s_cat(line," ",96);s_cat(line,OS_VERSION,96);
  s_cat(line," - kernel x86 32 bit",96);term_print(line);
  fmt_uint(num,ram_kb/1024);s_copy(line,"RAM: ",96);s_cat(line,num,96);s_cat(line," MB",96);term_print(line);
 }else if(s_eq(cmd,"app")){
  term_print("Finder Terminale Note Calcolatrice Monitor");
  term_print("Sicurezza Emulatore Impostazioni Info");
 }else if(s_starts(cmd,"apri ")){
  const char*name=cmd+5;int found=-1;
  for(int i=0;i<APP_COUNT;i++){
   /* confronto senza distinzione maiuscole/minuscole, semplice */
   const char*a=app_names[i];const char*b=name;int ok=1;
   while(*a&&*b){char ca=*a,cb=*b;if(ca>='A'&&ca<='Z')ca+=32;if(cb>='A'&&cb<='Z')cb+=32;if(ca!=cb){ok=0;break;}a++;b++;}
   if(ok&&!*a&&!*b)found=i;
  }
  if(found>=0){open_app(found);s_copy(line,"Apro ",96);s_cat(line,app_names[found],96);term_print(line);}
  else term_print("App non trovata. Scrivi 'app'.");
 }else if(s_eq(cmd,"data")){
  char d[16],c[16];date_string(d);clock_string(c,1);
  s_copy(line,d,96);s_cat(line,"  ",96);s_cat(line,c,96);term_print(line);
 }else if(s_starts(cmd,"echo ")){
  term_print(cmd+5);
 }else if(s_eq(cmd,"compat")){
  term_print("Compatibilita' app esterne (ROADMAP.md):");
  term_print("  Linux ELF    : dopo processi e filesystem");
  term_print("  Windows PE   : dopo il livello Win32");
  term_print("  macOS Mach-O : dopo il livello Darwin");
  term_print("  ARM64        : porting + emulazione");
 }else if(s_eq(cmd,"sicurezza")){
  open_app(APP_SECURITY);
  term_print(firewall_on?"Firewall attivo, nessuna porta in ascolto.":"Firewall DISATTIVO.");
  fmt_int(num,password_score());s_copy(line,"Password: ",96);s_cat(line,num,96);s_cat(line,"/100",96);term_print(line);
 }else if(s_eq(cmd,"scansione")){
  run_scan();
  term_print("Scansione completata: 3 file puliti,");
  term_print("2 esempi sospetti in quarantena (Server.exe, svchost.exe).");
 }else if(s_eq(cmd,"firewall on")||s_eq(cmd,"firewall off")||s_eq(cmd,"firewall")){
  if(s_eq(cmd,"firewall on"))firewall_on=1;
  else if(s_eq(cmd,"firewall off"))firewall_on=0;
  serial_write(firewall_on?"[sicurezza] firewall attivo\n":"[sicurezza] firewall disattivo\n");
  term_print(firewall_on?"Firewall attivo.":"Firewall disattivo.");
 }else if(s_eq(cmd,"dado")){
  roll_dice();fmt_int(num,dice_value);
  s_copy(line,"Dado: ",96);s_cat(line,num,96);term_print(line);
 }else if(s_eq(cmd,"download")){
  finder_folder=3;open_app(APP_FINDER);term_print("Finder: Download");
 }else if(s_eq(cmd,"applicazioni")){
  finder_folder=1;open_app(APP_FINDER);term_print("Finder: Applicazioni");
 }else if(s_starts(cmd,"widget ")){
  const char*names[APP_COUNT]={"finder","terminale","note","calcolatrice","monitor","sicurezza","emulatore","browser","remoto","connect","sviluppo","impostazioni","info"};
  int found=-1;
  for(int i=0;i<APP_COUNT;i++)if(s_eq(cmd+7,names[i]))found=i;
  if(found>=0){widget_pinned=found;widget_app=found;
   if(found==APP_CALC)calc_focus=1;
   term_print("Widget fissato sopra il dock (Esc per chiudere)");}
  else term_print("Uso: widget <app>");
 }else if(s_eq(cmd,"incolla")){
  term_print(clipboard[0]?clipboard:"(appunti vuoti)");
 }else if(s_eq(cmd,"controllo")){control_open=1;term_print("Centro Controllo aperto");
 }else if(s_eq(cmd,"finestre")){expose_open=1;term_print("Finestre sparse (Esc chiude)");
 }else if(s_eq(cmd,"server")){
  term_print(server_autostart?"Server remoto: avvio automatico attivo":"Server remoto: spento");
  {char ips[24],line2[64];net_ip_string(ips);s_copy(line2,"IP: ",64);s_cat(line2,ips,64);term_print(line2);}
 }else if(s_starts(cmd,"luminosita ")){
  int v=0;const char*q=cmd+11;while(*q>='0'&&*q<='9'){v=v*10+(*q-'0');q++;}
  brightness=v<10?10:(v>100?100:v);term_print("Luminosita' aggiornata");
 }else if(s_starts(cmd,"volume ")){
  int v=0;const char*q=cmd+7;while(*q>='0'&&*q<='9'){v=v*10+(*q-'0');q++;}
  volume_level=v>100?100:v;term_print("Volume aggiornato");
 }else if(s_eq(cmd,"ai")){ai_open=1;term_print("Widget AI aperto dal puntino bianco");
 }else if(s_starts(cmd,"token ")){
  /* token <1-4> <quantita> */
  int idx=cmd[6]-'1';int v=0;const char*q=cmd+8;
  while(*q>='0'&&*q<='9'){v=v*10+(*q-'0');q++;}
  if(idx>=0&&idx<4&&v>0){ai_tokens[idx]+=v;ai_open=1;term_print("Token aggiunti al widget AI");}
  else term_print("Uso: token <1-4> <quantita>");
 }else if(s_starts(cmd,"ping ")){
  uint8_t ip[4];
  if(net_dns(cmd+5,ip)==1&&net_ping(ip)==1)term_print("Ping ok");
  else term_print("Ping fallito");
 }else if(s_starts(cmd,"dns ")){
  uint8_t ip[4];
  if(net_dns(cmd+4,ip)==1){
   fmt_int(num,ip[0]);s_copy(line,cmd+4,96);s_cat(line," -> ",96);s_cat(line,num,96);
   for(int i=1;i<4;i++){fmt_int(num,ip[i]);s_cat(line,".",96);s_cat(line,num,96);}
   term_print(line);
  }else term_print("DNS fallito");
 }else if(s_eq(cmd,"disco")){
  char names[16][16];int n=fat_list(names,16);
  if(!n)term_print("Disco FAT non montato o vuoto");
  for(int i=0;i<n;i++)term_print(names[i]);
 }else if(s_starts(cmd,"cat ")){
  static uint8_t buf[4096];
  int n=fat_read(cmd+4,buf,sizeof(buf)-1);
  if(n<0)term_print("File non trovato sul disco");
  else{buf[n]=0;term_print_user((const char*)buf,n);}
 }else if(s_starts(cmd,"scrivi ")){
  const char*txt="Ciao da Grafite OS alfa 0.3!\n";
  if(fat_write(cmd+7,(const uint8_t*)txt,s_len(txt)))term_print("File scritto sul disco FAT");
  else term_print("Scrittura fallita");
 }else if(s_starts(cmd,"esegui ")){
  static uint8_t buf[262144];
  int n=fat_read(cmd+7,buf,sizeof(buf));
  if(n<0)term_print("Programma non trovato sul disco (comando disco)");
  else{
   int code=-1;
   if(buf[0]==0x7F&&buf[1]=='E')code=compat_run_linux(buf,n);
   else if(buf[0]=='M'&&buf[1]=='Z')code=compat_run_windows(buf,n);
   else code=compat_run_macos(buf,n);
   fmt_int(num,code);s_copy(line,"Uscito con codice ",96);s_cat(line,num,96);term_print(line);
  }
 }else if(s_eq(cmd,"processi")){
  proc_start_demo_task();
  fmt_int(num,proc_tasks_count());s_copy(line,"Task kernel: ",96);s_cat(line,num,96);
  fmt_int(num,proc_demo_counter());s_cat(line,"  contatore scheduler: ",96);s_cat(line,num,96);
  term_print(line);
 }else if(s_eq(cmd,"pulisci")){
  term_count=0;
 }else if(s_eq(cmd,"blocca")){
  lock_screen();
 }else if(s_eq(cmd,"riavvia")){
  reboot();
 }else{
  s_copy(line,"Comando sconosciuto: ",96);s_cat(line,cmd,96);term_print(line);
 }
}

/* ---------- input ---------- */
static int prev_click=0;
static int drag_app=-1,drag_dx=0,drag_dy=0;

static void app_click(int app,int rx,int ry){
 Window*w=&wins[app];
 if(app==APP_FINDER){
  if(rx<150){
   int i=(ry-30-36+5)/34;
   if(ry>=30+31&&i>=0&&i<6)finder_folder=i;
  }else{
   int i=(ry-30-44)/32;
   if(ry>=30+44&&i>=0&&i<10&&finder_files[finder_folder][i]){
    if(finder_folder==1)open_app(i);
    else if(finder_folder==3){
     static int last_file=-1;static uint32_t last_tick=0;
     uint32_t now=timer_ticks();
     if(last_file==i&&now-last_tick<60){emu_open_rom(finder_files[finder_folder][i]);last_file=-1;}
     else{last_file=i;last_tick=now;}
    }
    else if(s_starts(finder_files[finder_folder][i],"Leggimi")||
            s_starts(finder_files[finder_folder][i],"Roadmap")||
            s_starts(finder_files[finder_folder][i],"Idee"))open_app(APP_NOTES);
    else if(s_starts(finder_files[finder_folder][i],"Terminale"))open_app(APP_TERMINAL);
   }
  }
 }else if(app==APP_CALC){
  int col=(rx-18)/68,row=(ry-114)/56;
  if(rx>=18&&col>=0&&col<4&&(rx-18)%68<60&&ry>=114&&row>=0&&row<4&&(ry-114)%56<48)
   calc_key(calc_rows[row][col]);
 }else if(app==APP_REMOTE){
  int px=18,py=44;
  for(int i=0;i<APP_COUNT;i++){
   int gx=px+24+(i%4)*52,gy=py+96+(i/4)*58;
   if(rx>=gx&&rx<gx+42&&ry>=gy&&ry<gy+42&&i!=APP_REMOTE)open_app(i);
  }
 }else if(app==APP_CONNECT){
  int rx0=18+190;
  for(int i=0;i<4;i++){
   int ty=44+272+i*34;
   if(ry>=ty&&ry<ty+20&&rx>=rx0+330&&rx<rx0+374){
    if(i==0)connect_clip=!connect_clip;
    else if(i==1)connect_screen=!connect_screen;
    else if(i==2)connect_files=!connect_files;
    else connect_notif=!connect_notif;
   }
  }
 }else if(app==APP_DEV){
  int by=44+56+8*38+8;
  if(ry>=by&&ry<by+36&&rx>=18&&rx<208){dev_selected=0xFF;dev_installing=1;dev_progress=0;}
  if(ry>=by&&ry<by+36&&rx>=224&&rx<454){os_state=3;}
 }else if(app==APP_SECURITY){
  /* pulsante firewall: y contenuto 48+48, x a destra */
  if(ry>=96&&ry<130&&rx>=w->w-148&&rx<w->w-18){
   firewall_on=!firewall_on;
   serial_write(firewall_on?"[sicurezza] firewall attivo\n":"[sicurezza] firewall disattivo\n");
  }
  /* pulsante scansione */
  if(ry>=242&&ry<276&&rx>=w->w-168&&rx<w->w-18)run_scan();
 }else if(app==APP_SETTINGS){
  int y=48+22;
  if(ry>=y&&ry<y+54){
   int i=(rx-18)/96;
   if(rx>=18&&i>=0&&i<4&&(rx-18)%96<84){
    theme_idx=i;render_wallpaper();
    serial_write("[impostazioni] sfondo ");serial_write(theme_names[i]);serial_write("\n");
   }
  }
  int by=48+22+96+22+18+30;
  if(ry>=by&&ry<by+34){
   if(rx>=18&&rx<168)lock_screen();
   else if(rx>=184&&rx<334)open_app(APP_INFO);
  }
  if(ry>=366&&ry<366+6*24&&rx>=378&&rx<422){
   int i=(ry-366)/24;
   if(i==0)dock_magnify=!dock_magnify;
   else if(i==1)desktop_widgets=!desktop_widgets;
   else if(i==2)lock_widgets=!lock_widgets;
   else if(i==3)server_autostart=!server_autostart;
   else if(i==4)lock_method=!lock_method;
   else font_style=!font_style;
  }
  if(ry>=by+62&&ry<by+98){
   int i=(rx-18)/44;
   if(rx>=18&&i>=0&&i<5&&(rx-18)%44<24)accent_idx=i;
   else if(rx>=246&&rx<286)accent_idx=-1;
  }
 }
 (void)w;
}
static void handle_click(int mx,int my){
 /* menu Grafite OS */
 if(menu_open){
  if(mx>=8&&mx<228&&my>=MENUBAR_H+4&&my<MENUBAR_H+108){
   menu_open=0;
   if(my<MENUBAR_H+38)open_app(APP_INFO);
   else if(my<MENUBAR_H+68)lock_screen();
   else reboot();
   return;
  }
  menu_open=0;
 }
 if(my<MENUBAR_H){
  if(mx<112)menu_open=1;
  else if(mx>W-470)control_open=!control_open;
  return;
 }
 if(expose_open){
  int n=0;for(int i=0;i<APP_COUNT;i++)if(wins[i].open&&!wins[i].minimized)n++;
  int cols=n>4?4:(n?n:1);int tw=210,th=150;
  int sx=W/2-cols*tw/2,sy=110;int idx=0;
  for(int i=0;i<APP_COUNT;i++){
   if(!wins[i].open||wins[i].minimized)continue;
   int x=sx+(idx%cols)*tw,y=sy+(idx/cols)*(th+16);
   if(mx>=x+8&&mx<x+tw-8&&my>=y&&my<y+th){expose_open=0;open_app(i);return;}
   idx++;
  }
  expose_open=0;return;
 }
 if(control_open){
  int x=W-330,y=MENUBAR_H+8,w=314,h=292;
  if(mx>=x&&mx<x+w&&my>=y&&my<y+h){
   for(int i=0;i<2;i++){
    int sy=y+66+i*52;
    if(my>=sy+14&&my<sy+38&&mx>=x+16&&mx<x+w-16){
     int v=(mx-(x+16))*100/(w-32);if(v<0)v=0;if(v>100)v=100;
     if(i==0)brightness=v<10?10:v;else volume_level=v;
    }
   }
   for(int i=0;i<3;i++){
    int sy=y+176+i*34;
    if(my>=sy&&my<sy+20&&mx>=x+w-60&&mx<x+w-16){
     if(i==0)server_autostart=!server_autostart;
     else if(i==1)dock_magnify=!dock_magnify;
     else desktop_widgets=!desktop_widgets;
    }
   }
   return;
  }
  control_open=0;
 }
 if(widget_app>=0){
  int wx,wy,ww,wh;widget_geom(widget_app,&wx,&wy,&ww,&wh);
  if(mx>=wx&&mx<wx+ww&&my>=wy&&my<wy+wh){
   int by=wy+wh-44;
   if(my>=by&&my<by+32){
    if(mx>=wx+14&&mx<wx+154)widget_action(widget_app,0);
    else if(mx>=wx+164&&mx<wx+304)widget_action(widget_app,1);
   }else if(widget_app==APP_CALC)calc_focus=1;
   return;
  }
 }
 if(mx>=W-30&&my>=H/2-16&&my<H/2+16&&!ai_open){ai_open=1;return;}
 if(ai_open){
  int w=320,h=318,x=W-16-w,y=H/2-h/2;
  if(mx>=x&&mx<x+w&&my>=y&&my<y+h){
   for(int i=0;i<4;i++){
    int ry=y+62+i*54;
    if(my>=ry&&my<ry+46)ai_tokens[i]+=1000;
   }
   return;
  }
  if(!(mx>=W-30&&my>=H/2-16&&my<H/2+16))ai_open=0;
 }
 int di=dock_icon_at(mx,my);
 if(di>=APP_COUNT){
  finder_folder=(di==APP_COUNT)?2:(di==APP_COUNT+1)?3:5;
  open_app(APP_FINDER);return;
 }
 if(di>=0){
  if(wins[di].open&&!wins[di].minimized&&focused_app==di){wins[di].minimized=1;refocus();}
  else open_app(di);
  return;
 }
 for(int zi=APP_COUNT-1;zi>=0;zi--){
  int app=zorder[zi];Window*w=&wins[app];
  if(!w->open||w->minimized)continue;
  if(mx>=w->x&&mx<w->x+w->w&&my>=w->y&&my<w->y+w->h){
   bring_front(app);
   if(my<w->y+30){
    if(mx>=w->x+8&&mx<w->x+26){w->open=0;w->maximized=0;refocus();return;}
    if(mx>=w->x+28&&mx<w->x+46){w->minimized=1;refocus();return;}
    if(mx>=w->x+48&&mx<w->x+66){
     if(w->maximized){w->x=w->px;w->y=w->py;w->w=w->pw;w->h=w->ph;w->maximized=0;}
     else{w->px=w->x;w->py=w->y;w->pw=w->w;w->ph=w->h;
          w->x=8;w->y=MENUBAR_H+6;w->w=W-16;w->h=H-MENUBAR_H-DOCK_H-22;w->maximized=1;}
     return;
    }
    if(!w->maximized){drag_app=app;drag_dx=mx-w->x;drag_dy=my-w->y;}
   }else{
    app_click(app,mx-w->x,my-w->y);
   }
   return;
  }
 }
 /* widget dado */
 if(mx>=24&&mx<178&&my>=H-196&&my<H-100){roll_dice();return;}
 /* icone desktop */
 if(mx>=W-96&&mx<W-24){
  if(my>=48&&my<132){finder_folder=4;open_app(APP_FINDER);}
  else if(my>=140&&my<224){finder_folder=2;open_app(APP_FINDER);}
 }
}
static void handle_key_desktop(int c){
 if(c==KEY_ESC){
  if(expose_open||control_open||ai_open){expose_open=0;control_open=0;ai_open=0;return;}
  if(widget_pinned>=0||calc_focus){widget_pinned=-1;widget_app=-1;calc_focus=0;return;}
  lock_screen();return;
 }
 if(widget_app==APP_CALC&&(calc_focus||widget_pinned==APP_CALC)){
  calc_copied=0;
  if(c==KEY_BACK){if(calc_len>0)calc_input[--calc_len]=0;}
  else if(c==KEY_ENTER)widget_action(APP_CALC,0);
  else if(c>=32&&c<127&&calc_len<44){calc_input[calc_len++]=c;calc_input[calc_len]=0;}
  return;
 }
 if(c==(char)0xF3){expose_open=1;return;}
 if(c==KEY_TAB){
  for(int i=APP_COUNT-1;i>=0;i--){int a=zorder[i];
   if(a!=focused_app&&wins[a].open&&!wins[a].minimized){open_app(a);break;}}
  return;
 }
 if(focused_app==APP_TERMINAL){
  if(c==KEY_ENTER){
   char line[96];s_copy(line,username,96);s_cat(line,"@grafite ~ % ",96);s_cat(line,term_input,96);
   term_print(line);term_command(term_input);term_len=0;term_input[0]=0;
  }else if(c==KEY_BACK){if(term_len>0)term_input[--term_len]=0;}
  else if(c>=32&&c<127&&term_len<60){term_input[term_len++]=c;term_input[term_len]=0;}
 }else if(focused_app==APP_CALC){
  if(c==KEY_ENTER)calc_key('=');
  else if(c==KEY_BACK)calc_key('C');
  else if(c>=32&&c<127)calc_key((char)c);
 }else if(focused_app==APP_EMU){
  const char*keys="1234qwerasdfzxcv";
  for(int i=0;i<16;i++)if(c==keys[i])chip_keys[i]=1;
 }else if(focused_app==APP_BROWSER){
  if(c==KEY_ENTER)browser_fetch();
  else if(c==KEY_BACK){if(browser_len>0)browser_url[--browser_len]=0;}
  else if(c>=32&&c<127&&browser_len<60){browser_url[browser_len++]=c;browser_url[browser_len]=0;}
 }else if(focused_app==APP_NOTES){
  if(c==KEY_BACK){if(note_len>0)note_text[--note_len]=0;}
  else if((c==KEY_ENTER||(c>=32&&c<127))&&note_len<1000){
   note_text[note_len++]=(c==KEY_ENTER?'\n':c);note_text[note_len]=0;
  }
 }
}
static void handle_key_auth(int c){
 if(os_state==3){
  if(c>='1'&&c<='8')dev_selected^=(1<<(c-'1'));
  else if(c=='a'||c=='A')dev_selected=0xFF;
  else if(c=='n'||c=='N')dev_selected=0;
  else if(c==KEY_ENTER){dev_installing=1;dev_progress=0;}
  return;
 }
 if(os_state==0&&setup_step==0&&(c=='1'||c=='2')){setup_lang=c-'1';return;}
 if(os_state==0&&setup_step==1&&(c=='1'||c=='2')){setup_kbd=c-'1';keyboard_set_layout(setup_kbd);return;}
 if(os_state==0&&setup_step==4&&c>='1'&&c<='3'){setup_tz=c-'1';return;}
 if(c==KEY_ENTER){auth_submit();return;}
 if(c==KEY_BACK){if(edit_len>0)edit_buf[--edit_len]=0;return;}
 if(c>=32&&c<127&&edit_len<40){edit_buf[edit_len++]=c;edit_buf[edit_len]=0;}
}

/* ---------- main ---------- */
void kernel_main(uint32_t magic,multiboot_info_t*mb){
 init_serial();
 serial_write("\n[boot] Grafite OS alfa 0.3\n");
 init_gdt();serial_write("[boot] GDT ok\n");
 init_idt();serial_write("[boot] IDT ok\n");
 PIC_remap(0x20,0x28);
 init_kmalloc();
 init_pmm(mb);
 init_paging();
 init_timer(100);
 init_keyboard();
 asm volatile("sti");
 init_mouse();
 serial_write("[boot] timer/tastiera/mouse ok\n");

 if(magic!=0x2BADB002){serial_write("[boot] magic multiboot sbagliato\n");for(;;)asm volatile("hlt");}
 if(!(mb->flags&(1<<12))){serial_write("[boot] niente framebuffer\n");for(;;)asm volatile("hlt");}
 if(mb->flags&1)ram_kb=mb->mem_lower+mb->mem_upper;
 front=(uint32_t*)(((uint64_t)mb->framebuffer_addr_high<<32)|mb->framebuffer_addr_low);
 pitch_px=mb->framebuffer_pitch/4;
 W=mb->framebuffer_width;H=mb->framebuffer_height;
 serial_write("[boot] framebuffer ");serial_write_dec(W);serial_write("x");
 serial_write_dec(H);serial_write(" bpp=");serial_write_dec(mb->framebuffer_bpp);
 serial_write(" pitch=");serial_write_dec(mb->framebuffer_pitch);serial_write("\n");
 if(mb->framebuffer_bpp!=32){serial_write("[boot] serve framebuffer 32bpp\n");for(;;)asm volatile("hlt");}

 back=(uint32_t*)kmalloc(W*H*4);
 bg=(uint32_t*)kmalloc(W*H*4);
 if(!back||!bg){serial_write("[boot] memoria insufficiente\n");for(;;)asm volatile("hlt");}

 mouse_max_x=W-1;mouse_max_y=H-1;mouse_x=W/2;mouse_y=H/2;
 note_len=s_len(note_text);
 render_wallpaper();
 init_windows();
 term_init();
 init_pci_drivers();
 init_proc();
 fat_init();
 proc_start_demo_task();
 serial_write("[boot] desktop pronto, setup iniziale\n");

 uint32_t next_frame=timer_ticks();
 for(;;){
  int c;
  while((c=keyboard_getchar())>=0){
   if(os_state==1)handle_key_desktop(c);else handle_key_auth(c);
  }
  int click=mouse_click;
  if(click&&!prev_click){
   if(os_state==1)handle_click(mouse_x,mouse_y);
   else if(os_state==3){
    int bw=640,bh=560,bx=W/2-bw/2,by=H/2-bh/2;
    for(int i=0;i<8;i++){
     int ry=by+92+i*44;
     if(mouse_x>=bx+40&&mouse_x<bx+bw-40&&mouse_y>=ry&&mouse_y<ry+36)
      dev_selected^=(1<<i);
    }
    if(mouse_x>=W/2-110&&mouse_x<W/2+110&&mouse_y>=by+bh-64&&mouse_y<by+bh-24){
     dev_installing=1;dev_progress=0;
    }
   }else{
    int bh=340,by=H/2-bh/2;
    int btnx=W/2-70,btny=by+bh-64;
    if(os_state==2&&lock_method){
     int kx=W/2+250,ky=by+30;const char*keys="123456789C0<";
     for(int i=0;i<12;i++){
      int x=kx+(i%3)*48,y=ky+(i/3)*48;
      if(mouse_x>=x&&mouse_x<x+42&&mouse_y>=y&&mouse_y<y+42){
       char k=keys[i];
       if(k=='C'){edit_len=0;edit_buf[0]=0;}
       else if(k=='<'){if(edit_len>0)edit_buf[--edit_len]=0;}
       else if(edit_len<12){edit_buf[edit_len++]=k;edit_buf[edit_len]=0;
        if(edit_len>=4)auth_submit();}
      }
     }
    }
    if(mouse_x>btnx&&mouse_x<btnx+140&&mouse_y>btny&&mouse_y<btny+38)auth_submit();
   }
  }
  if(!click)drag_app=-1;
  if(drag_app>=0&&click){
   Window*w=&wins[drag_app];
   w->x=mouse_x-drag_dx;w->y=mouse_y-drag_dy;
   if(w->y<MENUBAR_H+2)w->y=MENUBAR_H+2;
   if(w->x<-(w->w-80))w->x=-(w->w-80);
   if(w->x>W-80)w->x=W-80;
   if(w->y>H-DOCK_H-40)w->y=H-DOCK_H-40;
  }
  prev_click=click;

  if(os_state==1&&keyboard_shift()){
   if(mouse_x<5)brightness=100-(mouse_y*100/H);
   else if(mouse_x>W-6)volume_level=100-(mouse_y*100/H);
   else if(mouse_y<MENUBAR_H+4)media_pos=mouse_x*100/W;
   static int last_quad=-1,quad_turns=0,last_qx=0,last_qy=0;
   int qx=mouse_x>W/2,qy=mouse_y>H/2;int quad=qy*2+(qy?!qx:qx);
   if(quad!=last_quad){
    if(last_quad>=0&&((quad-last_quad+4)%4)==1)quad_turns++;
    else if(last_quad>=0)quad_turns=0;
    last_quad=quad;last_qx=mouse_x;last_qy=mouse_y;
    if(quad_turns>=3){expose_open=1;quad_turns=0;}
   }
   (void)last_qx;(void)last_qy;
  }
  if(os_state==3&&dev_installing){
   dev_progress+=3;
   if(dev_progress>=100){dev_progress=100;dev_installing=0;
    dev_installed=dev_selected;os_state=1;
    serial_write("[sviluppo] ambienti installati allo startup\n");}
  }
  if(os_state==1)draw_desktop();else draw_auth();

  next_frame+=2; /* ~50 fps con timer a 100 Hz */
  if((int32_t)(timer_ticks()-next_frame)>10)next_frame=timer_ticks();
  while((int32_t)(timer_ticks()-next_frame)<0)asm volatile("hlt");
 }
}
