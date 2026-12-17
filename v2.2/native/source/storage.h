#pragma once
#include "irfile.h"
#ifndef PULSE_DIR
#define PULSE_DIR "sdmc:/3ds/CTRPulse22/"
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

/* Auxiliary remote data. Never replace the active bank while assigning a key. */
const Remote *link_source(unsigned source);
const char *link_load(unsigned slot,Signal *out);
const char *link_save(unsigned slot,const Signal *sig);
const char *route_save(unsigned bank,unsigned app,const char *route);
void route_read(unsigned bank,unsigned app,char *text,size_t n);
