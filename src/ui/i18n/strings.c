#include "strings.h"

#include <stdio.h>
#include <string.h>

// ============================================================================
// Word list (UTF-8). Sources: Zehnder's ComfoAir Q user manuals (display
// texts) and the ComfoSense C manual of each language; where Zehnder has no
// word, a plain translation. BOOST stays BOOST everywhere (owner's choice).
// ============================================================================

typedef const char* const lang_table_t[GUI_STR_COUNT];

static lang_table_t strings_en = {
    [GUI_STR_BOOST]            = "BOOST",
    [GUI_STR_AUTO]             = "AUTO",
    [GUI_STR_MANUAL]           = "MANUAL",
    [GUI_STR_MODE]             = "MODE",
    [GUI_STR_PROFILE_NORMAL]   = "NORMAL",
    [GUI_STR_PROFILE_COOL]     = "COOL",
    [GUI_STR_PROFILE_WARM]     = "WARM",
    [GUI_STR_FILTER_CHANGE]    = "Filter change",
    [GUI_STR_FILTER_IN]        = "in",
    [GUI_STR_DAY]              = "day",
    [GUI_STR_DAYS]             = "days",
    [GUI_STR_PERFORMANCE]      = "PERFORMANCE",
    [GUI_STR_FAN_SUPPLY]       = "SUPPLY",
    [GUI_STR_FAN_EXTRACT]      = "EXTRACT",
    [GUI_STR_POWER]            = "POWER CONSUMPTION",
    [GUI_STR_SPECIFIC_POWER]   = "SPECIFIC POWER",
    [GUI_STR_FLOW_BALANCE]     = "FLOW BALANCE",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% open",
    [GUI_STR_HEAT_RECOVERY]    = "HEAT RECOVERY",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "SUPPLY AIR TEMP.",
    [GUI_STR_AVOIDED_HEATING]  = "AVOIDED HEATING",
    [GUI_STR_USED_YEAR]        = "USED / YEAR",
    [GUI_STR_AVOIDED_YEAR]     = "AVOIDED / YEAR",
    [GUI_STR_SETTINGS]         = "SETTINGS",
    [GUI_STR_BRIGHTNESS]       = "BRIGHTNESS",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Dimming is switched off in secrets.h",
    [GUI_STR_NIGHT_MODE]       = "NIGHT MODE",
    [GUI_STR_SCREEN_OFF_FROM]  = "SCREEN OFF FROM",
    [GUI_STR_UNTIL]            = "UNTIL",
    [GUI_STR_DEVICE]           = "DEVICE",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "IP address",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "connected",
    [GUI_STR_NOT_CONNECTED]    = "not connected",
};

static lang_table_t strings_de = {
    [GUI_STR_BOOST]            = "BOOST",
    [GUI_STR_AUTO]             = "AUTO",
    [GUI_STR_MANUAL]           = "MANUELL",
    [GUI_STR_MODE]             = "MODUS",
    [GUI_STR_PROFILE_NORMAL]   = "NORMAL",
    [GUI_STR_PROFILE_COOL]     = "KÜHL",
    [GUI_STR_PROFILE_WARM]     = "WARM",
    [GUI_STR_FILTER_CHANGE]    = "Filterwechsel",
    [GUI_STR_FILTER_IN]        = "in",
    [GUI_STR_DAY]              = "Tag",
    [GUI_STR_DAYS]             = "Tagen",
    [GUI_STR_PERFORMANCE]      = "LEISTUNG",
    [GUI_STR_FAN_SUPPLY]       = "ZULUFT",
    [GUI_STR_FAN_EXTRACT]      = "ABLUFT",
    [GUI_STR_POWER]            = "ENERGIEVERBRAUCH",
    [GUI_STR_SPECIFIC_POWER]   = "SPEZ. LEISTUNG",
    [GUI_STR_FLOW_BALANCE]     = "BALANCE ZU-/ABLUFT",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% offen",
    [GUI_STR_HEAT_RECOVERY]    = "WÄRMERÜCKGEWINNUNG",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "TEMP. ZULUFT",
    [GUI_STR_AVOIDED_HEATING]  = "EINSPARUNG HEIZEN",
    [GUI_STR_USED_YEAR]        = "VERBRAUCH / JAHR",
    [GUI_STR_AVOIDED_YEAR]     = "EINSPARUNG / JAHR",
    [GUI_STR_SETTINGS]         = "EINSTELLUNGEN",
    [GUI_STR_BRIGHTNESS]       = "HELLIGKEIT",
    [GUI_STR_OFF]              = "AUS",
    [GUI_STR_DIMMING_OFF_NOTE] = "Dimmen ist in secrets.h ausgeschaltet",
    [GUI_STR_NIGHT_MODE]       = "NACHTMODUS",
    [GUI_STR_SCREEN_OFF_FROM]  = "DISPLAY AUS VON",
    [GUI_STR_UNTIL]            = "BIS",
    [GUI_STR_DEVICE]           = "GERÄT",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "IP-Adresse",
    [GUI_STR_WIFI]             = "WLAN",
    [GUI_STR_CONNECTED]        = "verbunden",
    [GUI_STR_NOT_CONNECTED]    = "nicht verbunden",
};

