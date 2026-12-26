#ifndef COMPAT_H
#define COMPAT_H
#include <stdint.h>
/* Caricatori compatibilita' alfa 0.3: eseguono programmi console veri
   in ring 3. Ritornano codice di uscita o -1 se formato non valido. */
int compat_run_linux(const uint8_t* data,int len);
int compat_run_windows(const uint8_t* data,int len);
int compat_run_macos(const uint8_t* data,int len);
int compat_run_grafite(const uint8_t* data,int len);
#endif
