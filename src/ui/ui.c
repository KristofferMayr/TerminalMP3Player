#include "ui/ui.h"

#include <locale.h>
#include <ncurses.h>
#include <stdio.h>
#include <string.h>

// fuers Scrollen, eins pro Liste
static int songs_first = 0;
static int playlist_first = 0;

#define MESSAGE_LINE (LINES - 9) // Zeile fuer Meldungen und Eingaben

/* ncurses einrichten */
void ui_init(void) {
    setlocale(LC_ALL, "");
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    timeout(100); // getch wartet max. 100 ms
}

/* Terminal wieder normal */
void ui_close(void) {
    endwin();
}

/* Text fuer die Statuszeile */
static const char *state_text(player_state state) {
    switch (state) {
    case PLAYER_PLAYING:
        return "Wiedergabe";
    case PLAYER_PAUSED:
        return "Pausiert";
    default:
        return "Gestoppt";
    }
}

/* Sekunden als mm:ss */
static void format_time(char *buf, size_t size, double seconds) {
    int s = (int)seconds;
    snprintf(buf, size, "%02d:%02d", s / 60, s % 60);
}

/* Zeile "Label  Wert", Wert wird auf die Breite gekuerzt */
static void draw_field(int y, const char *label, const char *value) {
    mvaddstr(y, 1, label);
    int space = COLS - getcurx(stdscr) - 1;
    if (space > 0)
        addnstr(value[0] != '\0' ? value : "-", space);
}

/* z.B. 01:23 [#######-------] -02:10 */
static void draw_progress(int y) {
    double pos = player_get_position();
    double len = player_get_duration();

    char pos_text[16];
    char rest_text[16];
    format_time(pos_text, sizeof(pos_text), pos);
    format_time(rest_text, sizeof(rest_text), len - pos);

    int width = COLS - 18; // Rest geht fuer die Zeiten drauf
    if (width < 1)
        return;
    int filled = len > 0 ? (int)(width * pos / len) : 0;

    mvprintw(y, 1, "%s [", pos_text);
    for (int i = 0; i < width; i++)
        addch(i < filled ? '#' : '-');
    printw("] -%s", rest_text);
}

/* erste sichtbare Zeile so verschieben, dass die Auswahl im Bild bleibt */
static void keep_visible(int *first, int selected, int height) {
    if (selected < *first)
        *first = selected;
    if (selected >= *first + height)
        *first = selected - height + 1;
    if (*first < 0)
        *first = 0;
}

/* linke Spalte: alle Songs */
static void draw_songs(const library *lib, const ui_view *view, int top, int height, int width) {
    keep_visible(&songs_first, view->selected_song, height);

    for (int row = 0; row < height; row++) {
        int i = songs_first + row;
        if (i >= lib->count)
            break;

        int highlight = !view->focus_playlist && i == view->selected_song;
        if (highlight)
            attron(A_REVERSE);
        mvaddstr(top + row, 1, i == view->playing_song ? "> " : "  ");
        addnstr(lib->songs[i].name, width - 2);
        if (highlight)
            attroff(A_REVERSE);
    }
}

/* rechte Spalte: angezeigte Playlist in ihrer Reihenfolge, nummeriert */
static void draw_playlist(const playlists *all, int shown, const ui_view *view, int top, int height,
                          int left, int width) {
    if (shown < 0) {
        mvaddnstr(top, left, "  (keine, mit c anlegen)", width);
        return;
    }
    const library *songs = &all->lists[shown].songs;
    if (songs->count == 0) {
        mvaddnstr(top, left, "  (leer, mit a hinzufügen)", width);
        return;
    }

    keep_visible(&playlist_first, view->selected_entry, height);

    for (int row = 0; row < height; row++) {
        int i = playlist_first + row;
        if (i >= songs->count)
            break;

        char number[16];
        snprintf(number, sizeof(number), "%s%d. ", i == view->playing_entry ? "> " : "  ", i + 1);

        int highlight = view->focus_playlist && i == view->selected_entry;
        if (highlight)
            attron(A_REVERSE);
        mvaddstr(top + row, left, number);
        int space = width - (int)strlen(number);
        if (space > 0)
            addnstr(playlist_song_name(&songs->songs[i]), space);
        if (highlight)
            attroff(A_REVERSE);
    }
}

/* Songliste, Playlist, aktueller Song, Status und Tastenhilfe zeichnen */
void ui_draw(const library *lib, const playlists *all, int shown, const ui_view *view) {
    erase();

    mvaddstr(0, 1, "TerminalMP3Player");

    // zwei Spalten, die aktive Ueberschrift fett
    int middle = COLS / 2;
    int list_top = 2;
    int list_height = LINES - 11;
    if (list_height < 1)
        list_height = 1;

    if (!view->focus_playlist)
        attron(A_BOLD);
    mvprintw(1, 1, "Songs (%d)", lib->count);
    attroff(A_BOLD);

    if (view->focus_playlist)
        attron(A_BOLD);
    if (shown >= 0)
        mvprintw(1, middle + 1, "Playlist %d/%d: %s (%d)", shown + 1, all->count,
                 all->lists[shown].name, all->lists[shown].songs.count);
    else
        mvaddstr(1, middle + 1, "Playlist");
    attroff(A_BOLD);

    draw_songs(lib, view, list_top, list_height, middle - 2);
    draw_playlist(all, shown, view, list_top, list_height, middle + 1, COLS - middle - 2);

    if (view->message[0] != '\0')
        mvaddnstr(MESSAGE_LINE, 1, view->message, COLS - 2);

    if (view->now_playing != NULL) {
        const id3_tags *tags = &view->now_playing->tags;
        draw_field(LINES - 8, "Titel:     ", tags->title);
        draw_field(LINES - 7, "Künstler:  ", tags->artist);
        draw_field(LINES - 6, "Album:     ", tags->album);
    }
    draw_progress(LINES - 5);

    mvprintw(LINES - 4, 1, "Status: %-10s  Lautstärke: %d%%", state_text(player_get_state()),
             player_get_volume());

    mvaddstr(LINES - 3, 1, "Enter Abspielen | Space Pause | s Stopp | n/p Nächster/Vorheriger | ←→ Spulen");
    mvaddstr(LINES - 2, 1, "+- Lautstärke | Tab Songs/Playlist | q Ende");
    mvaddstr(LINES - 1, 1, "a Hinzufügen | d Entfernen | c Neue Playlist | l Playlist wechseln");

    refresh();
}

/* Text in der Meldungszeile eintippen lassen, -1 wenn leer (= abgebrochen) */
int ui_read_text(const char *prompt, char *buf, int size) {
    move(MESSAGE_LINE, 0);
    clrtoeol();
    mvaddstr(MESSAGE_LINE, 1, prompt);

    // waehrend der Eingabe normal tippen und ohne Timeout warten
    echo();
    curs_set(1);
    timeout(-1);
    getnstr(buf, size - 1);
    noecho();
    curs_set(0);
    timeout(100);

    return buf[0] != '\0' ? 0 : -1;
}
