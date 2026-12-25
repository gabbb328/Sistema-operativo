/* Grafite OS alfa 0.2 - bootloader UEFI x86_64 freestanding.
 *
 * Carica \grafite.bin dalla ESP a 0x100000 (binario flat, entry a
 * offset 0), costruisce una struct multiboot_info compatibile con
 * framebuffer GOP e memory map, esce dai Boot Services, imposta
 * identity mapping dei primi 4GB (pagine da 2MB) e salta al kernel con:
 *   RDI = R12 = 0x2BADB002 (magic)
 *   RSI = R13 = puntatore a multiboot_info
 *   RSP = stack nuovo da 128KB
 * Header EFI definiti a mano: nessuna dipendenza da gnu-efi.
 */
#include <stdint.h>
#include <stddef.h>

typedef uint64_t EFI_STATUS;
typedef void *EFI_HANDLE;
typedef uint16_t CHAR16;
typedef uint64_t UINTN;

#define EFI_SUCCESS 0
#define EFI_ERROR(s) ((int64_t)(s) < 0)

typedef struct {
    uint32_t Data1;
    uint16_t Data2, Data3;
    uint8_t Data4[8];
} EFI_GUID;

typedef struct {
    uint64_t Signature;
    uint32_t Revision;
    uint32_t HeaderSize;
    uint32_t CRC32;
    uint32_t Reserved;
} EFI_TABLE_HEADER;

typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    void *Reset;
    EFI_STATUS (*OutputString)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, CHAR16 *);
    void *TestString, *QueryMode, *SetMode, *SetAttribute, *ClearScreen,
         *SetCursorPosition, *EnableCursor;
    void *Mode;
} EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;

/* Boot Services: solo le funzioni usate, ordine da specifica UEFI. */
typedef struct {
    EFI_TABLE_HEADER Hdr;
    void *RaiseTPL, *RestoreTPL;
    EFI_STATUS (*AllocatePages)(int Type, int MemoryType, UINTN Pages, uint64_t *Memory);
    EFI_STATUS (*FreePages)(uint64_t Memory, UINTN Pages);
    EFI_STATUS (*GetMemoryMap)(UINTN *MapSize, void *Map, UINTN *MapKey,
                               UINTN *DescriptorSize, uint32_t *DescriptorVersion);
    EFI_STATUS (*AllocatePool)(int PoolType, UINTN Size, void **Buffer);
    EFI_STATUS (*FreePool)(void *Buffer);
    void *CreateEvent, *SetTimer, *WaitForEvent, *SignalEvent, *CloseEvent,
         *CheckEvent, *InstallProtocolInterface, *ReinstallProtocolInterface,
         *UninstallProtocolInterface;
    EFI_STATUS (*HandleProtocol)(EFI_HANDLE Handle, EFI_GUID *Protocol, void **Interface);
    void *Reserved, *RegisterProtocolNotify, *LocateHandle, *LocateDevicePath,
         *InstallConfigurationTable, *LoadImage, *StartImage, *Exit,
         *UnloadImage;
    EFI_STATUS (*ExitBootServices)(EFI_HANDLE ImageHandle, UINTN MapKey);
    void *GetNextMonotonicCount;
    EFI_STATUS (*Stall)(UINTN Microseconds);
    void *SetWatchdogTimer, *ConnectController, *DisconnectController,
         *OpenProtocol, *CloseProtocol, *OpenProtocolInformation,
         *ProtocolsPerHandle, *LocateHandleBuffer;
    EFI_STATUS (*LocateProtocol)(EFI_GUID *Protocol, void *Registration, void **Interface);
    void *InstallMultipleProtocolInterfaces, *UninstallMultipleProtocolInterfaces,
         *CalculateCrc32, *CopyMem, *SetMem, *CreateEventEx;
} EFI_BOOT_SERVICES;

typedef struct {
    EFI_TABLE_HEADER Hdr;
    CHAR16 *FirmwareVendor;
    uint32_t FirmwareRevision;
    uint32_t _pad;
    EFI_HANDLE ConsoleInHandle;
    void *ConIn;
    EFI_HANDLE ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *ConOut;
    EFI_HANDLE StandardErrorHandle;
    void *StdErr;
    void *RuntimeServices;
    EFI_BOOT_SERVICES *BootServices;
    UINTN NumberOfTableEntries;
    void *ConfigurationTable;
} EFI_SYSTEM_TABLE;

/* Graphics Output Protocol */
typedef struct {
    uint32_t Version, HorizontalResolution, VerticalResolution;
    uint32_t PixelFormat;
    uint32_t PixelInformation[4];
    uint32_t PixelsPerScanLine;
} EFI_GRAPHICS_OUTPUT_MODE_INFORMATION;

