// NON-DX SPOT FILTER: hides routine local / European stations in the DX spots list.
// The same lists are in SpaceClock_Android/assets/nondx_stations.txt - keep both identical.
//
// A prefix matches only as a whole: F matches F5ABC but not FR5ABC, G matches G3ABC but not GM3ABC.
// '?' stands for any one letter. For a compound call (EA/SP6ABC) the prefix of the place of operation counts; /P /M /QRP are ignored.

#pragma once

// Band numbers as in the DX spots band list: 1 = 160 m, 2 = 80, 3 = 60, 4 = 40, 5 = 30, 6 = 20, 7 = 17, 8 = 15, 9 = 12, 10 = 10 m

// THESE PREFIXES WILL BE EXCLUDED (routine local and European stations):
// ON THESE BANDS: 80, 60, 40, 30, 20, 17, 15, 12, 10 m
#define NONDX_BANDS 0x07FCu
static const char *const NONDX_PREFIXES[] = {
    "SO", "SN", "SP", "SQ", "HF", "3Z", "DA", "DB", "DC", "DD", "DF", "DG", "DH", "DI", "DJ", "DK", "DL", "DM", "DN",
    "DO", "DQ", "DR", "Y2", "Y3", "Y4", "Y5", "Y6", "Y7", "Y8", "Y9", "OK", "OL", "OM", "LY", "EU", "EV", "EW", "UR",
    "US", "UT", "UU", "UV", "UW", "UX", "UY", "UZ", "EM", "EN", "EO", "R1", "R2", "R3", "R4", "R5", "R6", "R7",
    "R?1", "R?2", "R?3", "R?4", "R?5", "R?6", "R?7", "UA1", "UA2", "UA3", "UA4", "UA5", "UA6", "UA7", "UB1", "UB2",
    "UB3", "UB4", "UB5", "UB6", "UB7", "UC1", "UC2", "UC3", "UC4", "UC5", "UC6", "UC7", "UD1", "UD2", "UD3", "UD4",
    "UD5", "UD6", "UD7", "UE1", "UE2", "UE3", "UE4", "UE5", "UE6", "UE7", "UF1", "UF2", "UF3", "UF4", "UF5", "UF6",
    "UF7", "UG1", "UG2", "UG3", "UG4", "UG5", "UG6", "UG7", "UH1", "UH2", "UH3", "UH4", "UH5", "UH6", "UH7", "UI1",
    "UI2", "UI3", "UI4", "UI5", "UI6", "UI7", "OE", "ON", "OO", "OP", "OQ", "OR", "OS", "OT", "E7", "T9", "LZ", "9A",
    "OU", "OV", "OW", "OZ", "5P", "5Q", "ES", "OF", "OG", "OH", "OI", "F", "HW", "HX", "HY", "SV", "SW", "HA", "HG",
    "TF", "EI", "EJ", "I", "IA", "IB", "IC", "ID", "IE", "IF", "IG", "IH", "II", "IJ", "IK", "IL", "IN", "IO", "IP",
    "IQ", "IT", "IU", "IV", "IW", "IX", "IZ", "YL", "LX", "Z3", "ER", "4O", "PA", "PB", "PC", "PD", "PE", "PF", "PG",
    "PH", "PI", "LA", "LB", "LC", "LD", "LE", "LF", "LG", "LH", "LI", "LJ", "LK", "LL", "LM", "LN", "CQ", "CR", "CS",
    "CT", "YO", "YT", "YU", "S5", "EA", "EB", "EC", "EG", "EH", "SA", "SB", "SC", "SD", "SE", "SF", "SG", "SH", "SI",
    "SJ", "SK", "SL", "SM", "7S", "8S", "HB", "HE", "TA", "TB", "ZA", "G", "M", "2E", "GM", "GW"
};

