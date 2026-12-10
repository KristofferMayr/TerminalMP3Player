#ifndef UI_H
#define UI_H

#include "audio/player.h"
#include "library/library.h"
#include "library/playlist.h"

// alles was die UI zum Zeichnen braucht
typedef struct {
    int focus_playlist; // 0 = Songliste aktiv, 1 = Playlist aktiv
    int selected_song;  // Auswahl in der Songliste
    int selected_entry; // Auswahl in der Playlist
    int playing_song;   // Index in der Bibliothek, -1 = keiner
    int playing_entry;  // Position in der Playlist, -1 = nicht aus der Playlist
    const char *message;
} ui_view;

void ui_init(void);
void ui_close(void);
void ui_draw(const library *lib, const playlist *list, const ui_view *view);

#endif
