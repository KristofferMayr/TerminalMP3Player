#include "app/app.h"

#include <ncurses.h>

#include "audio/player.h"
#include "library/playlist.h"
#include "ui/ui.h"

#define SEEK_STEP 5   // Sekunden
#define VOLUME_STEP 5 // Prozent

static const library *lib;
static playlist list = {NULL, 0};

static int from_playlist = 0; // spielt gerade aus der Playlist?
static int playing_pos = -1;  // Position in der Liste, aus der gespielt wird, -1 = nichts
static const char *message = "";

/* Laenge der Liste, aus der gerade gespielt wird */
static int play_list_count(void) {
    return from_playlist ? list.count : lib->count;
}

/* Bibliotheks-Index vom Song an pos in der aktuellen Liste */
static int song_at(int pos) {
    return from_playlist ? list.songs[pos] : pos;
}

/* naechsten Song schon vorladen, nach dem letzten kommt nichts */
static void preload_next(void) {
    int next = playing_pos + 1;
    if (playing_pos >= 0 && next < play_list_count())
        player_set_next(lib->songs[song_at(next)].path);
    else
        player_clear_next();
}

/* Song an pos aus Songliste oder Playlist starten */
static void start(int use_playlist, int pos) {
    from_playlist = use_playlist;
    if (player_play(lib->songs[song_at(pos)].path) == 0) {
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
    int count = play_list_count();
    start(from_playlist, (playing_pos + direction + count) % count);
}

/* Meldungen vom Player verarbeiten (US-09) */
static void handle_player_event(player_event event) {
    if (event == PLAYER_EVENT_NEXT) {
        playing_pos++;
        preload_next();
    } else if (event == PLAYER_EVENT_END && playing_pos >= 0 &&
               playing_pos + 1 < play_list_count()) {
        // konnte nicht vorgeladen werden (z.B. andere Samplerate), also normal starten
        start(from_playlist, playing_pos + 1);
    }
}

/* Playlist-Eintrag entfernen und die Abspielposition anpassen */
static void remove_entry(int pos) {
    if (from_playlist && playing_pos >= 0) {
        if (pos < playing_pos) {
            playing_pos--;
        } else if (pos == playing_pos) {
            // Song spielt fertig, danach geht es in der Songliste weiter
            from_playlist = 0;
            playing_pos = list.songs[pos];
        }
    }
    playlist_remove(&list, pos);
    preload_next(); // der naechste Song kann sich geaendert haben
}

/* Hauptschleife: Taste lesen, Player steuern, neu zeichnen */
void app_run(const library *all_songs) {
    lib = all_songs;
    ui_view view = {0, 0, 0, -1, -1, ""};
    int running = 1;

    while (running) {
        handle_player_event(player_update());

        view.playing_song = playing_pos >= 0 ? song_at(playing_pos) : -1;
        view.playing_entry = from_playlist ? playing_pos : -1;
        view.message = message;
        ui_draw(lib, &list, &view);

        // Auswahl der gerade aktiven Liste
        int *selected = view.focus_playlist ? &view.selected_entry : &view.selected_song;
        int count = view.focus_playlist ? list.count : lib->count;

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
                start(view.focus_playlist, *selected);
            break;
        case 'a':
            if (!view.focus_playlist) {
                playlist_add(&list, view.selected_song);
                if (from_playlist)
                    preload_next();
            }
            break;
        case 'd':
        case KEY_DC:
            if (view.focus_playlist && list.count > 0) {
                remove_entry(view.selected_entry);
                if (view.selected_entry >= list.count && view.selected_entry > 0)
                    view.selected_entry--;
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

    playlist_free(&list);
}
