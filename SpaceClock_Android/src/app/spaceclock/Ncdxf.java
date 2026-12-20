package app.spaceclock;

/** NCDXF / IARU beacon network: which beacon transmits now on a band (from the UTC clock). */
final class Ncdxf {
    private Ncdxf() {}

    static final String[] CALL = {
        "4U1UN", "VE8AT", "W6WX", "KH6RS", "ZL6B", "VK6RBP", "JA2IGY", "RR9O", "VR2B",
        "4S7B", "ZS6DN", "5Z4B", "4X6TU", "OH2B", "CS3B", "LU4AA", "OA4B", "YV5B" };
    static final String[] QTH = {
        "New York, USA", "Inuvik, Canada", "Mt Umunhum, USA", "Maui, Hawaii", "Masterton, New Zealand", "Rolystone, Australia",
        "Mt Asama, Japan", "Novosibirsk, Russia", "Hong Kong", "Colombo, Sri Lanka", "Pretoria, South Africa", "Kiambu, Kenya",
        "Tel Aviv, Israel", "Lohja, Finland", "Madeira, Portugal", "Buenos Aires, Argentina", "Lima, Peru", "Caracas, Venezuela" };
    // bands in order of rising frequency; on every band the schedule is the 20 m one shifted by one 10 s slot per band
    static final String[] BAND = { "20 m", "17 m", "15 m", "12 m", "10 m" };
    static final String[] FREQ = { "14.100 MHz", "18.110 MHz", "21.150 MHz", "24.930 MHz", "28.200 MHz" };

    /** Index of the beacon on band 0..4 at the given UTC minute and second. */
    static int beacon(int band, int minute, int second) {
        int slot20 = (((minute * 60) + second) / 10) % 18;
        return (slot20 + 18 - band) % 18;
    }
}
