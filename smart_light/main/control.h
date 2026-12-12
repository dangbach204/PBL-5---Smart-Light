#pragma once
// Cac ham thay doi trang thai den. DUNG CHUNG cho web va RainMaker.
// LUU Y: goi khi DANG GIU LOCK() (xem state.h). Moi ham deu dat dirty = true.
#include <stdbool.h>
#include <stdint.h>

void ctl_power(bool on);
void ctl_brightness(int v);        // 1..120
void ctl_speed(int s);             // 1..20
int  ctl_get_speed(void);
void ctl_dir(int d);               // -1 trai, 1 phai
void ctl_sprite(int id);           // 0..11
void ctl_showimg(bool on);
void ctl_sound(int v);             // 0 tat, 1 cot nhac, 2 cau vong
void ctl_sens(int v);              // 1..10
void ctl_extra(int v);             // 0 khong, 1 to diem, 2 dong ho, 3 hieu ung, 4 chu chay
void ctl_fx(int id);               // 0..8
void ctl_fx_color(uint32_t rgb);
void ctl_clock_pos(int p);         // 0..31
void ctl_test(bool on);
void ctl_ground(bool v);
void ctl_mirror(bool v);
void ctl_flip(bool v);
void ctl_gap(bool v);
void ctl_paint_move(bool v);
void ctl_img_move(bool v);

bool ctl_text(const char *utf8);   // dat chu (bo dau) va bat che do chu; false neu rong
void ctl_text_color(uint32_t rgb);
void ctl_text_rainbow(bool v);
void ctl_text_size(int s);         // 0 tu dong, 1 thuong, 2 lon, 3 nho

uint32_t ctl_hue_to_rgb(int hue);  // 0..359 -> RGB (bao hoa, sang toi da)
int      ctl_rgb_to_hue(uint32_t rgb);

// Che do dang chay (khong tinh kiem tra):
// 0 nhan vat, 1 hieu ung, 2 cot nhac, 3 cau vong theo nhac, 4 chu chay, 5 dong ho, 6 bang mau, 7 anh
int ctl_mode(void);
