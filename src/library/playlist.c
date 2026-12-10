#include "library/playlist.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* hat der Dateiname vorne eine Nummer wie "001_"? */
static int has_number(const char *filename) {
    return isdigit((unsigned char)filename[0]) && isdigit((unsigned char)filename[1]) &&
           isdigit((unsigned char)filename[2]) && filename[3] == '_';
}

/* Dateiname ohne die Nummer vorne, fuer die Anzeige */
const char *playlist_song_name(const song *s) {
    return has_number(s->name) ? s->name + 4 : s->name;
}

/* Ordner neu einlesen, z.B. nach Hinzufuegen/Entfernen */
static void reload(playlist *list) {
    library_free(&list->songs);
    library_load(&list->songs, list->path);

    // ohne ID3 Titel steht der Dateiname als Titel drin, dann ohne Nummer
    for (int i = 0; i < list->songs.count; i++) {
        song *s = &list->songs.songs[i];
        if (has_number(s->name) && strncmp(s->tags.title, s->name, 4) == 0)
            memmove(s->tags.title, s->tags.title + 4, strlen(s->tags.title + 4) + 1);
    }
}

/* Playlist hinten ans Array anhaengen und Ordner einlesen, -1 wenn kein Speicher */
static int append(playlists *all, const char *name) {
    playlist *bigger = realloc(all->lists, (all->count + 1) * sizeof(playlist));
    if (bigger == NULL)
        return -1;
    all->lists = bigger;

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", all->dir, name);

    playlist *list = &all->lists[all->count];
    list->name = strdup(name);
    list->path = strdup(path);
    list->songs.songs = NULL;
    list->songs.count = 0;
    reload(list);

    all->count++;
    return all->count - 1;
}

/* fuer qsort, alphabetisch nach Name */
static int compare_playlists(const void *a, const void *b) {
    const playlist *pa = a;
    const playlist *pb = b;
    return strcasecmp(pa->name, pb->name);
}

/* alle Unterordner von <music_dir>/playlists laden, fehlt der Ordner gibt es einfach keine */
void playlists_load(playlists *all, const char *music_dir) {
    char dir[PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/playlists", music_dir);
    all->dir = strdup(dir);
    all->lists = NULL;
    all->count = 0;

    DIR *d = opendir(all->dir);
    if (d == NULL)
        return;

    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        if (entry->d_name[0] == '.') // ".", ".." und versteckte
            continue;

        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/%s", all->dir, entry->d_name);
        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode))
            append(all, entry->d_name);
    }
    closedir(d);

    if (all->count > 0)
        qsort(all->lists, all->count, sizeof(playlist), compare_playlists);
}

/* neuen Ordner anlegen, gibt Index der Playlist zurueck, -1 bei Fehler
   (Name ungueltig oder schon vergeben) */
int playlist_create(playlists *all, const char *name) {
    if (name[0] == '\0' || name[0] == '.' || strchr(name, '/') != NULL)
        return -1;

    mkdir(all->dir, 0755); // gibt es meistens schon, Fehler egal

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", all->dir, name);
    if (mkdir(path, 0755) != 0)
        return -1;

    return append(all, name);
}

/* Datei kopieren, -1 bei Fehler; "x" -> nichts ueberschreiben */
static int copy_file(const char *from, const char *to) {
    FILE *in = fopen(from, "rb");
    if (in == NULL)
        return -1;
    FILE *out = fopen(to, "wbx");
    if (out == NULL) {
        fclose(in);
        return -1;
    }

    char buffer[65536];
    size_t n;
    int result = 0;
    while ((n = fread(buffer, 1, sizeof(buffer), in)) > 0) {
        if (fwrite(buffer, 1, n, out) != n) {
            result = -1;
            break;
        }
    }

    fclose(in);
    if (fclose(out) != 0)
        result = -1;
    if (result != 0)
        remove(to); // halbe Kopie nicht liegen lassen
    return result;
}

/* Song hinten anhaengen: Kopie als <naechste nummer>_<name>.mp3, -1 bei Fehler */
int playlist_add(playlist *list, const song *s) {
    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%03d_%s", list->path, list->songs.count + 1,
             playlist_song_name(s));

    int result = copy_file(s->path, path);
    reload(list);
    return result;
}

/* Kopie an pos loeschen, die Nummern danach ruecken auf, -1 bei Fehler */
int playlist_remove(playlist *list, int pos) {
    if (pos < 0 || pos >= list->songs.count)
        return -1;
    if (remove(list->songs.songs[pos].path) != 0)
        return -1;

    // neu durchnummerieren, von vorne, damit nichts ueberschrieben wird
    int number = 1;
    for (int i = 0; i < list->songs.count; i++) {
        if (i == pos)
            continue;
        const song *s = &list->songs.songs[i];
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/%03d_%s", list->path, number, playlist_song_name(s));
        rename(s->path, path);
        number++;
    }

    reload(list);
    return 0;
}

/* Speicher freigeben */
void playlists_free(playlists *all) {
    for (int i = 0; i < all->count; i++) {
        free(all->lists[i].name);
        free(all->lists[i].path);
        library_free(&all->lists[i].songs);
    }
    free(all->lists);
    free(all->dir);
    all->lists = NULL;
    all->count = 0;
}
