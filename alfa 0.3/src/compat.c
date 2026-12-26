/* Grafite OS alfa 0.3 - caricatori di compatibilita'.
 *
 * Eseguono programmi CONSOLE veri in ring 3 (via proc_run_user):
 *  - ELF64 statico (Linux e Grafite): PT_LOAD, entry, stack argc/argv/
 *    envp/auxv minimi. Niente interprete dinamico (PT_INTERP rifiutato).
 *  - PE32+ (Windows): sezioni, import per nome da kernel32 risolti con
 *    stub ring3 (int 0x80, numeri 0x1000+id gestiti dal kernel),
 *    rilocazioni base DIR64 se l'ImageBase va rimappata.
 *  - Mach-O 64 statico (macOS): LC_SEGMENT_64, entry LC_MAIN o
 *    LC_UNIXTHREAD. Niente dyld: librerie dinamiche rifiutate.
 *
 * Limiti onesti: niente GUI, niente librerie dinamiche, niente TLS
 * complesso, syscall solo il sottoinsieme gestito dal kernel.
 * Ritorno: codice di uscita del programma, o -1 se formato non valido
 * o non supportato.
 */
#include "compat.h"
#include "proc.h"
#include "paging.h"
#include "kmalloc.h"

/* Fornita dal kernel (paging.c): mappa 4 KB user+rw. Dichiarata qui
   per non dipendere dall'ordine di aggiornamento di paging.h. */
int paging_map_user(uint64_t virt, uint64_t phys);

#define USER_STACK_TOP  0x7F010000ULL
#define USER_STACK_BASE 0x7F000000ULL
#define STUB_BASE       0x7E000000ULL
#define PAGE            4096ULL

static void mem_zero(uint8_t* p, uint64_t n) { for (uint64_t i = 0; i < n; i++) p[i] = 0; }
static void mem_copy(uint8_t* d, const uint8_t* s, uint64_t n) {
    for (uint64_t i = 0; i < n; i++) d[i] = s[i];
}
static int str_eq(const char* a, const char* b) {
    int i = 0; while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t* p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}
static void wr64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i));
}

/* Mappa [virt, virt+size) con frame fisici nuovi azzerati, user+rw.
   Ritorna 1 se ok. Scriviamo poi tramite l'indirizzo virtuale
   (SMAP non attivo nel kernel Grafite). */
static int map_user_range(uint64_t virt, uint64_t size) {
    if (size == 0) return 1;
    uint64_t start = virt & ~(PAGE - 1);
    uint64_t end = (virt + size + PAGE - 1) & ~(PAGE - 1);
    if (end <= start || end > 0x100000000ULL) return 0;
    for (uint64_t v = start; v < end; v += PAGE) {
        uint64_t phys = pmm_alloc_frame();
        if (!phys) return 0;
        if (!paging_map_user(v, phys)) return 0;
        mem_zero((uint8_t*)v, PAGE);
    }
    return 1;
}

static int setup_stack(void) {
    return map_user_range(USER_STACK_BASE, USER_STACK_TOP - USER_STACK_BASE);
}

/* ---------------- ELF64 (Linux / Grafite) ---------------- */
#define PT_LOAD   1
#define PT_INTERP 3
#define ET_EXEC   2
#define ET_DYN    3

