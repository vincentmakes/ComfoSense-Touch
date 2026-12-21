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
    [GUI_STR_POWER]            = "CONSUMPTION",
    [GUI_STR_SPECIFIC_POWER]   = "SPECIFIC POWER",
    [GUI_STR_FLOW_BALANCE]     = "FLOW BALANCE",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% open",
    [GUI_STR_HEAT_RECOVERY]    = "HEAT RECOVERY",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "SUPPLY AIR TEMP.",
    [GUI_STR_AVOIDED_HEATING]  = "AVOIDED HEAT.",
    [GUI_STR_USED_YEAR]        = "USED / YEAR",
    [GUI_STR_AVOIDED_YEAR]     = "AVOIDED / YEAR",
    [GUI_STR_SETTINGS]         = "SETTINGS",
    [GUI_STR_BRIGHTNESS]       = "BRIGHTNESS",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Dimming is switched off in the setup portal",
    [GUI_STR_NIGHT_MODE]       = "NIGHT MODE",
    [GUI_STR_SCREEN_OFF_FROM]  = "SCREEN OFF FROM",
    [GUI_STR_UNTIL]            = "UNTIL",
    [GUI_STR_DEVICE]           = "DEVICE",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "IP address",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "connected",
    [GUI_STR_NOT_CONNECTED]    = "not connected",
    [GUI_STR_NETWORK]          = "NETWORK",
    [GUI_STR_NET_WIFI]         = "WI-FI",
    [GUI_STR_NET_NAME]         = "Network",
    [GUI_STR_NET_STATUS]       = "Status",
    [GUI_STR_NET_WIFI_OFF]     = "off",
    [GUI_STR_NET_NOT_SET]      = "not set",
    [GUI_STR_NET_SETUP]        = "SETUP",
    [GUI_STR_NET_START]        = "START",
    [GUI_STR_NET_STOP]         = "STOP",
    [GUI_STR_NET_SETUP_HINT]   = "Change all settings from a phone or a computer.",
    [GUI_STR_NET_SETUP_HINT2]  = "START opens the Wi-Fi %s for 10 minutes.",
    [GUI_STR_NET_JOIN]         = "Join this Wi-Fi",
    [GUI_STR_NET_PASSWORD]     = "Password",
    [GUI_STR_NET_OPEN]         = "Open",
    [GUI_STR_NET_CLOSES_IN]    = "Closes in %d min",
    [GUI_STR_NET_OPERATION]    = "OPERATION",
    [GUI_STR_NET_MODE_ROW]     = "Mode",
    [GUI_STR_NET_MODE_BRIDGE]  = "bridge",
    [GUI_STR_NET_MODE_CLIENT]  = "remote client",
    [GUI_STR_NET_TIME_ROW]     = "Time from",
    [GUI_STR_NET_TIME_INTERNET] = "internet",
    [GUI_STR_NET_TIME_UNIT]    = "ventilation unit",
    [GUI_STR_NET_TIME_NONE]    = "--",
    [GUI_STR_NET_OFF_TITLE]    = "Turn Wi-Fi off?",
    [GUI_STR_NET_OFF_BODY]     = "Time and date then come from the ventilation unit (no internet time). No Home Assistant (MQTT), no web log, no update over Wi-Fi.",
    [GUI_STR_NET_CANCEL]       = "CANCEL",
    [GUI_STR_NET_TURN_OFF]     = "TURN OFF",
    [GUI_STR_NET_CLIENT_TITLE] = "Wi-Fi stays on",
    [GUI_STR_NET_CLIENT_BODY]  = "A remote client gets everything over Wi-Fi (MQTT). The mode is changed in the setup portal.",
    [GUI_STR_NET_OK]           = "OK",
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
    [GUI_STR_POWER]            = "VERBRAUCH",
    [GUI_STR_SPECIFIC_POWER]   = "SPEZ. LEISTUNG",
    [GUI_STR_FLOW_BALANCE]     = "BALANCE",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% offen",
    [GUI_STR_HEAT_RECOVERY]    = "WÄRMERÜCKG.",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "TEMP. ZULUFT",
    [GUI_STR_AVOIDED_HEATING]  = "EINSPAR. HEIZEN",
    [GUI_STR_USED_YEAR]        = "VERBR. / JAHR",
    [GUI_STR_AVOIDED_YEAR]     = "EINSPAR. / JAHR",
    [GUI_STR_SETTINGS]         = "EINSTELLUNGEN",
    [GUI_STR_BRIGHTNESS]       = "HELLIGKEIT",
    [GUI_STR_OFF]              = "AUS",
    [GUI_STR_DIMMING_OFF_NOTE] = "Dimmen ist im Einrichtungsportal ausgeschaltet",
    [GUI_STR_NIGHT_MODE]       = "NACHTMODUS",
    [GUI_STR_SCREEN_OFF_FROM]  = "DISPLAY AUS VON",
    [GUI_STR_UNTIL]            = "BIS",
    [GUI_STR_DEVICE]           = "GERÄT",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "IP-Adresse",
    [GUI_STR_WIFI]             = "WLAN",
    [GUI_STR_CONNECTED]        = "verbunden",
    [GUI_STR_NOT_CONNECTED]    = "nicht verbunden",
    [GUI_STR_NETWORK]          = "NETZWERK",
    [GUI_STR_NET_WIFI]         = "WLAN",
    [GUI_STR_NET_NAME]         = "Netzwerk",
    [GUI_STR_NET_STATUS]       = "Status",
    [GUI_STR_NET_WIFI_OFF]     = "aus",
    [GUI_STR_NET_NOT_SET]      = "nicht eingerichtet",
    [GUI_STR_NET_SETUP]        = "EINRICHTUNG",
    [GUI_STR_NET_START]        = "STARTEN",
    [GUI_STR_NET_STOP]         = "BEENDEN",
    [GUI_STR_NET_SETUP_HINT]   = "Alle Einstellungen mit Handy oder Computer ändern.",
    [GUI_STR_NET_SETUP_HINT2]  = "STARTEN öffnet das WLAN %s für 10 Minuten.",
    [GUI_STR_NET_JOIN]         = "Mit diesem WLAN verbinden",
    [GUI_STR_NET_PASSWORD]     = "Passwort",
    [GUI_STR_NET_OPEN]         = "Öffnen",
    [GUI_STR_NET_CLOSES_IN]    = "Endet in %d Min.",
    [GUI_STR_NET_OPERATION]    = "BETRIEB",
    [GUI_STR_NET_MODE_ROW]     = "Modus",
    [GUI_STR_NET_MODE_BRIDGE]  = "Bridge",
    [GUI_STR_NET_MODE_CLIENT]  = "Remote-Client",
    [GUI_STR_NET_TIME_ROW]     = "Uhrzeit von",
    [GUI_STR_NET_TIME_INTERNET] = "Internet",
    [GUI_STR_NET_TIME_UNIT]    = "Lüftungsgerät",
    [GUI_STR_NET_TIME_NONE]    = "--",
    [GUI_STR_NET_OFF_TITLE]    = "WLAN ausschalten?",
    [GUI_STR_NET_OFF_BODY]     = "Uhrzeit und Datum kommen dann vom Lüftungsgerät (keine Internetzeit). Kein Home Assistant (MQTT), kein Web-Log, kein Update über WLAN.",
    [GUI_STR_NET_CANCEL]       = "ABBRECHEN",
    [GUI_STR_NET_TURN_OFF]     = "AUSSCHALTEN",
    [GUI_STR_NET_CLIENT_TITLE] = "WLAN bleibt an",
    [GUI_STR_NET_CLIENT_BODY]  = "Ein Remote-Client bekommt alles über WLAN (MQTT). Der Modus wird im Einrichtungsportal geändert.",
    [GUI_STR_NET_OK]           = "OK",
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
    [GUI_STR_POWER]            = "CONSOMMATION",
    [GUI_STR_SPECIFIC_POWER]   = "PUISSANCE SPÉC.",
    [GUI_STR_FLOW_BALANCE]     = "ÉQUIL. DÉBITS",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% ouvert",
    [GUI_STR_HEAT_RECOVERY]    = "RÉCUP. CHALEUR",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "AIR PULSION",
    [GUI_STR_AVOIDED_HEATING]  = "CHAUFFAGE ÉVITÉ",
    [GUI_STR_USED_YEAR]        = "CONSOMM. / AN",
    [GUI_STR_AVOIDED_YEAR]     = "ÉVITÉ / AN",
    [GUI_STR_SETTINGS]         = "RÉGLAGES",
    [GUI_STR_BRIGHTNESS]       = "LUMINOSITÉ",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Variation désactivée dans le portail de configuration",
    [GUI_STR_NIGHT_MODE]       = "MODE NUIT",
    [GUI_STR_SCREEN_OFF_FROM]  = "ÉCRAN ÉTEINT DE",
    [GUI_STR_UNTIL]            = "JUSQU'À",
    [GUI_STR_DEVICE]           = "APPAREIL",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "Adresse IP",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "connecté",
    [GUI_STR_NOT_CONNECTED]    = "non connecté",
    [GUI_STR_NETWORK]          = "RÉSEAU",
    [GUI_STR_NET_WIFI]         = "WI-FI",
    [GUI_STR_NET_NAME]         = "Réseau",
    [GUI_STR_NET_STATUS]       = "État",
    [GUI_STR_NET_WIFI_OFF]     = "désactivé",
    [GUI_STR_NET_NOT_SET]      = "non configuré",
    [GUI_STR_NET_SETUP]        = "CONFIGURATION",
    [GUI_STR_NET_START]        = "DÉMARRER",
    [GUI_STR_NET_STOP]         = "ARRÊTER",
    [GUI_STR_NET_SETUP_HINT]   = "Modifier tous les réglages depuis un téléphone ou un ordinateur.",
    [GUI_STR_NET_SETUP_HINT2]  = "DÉMARRER ouvre le Wi-Fi %s pendant 10 minutes.",
    [GUI_STR_NET_JOIN]         = "Rejoindre ce Wi-Fi",
    [GUI_STR_NET_PASSWORD]     = "Mot de passe",
    [GUI_STR_NET_OPEN]         = "Ouvrir",
    [GUI_STR_NET_CLOSES_IN]    = "Fermeture dans %d min",
    [GUI_STR_NET_OPERATION]    = "FONCTIONNEMENT",
    [GUI_STR_NET_MODE_ROW]     = "Mode",
    [GUI_STR_NET_MODE_BRIDGE]  = "bridge",
    [GUI_STR_NET_MODE_CLIENT]  = "client distant",
    [GUI_STR_NET_TIME_ROW]     = "Heure de",
    [GUI_STR_NET_TIME_INTERNET] = "internet",
    [GUI_STR_NET_TIME_UNIT]    = "unité de ventilation",
    [GUI_STR_NET_TIME_NONE]    = "--",
    [GUI_STR_NET_OFF_TITLE]    = "Désactiver le Wi-Fi ?",
    [GUI_STR_NET_OFF_BODY]     = "L'heure et la date viennent alors de l'unité de ventilation (pas d'heure internet). Pas de Home Assistant (MQTT), pas de journal web, pas de mise à jour par Wi-Fi.",
    [GUI_STR_NET_CANCEL]       = "ANNULER",
    [GUI_STR_NET_TURN_OFF]     = "DÉSACTIVER",
    [GUI_STR_NET_CLIENT_TITLE] = "Le Wi-Fi reste actif",
    [GUI_STR_NET_CLIENT_BODY]  = "Un client distant reçoit tout par Wi-Fi (MQTT). Le mode se change dans le portail de configuration.",
    [GUI_STR_NET_OK]           = "OK",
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
    [GUI_STR_POWER]            = "CONSUMO",
    [GUI_STR_SPECIFIC_POWER]   = "POTENZA SPEC.",
    [GUI_STR_FLOW_BALANCE]     = "BILANCIAMENTO",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% aperto",
    [GUI_STR_HEAT_RECOVERY]    = "RECUP. CALORE",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "ARIA MANDATA",
    [GUI_STR_AVOIDED_HEATING]  = "RISC. EVITATO",
    [GUI_STR_USED_YEAR]        = "CONSUMO/ANNO",
    [GUI_STR_AVOIDED_YEAR]     = "EVITATO/ANNO",
    [GUI_STR_SETTINGS]         = "IMPOSTAZIONI",
    [GUI_STR_BRIGHTNESS]       = "LUMINOSITÀ",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Regolazione disattivata nel portale di configurazione",
    [GUI_STR_NIGHT_MODE]       = "MODALITÀ NOTTE",
    [GUI_STR_SCREEN_OFF_FROM]  = "DISPLAY SPENTO DA",
    [GUI_STR_UNTIL]            = "FINO A",
    [GUI_STR_DEVICE]           = "DISPOSITIVO",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "Indirizzo IP",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "connesso",
    [GUI_STR_NOT_CONNECTED]    = "non connesso",
    [GUI_STR_NETWORK]          = "RETE",
    [GUI_STR_NET_WIFI]         = "WI-FI",
    [GUI_STR_NET_NAME]         = "Rete",
    [GUI_STR_NET_STATUS]       = "Stato",
    [GUI_STR_NET_WIFI_OFF]     = "disattivato",
    [GUI_STR_NET_NOT_SET]      = "non configurata",
    [GUI_STR_NET_SETUP]        = "CONFIGURAZIONE",
    [GUI_STR_NET_START]        = "AVVIA",
    [GUI_STR_NET_STOP]         = "FERMA",
    [GUI_STR_NET_SETUP_HINT]   = "Modificare tutte le impostazioni da telefono o computer.",
    [GUI_STR_NET_SETUP_HINT2]  = "AVVIA apre il Wi-Fi %s per 10 minuti.",
    [GUI_STR_NET_JOIN]         = "Collegarsi a questo Wi-Fi",
    [GUI_STR_NET_PASSWORD]     = "Password",
    [GUI_STR_NET_OPEN]         = "Aprire",
    [GUI_STR_NET_CLOSES_IN]    = "Si chiude tra %d min",
    [GUI_STR_NET_OPERATION]    = "FUNZIONAMENTO",
    [GUI_STR_NET_MODE_ROW]     = "Modalità",
    [GUI_STR_NET_MODE_BRIDGE]  = "bridge",
    [GUI_STR_NET_MODE_CLIENT]  = "client remoto",
    [GUI_STR_NET_TIME_ROW]     = "Ora da",
    [GUI_STR_NET_TIME_INTERNET] = "internet",
    [GUI_STR_NET_TIME_UNIT]    = "unità di ventilazione",
    [GUI_STR_NET_TIME_NONE]    = "--",
    [GUI_STR_NET_OFF_TITLE]    = "Disattivare il Wi-Fi?",
    [GUI_STR_NET_OFF_BODY]     = "Ora e data vengono allora dall'unità di ventilazione (nessuna ora da internet). Niente Home Assistant (MQTT), niente log web, nessun aggiornamento via Wi-Fi.",
    [GUI_STR_NET_CANCEL]       = "ANNULLA",
    [GUI_STR_NET_TURN_OFF]     = "DISATTIVA",
    [GUI_STR_NET_CLIENT_TITLE] = "Il Wi-Fi resta attivo",
    [GUI_STR_NET_CLIENT_BODY]  = "Un client remoto riceve tutto via Wi-Fi (MQTT). La modalità si cambia nel portale di configurazione.",
    [GUI_STR_NET_OK]           = "OK",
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
    [GUI_STR_HEAT_RECOVERY]    = "WARMTETERUGW.",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "TOEVOERLUCHT",
    [GUI_STR_AVOIDED_HEATING]  = "VERMEDEN VERW.",
    [GUI_STR_USED_YEAR]        = "VERBRUIK / JAAR",
    [GUI_STR_AVOIDED_YEAR]     = "VERMEDEN / JAAR",
    [GUI_STR_SETTINGS]         = "INSTELLINGEN",
    [GUI_STR_BRIGHTNESS]       = "HELDERHEID",
    [GUI_STR_OFF]              = "OFF",
    [GUI_STR_DIMMING_OFF_NOTE] = "Dimmen is uitgeschakeld in het configuratieportaal",
    [GUI_STR_NIGHT_MODE]       = "NACHTMODUS",
    [GUI_STR_SCREEN_OFF_FROM]  = "SCHERM UIT VAN",
    [GUI_STR_UNTIL]            = "TOT",
    [GUI_STR_DEVICE]           = "TOESTEL",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "IP-adres",
    [GUI_STR_WIFI]             = "Wifi",
    [GUI_STR_CONNECTED]        = "verbonden",
    [GUI_STR_NOT_CONNECTED]    = "niet verbonden",
    [GUI_STR_NETWORK]          = "NETWERK",
    [GUI_STR_NET_WIFI]         = "WIFI",
    [GUI_STR_NET_NAME]         = "Netwerk",
    [GUI_STR_NET_STATUS]       = "Status",
    [GUI_STR_NET_WIFI_OFF]     = "uit",
    [GUI_STR_NET_NOT_SET]      = "niet ingesteld",
    [GUI_STR_NET_SETUP]        = "CONFIGURATIE",
    [GUI_STR_NET_START]        = "STARTEN",
    [GUI_STR_NET_STOP]         = "STOPPEN",
    [GUI_STR_NET_SETUP_HINT]   = "Alle instellingen wijzigen met een telefoon of computer.",
    [GUI_STR_NET_SETUP_HINT2]  = "STARTEN opent de wifi %s gedurende 10 minuten.",
    [GUI_STR_NET_JOIN]         = "Met deze wifi verbinden",
    [GUI_STR_NET_PASSWORD]     = "Wachtwoord",
    [GUI_STR_NET_OPEN]         = "Openen",
    [GUI_STR_NET_CLOSES_IN]    = "Sluit over %d min",
    [GUI_STR_NET_OPERATION]    = "WERKING",
    [GUI_STR_NET_MODE_ROW]     = "Modus",
    [GUI_STR_NET_MODE_BRIDGE]  = "bridge",
    [GUI_STR_NET_MODE_CLIENT]  = "externe client",
    [GUI_STR_NET_TIME_ROW]     = "Tijd van",
    [GUI_STR_NET_TIME_INTERNET] = "internet",
    [GUI_STR_NET_TIME_UNIT]    = "ventilatie-unit",
    [GUI_STR_NET_TIME_NONE]    = "--",
    [GUI_STR_NET_OFF_TITLE]    = "Wifi uitschakelen?",
    [GUI_STR_NET_OFF_BODY]     = "Tijd en datum komen dan van de ventilatie-unit (geen internettijd). Geen Home Assistant (MQTT), geen weblog, geen update via wifi.",
    [GUI_STR_NET_CANCEL]       = "ANNULEREN",
    [GUI_STR_NET_TURN_OFF]     = "UITSCHAKELEN",
    [GUI_STR_NET_CLIENT_TITLE] = "Wifi blijft aan",
    [GUI_STR_NET_CLIENT_BODY]  = "Een externe client krijgt alles via wifi (MQTT). De modus wijzigt u in het configuratieportaal.",
    [GUI_STR_NET_OK]           = "OK",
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
    [GUI_STR_POWER]            = "CONSUMO",
    [GUI_STR_SPECIFIC_POWER]   = "POTENCIA ESPEC.",
    [GUI_STR_FLOW_BALANCE]     = "EQUILIBRIO",
    [GUI_STR_BYPASS]           = "BYPASS",
    [GUI_STR_UNIT_OPEN]        = "% abierto",
    [GUI_STR_HEAT_RECOVERY]    = "RECUP. DE CALOR",
    [GUI_STR_SUPPLY_AIR_TEMP]  = "AIRE IMPULSIÓN",
    [GUI_STR_AVOIDED_HEATING]  = "AHORRO CALEF.",
    [GUI_STR_USED_YEAR]        = "CONSUMO / AÑO",
    [GUI_STR_AVOIDED_YEAR]     = "AHORRO / AÑO",
    [GUI_STR_SETTINGS]         = "AJUSTES",
    [GUI_STR_BRIGHTNESS]       = "BRILLO",
    [GUI_STR_OFF]              = "APAGADO",
    [GUI_STR_DIMMING_OFF_NOTE] = "Atenuación desactivada en el portal de configuración",
    [GUI_STR_NIGHT_MODE]       = "MODO NOCHE",
    [GUI_STR_SCREEN_OFF_FROM]  = "PANTALLA APAGADA DESDE",
    [GUI_STR_UNTIL]            = "HASTA",
    [GUI_STR_DEVICE]           = "DISPOSITIVO",
    [GUI_STR_FIRMWARE]         = "Firmware",
    [GUI_STR_IP_ADDRESS]       = "Dirección IP",
    [GUI_STR_WIFI]             = "Wi-Fi",
    [GUI_STR_CONNECTED]        = "conectado",
    [GUI_STR_NOT_CONNECTED]    = "no conectado",
    [GUI_STR_NETWORK]          = "RED",
    [GUI_STR_NET_WIFI]         = "WI-FI",
    [GUI_STR_NET_NAME]         = "Red",
    [GUI_STR_NET_STATUS]       = "Estado",
    [GUI_STR_NET_WIFI_OFF]     = "desactivado",
    [GUI_STR_NET_NOT_SET]      = "sin configurar",
    [GUI_STR_NET_SETUP]        = "CONFIGURACIÓN",
    [GUI_STR_NET_START]        = "INICIAR",
    [GUI_STR_NET_STOP]         = "DETENER",
    [GUI_STR_NET_SETUP_HINT]   = "Cambiar todos los ajustes desde un teléfono u ordenador.",
    [GUI_STR_NET_SETUP_HINT2]  = "INICIAR abre la Wi-Fi %s durante 10 minutos.",
    [GUI_STR_NET_JOIN]         = "Conectarse a esta Wi-Fi",
    [GUI_STR_NET_PASSWORD]     = "Contraseña",
    [GUI_STR_NET_OPEN]         = "Abrir",
    [GUI_STR_NET_CLOSES_IN]    = "Se cierra en %d min",
    [GUI_STR_NET_OPERATION]    = "FUNCIONAMIENTO",
    [GUI_STR_NET_MODE_ROW]     = "Modo",
    [GUI_STR_NET_MODE_BRIDGE]  = "bridge",
    [GUI_STR_NET_MODE_CLIENT]  = "cliente remoto",
    [GUI_STR_NET_TIME_ROW]     = "Hora de",
    [GUI_STR_NET_TIME_INTERNET] = "internet",
    [GUI_STR_NET_TIME_UNIT]    = "unidad de ventilación",
    [GUI_STR_NET_TIME_NONE]    = "--",
    [GUI_STR_NET_OFF_TITLE]    = "¿Desactivar la Wi-Fi?",
    [GUI_STR_NET_OFF_BODY]     = "La hora y la fecha vienen entonces de la unidad de ventilación (sin hora de internet). Sin Home Assistant (MQTT), sin registro web, sin actualización por Wi-Fi.",
    [GUI_STR_NET_CANCEL]       = "CANCELAR",
    [GUI_STR_NET_TURN_OFF]     = "DESACTIVAR",
    [GUI_STR_NET_CLIENT_TITLE] = "La Wi-Fi sigue activa",
    [GUI_STR_NET_CLIENT_BODY]  = "Un cliente remoto lo recibe todo por Wi-Fi (MQTT). El modo se cambia en el portal de configuración.",
    [GUI_STR_NET_OK]           = "OK",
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

// The table's own formats (one %s, one %d; strings_test checks every language)
int GUI_format_setup_hint_lang(GUI_Lang lang, char* buf, size_t n, const char* ap_name) {
    return snprintf(buf, n, GUI_tr_lang(lang, GUI_STR_NET_SETUP_HINT2), ap_name != NULL ? ap_name : "");
}

int GUI_format_setup_hint(char* buf, size_t n, const char* ap_name) {
    return GUI_format_setup_hint_lang(current_lang, buf, n, ap_name);
}

int GUI_format_closes_in_lang(GUI_Lang lang, char* buf, size_t n, int minutes) {
    return snprintf(buf, n, GUI_tr_lang(lang, GUI_STR_NET_CLOSES_IN), minutes);
}

int GUI_format_closes_in(char* buf, size_t n, int minutes) {
    return GUI_format_closes_in_lang(current_lang, buf, n, minutes);
}