// BUT THESE CALLS ARE NOT LOCAL (islands, Asiatic Russia, Kaliningrad ...; SV/A = a call with /A, Mount Athos):
static const char *const NONDX_EXC[] = {
    "1A", "3A", "4U1ITU", "4U1VIC", "9H", "C3", "HB0", "HV", "T7", "ZB2", "TK", "GD", "GT", "GI", "GN", "GJ", "GH",
    "GS", "GU", "GP", "GC", "CQ1", "CQ2", "CQ3", "CQ8", "CQ9", "CR1", "CR2", "CR3", "CR8", "CR9", "CS3", "CS4",
    "CS8", "CS9", "CT3", "CT8", "CT9", "CU0", "CU1", "CU2", "CU3", "CU4", "CU5", "CU6", "CU7", "CU8", "CU9", "EA6",
    "EB6", "EC6", "EG6", "EH6", "EA8", "EB8", "EC8", "EG8", "EH8", "EA9", "EB9", "EC9", "ED9", "EE9", "EF9", "EG9",
    "EH9", "IM0", "IS0", "JW", "JX", "OH0", "OJ0", "OY", "R1FJ", "SV/A", "SV5", "J45", "SV9", "J49", "R2", "R?2",
    "UA2", "UB2", "UC2", "UD2", "UE2", "UF2", "UG2", "UH2", "UI2", "R0", "R8", "R9", "R?0", "R?8", "R?9", "UA0",
    "UA8", "UA9", "UB0", "UB8", "UB9", "UC0", "UC8", "UC9", "UD0", "UD8", "UD9", "UE0", "UE8", "UE9", "UF0", "UF8",
    "UF9", "UG0", "UG8", "UG9", "UH0", "UH8", "UH9", "UI0", "UI8", "UI9", "ED0", "EE0", "EF0"
};

// A CALL OF THESE PREFIXES IS A SPECIAL-EVENT CALL (any country; for a local call the area digit 0, a suffix of 4 and more letters
// and more than one digit after the prefix also make a call special):
static const char *const NONDX_SPECIAL[] = {
    "DQ", "DR", "II", "IQ", "TM", "OL", "GB", "ES9", "TC"
};

// A CALL OF THESE PREFIXES IS AN UNUSUAL CALL (rare European prefixes, organisations such as ITU, UN, WMO):
static const char *const NONDX_UNUSUAL[] = {
    "SR", "DE", "DP", "SX", "SY", "SZ", "J4", "YP", "YQ", "YR", "ED", "EE", "EF", "YM", "GX", "MX", "Z6", "4U1ITU",
    "4U1UN", "4U1VIC", "C7", "1A"
};

// A LOCAL CALL WITH THE AREA DIGIT 0 AFTER THESE PREFIXES IS AN ORDINARY STATION, NOT A SPECIAL EVENT CALL:
static const char *const NONDX_ZERO_OK[] = {
    "I", "IK", "IZ", "IW", "IU", "IN", "SM", "SA", "SK", "SL", "SH", "PA", "PD", "PE", "PH", "PI", "F", "SP", "SQ"
};

// A CALL OF THESE PREFIXES IS FROM A RARE PLACE (islands, remote territories, rare countries): shown as a DX expedition.
// A mask matches the start of the call: a letter or digit as it is, # = a digit, ? = a letter, @ = any letter or digit, [A-C0] = one of the listed characters.
static const char *const NONDX_DXPED[] = {
    "P5", "3Y", "KP1", "FT#W", "FT#X", "FT#Z", "FT#E", "FT#G", "FT#T", "FT#J", "FT#Y", "BS7", "VP8", "VK0", "VK9",
    "9M0", "1S", "DX0", "3D2", "T3#", "H40", "KH1", "KH3", "KH4", "KH5", "KH7K", "KH9", "KP5", "TX", "FW", "E6",
    "ZK1", "ZK2", "ZK3", "ZL7", "ZL8", "ZL9", "CE0X", "CE0Y", "CE0Z", "XF4", "YV0", "JD1", "JW", "JX", "OJ0", "ZD7",
    "ZD8", "ZD9", "ZS8", "3B6", "3B7", "3B9", "VQ9", "S0", "E3", "T5", "Z8", "7O", "YK", "T6", "5A", "TT", "9U",
    "D6", "A5", "XW", "T2", "C2", "V7", "V6", "T8", "VP6", "TI9", "3C0", "HK0", "PY0", "VU4", "VU7", "CY0", "CY9",
    "CE9", "IA0", "DT8"
};

// A CALL THAT STARTS LIKE THESE MASKS HAS A PREFIX THAT IS NOT ISSUED (typing error, experimental call): shown as an unusual call (from the DX Atlas prefix list).
static const char *const NONDX_UNASSIGNED[] = {
    "##", "0@", "1[C-Z]", "4N", "Q?", "[OX]#", "[ACDLPV][01]", "E[0189]", "H[015]", "[JT][019]", "Z[014579]",
    "Y[01Z]", "S[14]"
};