static lang_table_t strings_fr = {
    [GUI_STR_BOOST]            = "BOOST",
    [GUI_STR_AUTO]             = "AUTO",
    [GUI_STR_MANUAL]           = "MANUEL",
    [GUI_STR_MODE]             = "MODE",
    [GUI_STR_PROFILE_NORMAL]   = "NORMAL",
    [GUI_STR_PROFILE_COOL]     = "FRAIS",
    [GUI_STR_PROFILE_WARM]     = "CHAUD",
    [GUI_STR_FILTER_CHANGE]    = "Changer filtres",
    [GUI_STR_FILTER_IN]        = "dans",
    [GUI_STR_DAY]              = "jour",
    [GUI_STR_DAYS]             = "jours",
    [GUI_STR_PERFORMANCE]      = "PERFORMANCE",
    [GUI_STR_FAN_SUPPLY]       = "PULSION",
    [GUI_STR_FAN_EXTRACT]      = "EXTRACTION",
    [GUI_STR_POWER]            = "CONSOMM. ÉLECTRIQUE",
    [GUI_STR_SPECIFIC_POWER]   = "PUISSANCE SPÉC.",
    [GUI_STR_FLOW_BALANCE]     = "ÉQUILIBRE DÉBITS",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% ouvert",
    [GUI_STR_HEAT_RECOVERY]    = "RÉCUP. DE CHALEUR",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "TEMP. AIR PULSION",
    [GUI_STR_AVOIDED_HEATING]  = "CHAUFFAGE ÉVITÉ",
    [GUI_STR_USED_YEAR]        = "CONSOMM. / AN",
    [GUI_STR_AVOIDED_YEAR]     = "ÉVITÉ / AN",
    [GUI_STR_SETTINGS]         = "RÉGLAGES",
    [GUI_STR_BRIGHTNESS]       = "LUMINOSITÉ",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Variation désactivée dans secrets.h",
    [GUI_STR_NIGHT_MODE]       = "MODE NUIT",
    [GUI_STR_SCREEN_OFF_FROM]  = "ÉCRAN ÉTEINT DE",
    [GUI_STR_UNTIL]            = "JUSQU'À",
    [GUI_STR_DEVICE]           = "APPAREIL",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "Adresse IP",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "connecté",
    [GUI_STR_NOT_CONNECTED]    = "non connecté",
};

