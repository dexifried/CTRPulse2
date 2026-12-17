#pragma once
_Noreturn void codec_abort(void);
#define furi_check(x, ...) do { if (!(x)) codec_abort(); } while (0)
#define furi_assert furi_check
#define furi_crash(...) codec_abort()