static int run_elf(const uint8_t* d, int len) {
    if (len < 64) return -1;
    if (d[0] != 0x7F || d[1] != 'E' || d[2] != 'L' || d[3] != 'F') return -1;
    if (d[4] != 2 || d[5] != 1) return -1;              /* 64 bit, little endian */
    uint16_t type = rd16(d + 16);
    if (type != ET_EXEC && type != ET_DYN) return -1;
    if (rd16(d + 18) != 0x3E) return -1;                /* x86_64 */
    uint64_t entry = rd64(d + 24);
    uint64_t phoff = rd64(d + 32);
    uint16_t phentsize = rd16(d + 54);
    uint16_t phnum = rd16(d + 56);
    if (phentsize < 56 || phoff + (uint64_t)phnum * phentsize > (uint64_t)len) return -1;

    /* bias per PIE statici (vaddr bassi): carica a 0x400000 */
    uint64_t minv = ~0ULL;
    for (int i = 0; i < phnum; i++) {
        const uint8_t* ph = d + phoff + (uint64_t)i * phentsize;
        if (rd32(ph) == PT_INTERP) return -1;           /* dinamico: no */
        if (rd32(ph) == PT_LOAD && rd64(ph + 16) < minv) minv = rd64(ph + 16);
    }
    if (minv == ~0ULL) return -1;
    uint64_t bias = (minv < 0x10000) ? 0x400000ULL : 0;
    if (minv + bias >= 0x100000000ULL) return -1;

    uint64_t phdr_virt = 0;
    for (int i = 0; i < phnum; i++) {
        const uint8_t* ph = d + phoff + (uint64_t)i * phentsize;
        if (rd32(ph) != PT_LOAD) continue;
        uint64_t off = rd64(ph + 8), vaddr = rd64(ph + 16) + bias;
        uint64_t filesz = rd64(ph + 32), memsz = rd64(ph + 40);
        if (off + filesz > (uint64_t)len || memsz < filesz) return -1;
        if (!map_user_range(vaddr, memsz)) return -1;
        mem_copy((uint8_t*)vaddr, d + off, filesz);
        if (phoff >= off && phoff < off + filesz)
            phdr_virt = vaddr + (phoff - off);
    }
    if (!setup_stack()) return -1;

    /* Stack Linux: [argc][argv0][NULL][envp NULL][auxv...][stringa] */
    uint64_t sp = USER_STACK_TOP;
    const char* prog = "programma";
    int plen = 10;
    sp -= plen; mem_copy((uint8_t*)sp, (const uint8_t*)prog, plen);
    uint64_t argv0 = sp;
    sp &= ~15ULL;
    uint64_t words[16]; int nw = 0;
    words[nw++] = 1;                 /* argc */
    words[nw++] = argv0;
    words[nw++] = 0;                 /* fine argv */
    words[nw++] = 0;                 /* fine envp */
    words[nw++] = 6;  words[nw++] = 4096;          /* AT_PAGESZ */
    if (phdr_virt) { words[nw++] = 3; words[nw++] = phdr_virt; }  /* AT_PHDR */
    words[nw++] = 5;  words[nw++] = phnum;         /* AT_PHNUM */
    words[nw++] = 9;  words[nw++] = entry + bias;  /* AT_ENTRY */
    words[nw++] = 0;  words[nw++] = 0;             /* AT_NULL */
    sp -= (uint64_t)nw * 8;
    for (int i = 0; i < nw; i++) wr64((uint8_t*)(sp + (uint64_t)i * 8), words[i]);
    return proc_run_user(entry + bias, sp, 0);
}

int compat_run_linux(const uint8_t* data, int len)   { return run_elf(data, len); }
int compat_run_grafite(const uint8_t* data, int len) { return run_elf(data, len); }

/* ---------------- PE32+ (Windows) ---------------- */
/* Stub ring3: mov eax,0x1000+id ; int 0x80 ; ret
   Gli argomenti Windows restano in rcx,rdx,r8,r9 e stack: il kernel
   li legge dai registri salvati dell'int 0x80. */
static const struct { const char* name; int id; } win_api[] = {
    { "GetStdHandle", 0 }, { "WriteFile", 1 },
    { "ExitProcess", 2 },  { "WriteConsoleA", 3 },
};
#define WIN_API_COUNT 4

static int make_stubs(void) {
    if (!map_user_range(STUB_BASE, PAGE)) return 0;
    uint8_t* s = (uint8_t*)STUB_BASE;
    for (int i = 0; i < WIN_API_COUNT; i++) {
        uint8_t* p = s + i * 16;
        p[0] = 0xB8; wr64(p + 1, 0);            /* mov eax, imm32 */
        uint32_t imm = 0x1000 + (uint32_t)win_api[i].id;
        p[1] = imm & 0xFF; p[2] = (imm >> 8) & 0xFF;
        p[3] = (imm >> 16) & 0xFF; p[4] = (imm >> 24) & 0xFF;
        p[5] = 0xCD; p[6] = 0x80;              /* int 0x80 */
        p[7] = 0xC3;                            /* ret */
    }
    return 1;
}