typedef struct {
    uint32_t MaxMode, Mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info;
    UINTN SizeOfInfo;
    uint64_t FrameBufferBase;
    UINTN FrameBufferSize;
} EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE;

typedef struct EFI_GRAPHICS_OUTPUT_PROTOCOL {
    EFI_STATUS (*QueryMode)(struct EFI_GRAPHICS_OUTPUT_PROTOCOL *, uint32_t,
                            UINTN *, EFI_GRAPHICS_OUTPUT_MODE_INFORMATION **);
    EFI_STATUS (*SetMode)(struct EFI_GRAPHICS_OUTPUT_PROTOCOL *, uint32_t);
    void *Blt;
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *Mode;
} EFI_GRAPHICS_OUTPUT_PROTOCOL;

/* Loaded Image Protocol */
typedef struct {
    uint32_t Revision;
    EFI_HANDLE ParentHandle;
    EFI_SYSTEM_TABLE *SystemTable;
    EFI_HANDLE DeviceHandle;
    void *FilePath;
    void *Reserved;
    uint32_t LoadOptionsSize;
    void *LoadOptions;
    void *ImageBase;
    UINTN ImageSize;
    int ImageCodeType, ImageDataType;
    void *Unload;
} EFI_LOADED_IMAGE_PROTOCOL;

/* Simple File System + File Protocol */
typedef struct EFI_FILE_PROTOCOL EFI_FILE_PROTOCOL;
struct EFI_FILE_PROTOCOL {
    uint64_t Revision;
    EFI_STATUS (*Open)(EFI_FILE_PROTOCOL *, EFI_FILE_PROTOCOL **, CHAR16 *,
                       uint64_t, uint64_t);
    EFI_STATUS (*Close)(EFI_FILE_PROTOCOL *);
    void *Delete;
    EFI_STATUS (*Read)(EFI_FILE_PROTOCOL *, UINTN *, void *);
    void *Write, *GetPosition, *SetPosition;
    EFI_STATUS (*GetInfo)(EFI_FILE_PROTOCOL *, EFI_GUID *, UINTN *, void *);
    void *SetInfo, *Flush, *OpenEx, *ReadEx, *WriteEx, *FlushEx;
};

typedef struct {
    uint64_t Revision;
    EFI_STATUS (*OpenVolume)(void *, EFI_FILE_PROTOCOL **);
} EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;

typedef struct {
    uint64_t Size, FileSize, PhysicalSize;
    uint8_t Times[48];
    uint64_t Attribute;
    CHAR16 FileName[1];
} EFI_FILE_INFO;

/* Memory descriptor UEFI */
typedef struct {
    uint32_t Type;
    uint32_t _pad;
    uint64_t PhysicalStart, VirtualStart, NumberOfPages, Attribute;
} EFI_MEMORY_DESCRIPTOR;

static EFI_GUID gop_guid = {0x9042a9de, 0x23dc, 0x4a38,
    {0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a}};
