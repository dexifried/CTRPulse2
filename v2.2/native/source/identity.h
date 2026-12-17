#pragma once
#include <stdbool.h>
#include <stdint.h>
/* The pairing key belongs to this app. A single worker owns initialization. */
const char *identity_open(void);
void identity_close(void);
void identity_cancel(bool stop);
bool identity_sign(const uint8_t challenge[20],uint8_t signature[256]);
const char *identity_public(void);
const char *identity_fingerprint(void);
