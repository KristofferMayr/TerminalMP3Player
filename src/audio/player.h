#ifndef PLAYER_H
#define PLAYER_H

typedef enum {
    PLAYER_STOPPED,
    PLAYER_PLAYING,
    PLAYER_PAUSED
} player_state;

// was player_update seit dem letzten Aufruf gemerkt hat
typedef enum {
    PLAYER_EVENT_NONE,
    PLAYER_EVENT_NEXT, // ohne Pause zum vorgeladenen Song gewechselt
    PLAYER_EVENT_END   // Song fertig, nichts mehr vorgeladen
} player_event;

int player_init(void);
void player_close(void);

int player_play(const char *path);
void player_unload(void);
void player_toggle_pause(void);
void player_stop(void);
player_event player_update(void);
int player_set_next(const char *path);
void player_clear_next(void);
void player_seek(double seconds);
void player_set_volume(int new_volume);

player_state player_get_state(void);
int player_get_volume(void);
double player_get_position(void);
double player_get_duration(void);

#endif
