#pragma once
#include "codec.h"
enum { MAX_ENTRIES=2048, MAX_FILE=1024*1024, MAX_ROW=8900 };
#define IR_HEADER "Filetype: IR signals file\nVersion: 1\n"
typedef struct {
    uint32_t start, end;
    char label[LABEL_BYTES];
} Entry;
typedef struct {
    const char *data;
    uint32_t bytes, count;
    bool library;
    Entry entries[MAX_ENTRIES];
} Remote;
const char *ir_index(Remote *doc,const char *data,size_t size);
const char *ir_get(const Remote *doc,unsigned index,Signal *sig);
size_t ir_format(const Signal *sig,char *buf,size_t size);
bool ir_power(const Signal *sig);
