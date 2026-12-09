# Black & White Revived

*[Read in English](README.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![L'introduzione al tramonto, 21:9 a 3440x1440](docs/screenshot.png)

**Black & White** (Lionhead Studios, 2001), il god game, su Windows 10 e 11 alla risoluzione del tuo monitor, anche
widescreen. È l'edizione italiana, versione 1.3 con la patch non ufficiale 1.42.

Il gioco era fatto per DirectDraw e Direct3D 7. Questo progetto gli dà un nuovo `ddraw.dll`: DirectDraw e Direct3D 7
scritti sopra Direct3D 9, così il gioco disegna a qualsiasi grandezza con le schede video di oggi. L'exe del gioco
resta invariato sul disco; Windows carica la DLL insieme al gioco, che quindi si avvia come sempre.

## Giocare

1. Scarica `BlackAndWhite-Revived.zip` dalla pagina [Releases](../../releases) ed estrailo.
2. Avvia `Black and White\runblack.exe`.

Non serve installare nulla, né il CD, né i diritti di amministratore. Il gioco va in una finestra a schermo intero
senza bordi, alla risoluzione del monitor, senza cambiare la modalità video. Profili, salvataggi e impostazioni
restano nella cartella del gioco; nel registro di Windows non viene scritto nulla.

## Cosa sistema

- **Grafica.** Il nuovo `ddraw.dll` implementa quello che il gioco usa di DirectDraw 7 e Direct3D 7, texture compresse
  (DXT) comprese, e lo disegna con Direct3D 9.
- **Risoluzione e widescreen.** Il gioco disegna il 3D alla grandezza del monitor, 3440x1440 su un monitor
  ultrawide. Menu e scritte mantengono la loro grandezza in pixel, quindi su un monitor grande sono piccoli.
- **Schermo intero.** Una finestra senza bordi sopra il monitor, senza cambiare la modalità video.
- **Registro.** Il gioco tiene impostazioni e profili dei giocatori nel registro di Windows; il port li tiene in
  `registry.ini` nella cartella del gioco. Le impostazioni video vengono da `BlackAndWhiteRevived.ini`, quindi il
  `Setup.exe` del gioco non serve.
- **Niente installazione.** La cartella del gioco è costruita da una copia installata, senza il driver della
  protezione anticopia (`secdrv.sys`), che Windows 10/11 rifiuta di caricare.
- **Testi.** Il menu iniziale e alcune voci del multigiocatore, aggiunti da una patch, erano in inglese: sono tradotti.
- **Un crash all'uscita**, causato dal renderer stesso del port, è sparito.

Il multigiocatore e i servizi online (il meteo reale, l'invio della creatura) richiedono i server di Lionhead, che
non esistono più.

## Impostazioni

`BlackAndWhiteRevived.ini`, accanto al gioco (aprilo con il Blocco note):

| Sezione | Chiave | Valori (predefinito per primo) | Effetto |
| --- | --- | --- | --- |
| `[display]` | `mode` | `fullscreen`, `window` | fullscreen è una finestra senza bordi sopra il monitor |
| `[display]` | `width`, `height` | `0`, *pixel* | grandezza a cui disegna il gioco; 0 = il monitor (in finestra: 3/4) |
| `[display]` | `vsync` | `1`, `0` | aspetta l'aggiornamento del monitor |
| `[display]` | `stretch` | `0`, `1` | 1 = riempie lo schermo invece di mantenere le proporzioni |
| `[display]` | `renderer` | `d3d9`, `system` | il renderer del port, o il Direct3D 7 di Windows (per confronto; su Windows 11 può mostrare solo nero) |
| `[port]` | `log` | `1`, `0`, `2` | `BlackAndWhiteRevived.log`: 0 niente, 1 avvio e problemi, 2 tutto |

Le opzioni del gioco (dettaglio, audio, comandi) sono nel suo menu Opzioni.

## Compilare

Servono Python 3 (con `pefile`; `capstone` solo per `tools\disasm.py`), 7-Zip e Visual Studio 2022 con il C++. Il
gioco non è in questo repository: `tools\build.py` prende uno ZIP di Black & White installato (il suo `runblack.exe`
deve essere quello della patch 1.42, MD5 `44dcf02750625f0775126dca687c4a1d`) o la cartella installata, e di
predefinito cerca `black-and-white.zip` nella cartella del progetto.

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 -Src "percorso\di\black-and-white.zip"
```

Esegue `build.bat` (la DLL) e `tools\build.py` (la cartella del gioco: i file che servono, l'import del registro di
LHLogR.dll puntato sulla nostra DLL, i testi della patch tradotti), poi scrive `dist\Black and White\` e
`dist\BlackAndWhite-Revived.zip`. Per lo sviluppo, `python tools\build.py` crea `game\` e `build.bat` ci mette la DLL.

| Percorso | Contenuto |
| --- | --- |
| `wrapper\src\` | i sorgenti di `ddraw.dll` (C): `dd7_ddraw.c` / `dd7_device.c` DirectDraw e Direct3D 7, `gpu9.c` Direct3D 9, `registry.c` il registro in un ini, `game.c` impostazioni e finestra del gioco |
| `wrapper\BlackAndWhiteRevived.ini` | le impostazioni predefinite |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (prove automatiche), `disasm.py`, script di esportazione `ghidra\` |
| `NOTES.md` | come funzionano il gioco e il port, e le scoperte dietro ogni correzione (in inglese) |

## Prove

`tools\run_test.ps1` avvia il gioco, invia tasti e clic del mouse ai secondi indicati, salva screenshot e fotogrammi
del renderer, lo chiude e riassume cosa è successo. Di norma la prova resta in background e il computer si può usare: la finestra del gioco non viene mai attivata e
resta dietro alle altre, il gioco è muto e non sposta il puntatore, le finestre di dialogo vengono accettate e i
tasti arrivano alla finestra come messaggi. `-Foreground` avvia il gioco come lo vede un giocatore, con input reale
(non usare il computer nel frattempo); servono così gli screenshot (`-Shots`) e i clic del mouse.
Fino al menu principale, in background:

```
powershell -File tools/run_test.ps1 -Seconds 45 -Frames 5
```

Dall'avvio, oltre il profilo, fino all'introduzione col motore del gioco (in primo piano, monitor 3440x1440):

```
powershell -File tools/run_test.ps1 -Foreground -Seconds 100 -Frames 8 -Keys "10:ENTER 28:CLICK@1580,832"
```

Variabili d'ambiente lette da `ddraw.dll`:

| Variabile | Effetto |
| --- | --- |
| `BWR_TEST_BACKGROUND=1` | la modalità di prova in background descritta sopra (`wrapper\src\background.c`) |
| `BWR_LOG_LEVEL=n` | livello del log, al posto di `[port] log` |
| `BWR_FRAMES=s`, `BWR_FRAMES_DIR=cartella` | salva l'immagine del gioco ogni s secondi in BMP |

## Licenza

Il codice di questo repository è sotto [licenza MIT](LICENSE). Black & White e i suoi dati appartengono ai rispettivi
titolari dei diritti.

## Supporto

Questo progetto è gratuito. Se ti è utile, puoi [offrirmi un caffè su Ko-fi](https://ko-fi.com/xsauroxplayer).
