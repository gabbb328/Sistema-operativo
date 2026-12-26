/* Hello Windows PE32+: solo kernel32 (GetStdHandle, WriteFile, ExitProcess) */
typedef void* HANDLE;
typedef unsigned long DWORD;
__declspec(dllimport) HANDLE __stdcall GetStdHandle(DWORD);
__declspec(dllimport) int __stdcall WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
__declspec(dllimport) void __stdcall ExitProcess(unsigned);
void mainCRTStartup(void) {
    static const char msg[] = "Ciao da Windows su Grafite OS!\r\n";
    static const char* msg_ptr = msg; /* forza una rilocazione DIR64 */
    DWORD written = 0;
    HANDLE out = GetStdHandle((DWORD)-11); /* STD_OUTPUT_HANDLE */
    WriteFile(out, msg_ptr, sizeof(msg) - 1, &written, 0);
    ExitProcess(0);
}