static lang_table_t strings_it = {
    [GUI_STR_BOOST]            = "BOOST",
    [GUI_STR_AUTO]             = "AUTO",
    [GUI_STR_MANUAL]           = "MANUALE",
    [GUI_STR_MODE]             = "MODO",
    [GUI_STR_PROFILE_NORMAL]   = "NORMALE",
    [GUI_STR_PROFILE_COOL]     = "FREDDO",
    [GUI_STR_PROFILE_WARM]     = "CALDO",
    [GUI_STR_FILTER_CHANGE]    = "Cambio filtri",
    [GUI_STR_FILTER_IN]        = "tra",
    [GUI_STR_DAY]              = "giorno",
    [GUI_STR_DAYS]             = "giorni",
    [GUI_STR_PERFORMANCE]      = "PRESTAZIONI",
    [GUI_STR_FAN_SUPPLY]       = "MANDATA",
    [GUI_STR_FAN_EXTRACT]      = "RIPRESA",
    [GUI_STR_POWER]            = "CONSUMO DI ENERGIA",
    [GUI_STR_SPECIFIC_POWER]   = "POTENZA SPECIFICA",
    [GUI_STR_FLOW_BALANCE]     = "BILANCIAMENTO",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% aperto",
    [GUI_STR_HEAT_RECOVERY]    = "RECUPERO DI CALORE",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "TEMP. ARIA MANDATA",
    [GUI_STR_AVOIDED_HEATING]  = "RISCALDAM. EVITATO",
    [GUI_STR_USED_YEAR]        = "CONSUMO / ANNO",
    [GUI_STR_AVOIDED_YEAR]     = "EVITATO / ANNO",
    [GUI_STR_SETTINGS]         = "IMPOSTAZIONI",
    [GUI_STR_BRIGHTNESS]       = "LUMINOSITÀ",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Regolazione disattivata in secrets.h",
    [GUI_STR_NIGHT_MODE]       = "MODALITÀ NOTTE",
    [GUI_STR_SCREEN_OFF_FROM]  = "DISPLAY SPENTO DA",
    [GUI_STR_UNTIL]            = "FINO A",
    [GUI_STR_DEVICE]           = "DISPOSITIVO",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "Indirizzo IP",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "connesso",
    [GUI_STR_NOT_CONNECTED]    = "non connesso",
};

static lang_table_t strings_nl = {
    [GUI_STR_BOOST]            = "BOOST",
    [GUI_STR_AUTO]             = "AUTO",
    [GUI_STR_MANUAL]           = "MANUEEL",
    [GUI_STR_MODE]             = "MODUS",
    [GUI_STR_PROFILE_NORMAL]   = "NORMAAL",
    [GUI_STR_PROFILE_COOL]     = "KOEL",
    [GUI_STR_PROFILE_WARM]     = "WARM",
    [GUI_STR_FILTER_CHANGE]    = "Filters vervangen",
    [GUI_STR_FILTER_IN]        = "over",
    [GUI_STR_DAY]              = "dag",
    [GUI_STR_DAYS]             = "dagen",
    [GUI_STR_PERFORMANCE]      = "PRESTATIES",
    [GUI_STR_FAN_SUPPLY]       = "TOEVOER",
    [GUI_STR_FAN_EXTRACT]      = "AFVOER",
    [GUI_STR_POWER]            = "VERMOGEN",
    [GUI_STR_SPECIFIC_POWER]   = "SPEC. VERMOGEN",
    [GUI_STR_FLOW_BALANCE]     = "DEBIETBALANS",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% open",
    [GUI_STR_HEAT_RECOVERY]    = "WARMTETERUGWINNING",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "TEMP. TOEVOERLUCHT",
    [GUI_STR_AVOIDED_HEATING]  = "VERMEDEN VERWARMING",
    [GUI_STR_USED_YEAR]        = "VERBRUIK / JAAR",
    [GUI_STR_AVOIDED_YEAR]     = "VERMEDEN / JAAR",
    [GUI_STR_SETTINGS]         = "INSTELLINGEN",
    [GUI_STR_BRIGHTNESS]       = "HELDERHEID",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Dimmen is uitgeschakeld in secrets.h",
    [GUI_STR_NIGHT_MODE]       = "NACHTMODUS",
    [GUI_STR_SCREEN_OFF_FROM]  = "SCHERM UIT VAN",
    [GUI_STR_UNTIL]            = "TOT",
    [GUI_STR_DEVICE]           = "TOESTEL",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "IP-adres",
    [GUI_STR_WIFI]             = "Wifi",
    [GUI_STR_CONNECTED]        = "verbonden",
    [GUI_STR_NOT_CONNECTED]    = "niet verbonden",
};