int compat_run_windows(const uint8_t* d, int len) {
    if (len < 0x40 || d[0] != 'M' || d[1] != 'Z') return -1;
    uint32_t peoff = rd32(d + 0x3C);
    if (peoff + 24 > (uint32_t)len) return -1;
    const uint8_t* pe = d + peoff;
    if (pe[0] != 'P' || pe[1] != 'E' || pe[2] || pe[3]) return -1;
    if (rd16(pe + 4) != 0x8664) return -1;              /* x86_64 */
    uint16_t nsec = rd16(pe + 6);
    uint16_t optsize = rd16(pe + 20);
    const uint8_t* opt = pe + 24;
    if (opt + optsize > d + len || optsize < 112) return -1;
    if (rd16(opt) != 0x20B) return -1;                  /* PE32+ */
    uint32_t entry_rva = rd32(opt + 16);
    uint64_t image_base = rd64(opt + 24);
    uint32_t size_image = rd32(opt + 56);
    uint32_t num_dirs = rd32(opt + 108);
    /* directory: 1=import, 5=relocazioni */
    uint32_t imp_rva = 0, imp_size = 0, rel_rva = 0, rel_size = 0;
    if (num_dirs > 1 && optsize >= 112 + 16) { imp_rva = rd32(opt + 112 + 8); imp_size = rd32(opt + 112 + 12); }
    if (num_dirs > 5 && optsize >= 112 + 48) { rel_rva = rd32(opt + 112 + 40); rel_size = rd32(opt + 112 + 44); }
    if (!entry_rva || !size_image || size_image > 0x10000000) return -1;

    uint64_t base;
    if (image_base >= 0x10000 && image_base + size_image < 0x100000000ULL)
        base = image_base;
    else
        base = 0x10000000ULL;
    int64_t delta = (int64_t)base - (int64_t)image_base;
    if (delta != 0 && !rel_rva) return -1;              /* non rilocabile: onesto */

    if (!map_user_range(base, size_image)) return -1;
    /* header */
    uint32_t hdr_size = rd32(opt + 60);
    if (hdr_size > (uint32_t)len) hdr_size = (uint32_t)len;
    mem_copy((uint8_t*)base, d, hdr_size);
    /* sezioni */
    const uint8_t* sec = opt + optsize;
    if (sec + (uint64_t)nsec * 40 > d + len) return -1;
    for (int i = 0; i < nsec; i++) {
        const uint8_t* s = sec + i * 40;
        uint32_t vsize = rd32(s + 8), vaddr = rd32(s + 12);
        uint32_t rawsize = rd32(s + 16), rawoff = rd32(s + 20);
        if (!rawsize) continue;
        if (rawoff + rawsize > (uint32_t)len) return -1;
        if (vaddr + rawsize > size_image) return -1;
        mem_copy((uint8_t*)(base + vaddr), d + rawoff, rawsize);
        (void)vsize;
    }
    /* rilocazioni base DIR64 */
    if (delta != 0 && rel_rva) {
        uint64_t p = base + rel_rva, end = p + rel_size;
        while (p + 8 <= end) {
            uint32_t page_rva = rd32((const uint8_t*)p);
            uint32_t block = rd32((const uint8_t*)(p + 4));
            if (block < 8 || p + block > end) break;
            for (uint32_t i = 8; i + 2 <= block; i += 2) {
                uint16_t e = rd16((const uint8_t*)(p + i));
                if ((e >> 12) == 10) {                  /* DIR64 */
                    uint64_t* at = (uint64_t*)(base + page_rva + (e & 0xFFF));
                    *at = (uint64_t)((int64_t)*at + delta);
                }
            }
            p += block;
        }
    }
    /* import: risolvi per nome con gli stub */
    if (imp_rva) {
        if (!make_stubs()) return -1;
        uint64_t desc = base + imp_rva;
        for (int guard = 0; guard < 64; guard++, desc += 20) {
            uint32_t ilt_rva = rd32((const uint8_t*)desc);
            uint32_t name_rva = rd32((const uint8_t*)(desc + 12));
            uint32_t iat_rva = rd32((const uint8_t*)(desc + 16));
            if (!ilt_rva && !iat_rva && !name_rva) break;
            if (!iat_rva) return -1;
            uint32_t thunk_rva = ilt_rva ? ilt_rva : iat_rva;
            for (int t = 0; t < 1024; t++) {
                uint64_t thunk = rd64((const uint8_t*)(base + thunk_rva + (uint64_t)t * 8));
                if (!thunk) break;
                if (thunk & (1ULL << 63)) return -1;    /* import per ordinale: no */
                const char* fname = (const char*)(base + (thunk & 0x7FFFFFFF) + 2);
                int found = -1;
                for (int a = 0; a < WIN_API_COUNT; a++)
                    if (str_eq(fname, win_api[a].name)) { found = win_api[a].id; break; }
                if (found < 0) return -1;               /* API non supportata: onesto */
                wr64((uint8_t*)(base + iat_rva + (uint64_t)t * 8),
                     STUB_BASE + (uint64_t)found * 16);
            }
        }
        (void)imp_size;
    }
    if (!setup_stack()) return -1;
    return proc_run_user(base + entry_rva, USER_STACK_TOP, 2);
}

