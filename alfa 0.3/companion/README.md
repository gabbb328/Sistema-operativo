# Grafite Connect companion

Collegamento stile iPhone-Mac per tutti i dispositivi: copia e incolla
universale, condivisione schermo, file/foto, notifiche, Handoff, launcher
app, controller e slider.

## Installabile subito (PWA)
La pagina in `../remote/` e' una PWA: aprila dall'indirizzo mostrato da
Grafite e scegli "Aggiungi a schermata Home" su iPhone o "Installa app"
su Android. Funziona come app a schermo intero.

## Android (APK)
Progetto nativo in `android/` (Kotlin + WebView verso il server Grafite,
con bridge appunti). Si compila con Android Studio / Gradle:
`./gradlew assembleDebug` produce l'APK installabile.

## iPhone (IPA)
Progetto SwiftUI in `ios/` (WKWebView + appunti). Apple richiede firma
con account sviluppatore: si compila con Xcode sul Mac e si installa
via TestFlight o App Store; un IPA scaricato dal sito non si installa
come un APK.

## Protocollo server (quando il driver di rete e' attivo)
- POST /api/launch {app}
- POST /api/clipboard {text} · GET /api/clipboard
- GET /api/screen.png · POST /api/key {key}
- POST /api/files (multipart) · POST /api/brightness · POST /api/volume
- Pairing con codice mostrato nell'app Connect di Grafite.
