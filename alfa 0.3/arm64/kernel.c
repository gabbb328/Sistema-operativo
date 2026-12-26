/* Grafite OS alfa 0.3 - porting ARM64 minimo per QEMU virt.
   Reale: boot EL2->EL1, UART PL011, timer generico, framebuffer ramfb
   via fw_cfg, setup testuale via UART, programma EL0 con SVC.
   Non c'e' ancora: desktop, MMU/paging, processi, app x86. */
#include <stdint.h>
#include <stddef.h>

#define UART0 0x09000000UL
#define UART_DR (*(volatile uint32_t *)(UART0 + 0x00))
#define UART_FR (*(volatile uint32_t *)(UART0 + 0x18))
#define UART_FR_TXFF (1 << 5)
#define UART_FR_RXFE (1 << 4)

static void uart_putc(char c) {
    while (UART_FR & UART_FR_TXFF) { }
    UART_DR = (uint32_t)c;
}
static void uart_puts(const char *s) {
    while (*s) {
        if (*s == '\n') uart_putc('\r');
        uart_putc(*s++);
    }
}
static void uart_put_dec(uint64_t v) {
    char buf[24]; int n = 0;
    if (!v) { uart_putc('0'); return; }
    while (v) { buf[n++] = '0' + (v % 10); v /= 10; }
    while (n) uart_putc(buf[--n]);
}
static int uart_getc(void) {
    while (UART_FR & UART_FR_RXFE) { }
    return (int)(UART_DR & 0xFF);
}

/* Timer generico ARM */
static uint64_t timer_freq(void) {
    uint64_t v; asm volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v;
}
static uint64_t timer_count(void) {
    uint64_t v; asm volatile("mrs %0, cntpct_el0" : "=r"(v)); return v;
}
static void delay_ms(uint64_t ms) {
    uint64_t end = timer_count() + timer_freq() * ms / 1000;
    while (timer_count() < end) { }
}

/* Framebuffer ramfb via fw_cfg (QEMU virt, -device ramfb) */
#define FW_CFG 0x09020000UL
#define FB_W 1024
#define FB_H 768
static volatile uint32_t framebuffer[FB_W * FB_H] __attribute__((aligned(4096)));

static uint32_t be32(uint32_t v) { return __builtin_bswap32(v); }
static uint64_t be64(uint64_t v) { return __builtin_bswap64(v); }

static void fw_cfg_select(uint16_t select) {
    *(volatile uint16_t *)(FW_CFG + 8) = (uint16_t)__builtin_bswap16(select);
}
static void fw_cfg_read(void *buf, uint32_t len) {
    uint8_t *b = buf;
    for (uint32_t i = 0; i < len; i++)
        b[i] = *(volatile uint8_t *)FW_CFG;
}
static int ramfb_init(void) {
    static uint8_t dir[4096];
    fw_cfg_select(0x0019);
    fw_cfg_read(dir, sizeof(dir));
    uint32_t count = be32(*(uint32_t *)dir);
    if (count > 60) count = 60;
    uint16_t select = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *e = dir + 4 + i * 64;
        const char *name = (const char *)(e + 8);
        const char *want = "etc/ramfb";
        int j = 0;
        while (want[j] && name[j] == want[j]) j++;
        if (want[j] == 0 && name[j] == 0) {
            select = (uint16_t)((e[4] << 8) | e[5]);
            break;
        }
    }
    if (!select) return 0;
    struct {
        uint64_t addr; uint32_t fourcc; uint32_t flags;
        uint32_t width; uint32_t height; uint32_t stride;
    } __attribute__((packed)) cfg;
    cfg.addr = be64((uint64_t)framebuffer);
    cfg.fourcc = be32(0x34325258);
    cfg.flags = 0;
    cfg.width = be32(FB_W);
    cfg.height = be32(FB_H);
    cfg.stride = be32(FB_W * 4);
    struct { uint32_t control; uint32_t length; uint64_t address; }
        __attribute__((packed)) dma;
    dma.control = be32(((uint32_t)select << 16) | 0x08 | 0x10);
    dma.length = be32(sizeof(cfg));
    dma.address = be64((uint64_t)&cfg);
    *(volatile uint64_t *)(FW_CFG + 0x10) = be64((uint64_t)&dma);
    for (volatile int i = 0; i < 10000000; i++)
        if (!(be32(dma.control) & ~1u)) break;
    return !(be32(dma.control) & 1u);
}