/* ---------------- Mach-O 64 (macOS) ---------------- */
#define LC_SEGMENT_64    0x19
#define LC_UNIXTHREAD    0x05
#define LC_MAIN          0x80000028
#define LC_LOAD_DYLIB    0x0C
#define LC_LOAD_DYLINKER 0x0E
#define LC_ID_DYLIB      0x0D

int compat_run_macos(const uint8_t* d, int len) {
    if (len < 32) return -1;
    if (rd32(d) != 0xFEEDFACF) return -1;               /* MH_MAGIC_64 */
    if (rd32(d + 4) != 0x01000007) return -1;           /* CPU_TYPE_X86_64 */
    uint32_t ncmds = rd32(d + 16);
    uint32_t sizeofcmds = rd32(d + 20);
    if (32 + sizeofcmds > (uint32_t)len) return -1;

    /* prima passata: base minima (escluso __PAGEZERO) e controlli */
    uint64_t minv = ~0ULL, entryoff = 0, text_vmaddr = 0;
    int have_main = 0;
    uint64_t unix_rip = 0;
    uint32_t off = 32;
    for (uint32_t i = 0; i < ncmds; i++) {
        if (off + 8 > 32 + sizeofcmds) return -1;
        uint32_t cmd = rd32(d + off), cmdsize = rd32(d + off + 4);
        if (cmdsize < 8 || off + cmdsize > 32 + sizeofcmds) return -1;
        if (cmd == LC_LOAD_DYLIB || cmd == LC_ID_DYLIB)
            return -1;  /* librerie dinamiche: niente dyld. LC_LOAD_DYLINKER
                           da solo (binari statici) e' innocuo: ignorato. */
        if (cmd == LC_SEGMENT_64 && cmdsize >= 72) {
            uint64_t vmaddr = rd64(d + off + 24);
            uint64_t vmsize = rd64(d + off + 32);
            uint64_t filesize = rd64(d + off + 48);
            int pagezero = (vmaddr == 0 && filesize == 0);
            if (vmsize && !pagezero && vmaddr < minv) minv = vmaddr;
            if (!text_vmaddr && filesize && d[off + 8] == '_' && d[off + 9] == '_')
                text_vmaddr = vmaddr;                   /* __TEXT (primo con file) */
        }
        if (cmd == LC_MAIN && cmdsize >= 24) {
            entryoff = rd64(d + off + 8); have_main = 1;
        }
        if (cmd == LC_UNIXTHREAD && cmdsize >= 16 + 21 * 8) {
            /* x86_thread_state64: rip e' il 17o registro */
            unix_rip = rd64(d + off + 16 + 16 * 8);
        }
        off += cmdsize;
    }
    if (minv == ~0ULL || (!have_main && !unix_rip)) return -1;
    int64_t delta = 0;
    if (minv >= 0x100000000ULL || minv < 0x10000)
        delta = (int64_t)0x20000000ULL - (int64_t)minv;

    /* seconda passata: mappa i segmenti */
    off = 32;
    for (uint32_t i = 0; i < ncmds; i++) {
        uint32_t cmd = rd32(d + off), cmdsize = rd32(d + off + 4);
        if (cmd == LC_SEGMENT_64 && cmdsize >= 72) {
            uint64_t vmaddr = rd64(d + off + 24);
            uint64_t vmsize = rd64(d + off + 32);
            uint64_t fileoff = rd64(d + off + 40);
            uint64_t filesize = rd64(d + off + 48);
            int pagezero = (vmaddr == 0 && filesize == 0);
            if (vmsize && !pagezero) {
                uint64_t dst = (uint64_t)((int64_t)vmaddr + delta);
                if (fileoff + filesize > (uint64_t)len) return -1;
                if (!map_user_range(dst, vmsize)) return -1;
                mem_copy((uint8_t*)dst, d + fileoff, filesize);
            }
        }
        off += cmdsize;
    }
    if (!setup_stack()) return -1;
    uint64_t entry = have_main
        ? (uint64_t)((int64_t)text_vmaddr + delta) + entryoff
        : (uint64_t)((int64_t)unix_rip + delta);
    /* Stack Darwin minimale: argc, argv, envp, apple, tutti NULL-terminati.
       I programmi statici con LC_MAIN di solito non lo leggono. */
    uint64_t sp = USER_STACK_TOP - 64;
    mem_zero((uint8_t*)sp, 64);
    wr64((uint8_t*)sp, 1);                              /* argc */
    return proc_run_user(entry, sp, 1);
}
