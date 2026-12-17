#pragma once
#include "hardware.h"
#include "learn.h"
#include "storage.h"
#include "view.h"

enum Page { PAD, BANKS, FUNCTIONS, TOOLS, RX, STATS, DELETE_KEY };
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
void refresh_now(void);
bool keyboard(char *name,size_t capacity,const char *title);
void log_action(bool receive,const char *status);
unsigned menu_count(void);
enum Tool tool_at(unsigned i);
const char *display_name(const char *label);
bool needs_power(void);
