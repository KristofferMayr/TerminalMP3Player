#ifndef PLAYLIST_H
#define PLAYLIST_H

typedef struct {
    int *songs; // Indizes in die Bibliothek, gleicher Song darf mehrmals drin sein
    int count;
} playlist;

int playlist_add(playlist *list, int song);
void playlist_remove(playlist *list, int pos);
void playlist_free(playlist *list);

#endif
