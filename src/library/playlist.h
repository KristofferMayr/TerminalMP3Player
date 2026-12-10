#ifndef PLAYLIST_H
#define PLAYLIST_H

#include "library/library.h"

// eine Playlist = ein Ordner mit Kopien der Songs,
// Reihenfolge steht als Nummer vorne im Dateinamen (001_lied.mp3)
typedef struct {
    char *name;    // Ordnername = Name der Playlist
    char *path;    // <musikordner>/playlists/<name>
    library songs; // Dateien im Ordner, nach Nummer sortiert
} playlist;

typedef struct {
    char *dir; // <musikordner>/playlists
    playlist *lists;
    int count;
} playlists;

void playlists_load(playlists *all, const char *music_dir);
int playlist_create(playlists *all, const char *name);
int playlist_add(playlist *list, const song *s);
int playlist_remove(playlist *list, int pos);
const char *playlist_song_name(const song *s);
void playlists_free(playlists *all);

#endif
