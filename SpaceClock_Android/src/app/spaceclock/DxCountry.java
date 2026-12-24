package app.spaceclock;

/** The country of a callsign: the longest matching prefix of a short table (main DXCC entities only, approximate). */
final class DxCountry {
    private static final String[][] T = {
        {"2D","Isle of Man"},{"2E","England"},{"2I","N. Ireland"},{"2J","Jersey"},{"2M","Scotland"},{"2U","Guernsey"},
        {"2W","Wales"},{"3A","Monaco"},{"3B8","Mauritius"},{"3D2","Fiji"},{"3DA","Eswatini"},{"3E","Panama"},
        {"3F","Panama"},{"3G","Chile"},{"3H","China"},{"3I","China"},{"3J","China"},{"3K","China"},{"3L","China"},
        {"3M","China"},{"3N","China"},{"3O","China"},{"3P","China"},{"3Q","China"},{"3R","China"},{"3S","China"},
        {"3T","China"},{"3U","China"},{"3V","Tunisia"},{"3W","Vietnam"},{"3X","Guinea"},{"3Y","Norway"},{"3Z","Poland"},
        {"4A","Mexico"},{"4B","Mexico"},{"4C","Mexico"},{"4D","Philippines"},{"4E","Philippines"},{"4F","Philippines"},
        {"4G","Philippines"},{"4H","Philippines"},{"4I","Philippines"},{"4J","Azerbaijan"},{"4K","Azerbaijan"},
        {"4L","Georgia"},{"4M","Venezuela"},{"4O","Montenegro"},{"4R","Sri Lanka"},{"4S","Sri Lanka"},{"4T","Peru"},
        {"4V","Haiti"},{"4X","Israel"},{"4Z","Israel"},{"5A","Libya"},{"5B","Cyprus"},{"5C","Morocco"},{"5D","Morocco"},
        {"5E","Morocco"},{"5F","Morocco"},{"5G","Morocco"},{"5H","Tanzania"},{"5I","Tanzania"},{"5J","Colombia"},
        {"5K","Colombia"},{"5L","Liberia"},{"5M","Liberia"},{"5N","Nigeria"},{"5O","Nigeria"},{"5P","Denmark"},
        {"5Q","Denmark"},{"5R","Madagascar"},{"5S","Madagascar"},{"5T","Mauritania"},{"5U","Niger"},{"5V","Togo"},
        {"5W","Samoa"},{"5X","Uganda"},{"5Y","Kenya"},{"5Z","Kenya"},{"6A","Egypt"},{"6B","Egypt"},{"6C","Syria"},
        {"6D","Mexico"},{"6E","Mexico"},{"6F","Mexico"},{"6G","Mexico"},{"6H","Mexico"},{"6I","Mexico"},{"6J","Mexico"},
        {"6K","S. Korea"},{"6L","S. Korea"},{"6M","S. Korea"},{"6N","S. Korea"},{"6O","Somalia"},{"6P","Pakistan"},
        {"6Q","Pakistan"},{"6R","Pakistan"},{"6S","Pakistan"},{"6T","Sudan"},{"6U","Sudan"},{"6V","Senegal"},
        {"6W","Senegal"},{"6Y","Jamaica"},{"7A","Indonesia"},{"7B","Indonesia"},{"7C","Indonesia"},{"7D","Indonesia"},
        {"7E","Indonesia"},{"7F","Indonesia"},{"7G","Indonesia"},{"7H","Indonesia"},{"7I","Indonesia"},{"7J","Japan"},
        {"7K","Japan"},{"7L","Japan"},{"7M","Japan"},{"7N","Japan"},{"7O","Yemen"},{"7P","Lesotho"},{"7Q","Malawi"},
        {"7S","Sweden"},{"7T","Algeria"},{"7U","Algeria"},{"7V","Algeria"},{"7W","Algeria"},{"7X","Algeria"},
        {"7Y","Algeria"},{"7Z","Saudi Arabia"},{"8A","Indonesia"},{"8B","Indonesia"},{"8C","Indonesia"},{"8D","Indonesia"},
        {"8E","Indonesia"},{"8F","Indonesia"},{"8G","Indonesia"},{"8H","Indonesia"},{"8I","Indonesia"},{"8J","Japan"},
        {"8J1","Antarctica"},{"8K","Japan"},{"8L","Japan"},{"8M","Japan"},{"8N","Japan"},{"8P","Barbados"},
        {"8Q","Maldives"},{"8R","Guyana"},{"8S","Sweden"},{"8T","India"},{"8U","India"},{"8V","India"},{"8W","India"},
        {"8X","India"},{"8Y","India"},{"8Z","Saudi Arabia"},{"9A","Croatia"},{"9E","Ethiopia"},{"9F","Ethiopia"},
        {"9G","Ghana"},{"9H","Malta"},{"9I","Zambia"},{"9J","Zambia"},{"9K","Kuwait"},{"9L","Sierra Leone"},
        {"9M","Malaysia"},{"9N","Nepal"},{"9Q","DR Congo"},{"9R","DR Congo"},{"9S","DR Congo"},{"9T","DR Congo"},
        {"9U","Burundi"},{"9V","Singapore"},{"9W","Malaysia"},{"9X","Rwanda"},{"9Y","Trinidad & Tob."},
        {"9Z","Trinidad & Tob."},{"A2","Botswana"},{"A3","Tonga"},{"A4","Oman"},{"A5","Bhutan"},{"A6","UAE"},{"A7","Qatar"},
        {"A8","Liberia"},{"A9","Bahrain"},{"AA","United States"},{"AB","United States"},{"AC","United States"},
        {"AD","United States"},{"AE","United States"},{"AF","United States"},{"AG","United States"},{"AH2","Guam"},
        {"AH6","Hawaii"},{"AI","United States"},{"AJ","United States"},{"AK","United States"},{"AL7","Alaska"},
        {"AM","Spain"},{"AN","Spain"},{"AO","Spain"},{"AP","Pakistan"},{"AT","India"},{"AU","India"},{"AV","India"},
        {"AW","India"},{"AX","Australia"},{"AY","Argentina"},{"AZ","Argentina"},{"BA","China"},{"BD","China"},
        {"BG","China"},{"BH","China"},{"BI","China"},{"BJ","China"},{"BL","China"},{"BM","Taiwan"},{"BN","Taiwan"},
        {"BO","Taiwan"},{"BP","Taiwan"},{"BQ","Taiwan"},{"BR","China"},{"BS","China"},{"BT","China"},{"BU","Taiwan"},
        {"BV","Taiwan"},{"BW","China"},{"BX","China"},{"BY","China"},{"BZ","China"},{"C2","Nauru"},{"C3","Andorra"},
        {"C4","Cyprus"},{"C5","Gambia"},{"C6","Bahamas"},{"C8","Mozambique"},{"C9","Mozambique"},{"CA","Chile"},
        {"CB","Chile"},{"CC","Chile"},{"CD","Chile"},{"CE","Chile"},{"CE0Y","Easter Is."},{"CE9","Antarctica"},
        {"CF","Canada"},{"CG","Canada"},{"CH","Canada"},{"CJ","Canada"},{"CK","Canada"},{"CM","Cuba"},{"CN","Morocco"},
        {"CO","Cuba"},{"CP","Bolivia"},{"CQ","Portugal"},{"CQ2","Azores"},{"CQ3","Madeira"},{"CR","Portugal"},
        {"CR3","Madeira"},{"CS","Portugal"},{"CT","Portugal"},{"CT3","Madeira"},{"CT8","Azores"},{"CU","Azores"},
        {"CV","Uruguay"},{"CW","Uruguay"},{"CX","Uruguay"},{"CY","Canada"},{"CZ","Canada"},{"D2","Angola"},{"D3","Angola"},
        {"D4","Cape Verde"},{"D5","Liberia"},{"D6","Comoros"},{"D7","S. Korea"},{"D8","S. Korea"},{"D9","S. Korea"},
        {"DA","Germany"},{"DB","Germany"},{"DC","Germany"},{"DD","Germany"},{"DF","Germany"},{"DG","Germany"},
        {"DH","Germany"},{"DJ","Germany"},{"DK","Germany"},{"DL","Germany"},{"DM","Germany"},{"DN","Germany"},
        {"DO","Germany"},{"DP","Germany"},{"DQ","Germany"},{"DR","Germany"},{"DS","S. Korea"},{"DT","S. Korea"},
        {"DU","Philippines"},{"DV","Philippines"},{"DW","Philippines"},{"DX","Philippines"},{"DY","Philippines"},
        {"DZ","Philippines"},{"E2","Thailand"},{"E3","Eritrea"},{"E5","Cook Is."},{"E6","Niue"},{"E7","Bosnia-Herz."},
        {"EA","Spain"},{"EA6","Balearic Is."},{"EA8","Canary Is."},{"EA9","Ceuta/Melilla"},{"EB","Spain"},
        {"EB6","Balearic Is."},{"EB8","Canary Is."},{"EB9","Ceuta/Melilla"},{"EC","Spain"},{"EC6","Balearic Is."},
        {"EC8","Canary Is."},{"ED","Spain"},{"EE","Spain"},{"EF","Spain"},{"EG","Spain"},{"EH","Spain"},{"EI","Ireland"},
        {"EJ","Ireland"},{"EK","Armenia"},{"EL","Liberia"},{"EM","Ukraine"},{"EN","Ukraine"},{"EO","Ukraine"},{"EP","Iran"},
        {"EQ","Iran"},{"ER","Moldova"},{"ES","Estonia"},{"ET","Ethiopia"},{"EU","Belarus"},{"EV","Belarus"},
        {"EW","Belarus"},{"EX","Kyrgyzstan"},{"EY","Tajikistan"},{"EZ","Turkmenistan"},{"F","France"},{"FG","Guadeloupe"},
        {"FH","Mayotte"},{"FK","New Caledonia"},{"FM","Martinique"},{"FO","Fr. Polynesia"},{"FP","St Pierre & M."},
        {"FR","Reunion"},{"FY","Fr. Guiana"},{"G","England"},{"GD","Isle of Man"},{"GI","N. Ireland"},{"GJ","Jersey"},
        {"GM","Scotland"},{"GU","Guernsey"},{"GW","Wales"},{"H2","Cyprus"},{"H3","Panama"},{"H4","Solomon Is."},
        {"H6","Nicaragua"},{"H7","Nicaragua"},{"H8","Panama"},{"H9","Panama"},{"HA","Hungary"},{"HB","Switzerland"},
        {"HB0","Liechtenstein"},{"HC","Ecuador"},{"HC8","Galapagos"},{"HD","Ecuador"},{"HD8","Galapagos"},
        {"HE","Switzerland"},{"HE0","Liechtenstein"},{"HF","Poland"},{"HG","Hungary"},{"HH","Haiti"},
        {"HI","Dominican Rep."},{"HJ","Colombia"},{"HK","Colombia"},{"HL","S. Korea"},{"HO","Panama"},{"HP","Panama"},
        {"HQ","Honduras"},{"HR","Honduras"},{"HS","Thailand"},{"HT","Nicaragua"},{"HU","El Salvador"},{"HV","Vatican"},
        {"HW","France"},{"HX","France"},{"HY","France"},{"HZ","Saudi Arabia"},{"I","Italy"},{"IM0","Sardinia"},
        {"IS","Sardinia"},{"J2","Djibouti"},{"J3","Grenada"},{"J4","Greece"},{"J45","Dodecanese"},{"J49","Crete"},
        {"J6","St Lucia"},{"J7","Dominica"},{"J8","St Vincent"},{"JA","Japan"},{"JD1","Ogasawara"},{"JE","Japan"},
        {"JF","Japan"},{"JG","Japan"},{"JH","Japan"},{"JI","Japan"},{"JJ","Japan"},{"JK","Japan"},{"JL","Japan"},
        {"JM","Japan"},{"JN","Japan"},{"JO","Japan"},{"JP","Japan"},{"JQ","Japan"},{"JR","Japan"},{"JS","Japan"},
        {"JT","Mongolia"},{"JU","Mongolia"},{"JV","Mongolia"},{"JW","Svalbard"},{"JX","Jan Mayen"},{"JY","Jordan"},
        {"K","United States"},{"KC4","Antarctica"},{"KH2","Guam"},{"KH6","Hawaii"},{"KL","Alaska"},{"KL7","Alaska"},
        {"KP2","US Virgin Is."},{"KP3","Puerto Rico"},{"KP4","Puerto Rico"},{"L2","Argentina"},{"L3","Argentina"},
        {"L4","Argentina"},{"L5","Argentina"},{"L6","Argentina"},{"L7","Argentina"},{"L8","Argentina"},{"L9","Argentina"},
        {"LA","Norway"},{"LB","Norway"},{"LC","Norway"},{"LD","Norway"},{"LE","Norway"},{"LF","Norway"},{"LG","Norway"},
        {"LH","Norway"},{"LI","Norway"},{"LJ","Norway"},{"LK","Norway"},{"LL","Norway"},{"LM","Norway"},{"LN","Norway"},
        {"LO","Argentina"},{"LP","Argentina"},{"LQ","Argentina"},{"LR","Argentina"},{"LS","Argentina"},{"LT","Argentina"},
        {"LU","Argentina"},{"LV","Argentina"},{"LW","Argentina"},{"LX","Luxembourg"},{"LY","Lithuania"},{"LZ","Bulgaria"},
        {"M","England"},{"MD","Isle of Man"},{"MI","N. Ireland"},{"MJ","Jersey"},{"MM","Scotland"},{"MU","Guernsey"},
        {"MW","Wales"},{"N","United States"},{"NH2","Guam"},{"NH6","Hawaii"},{"NL7","Alaska"},{"NP2","US Virgin Is."},
        {"NP4","Puerto Rico"},{"OA","Peru"},{"OB","Peru"},{"OC","Peru"},{"OD","Lebanon"},{"OE","Austria"},{"OF","Finland"},
        {"OF0","Aland Is."},{"OG","Finland"},{"OG0","Aland Is."},{"OH","Finland"},{"OH0","Aland Is."},{"OI","Finland"},
        {"OI0","Aland Is."},{"OK","Czech Rep."},{"OL","Czech Rep."},{"OM","Slovakia"},{"ON","Belgium"},{"OO","Belgium"},
        {"OP","Belgium"},{"OQ","Belgium"},{"OR","Belgium"},{"OS","Belgium"},{"OT","Belgium"},{"OU","Denmark"},
        {"OV","Denmark"},{"OX","Greenland"},{"OY","Faroe Is."},{"OZ","Denmark"},{"P2","Papua N. Guinea"},{"P3","Cyprus"},
        {"P4","Aruba"},{"P5","N. Korea"},{"P6","N. Korea"},{"P7","N. Korea"},{"P8","N. Korea"},{"P9","N. Korea"},
        {"PA","Netherlands"},{"PB","Netherlands"},{"PC","Netherlands"},{"PD","Netherlands"},{"PE","Netherlands"},
        {"PF","Netherlands"},{"PG","Netherlands"},{"PH","Netherlands"},{"PI","Netherlands"},{"PJ2","Curacao"},
        {"PJ7","St Maarten"},{"PP","Brazil"},{"PQ","Brazil"},{"PR","Brazil"},{"PS","Brazil"},{"PT","Brazil"},
        {"PU","Brazil"},{"PV","Brazil"},{"PW","Brazil"},{"PX","Brazil"},{"PY","Brazil"},{"PZ","Suriname"},{"R","Russia"},
        {"RA2","Kaliningrad"},{"RC2","Kaliningrad"},{"RK2","Kaliningrad"},{"RN2","Kaliningrad"},{"RU2","Kaliningrad"},
        {"RV2","Kaliningrad"},{"RW2","Kaliningrad"},{"RX2","Kaliningrad"},{"RZ2","Kaliningrad"},{"S2","Bangladesh"},
        {"S3","Bangladesh"},{"S5","Slovenia"},{"S6","Singapore"},{"S7","Seychelles"},{"SA","Sweden"},{"SB","Sweden"},
        {"SC","Sweden"},{"SD","Sweden"},{"SE","Sweden"},{"SF","Sweden"},{"SG","Sweden"},{"SH","Sweden"},{"SI","Sweden"},
        {"SJ","Sweden"},{"SK","Sweden"},{"SL","Sweden"},{"SM","Sweden"},{"SN","Poland"},{"SO","Poland"},{"SP","Poland"},
        {"SQ","Poland"},{"SR","Poland"},{"ST","Sudan"},{"SU","Egypt"},{"SV","Greece"},{"SV5","Dodecanese"},{"SV9","Crete"},
        {"SW","Greece"},{"SX","Greece"},{"SY","Greece"},{"SZ","Greece"},{"T2","Tuvalu"},{"T3","Kiribati"},{"T4","Cuba"},
        {"T5","Somalia"},{"T7","San Marino"},{"T8","Palau"},{"TA","Turkey"},{"TB","Turkey"},{"TC","Turkey"},
        {"TD","Guatemala"},{"TE","Costa Rica"},{"TF","Iceland"},{"TG","Guatemala"},{"TH","France"},{"TI","Costa Rica"},
        {"TJ","Cameroon"},{"TK","Corsica"},{"TM","France"},{"TN","Congo"},{"TP","France"},{"TQ","France"},{"TR","Gabon"},
        {"TS","Tunisia"},{"TT","Chad"},{"TU","Ivory Coast"},{"TV","France"},{"TW","France"},{"TX","France"},{"TY","Benin"},
        {"TZ","Mali"},{"UA","Russia"},{"UA2","Kaliningrad"},{"UB","Russia"},{"UC","Russia"},{"UD","Russia"},{"UE","Russia"},
        {"UF","Russia"},{"UG","Russia"},{"UH","Russia"},{"UI","Russia"},{"UK","Uzbekistan"},{"UN","Kazakhstan"},
        {"UO","Kazakhstan"},{"UP","Kazakhstan"},{"UQ","Kazakhstan"},{"UR","Ukraine"},{"US","Ukraine"},{"UT","Ukraine"},
        {"UU","Ukraine"},{"UV","Ukraine"},{"UW","Ukraine"},{"UX","Ukraine"},{"UY","Ukraine"},{"UZ","Ukraine"},
        {"V2","Antigua"},{"V3","Belize"},{"V4","St Kitts"},{"V5","Namibia"},{"V6","Micronesia"},{"V7","Marshall Is."},
        {"V8","Brunei"},{"VA","Canada"},{"VE","Canada"},{"VK","Australia"},{"VO","Canada"},{"VP2E","Anguilla"},
        {"VP2M","Montserrat"},{"VP2V","Br. Virgin Is."},{"VP5","Turks & Caicos"},{"VP8","Falkland Is."},{"VP9","Bermuda"},
        {"VR","Hong Kong"},{"VU","India"},{"VU4","Andaman Is."},{"VU7","Lakshadweep"},{"VY","Canada"},{"W","United States"},
        {"WH2","Guam"},{"WH6","Hawaii"},{"WL7","Alaska"},{"WP2","US Virgin Is."},{"WP4","Puerto Rico"},{"XE","Mexico"},
        {"XF","Mexico"},{"XP","Greenland"},{"XQ","Chile"},{"XR","Chile"},{"XS","China"},{"XU","Cambodia"},{"XV","Vietnam"},
        {"XW","Laos"},{"XX9","Macao"},{"XY","Myanmar"},{"XZ","Myanmar"},{"YB","Indonesia"},{"YC","Indonesia"},
        {"YD","Indonesia"},{"YE","Indonesia"},{"YF","Indonesia"},{"YG","Indonesia"},{"YH","Indonesia"},{"YI","Iraq"},
        {"YJ","Vanuatu"},{"YK","Syria"},{"YL","Latvia"},{"YM","Turkey"},{"YN","Nicaragua"},{"YO","Romania"},
        {"YP","Romania"},{"YQ","Romania"},{"YR","Romania"},{"YS","El Salvador"},{"YT","Serbia"},{"YU","Serbia"},
        {"YV","Venezuela"},{"YW","Venezuela"},{"YX","Venezuela"},{"YY","Venezuela"},{"Z2","Zimbabwe"},{"Z3","N. Macedonia"},
        {"Z6","Kosovo"},{"ZA","Albania"},{"ZB","Gibraltar"},{"ZF","Cayman Is."},{"ZG","Gibraltar"},{"ZL","New Zealand"},
        {"ZM","New Zealand"},{"ZP","Paraguay"},{"ZR","South Africa"},{"ZS","South Africa"},{"ZT","South Africa"},
        {"ZU","South Africa"},{"ZV","Brazil"},{"ZW","Brazil"},{"ZX","Brazil"},{"ZY","Brazil"},{"ZZ","Brazil"},
    };

