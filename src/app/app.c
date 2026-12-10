#include "app/app.h"

#include <ncurses.h>

#include "audio/player.h"
#include "library/playlist.h"
#include "ui/ui.h"

#define SEEK_STEP 5   // Sekunden
#define VOLUME_STEP 5 // Prozent

static const library *lib;
static playlists all;
static int shown = -1; // angezeigte Playlist, -1 = es gibt keine

static int playing_list = -1; // -1 = spielt aus der Songliste, sonst Index der Playlist
static int playing_pos = -1;  // Position in der Liste, aus der gespielt wird, -1 = nichts
static const char *message = "";

/* Songs der Liste, aus der gerade gespielt wird */
static const library *source(void) {
    return playing_list < 0 ? lib : &all.lists[playing_list].songs;
}

/* naechsten Song schon vorladen, nach dem letzten kommt nichts */
static void preload_next(void) {
    int next = playing_pos + 1;
    if (playing_pos >= 0 && next < source()->count)
        player_set_next(source()->songs[next].path);
    else
        player_clear_next();
}

/* Song an pos starten, list_index -1 = Songliste, sonst Playlist */
static void start(int list_index, int pos) {
    playing_list = list_index;
    if (player_play(source()->songs[pos].path) == 0) {
        playing_pos = pos;
        message = "";
        preload_next();
    } else {
        playing_pos = -1;
        message = "Fehler: Datei konnte nicht abgespielt werden";
    }
}

/* naechster (+1) oder vorheriger (-1) Song, am Ende wieder von vorne */
static void skip(int direction) {
    if (playing_pos < 0)
        return;
    int count = source()->count;
    start(playing_list, (playing_pos + direction + count) % count);
}

/* Meldungen vom Player verarbeiten (US-09) */
static void handle_player_event(player_event event) {
    if (event == PLAYER_EVENT_NEXT) {
        playing_pos++;
        preload_next();
    } else if (event == PLAYER_EVENT_END && playing_pos >= 0 &&
               playing_pos + 1 < source()->count) {
        // konnte nicht vorgeladen werden (z.B. andere Samplerate), also normal starten
        start(playing_list, playing_pos + 1);
    }
}

/* ausgewaehlten Song in die angezeigte Playlist kopieren */
static void add_song(int song_index) {
    if (shown < 0) {
        message = "Zuerst mit c eine Playlist anlegen";
        return;
    }
    if (playlist_add(&all.lists[shown], &lib->songs[song_index]) != 0) {
        message = "Fehler: Song konnte nicht in die Playlist kopiert werden";
        return;
    }
    message = "";
    if (playing_list == shown)
        preload_next(); // war der letzte Song, jetzt gibt es einen naechsten
}

/* Eintrag aus der angezeigten Playlist loeschen und die Abspielposition anpassen */
static void remove_entry(int pos) {
    if (playlist_remove(&all.lists[shown], pos) != 0) {
        message = "Fehler: Datei konnte nicht gelöscht werden";
        return;
    }
    message = "";
    if (playing_list != shown || playing_pos < 0)
        return;

    int count = all.lists[shown].songs.count;
    if (pos < playing_pos) {
        playing_pos--;
        preload_next();
    } else if (pos == playing_pos) {
        // laufende Datei ist weg -> mit dem nachgerueckten Song weiter
        if (count > 0) {
            start(shown, pos % count);
        } else {
            player_unload();
            playing_pos = -1;
        }
    } else {
        preload_next(); // der naechste Song kann sich geaendert haben
    }
}

/* Namen eintippen lassen und neue Playlist anlegen */
static void create_playlist(void) {
    char name[64];
    if (ui_read_text("Name der neuen Playlist (leer = abbrechen): ", name, sizeof(name)) != 0)
        return;

    int index = playlist_create(&all, name);
    if (index < 0) {
        message = "Fehler: Playlist konnte nicht angelegt werden (Name ungültig oder schon vergeben)";
        return;
    }
    shown = index;
    message = "";
}

/* Hauptschleife: Taste lesen, Player steuern, neu zeichnen */
void app_run(const library *all_songs, const char *music_dir) {
    lib = all_songs;
    playlists_load(&all, music_dir);
    if (all.count > 0)
        shown = 0;

    ui_view view = {0, 0, 0, -1, -1, NULL, ""};
    int running = 1;

    while (running) {
        handle_player_event(player_update());

        view.playing_song = playing_list < 0 ? playing_pos : -1;
        view.playing_entry = playing_list >= 0 && playing_list == shown ? playing_pos : -1;
        view.now_playing = playing_pos >= 0 ? &source()->songs[playing_pos] : NULL;
        view.message = message;
        ui_draw(lib, &all, shown, &view);

        // Auswahl der gerade aktiven Liste
        int *selected = view.focus_playlist ? &view.selected_entry : &view.selected_song;
        int count = lib->count;
        if (view.focus_playlist)
            count = shown >= 0 ? all.lists[shown].songs.count : 0;

        int key = getch();
        switch (key) {
        case KEY_UP:
            if (*selected > 0)
                (*selected)--;
            break;
        case KEY_DOWN:
            if (*selected < count - 1)
                (*selected)++;
            break;
        case '\t':
            view.focus_playlist = !view.focus_playlist;
            break;
        case '\n':
        case KEY_ENTER:
            if (count > 0)
                start(view.focus_playlist ? shown : -1, *selected);
            break;
        case 'a':
            if (!view.focus_playlist)
                add_song(view.selected_song);
            break;
        case 'd':
        case KEY_DC:
            if (view.focus_playlist && count > 0) {
                remove_entry(view.selected_entry);
                if (view.selected_entry >= count - 1 && view.selected_entry > 0)
                    view.selected_entry--;
            }
            break;
        case 'c':
            create_playlist();
            view.selected_entry = 0;
            break;
        case 'l':
            if (all.count > 0) {
                shown = (shown + 1) % all.count;
                view.selected_entry = 0;
            }
            break;
        case 'n':
            skip(1);
            break;
        case 'p':
            skip(-1);
            break;
        case ' ':
            player_toggle_pause();
            break;
        case 's':
            player_stop();
            break;
        case KEY_RIGHT:
            player_seek(SEEK_STEP);
            break;
        case KEY_LEFT:
            player_seek(-SEEK_STEP);
            break;
        case '+':
            player_set_volume(player_get_volume() + VOLUME_STEP);
            break;
        case '-':
            player_set_volume(player_get_volume() - VOLUME_STEP);
            break;
        case 'q':
            running = 0;
            break;
        }
    }

    playlists_free(&all);
}