static lang_table_t strings_es = {
    [GUI_STR_BOOST]            = "BOOST",
    [GUI_STR_AUTO]             = "AUTO",
    [GUI_STR_MANUAL]           = "MANUAL",
    [GUI_STR_MODE]             = "MODO",
    [GUI_STR_PROFILE_NORMAL]   = "NORMAL",
    [GUI_STR_PROFILE_COOL]     = "FRÍO",
    [GUI_STR_PROFILE_WARM]     = "CÁLIDO",
    [GUI_STR_FILTER_CHANGE]    = "Cambiar filtros",
    [GUI_STR_FILTER_IN]        = "en",
    [GUI_STR_DAY]              = "día",
    [GUI_STR_DAYS]             = "días",
    [GUI_STR_PERFORMANCE]      = "RENDIMIENTO",
    [GUI_STR_FAN_SUPPLY]       = "IMPULSIÓN",
    [GUI_STR_FAN_EXTRACT]      = "EXTRACCIÓN",
    [GUI_STR_POWER]            = "CONSUMO ELÉCTRICO",
    [GUI_STR_SPECIFIC_POWER]   = "POTENCIA ESPEC.",
    [GUI_STR_FLOW_BALANCE]     = "EQUILIBRIO",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% abierto",
    [GUI_STR_HEAT_RECOVERY]    = "RECUP. DE CALOR",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "TEMP AIRE IMPULSIÓN",
    [GUI_STR_AVOIDED_HEATING]  = "AHORRO CALEFAC.",
    [GUI_STR_USED_YEAR]        = "CONSUMO / AÑO",
    [GUI_STR_AVOIDED_YEAR]     = "AHORRO / AÑO",
    [GUI_STR_SETTINGS]         = "AJUSTES",
    [GUI_STR_BRIGHTNESS]       = "BRILLO",
    [GUI_STR_OFF]              = "APAGADO",
    [GUI_STR_DIMMING_OFF_NOTE] = "Atenuación desactivada en secrets.h",
    [GUI_STR_NIGHT_MODE]       = "MODO NOCHE",
    [GUI_STR_SCREEN_OFF_FROM]  = "PANTALLA APAGADA DESDE",
    [GUI_STR_UNTIL]            = "HASTA",
    [GUI_STR_DEVICE]           = "DISPOSITIVO",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "Dirección IP",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "conectado",
    [GUI_STR_NOT_CONNECTED]    = "no conectado",
};

static const char* const* const lang_tables[GUI_LANG_COUNT] = {
    [GUI_LANG_EN] = strings_en,
    [GUI_LANG_DE] = strings_de,
    [GUI_LANG_FR] = strings_fr,
    [GUI_LANG_IT] = strings_it,
    [GUI_LANG_NL] = strings_nl,
    [GUI_LANG_ES] = strings_es,
};

static const char* const lang_codes[GUI_LANG_COUNT] = { "en", "de", "fr", "it", "nl", "es" };
static const char* const lang_names[GUI_LANG_COUNT] = {
    "ENGLISH", "DEUTSCH", "FRANÇAIS", "ITALIANO", "NEDERLANDS", "ESPAÑOL"
};

