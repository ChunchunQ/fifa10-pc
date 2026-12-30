// Made by tools/py/make_button_table.py: the boxes of the letters in FIFA 10's button pictures. No picture data.
#pragma once
enum Shape : uint8_t { Face, Text, Stick, Guide };
struct Picture { uint16_t width, height; uint64_t hash; const char* key; const char* ps; Shape shape; int16_t x0, y0, x1, y1; };
constexpr Picture kPictures[] = {
    { 32, 32, 0x7BCB49B43A4D0C02ull, "a", "cross", Face, 1, 1, 20, 20 },   // a
    { 32, 32, 0xCF22645012C4A639ull, "b", "circle", Face, 1, 1, 20, 20 },   // b
    { 32, 32, 0x1D00B2125400364Dull, "guide", "house", Guide, 2, 2, 27, 27 },   // hud
    { 44, 32, 0x8181BC6C5A006183ull, "lstick_press", "L3", Text, 13, 8, 30, 22 },   // l3
    { 44, 32, 0x677E7F710E2CBDB4ull, "lstick_press", "L3", Text, 12, 3, 29, 16 },   // las
    { 52, 52, 0x02F0A1ECBD832B09ull, "ls", "L", Stick, 17, 19, 34, 32 },   // las_all
    { 32, 44, 0x1CAB28E96DF779DDull, "ls", "L", Stick, 8, 10, 25, 23 },   // las_d
    { 44, 32, 0x78D0E6EB6367ADCDull, "ls", "L", Stick, 17, 9, 34, 22 },   // las_l
    { 52, 32, 0xBF2757AE6156EFD5ull, "ls", "L", Stick, 17, 10, 34, 23 },   // las_lr
    { 32, 32, 0xAF65112777617B25ull, "ls", "L", Stick, 8, 10, 25, 23 },   // las_none
    { 44, 32, 0x97B417CA37A46F5Cull, "ls", "L", Stick, 7, 9, 24, 22 },   // las_r
    { 32, 44, 0xAF0A603E45A721BCull, "ls", "L", Stick, 8, 19, 25, 32 },   // las_u
    { 32, 52, 0x35E7746DBB0D30A6ull, "ls", "L", Stick, 7, 19, 24, 32 },   // las_ud
    { 36, 32, 0x67B48F8A182BDF89ull, "left_shoulder", "L1", Text, 11, 5, 28, 18 },   // lb
    { 36, 32, 0xB6BC370D42DD102Aull, "right_shoulder", "R1", Text, 5, 5, 24, 18 },   // lbrb5
    { 32, 32, 0xC3553C2DEC71A291ull, "left_trigger", "L2", Text, 10, 8, 25, 20 },   // lt
    { 32, 32, 0x70D7A905E96F7AE0ull, "right_trigger", "R2", Text, 6, 8, 22, 20 },   // ltrt5
    { 44, 32, 0x541BBB5D47FC54AAull, "rstick_press", "R3", Text, 12, 9, 31, 22 },   // r3
    { 44, 32, 0x04C87E7A42D61777ull, "rstick_press", "R3", Text, 11, 3, 30, 16 },   // ras
    { 52, 52, 0xB3F4C4220B1E06B8ull, "rs", "R", Stick, 16, 19, 35, 32 },   // ras_all
    { 32, 44, 0x7B38B227F3C13275ull, "rs", "R", Stick, 7, 10, 26, 23 },   // ras_d
    { 44, 32, 0x97878C89B07DCEA0ull, "rs", "R", Stick, 16, 9, 35, 22 },   // ras_l
    { 52, 32, 0x331E9C99F40A6445ull, "rs", "R", Stick, 16, 10, 35, 23 },   // ras_lr
    { 32, 32, 0x0ECB091E98471EA7ull, "rs", "R", Stick, 7, 9, 26, 22 },   // ras_none
    { 44, 32, 0x83E95870543EEF86ull, "rs", "R", Stick, 6, 9, 25, 22 },   // ras_r
    { 32, 44, 0x7AEA15EE3245D6CCull, "rs", "R", Stick, 7, 19, 26, 32 },   // ras_u
    { 32, 52, 0xD0CDECA5C8E52F94ull, "rs", "R", Stick, 6, 19, 25, 32 },   // ras_ud
    { 32, 32, 0x2A10EA9AEE578DFBull, "back", "share", Text, 9, 7, 17, 16 },   // select
    { 32, 32, 0xC05B55E86374B50Full, "start", "options", Text, 9, 6, 19, 16 },   // start
    { 32, 32, 0x87E1F0E75022C749ull, "x", "square", Face, 1, 1, 20, 20 },   // x
    { 32, 32, 0xD0F94823077B9F60ull, "y", "triangle", Face, 1, 1, 20, 20 },   // y
};
