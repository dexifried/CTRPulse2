#pragma once
#include "fire.h"
/* The wire client only exposes remote actions. It has no shell text input. */
void adb_begin(uint64_t now);
void adb_reset(void);
void adb_fail(const char *reason);
size_t adb_outgoing(const uint8_t **bytes);
void adb_sent(size_t n);
uint8_t *adb_incoming(size_t *n);
void adb_received(size_t n,uint64_t now);
void adb_advance(uint64_t now);
