# TerminalMP3Player

Terminal-MP3-Player in C – spielt MP3s ab, verwaltet Playlists und läuft komplett im Terminal.

## Projektstruktur

```
TerminalMP3Player/
├── README.md
├── src/
│   ├── core/          Fehlercodes, Logging, Konfiguration/Tastenbelegung (US-13, US-15)
│   ├── audio/         Dekodierung (minimp3), Audioausgabe (PortAudio),
│   │                  Ringpuffer, Player-Threads (US-01 – US-06, US-09)
│   ├── library/       Songbibliothek & Suche, Playlist, ID3-Tags (US-07, US-08, US-10, US-12)
│   ├── ui/            ncurses-Oberfläche, Fortschrittsbalken, Visualisierung (US-10, US-11, US-14)
│   └── app/           Hauptschleife, verbindet Tastatureingaben mit Aktionen
├── tests/             Unit-Tests
├── docs/              Anforderungen (User Stories, Pitch) und Dokumentation
├── config/            Konfigurationsdateien (z. B. Tastenbelegung)
└── third_party/
    └── minimp3/       Header-only MP3-Decoder
```

## Bauen & Starten

Benötigt: CMake, C-Compiler, PortAudio und ncurses (Arch: `sudo pacman -S cmake portaudio ncurses`, andere OS sollen das selbst rausfinden).

```sh
cmake -B build
cmake --build build
./build/tmp3 ~/Musik
```

| Taste     | Aktion                          |
|-----------|---------------------------------|
| ↑ / ↓     | Song auswählen                  |
| Tab       | Zwischen Songliste und Playlist wechseln |
| Enter     | Ausgewählten Song abspielen     |
| `c`       | Neue Playlist anlegen (Name eintippen, Enter) |
| `l`       | Zur nächsten Playlist wechseln  |
| `a`       | Song zur angezeigten Playlist hinzufügen |
| `d` / Entf| Eintrag aus der Playlist entfernen |
| `n` / `p` | Nächster / vorheriger Song (bricht am Listenende um) |
| Leertaste | Pause / Weiter                  |
| `s`       | Stopp (zurück auf 0:00)         |
| ← / →     | 5 Sekunden zurück / vor spulen  |
| `+` / `-` | Lautstärke lauter / leiser      |
| `q`       | Beenden                         |

Nach dem Songende startet automatisch der nächste Song, nach dem letzten ist Schluss. Wurde der Song aus der Playlist gestartet, geht es in der Playlist weiter, sonst in der Songliste.

### Playlists

Jede Playlist ist ein eigener Ordner unter `<musikordner>/playlists/` und bleibt nach dem Beenden erhalten. Beim Hinzufügen wird die MP3 in den Ordner kopiert, die Nummer vorne im Dateinamen legt die Reihenfolge fest:

```
~/Musik/playlists/Rock/
├── 001_lied_a.mp3
├── 002_lied_b.mp3
└── 003_lied_c.mp3
```

Beim Entfernen wird die Kopie gelöscht und der Rest neu durchnummeriert. Ein Playlist-Ordner kann auch direkt gestartet werden: `./build/tmp3 ~/Musik/playlists/Rock`.
