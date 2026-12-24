// NON-DX SPOT FILTER (Europe): suppresses routine local / European spots in the DX spots list.
// An operating preference, NOT a change to the ARRL DXCC entity list. Checked against the DXCC list (340 entities, January 2026).
//
// MATCHING RULES:
// 1. A prefix item is a complete callsign prefix, not an arbitrary first character: the call must start with it, and
//    the item must end with a digit, or the call ends there, or a digit follows (F matches F5ABC but not FR5ABC;
//    G matches G3ABC but not GM3ABC; HB matches HB9ABC but not HB0AB). '?' in an item stands for any one letter.
// 2. Exceptions are an ALLOW-LIST: a matching callsign is always KEPT (they override both groups).
// 3. Ranges are written out as explicit prefix items (no DA-DR style ranges).
// 4. The prefix that counts is the one of the place of operation: EA/SP6ABC is Spain, SP6ABC/EA8 is the Canaries.
//    /P /M /QRP are ignored.
// 5. 'Keep unusual calls' (a menu option) additionally keeps a callsign that looks unusual: a suffix of one letter or four and more letters,
//    more than 6 characters (without /P /M /QRP and the prefix of a compound call), more than a 2-character prefix (HF100PL), the area
//    digit 0, a /MM /AM /LH /LGT mark, a word like SPECIAL / EVENT / SES / IOTA / SOTA / POTA / WWFF / DXPED in the comment of the spot,
//    or a prefix from the list 'Unusual prefixes' (mostly used for special events).
//
// What was checked / added to the first version of this file: Germany DE DM DN DO DP DQ DR and Y2 - Y9; Poland SN SR HF 3Z; Czechia OL;
// Ukraine EM EN EO; European Russia is now every R + letter / U + A - I with the area 1 - 7 (the first version listed RA RC RD RG RM RN RO RU only);
// Kaliningrad (area 2, a separate DXCC entity) is kept; Denmark OU OV OW 5P 5Q; Belgium OO - OT; Norway LC - LN; Sweden SA - SL 7S 8S; Spain ED - EH;
// Portugal CQ CR CS; Ireland EJ; Italy IA - IY; France HW HX HY TM (TK = Corsica is kept); Greece SW SX SY SZ; Romania YP YQ YR; Serbia YT;
// Bosnia T9; Switzerland HE; Turkey YM; UK 2E; the Franz Josef Land prefix is R1FJ.
//
#pragma once

// The bands as the index of the DX spots band list: 1 = 160 m, 2 = 80, 3 = 60, 4 = 40, 5 = 30, 6 = 20, 7 = 17, 8 = 15, 9 = 12, 10 = 10 m
// GROUP 1: the immediate neighbours of Poland, on 160, 80, 60, 40, 30, 20, 17, 15, 12 and 10 m
#define NONDX_G1_BANDS 0x07FEu
static const char *const NONDX_G1[] = {
    "SO", "SP", "SQ", "SN", "SR", "HF", "3Z", "DA", "DB", "DC", "DD", "DE", "DF", "DG", "DH", "DI", "DJ",
    "DK", "DL", "DM", "DN", "DO", "DP", "DQ", "DR", "Y2", "Y3", "Y4", "Y5", "Y6", "Y7", "Y8", "Y9", "OK",
    "OL", "OM", "LY", "EU", "EV", "EW", "UR", "US", "UT", "UU", "UV", "UW", "UX", "UY", "UZ", "EM", "EN",
    "EO", "R1", "R2", "R3", "R4", "R5", "R6", "R7", "R?1", "R?2", "R?3", "R?4", "R?5", "R?6", "R?7", "UA1",
    "UA2", "UA3", "UA4", "UA5", "UA6", "UA7", "UB1", "UB2", "UB3", "UB4", "UB5", "UB6", "UB7", "UC1", "UC2",
    "UC3", "UC4", "UC5", "UC6", "UC7", "UD1", "UD2", "UD3", "UD4", "UD5", "UD6", "UD7", "UE1", "UE2", "UE3",
    "UE4", "UE5", "UE6", "UE7", "UF1", "UF2", "UF3", "UF4", "UF5", "UF6", "UF7", "UG1", "UG2", "UG3", "UG4",
    "UG5", "UG6", "UG7", "UH1", "UH2", "UH3", "UH4", "UH5", "UH6", "UH7", "UI1", "UI2", "UI3", "UI4", "UI5",
    "UI6", "UI7"
};