static void draw_setup_screen(void) {
    for (int y = 0; y < FB_H; y++)
        for (int x = 0; x < FB_W; x++) {
            uint32_t r = 20 + (x * 40) / FB_W;
            uint32_t g = 24 + (y * 30) / FB_H;
            uint32_t b = 60 + ((x + y) * 60) / (FB_W + FB_H);
            framebuffer[y * FB_W + x] = (r << 16) | (g << 8) | b;
        }
    /* card centrale stile setup */
    for (int y = 234; y < 534; y++)
        for (int x = 262; x < 762; x++)
            framebuffer[y * FB_W + x] = 0x2B2F36;
    for (int y = 264; y < 344; y++)
        for (int x = 472; x < 552; x++) {
            int dx = x - 512, dy = y - 304;
            if (dx * dx + dy * dy < 1600)
                framebuffer[y * FB_W + x] = 0x2E9BE6;
        }
    for (int y = 454; y < 494; y++)
        for (int x = 442; x < 582; x++)
            framebuffer[y * FB_W + x] = 0x2E9BE6;
}

extern void enter_el0(void (*entry)(void), void *stack);
extern void user_main(void);
extern char __user_stack_top;

void unexpected_exception(void) {
    uint64_t esr, elr;
    asm volatile("mrs %0, esr_el1" : "=r"(esr));
    asm volatile("mrs %0, elr_el1" : "=r"(elr));
    uart_puts("[arm64] eccezione inattesa ESR=");
    uart_put_dec(esr);
    uart_puts(" ELR=");
    uart_put_dec(elr);
    uart_puts("\n");
}

/* Chiamata dal vettore sync EL0: regs[0..30] = x0..x30 */
void svc_handler(uint64_t *regs) {
    uint64_t num = regs[8];
    if (num == 1) {                     /* scrivi */
        const char *p = (const char *)regs[0];
        uint64_t len = regs[1];
        for (uint64_t i = 0; i < len; i++) {
            if (p[i] == '\n') uart_putc('\r');
            uart_putc(p[i]);
        }
        regs[0] = len;
    } else if (num == 2) {              /* esci */
        uart_puts("[arm64] programma EL0 terminato, codice ");
        uart_put_dec(regs[0]);
        uart_puts("\n[arm64] fine prova, CPU in attesa\n");
        for (;;) asm volatile("wfi");
    } else {
        uart_puts("[arm64] syscall sconosciuta\n");
        regs[0] = (uint64_t)-1;
    }
}

void kmain(void) {
    uart_puts("\n[arm64] Grafite OS alfa 0.3\n");
    uart_puts("[arm64] boot EL1 ok, UART PL011 0x09000000\n");
    uart_puts("[arm64] timer generico ");
    uart_put_dec(timer_freq() / 1000000);
    uart_puts(" MHz\n");
    delay_ms(50);

    draw_setup_screen();
    if (ramfb_init()) {
        uart_puts("[arm64] framebuffer ramfb 1024x768 attivo\n");
    } else {
        uart_puts("[arm64] ramfb non trovato: solo seriale\n");
    }

    uart_puts("\n=== Setup Grafite OS (ARM64) ===\n");
    uart_puts("Nome utente: ");
    char name[32]; int n = 0;
    for (;;) {
        int c = uart_getc();
        if (c == '\r' || c == '\n') { uart_putc('\r'); uart_putc('\n'); break; }
        if ((c == 0x7F || c == 0x08) && n > 0) {
            n--; uart_puts("\b \b"); continue;
        }
        if (c >= 32 && c < 127 && n < 31) {
            name[n++] = (char)c;
            uart_putc((char)c);         /* eco input */
        }
    }
    name[n] = 0;
    uart_puts("[arm64] benvenuto, ");
    uart_puts(n ? name : "utente");
    uart_puts("\n[arm64] avvio programma utente EL0\n");
    enter_el0(user_main, &__user_stack_top);
}
