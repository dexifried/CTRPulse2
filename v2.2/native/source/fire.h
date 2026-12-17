#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum FireKey {
    FK_MENU,FK_UP,FK_HOME,FK_LEFT,FK_OK,FK_RIGHT,FK_BACK,FK_DOWN,FK_PLAY,
    FK_REW,FK_FWD,FK_YOUTUBE,FK_NETFLIX,FK_PRIME,FK_DISNEY,FK_COUNT
};
enum FireStage { FIRE_OFF, FIRE_KEYGEN, FIRE_DIAL, FIRE_AUTH, FIRE_APPROVE, FIRE_ON, FIRE_ERROR };
typedef struct {
    enum FireStage stage;
    char address[24],device[48],status[74];
    unsigned changed,queued;
    bool problem,active;
} Fire;
extern Fire fire;
extern const char *const fire_labels[FK_COUNT];
bool fire_address(const char *s,uint32_t *host,uint16_t *port);
void fire_load(void);
void fire_start(void);
void fire_stop(void);
void fire_pump(void);
bool fire_press(unsigned key);
const char *identity_fingerprint(void);