// GROUP 2: routine European stations, on 30, 20, 17, 15, 12 and 10 m only
#define NONDX_G2_BANDS 0x07E0u
static const char *const NONDX_G2[] = {
    "OE", "ON", "OO", "OP", "OQ", "OR", "OS", "OT", "E7", "T9", "LZ", "9A", "OU", "OV", "OW", "OZ", "5P",
    "5Q", "ES", "OF", "OG", "OH", "OI", "F", "HW", "HX", "HY", "TM", "SV", "SW", "SX", "SY", "SZ", "HA",
    "HG", "TF", "EI", "EJ", "I", "IA", "IB", "IC", "ID", "IE", "IF", "IG", "IH", "II", "IJ", "IK", "IL",
    "IN", "IO", "IP", "IQ", "IT", "IU", "IV", "IW", "IX", "IY", "IZ", "YL", "LX", "Z3", "ER", "4O", "PA",
    "PB", "PC", "PD", "PE", "PF", "PG", "PH", "PI", "LA", "LB", "LC", "LD", "LE", "LF", "LG", "LH", "LI",
    "LJ", "LK", "LL", "LM", "LN", "CQ", "CR", "CS", "CT", "YO", "YP", "YQ", "YR", "YT", "YU", "S5", "EA",
    "EB", "EC", "ED", "EE", "EF", "EG", "EH", "SA", "SB", "SC", "SD", "SE", "SF", "SG", "SH", "SI", "SJ",
    "SK", "SL", "SM", "7S", "8S", "HB", "HE", "TA", "TB", "TC", "YM", "ZA", "Z6", "G", "M", "2E"
};

// EXCEPTIONS: always KEPT (an item with a slash: SV/A = a call with the /A of Mount Athos)
static const char *const NONDX_EXC[] = {
    "1A", "3A", "4U1ITU", "4U1VIC", "9H", "C3", "HB0", "HV", "T7", "ZB2", "TK", "GD", "GT", "GI", "GN", "GJ",
    "GH", "GM", "GS", "GU", "GP", "GW", "GC", "CQ1", "CQ2", "CQ3", "CQ8", "CQ9", "CR1", "CR2", "CR3", "CR8",
    "CR9", "CS3", "CS4", "CS8", "CS9", "CT3", "CT8", "CT9", "CU0", "CU1", "CU2", "CU3", "CU4", "CU5", "CU6",
    "CU7", "CU8", "CU9", "EA6", "EB6", "EC6", "ED6", "EE6", "EF6", "EG6", "EH6", "EA8", "EB8", "EC8", "ED8",
    "EE8", "EF8", "EG8", "EH8", "EA9", "EB9", "EC9", "ED9", "EE9", "EF9", "EG9", "EH9", "IM0", "IS0", "JW",
    "JX", "OH0", "OJ0", "OY", "R1FJ", "SV/A", "SV5", "J45", "SV9", "J49", "R2", "R?2", "UA2", "UB2", "UC2",
    "UD2", "UE2", "UF2", "UG2", "UH2", "UI2", "R0", "R8", "R9", "R?0", "R?8", "R?9", "UA0", "UA8", "UA9",
    "UB0", "UB8", "UB9", "UC0", "UC8", "UC9", "UD0", "UD8", "UD9", "UE0", "UE8", "UE9", "UF0", "UF8", "UF9",
    "UG0", "UG8", "UG9", "UH0", "UH8", "UH9", "UI0", "UI8", "UI9", "ES0", "ES9", "LZ0", "SP0", "SQ0", "3Z0",
    "TA0", "YO0", "EA0", "EB0", "EC0", "ED0", "EE0", "EF0", "EG0", "EH0"
};

// UNUSUAL PREFIXES (kept when 'Keep unusual calls' is on): mostly used for special events
static const char *const NONDX_UNUSUAL[] = {
    "DQ", "DR", "SN", "HF", "3Z", "II", "IQ", "TM", "OL"
};
