#pragma once
#include <stddef.h>

// Chuyen chuoi UTF-8 (co dau tieng Viet) thanh chu HOA khong dau.
// Chi giu cac ky tu ' '..'Z' (font tren den). Tra ve so ky tu ghi vao out.
size_t text_normalize(const char *in, char *out, size_t out_size);