static EFI_GUID loaded_image_guid = {0x5B1B31A1, 0x9562, 0x11d2,
    {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
static EFI_GUID sfs_guid = {0x964e5b22, 0x6459, 0x11d2,
    {0x8e, 0x39, 0x0, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static EFI_GUID file_info_guid = {0x09576e92, 0x6d3f, 0x11d2,
    {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};

enum {
    AllocateAnyPages = 0, AllocateMaxAddress = 1, AllocateAddress = 2
};
enum {
    EfiLoaderCode = 1, EfiLoaderData = 2, EfiBootServicesCode = 3,
    EfiBootServicesData = 4, EfiRuntimeServicesCode = 5,
    EfiRuntimeServicesData = 6, EfiConventionalMemory = 7
};

static EFI_SYSTEM_TABLE *ST;
static EFI_BOOT_SERVICES *BS;

static void print(CHAR16 *s) {
    if (ST && ST->ConOut) ST->ConOut->OutputString(ST->ConOut, s);
}

static void *alloc_pages_below_4gb(UINTN pages) {
    uint64_t addr = 0xFFFFFFFFULL;
    if (EFI_ERROR(BS->AllocatePages(AllocateMaxAddress, EfiLoaderData,
                                    pages, &addr)))
        return NULL;
    return (void *)(uintptr_t)addr;
}

static void zero(void *p, UINTN n) {
    uint8_t *b = p;
    for (UINTN i = 0; i < n; i++) b[i] = 0;
}

/* struct multiboot_info compatibile (offsets da specifica Multiboot 1) */
struct multiboot_info {
    uint32_t flags;          /* 0   */
    uint32_t mem_lower;      /* 4   */
    uint32_t mem_upper;      /* 8   */
    uint32_t boot_device;    /* 12  */
    uint32_t cmdline;        /* 16  */
    uint32_t mods_count;     /* 20  */
    uint32_t mods_addr;      /* 24  */
    uint32_t syms[4];        /* 28  */
    uint32_t mmap_length;    /* 44  */
    uint32_t mmap_addr;      /* 48  */
    uint32_t drives_length;  /* 52  */
    uint32_t drives_addr;    /* 56  */
    uint32_t config_table;   /* 60  */
    uint32_t boot_loader_name; /* 64 */
    uint32_t apm_table;      /* 68  */
    uint32_t vbe_control_info; /* 72 */
    uint32_t vbe_mode_info;  /* 76  */
    uint16_t vbe_mode;       /* 80  */
    uint16_t vbe_interface_seg; /* 82 */
    uint16_t vbe_interface_off; /* 84 */
    uint16_t vbe_interface_len; /* 86 */
    uint64_t framebuffer_addr;  /* 88  */
    uint32_t framebuffer_pitch; /* 96  */
    uint32_t framebuffer_width; /* 100 */
    uint32_t framebuffer_height;/* 104 */
    uint8_t framebuffer_bpp;    /* 108 */
    uint8_t framebuffer_type;   /* 109 */
    uint8_t color_info[6];      /* 110 */
};

EFI_STATUS efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *system_table) {
    ST = system_table;
    BS = ST->BootServices;
    print(L"Grafite OS alfa 0.2 - bootloader UEFI\r\n");

    /* --- GOP: preferisci 1024x768 --- */
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    if (EFI_ERROR(BS->LocateProtocol(&gop_guid, NULL, (void **)&gop)) || !gop) {
        print(L"Errore: GOP non trovato\r\n");
        return 1;
    }
    for (uint32_t m = 0; m <= gop->Mode->MaxMode; m++) {
        UINTN size;
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
        if (EFI_ERROR(gop->QueryMode(gop, m, &size, &info)) || !info) continue;
        int ok = info->HorizontalResolution == 1024 &&
                 info->VerticalResolution == 768 &&
                 info->PixelFormat <= 1; /* RGB/BGR 32bpp */
        BS->FreePool(info);
        if (ok) { gop->SetMode(gop, m); break; }
    }

    /* --- File system del volume di boot --- */
    EFI_LOADED_IMAGE_PROTOCOL *loaded = NULL;
    if (EFI_ERROR(BS->HandleProtocol(image, &loaded_image_guid,
                                     (void **)&loaded)) || !loaded) {
        print(L"Errore: LoadedImage non trovato\r\n");
        return 1;
    }
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs = NULL;
    if (EFI_ERROR(BS->HandleProtocol(loaded->DeviceHandle, &sfs_guid,
                                     (void **)&sfs)) || !sfs) {
        print(L"Errore: file system ESP non trovato\r\n");
        return 1;
    }
    EFI_FILE_PROTOCOL *root = NULL, *file = NULL;
    if (EFI_ERROR(sfs->OpenVolume(sfs, &root)) || !root) {
        print(L"Errore: apertura volume ESP fallita\r\n");
        return 1;
    }
    if (EFI_ERROR(root->Open(root, &file, L"\\grafite.bin", 1 /*READ*/, 0))
        || !file) {
        print(L"Errore: \\grafite.bin non trovato sulla ESP\r\n");
        return 1;
    }
    uint8_t info_buf[512];
    UINTN info_size = sizeof(info_buf);
    if (EFI_ERROR(file->GetInfo(file, &file_info_guid, &info_size, info_buf))) {
        print(L"Errore: GetInfo grafite.bin fallita\r\n");
        return 1;
    }
    uint64_t kernel_size = ((EFI_FILE_INFO *)info_buf)->FileSize;
    UINTN kernel_pages = (UINTN)((kernel_size + 0xFFF) / 0x1000);
    uint64_t kernel_addr = 0x100000;
    if (EFI_ERROR(BS->AllocatePages(AllocateAddress, EfiLoaderCode,
                                    kernel_pages, &kernel_addr))) {
        print(L"Errore: memoria a 0x100000 non disponibile\r\n");
        return 1;
    }
    UINTN read_size = (UINTN)kernel_size;
    if (EFI_ERROR(file->Read(file, &read_size, (void *)(uintptr_t)kernel_addr))
        || read_size != kernel_size) {
        print(L"Errore: lettura grafite.bin fallita\r\n");
        return 1;
    }
    file->Close(file);
    root->Close(root);
    print(L"Kernel caricato a 0x100000\r\n");

    /* --- Strutture sotto i 4GB: info, mmap, page table, stack --- */
    struct multiboot_info *mb = alloc_pages_below_4gb(1);
    uint8_t *mmap_buf = alloc_pages_below_4gb(4);      /* 16KB voci mmap */
    uint64_t *pt = alloc_pages_below_4gb(6);           /* PML4+PDPT+4 PD */
    uint8_t *stack = alloc_pages_below_4gb(32);        /* 128KB stack */
    if (!mb || !mmap_buf || !pt || !stack) {
        print(L"Errore: allocazione strutture fallita\r\n");
        return 1;
    }
    zero(mb, sizeof(*mb));
    zero(pt, 6 * 4096);

    /* Identity mapping primi 4GB, pagine da 2MB */
    uint64_t *pml4 = pt;
    uint64_t *pdpt = pt + 512;
    pml4[0] = (uint64_t)(uintptr_t)pdpt | 0x3;         /* present+write */
    for (int i = 0; i < 4; i++) {
        uint64_t *pd = pt + 1024 + i * 512;
        pdpt[i] = (uint64_t)(uintptr_t)pd | 0x3;
        for (int j = 0; j < 512; j++)
            pd[j] = ((uint64_t)i * 0x40000000ULL + (uint64_t)j * 0x200000ULL)
                    | 0x83;                            /* present+write+PS */
    }

    /* Framebuffer da GOP */
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *ginfo = gop->Mode->Info;
    mb->flags = (1u << 0) | (1u << 6) | (1u << 12);
    mb->mem_lower = 640;
    mb->framebuffer_addr = gop->Mode->FrameBufferBase;
    mb->framebuffer_pitch = ginfo->PixelsPerScanLine * 4;
    mb->framebuffer_width = ginfo->HorizontalResolution;
    mb->framebuffer_height = ginfo->VerticalResolution;
    mb->framebuffer_bpp = 32;
    mb->framebuffer_type = 1; /* RGB diretto */

    /* --- Memory map + ExitBootServices (con retry) --- */
    static uint8_t uefi_map[32768];
    UINTN map_size, map_key, desc_size;
    uint32_t desc_version;
    for (int attempt = 0; attempt < 4; attempt++) {
        map_size = sizeof(uefi_map);
        if (EFI_ERROR(BS->GetMemoryMap(&map_size, uefi_map, &map_key,
                                       &desc_size, &desc_version))) {
            print(L"Errore: GetMemoryMap fallita\r\n");
            return 1;
        }
        /* Converti in voci mmap Multiboot: size, base, length, type */
        uint32_t out = 0;
        uint64_t mem_upper_kb = 0;
        for (UINTN off = 0; off + desc_size <= map_size; off += desc_size) {
            EFI_MEMORY_DESCRIPTOR *d =
                (EFI_MEMORY_DESCRIPTOR *)(uefi_map + off);
            uint64_t base = d->PhysicalStart;
            uint64_t len = d->NumberOfPages * 4096ULL;
            uint32_t type;
            switch (d->Type) {
            case EfiConventionalMemory:
            case EfiLoaderCode: case EfiLoaderData:
            case EfiBootServicesCode: case EfiBootServicesData:
                type = 1; break; /* usabile (boot services liberata) */
            case EfiRuntimeServicesCode: case EfiRuntimeServicesData:
                type = 2; break; /* riservata */
            default:
                type = 2; break;
            }
            if (type == 1 && base + len > 0x100000) {
                uint64_t kb = (base + len - 0x100000) / 1024;
                if (kb > mem_upper_kb) mem_upper_kb = kb;
            }
            if (out + 24 > 4 * 4096) break;
            uint32_t *e = (uint32_t *)(mmap_buf + out);
            e[0] = 20;                              /* size voce */
            *(uint64_t *)(mmap_buf + out + 4) = base;
            *(uint64_t *)(mmap_buf + out + 12) = len;
            *(uint32_t *)(mmap_buf + out + 20) = type;
            out += 24;
        }
        mb->mmap_length = out;
        mb->mmap_addr = (uint32_t)(uintptr_t)mmap_buf;
        mb->mem_upper = (uint32_t)mem_upper_kb;

        if (!EFI_ERROR(BS->ExitBootServices(image, map_key)))
            goto exited;
        /* Mappa cambiata: riprova */
    }
    print(L"Errore: ExitBootServices fallita\r\n");
    return 1;

exited:;
    /* Da qui niente Boot Services. Salto al kernel flat a 0x100000. */
    uint64_t stack_top = (uint64_t)(uintptr_t)(stack + 32 * 4096) & ~0xFULL;
    __asm__ volatile(
        "cli\n\t"
        "mov %0, %%cr3\n\t"
        "mov %1, %%rsp\n\t"
        "mov $0x2BADB002, %%rdi\n\t"
        "mov $0x2BADB002, %%r12\n\t"
        "mov %2, %%rsi\n\t"
        "mov %2, %%r13\n\t"
        "xor %%rbp, %%rbp\n\t"
        "jmp *%3\n\t"
        :
        : "r"((uint64_t)(uintptr_t)pml4), "r"(stack_top),
          "r"((uint64_t)(uintptr_t)mb), "r"(kernel_addr)
        : "memory");
    for (;;) __asm__ volatile("hlt");
}