    /** The callsign filter: patterns separated by spaces / commas. "P6" = a prefix, a pattern with * or ? must match the whole call. */
    static boolean filterOk(String call, String filter) {
        boolean any = false;
        for (String tok : filter.trim().split("[ ,;]+")) {
            if (tok.isEmpty()) continue;
            any = true;
            boolean exact = tok.startsWith("=");                                        // =G1ABB: exactly this call
            String t = (exact ? tok.substring(1) : tok).toUpperCase(java.util.Locale.ENGLISH);
            if (t.isEmpty()) continue;
            if (!exact && t.indexOf('*') < 0 && t.indexOf('?') < 0) { if (call.regionMatches(true, 0, t, 0, t.length())) return true; continue; }   // plain text: the call starts with it (SP9)
            String re = java.util.regex.Pattern.quote(t).replace("*", "\\E.*\\Q").replace("?", "\\E.\\Q");   // a pattern for the whole call: G1A??, G1*
            if (call.toUpperCase(java.util.Locale.ENGLISH).matches(re)) return true;
        }
        return !any;
    }

    static String of(String call) {
        String use = call;
        int sl = call.indexOf('/');
        if (sl > 0) {
            String a = call.substring(0, sl), c = call.substring(sl + 1);
            boolean da = a.matches(".*\\d.*"), dc = c.matches(".*\\d.*");
            if (c.length() < 2) dc = false;                                          // "W1AW/4": a call area digit
            use = (da && dc) ? (a.length() <= c.length() ? a : c) : dc ? c : a;     // "EA8/DL1ABC": the shorter part is the prefix; "/P", "/MM" carry no digit
        }
        use = use.toUpperCase(java.util.Locale.ENGLISH);
        String best = "";
        int bestLen = 0;
        for (String[] e : T) if (e[0].length() > bestLen && use.startsWith(e[0])) { best = e[1]; bestLen = e[0].length(); }
        return best;
    }
}