// English: what strftime("%b.") printed before (C locale), "May." included
static const char* const months[GUI_LANG_COUNT][12] = {
    [GUI_LANG_EN] = { "Jan.", "Feb.", "Mar.", "Apr.", "May.", "Jun.",
                      "Jul.", "Aug.", "Sep.", "Oct.", "Nov.", "Dec." },
    [GUI_LANG_DE] = { "Jan.", "Feb.", "März", "Apr.", "Mai", "Juni",
                      "Juli", "Aug.", "Sept.", "Okt.", "Nov.", "Dez." },
    [GUI_LANG_FR] = { "janv.", "févr.", "mars", "avr.", "mai", "juin",
                      "juil.", "août", "sept.", "oct.", "nov.", "déc." },
    [GUI_LANG_IT] = { "gen", "feb", "mar", "apr", "mag", "giu",
                      "lug", "ago", "set", "ott", "nov", "dic" },
    [GUI_LANG_NL] = { "jan.", "feb.", "mrt.", "apr.", "mei", "juni",
                      "juli", "aug.", "sep.", "okt.", "nov.", "dec." },
    [GUI_LANG_ES] = { "ene", "feb", "mar", "abr", "may", "jun",
                      "jul", "ago", "sept", "oct", "nov", "dic" },
};

static GUI_Lang current_lang = GUI_LANG_EN;

static GUI_Lang valid_lang(GUI_Lang lang) {
    return ((int)lang >= 0 && lang < GUI_LANG_COUNT) ? lang : GUI_LANG_EN;
}

GUI_Lang GUI_lang_from_code(const char* code) {
    if (code == NULL) return GUI_LANG_EN;
    for (int i = 0; i < GUI_LANG_COUNT; i++) {
        if (strcmp(code, lang_codes[i]) == 0) return (GUI_Lang)i;
    }
    return GUI_LANG_EN;
}

const char* GUI_lang_code(GUI_Lang lang) {
    return lang_codes[valid_lang(lang)];
}

const char* GUI_lang_name(GUI_Lang lang) {
    return lang_names[valid_lang(lang)];
}

GUI_Lang GUI_lang_next(GUI_Lang lang) {
    return (GUI_Lang)((valid_lang(lang) + 1) % GUI_LANG_COUNT);
}

void GUI_set_lang(GUI_Lang lang) {
    current_lang = valid_lang(lang);
}

GUI_Lang GUI_get_lang(void) {
    return current_lang;
}

const char* GUI_tr_entry(GUI_Lang lang, GUI_StringId id) {
    if ((int)lang < 0 || lang >= GUI_LANG_COUNT || (int)id < 0 || id >= GUI_STR_COUNT) return NULL;
    return lang_tables[lang][id];
}

const char* GUI_tr_lang(GUI_Lang lang, GUI_StringId id) {
    if ((int)id < 0 || id >= GUI_STR_COUNT) return "";
    const char* text = lang_tables[valid_lang(lang)][id];
    if (text == NULL) text = strings_en[id];
    return text != NULL ? text : "";
}

const char* GUI_tr(GUI_StringId id) {
    return GUI_tr_lang(current_lang, id);
}

const char* GUI_month_abbr(GUI_Lang lang, int month) {
    if (month < 1 || month > 12) return "";
    return months[valid_lang(lang)][month - 1];
}

int GUI_format_filter_line_lang(GUI_Lang lang, char* buf, size_t n, int days) {
    return snprintf(buf, n, "%s\n%s %d %s",
                    GUI_tr_lang(lang, GUI_STR_FILTER_CHANGE),
                    GUI_tr_lang(lang, GUI_STR_FILTER_IN),
                    days,
                    GUI_tr_lang(lang, days == 1 ? GUI_STR_DAY : GUI_STR_DAYS));
}

int GUI_format_filter_line(char* buf, size_t n, int days) {
    return GUI_format_filter_line_lang(current_lang, buf, n, days);
}

int GUI_format_date_lang(GUI_Lang lang, char* buf, size_t n, int day, int month_1_12, int year) {
    // German writes the day as an ordinal: "20. Dez. 2026"
    const char* pattern = valid_lang(lang) == GUI_LANG_DE ? "%02d. %s %d" : "%02d %s %d";
    return snprintf(buf, n, pattern, day, GUI_month_abbr(lang, month_1_12), year);
}

int GUI_format_date(char* buf, size_t n, int day, int month_1_12, int year) {
    return GUI_format_date_lang(current_lang, buf, n, day, month_1_12, year);
}
