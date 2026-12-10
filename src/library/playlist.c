#include "library/playlist.h"

#include <stdlib.h>
#include <string.h>

/* Song hinten anhaengen, -1 wenn kein Speicher */
int playlist_add(playlist *list, int song) {
    int *bigger = realloc(list->songs, (list->count + 1) * sizeof(int));
    if (bigger == NULL)
        return -1;
    list->songs = bigger;
    list->songs[list->count] = song;
    list->count++;
    return 0;
}

/* Eintrag an pos entfernen, Rest rutscht nach */
void playlist_remove(playlist *list, int pos) {
    if (pos < 0 || pos >= list->count)
        return;
    memmove(&list->songs[pos], &list->songs[pos + 1], (list->count - pos - 1) * sizeof(int));
    list->count--;
}

/* Speicher freigeben */
void playlist_free(playlist *list) {
    free(list->songs);
    list->songs = NULL;
    list->count = 0;
}
