#pragma once
#include "irfile.h"
#ifndef PULSE_DIR
#define PULSE_DIR "sdmc:/3ds/CTRPulse2/"
#endif
#define LIB_DIR PULSE_DIR "remotes/"
#define MY_FILE PULSE_DIR "MyRemote.ir"
enum { SAMSUNG, LG, MY_REMOTE, TV_LIB, AUDIO_LIB, PROJECTOR_LIB, AC_LIB, FIRST_SD, MAX_SD_FILES=512 };
enum Update { ADD_BUTTON, RENAME_BUTTON, DELETE_BUTTON, MOVE_LEFT, MOVE_RIGHT };
extern Remote remote;
extern unsigned active_bank,bank_count;
extern bool index_limited;
const char *bank_title(unsigned id);
const char *storage_init(void);
void default_label(char *name,size_t n);
const char *bank_open(unsigned id);
const char *edit_remote(enum Update op,unsigned at,const Signal *sig,unsigned *selected);
const char *export_remote(const char *name);
