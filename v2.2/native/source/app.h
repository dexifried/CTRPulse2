#pragma once
#include "hardware.h"
#include "learn.h"
#include "storage.h"
#include "view.h"

enum Page { PAD, BANKS, FUNCTIONS, TOOLS, RX, STATS, DELETE_KEY, TV_PAD, TV_APPS, TV_TRAIN, TV_REPLAY, FIRE_SETUP, FIRE_PAD, FIRE_LINK, FIRE_PICK };
enum TvKey {
    TV_MENU, TV_UP, TV_HOME, TV_LEFT, TV_OK, TV_RIGHT, TV_BACK, TV_DOWN, TV_EXIT,
    TV_VOLDN, TV_MUTE, TV_VOLUP, TV_INPUT, TV_INFO, TV_YOUTUBE, TV_NETFLIX, TV_PRIME, TV_DISNEY, TV_COUNT
};
extern const char *const tv_labels[TV_COUNT];
extern unsigned tv_rows[TV_COUNT];
bool tv_index(void);
enum Tool {
    SAVE_KEY, LEARN_KEY, FRAME_OPTION, HOLD_OPTION, TRIM_OPTION, SHOW_STATS, TEST_KEY,
    PICK_FUNCTION, RENAME_KEY, MOVE_BACK, MOVE_FORWARD, EXPORT_KEYS, REMOVE_KEY
};
typedef struct {
    unsigned item,n;
} Group;
typedef struct {
    enum Page page;
    enum Engine mode;
    unsigned focus,total,menu,frames,trim,groups,group;
    bool hold;
    InputMode rx_mode;
    bool waiting,probe,marker,pressed;
    unsigned stage,misses;
    uint32_t tx_index;
    enum Tone tone;
    const char *problem;
    char note[86],hint[98],last_name[54];
    bool tv_available;
    unsigned tv_key,tv_return;
    uint32_t tv_held;
} State;

extern State ui;
extern View screen;
extern Signal current,learned;
extern Wave wave;
extern Report last;
extern const char *const engines[];
extern Group groups[];
extern unsigned rows[MAX_ENTRIES];

void app_init(void);
void app_select(unsigned key);
const char *app_bank(unsigned bank);
void app_prepare(void);
void app_present(void);
void app_input(uint32_t down,uint32_t held,int touch);
void app_stop_hold(void);
void app_message(enum Tone t,const char *message,const char *hint);
void app_page(enum Page p,unsigned index);
bool app_tv_pulse(unsigned key);
void smart_setup(void);
void smart_apps(void);
bool smart_input(uint32_t down,uint32_t held,int hit);
void smart_present(View *v);
bool smart_pump(void);
void smart_suspend(void);
void smart_exit(void);
void refresh_now(void);
bool keyboard(char *name,size_t capacity,const char *title);
void log_action(bool receive,const char *status);
unsigned menu_count(void);
enum Tool tool_at(unsigned i);
const char *display_name(const char *label);
bool needs_power(void);
