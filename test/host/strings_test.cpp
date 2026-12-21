// Host-side test for the screen texts (src/ui/i18n/strings.c).
//
// Build and run from the repository root (no PlatformIO needed; the table is
// C, so it is compiled as C first):
//   gcc -std=c11 -Wall -Wextra -c -o /tmp/strings.o src/ui/i18n/strings.c
//   g++ -std=c++11 -Wall -Wextra -o /tmp/strings_test test/host/strings_test.cpp /tmp/strings.o && /tmp/strings_test
//
// It also reads the generated companion fonts in src/ui/Content/assets/fonts/,
// so run it from the repository root.

#include <cstdio>
#include <cstring>
#include <string>
#include <set>
#include "../../src/ui/i18n/strings.h"
#include "../../src/ui/i18n/font_chars.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("  FAIL line %d: %s\n", __LINE__, #cond); } \
  } while (0)

#define CHECK_STR(got, want) do { \
    checks++; \
    if (strcmp((got), (want)) != 0) { failures++; printf("  FAIL line %d: '%s', expected '%s'\n", __LINE__, (got), (want)); } \
  } while (0)

#define TEST(name) printf("%s\n", name)

static const GUI_Lang ALL[GUI_LANG_COUNT] = {
  GUI_LANG_EN, GUI_LANG_DE, GUI_LANG_FR, GUI_LANG_IT, GUI_LANG_NL, GUI_LANG_ES
};

// Decodes UTF-8 into code points. False if the text is not valid UTF-8
// (bad lead byte, missing or extra continuation byte, overlong form,
// surrogate, beyond U+10FFFF).
static bool decode_utf8(const char* text, std::set<unsigned>* out) {
  const unsigned char* p = (const unsigned char*)text;
  while (*p) {
    unsigned c = *p;
    int more;
    unsigned cp, min;
    if (c < 0x80) { cp = c; more = 0; min = 0; }
    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; more = 1; min = 0x80; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; more = 2; min = 0x800; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; more = 3; min = 0x10000; }
    else return false;
    p++;
    for (int i = 0; i < more; i++, p++) {
      if ((*p & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (*p & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    if (out) out->insert(cp);
  }
  return true;
}

// Every text on the screen that comes from strings.c
static void for_each_text(void (*fn)(const char* what, const char* text)) {
  char what[64];
  for (int l = 0; l < GUI_LANG_COUNT; l++) {
    for (int id = 0; id < GUI_STR_COUNT; id++) {
      snprintf(what, sizeof what, "%s string %d", GUI_lang_code(ALL[l]), id);
      fn(what, GUI_tr_lang(ALL[l], (GUI_StringId)id));
    }
    for (int m = 1; m <= 12; m++) {
      snprintf(what, sizeof what, "%s month %d", GUI_lang_code(ALL[l]), m);
      fn(what, GUI_month_abbr(ALL[l], m));
    }
    snprintf(what, sizeof what, "%s name", GUI_lang_code(ALL[l]));
    fn(what, GUI_lang_name(ALL[l]));
  }
}

static std::set<unsigned> used_non_ascii;
static std::set<unsigned> font_chars;
static int bad_utf8 = 0;
static int missing_glyphs = 0;

static void collect(const char* what, const char* text) {
  std::set<unsigned> cps;
  if (!decode_utf8(text, &cps)) {
    bad_utf8++;
    printf("  not UTF-8: %s\n", what);
    return;
  }
  for (std::set<unsigned>::const_iterator it = cps.begin(); it != cps.end(); ++it) {
    if (*it < 0x80) continue;
    used_non_ascii.insert(*it);
    if (font_chars.count(*it) == 0) {
      missing_glyphs++;
      printf("  U+%04X in %s ('%s') is not in GUI_FONT_EXTRA_CHARS\n", *it, what, text);
    }
  }
}

// The "Opts:" line of a generated font names the letters it holds
// (--symbols ...); it must be exactly GUI_FONT_EXTRA_CHARS
static bool font_file_has_chars(const char* path) {
  FILE* f = fopen(path, "r");
  if (!f) {
    printf("  cannot open %s (run from the repository root)\n", path);
    return false;
  }
  char line[1024];
  bool ok = false;
  std::string want = std::string("--symbols ") + GUI_FONT_EXTRA_CHARS + " ";
  while (fgets(line, sizeof line, f)) {
    if (strstr(line, " * Opts:") == line) {
      ok = strstr(line, want.c_str()) != NULL;
      if (!ok) printf("  %s: %s", path, line);
      break;
    }
  }
  fclose(f);
  return ok;
}

int main() {
  TEST("every language has every text, not empty");
  {
    int missing = 0;
    for (int l = 0; l < GUI_LANG_COUNT; l++) {
      for (int id = 0; id < GUI_STR_COUNT; id++) {
        const char* t = GUI_tr_entry(ALL[l], (GUI_StringId)id);
        if (t == NULL || t[0] == '\0') {
          missing++;
          printf("  %s: string %d missing\n", GUI_lang_code(ALL[l]), id);
        }
      }
      for (int m = 1; m <= 12; m++) CHECK(GUI_month_abbr(ALL[l], m)[0] != '\0');
      CHECK(GUI_lang_name(ALL[l])[0] != '\0');
    }
    CHECK(missing == 0);
  }

  TEST("UTF-8, and every letter outside ASCII is in the fonts' character list");
  {
    CHECK(decode_utf8(GUI_FONT_EXTRA_CHARS, &font_chars));
    bool list_ascii_free = true;
    for (std::set<unsigned>::const_iterator it = font_chars.begin(); it != font_chars.end(); ++it) {
      if (*it < 0x80) list_ascii_free = false;
    }
    CHECK(list_ascii_free);   // ASCII is in the original fonts
    for_each_text(collect);
    CHECK(bad_utf8 == 0);
    CHECK(missing_glyphs == 0);
    // No letter in the list that no text needs (it would only cost flash)
    int unused = 0;
    for (std::set<unsigned>::const_iterator it = font_chars.begin(); it != font_chars.end(); ++it) {
      if (used_non_ascii.count(*it) == 0) { unused++; printf("  U+%04X is in the list but not used\n", *it); }
    }
    CHECK(unused == 0);
    printf("  %d letters outside ASCII\n", (int)used_non_ascii.size());
  }

  TEST("companion fonts are generated from the current character list");
  {
    CHECK(font_file_has_chars("src/ui/Content/assets/fonts/defaultsmall_1_extra.c"));
    CHECK(font_file_has_chars("src/ui/Content/assets/fonts/largebold_1_extra.c"));
    CHECK(font_file_has_chars("src/ui/Content/assets/fonts/lv_font_montserrat_14_extra.c"));
  }

  TEST("filter line: fits its buffer, singular for 1 day");
  {
    static const int days[] = { 0, 1, 2, 45, 999 };
    for (int l = 0; l < GUI_LANG_COUNT; l++) {
      for (unsigned i = 0; i < sizeof days / sizeof days[0]; i++) {
        char buf[GUI_FILTER_LINE_MAX];
        int n = GUI_format_filter_line_lang(ALL[l], buf, sizeof buf, days[i]);
        CHECK(n > 0 && n < (int)sizeof buf);
        CHECK(strchr(buf, '\n') != NULL);
      }
    }
    char buf[GUI_FILTER_LINE_MAX];
    GUI_format_filter_line_lang(GUI_LANG_EN, buf, sizeof buf, 45); CHECK_STR(buf, "Filter change\nin 45 days");
    GUI_format_filter_line_lang(GUI_LANG_EN, buf, sizeof buf, 1);  CHECK_STR(buf, "Filter change\nin 1 day");
    GUI_format_filter_line_lang(GUI_LANG_EN, buf, sizeof buf, 0);  CHECK_STR(buf, "Filter change\nin 0 days");
    GUI_format_filter_line_lang(GUI_LANG_DE, buf, sizeof buf, 45); CHECK_STR(buf, "Filterwechsel\nin 45 Tagen");
    GUI_format_filter_line_lang(GUI_LANG_DE, buf, sizeof buf, 1);  CHECK_STR(buf, "Filterwechsel\nin 1 Tag");
    GUI_format_filter_line_lang(GUI_LANG_FR, buf, sizeof buf, 45); CHECK_STR(buf, "Changer filtres\ndans 45 jours");
    GUI_format_filter_line_lang(GUI_LANG_FR, buf, sizeof buf, 1);  CHECK_STR(buf, "Changer filtres\ndans 1 jour");
    GUI_format_filter_line_lang(GUI_LANG_IT, buf, sizeof buf, 45); CHECK_STR(buf, "Cambio filtri\ntra 45 giorni");
    GUI_format_filter_line_lang(GUI_LANG_IT, buf, sizeof buf, 1);  CHECK_STR(buf, "Cambio filtri\ntra 1 giorno");
    GUI_format_filter_line_lang(GUI_LANG_NL, buf, sizeof buf, 999); CHECK_STR(buf, "Filters vervangen\nover 999 dagen");
    GUI_format_filter_line_lang(GUI_LANG_NL, buf, sizeof buf, 1);  CHECK_STR(buf, "Filters vervangen\nover 1 dag");
    GUI_format_filter_line_lang(GUI_LANG_ES, buf, sizeof buf, 45); CHECK_STR(buf, "Cambiar filtros\nen 45 días");
    GUI_format_filter_line_lang(GUI_LANG_ES, buf, sizeof buf, 1);  CHECK_STR(buf, "Cambiar filtros\nen 1 día");
    // Too small a buffer: cut, still terminated, needed length returned
    char tiny[8];
    int n = GUI_format_filter_line_lang(GUI_LANG_EN, tiny, sizeof tiny, 45);
    CHECK(n == (int)strlen("Filter change\nin 45 days"));
    CHECK(strlen(tiny) == sizeof tiny - 1);
  }

  TEST("date: every month in every language fits its buffer");
  {
    for (int l = 0; l < GUI_LANG_COUNT; l++) {
      for (int m = 1; m <= 12; m++) {
        char buf[GUI_DATE_MAX];
        int n = GUI_format_date_lang(ALL[l], buf, sizeof buf, 28, m, 2026);
        CHECK(n > 0 && n < (int)sizeof buf);
      }
    }
    char buf[GUI_DATE_MAX];
    GUI_format_date_lang(GUI_LANG_EN, buf, sizeof buf, 20, 12, 2026); CHECK_STR(buf, "20 Dec. 2026");
    GUI_format_date_lang(GUI_LANG_DE, buf, sizeof buf, 20, 12, 2026); CHECK_STR(buf, "20. Dez. 2026");
    GUI_format_date_lang(GUI_LANG_FR, buf, sizeof buf, 20, 12, 2026); CHECK_STR(buf, "20 déc. 2026");
    GUI_format_date_lang(GUI_LANG_IT, buf, sizeof buf, 20, 12, 2026); CHECK_STR(buf, "20 dic 2026");
    GUI_format_date_lang(GUI_LANG_NL, buf, sizeof buf, 20, 12, 2026); CHECK_STR(buf, "20 dec. 2026");
    GUI_format_date_lang(GUI_LANG_ES, buf, sizeof buf, 20, 12, 2026); CHECK_STR(buf, "20 dic 2026");
    // Two-digit day, as strftime("%d") before
    GUI_format_date_lang(GUI_LANG_EN, buf, sizeof buf, 2, 9, 2025); CHECK_STR(buf, "02 Sep. 2025");
    GUI_format_date_lang(GUI_LANG_DE, buf, sizeof buf, 3, 3, 2026); CHECK_STR(buf, "03. März 2026");
    GUI_format_date_lang(GUI_LANG_FR, buf, sizeof buf, 15, 8, 2026); CHECK_STR(buf, "15 août 2026");
    CHECK_STR(GUI_month_abbr(GUI_LANG_EN, 0), "");
    CHECK_STR(GUI_month_abbr(GUI_LANG_EN, 13), "");
  }

  TEST("network screen: one %s / one %d in each format, nothing else for printf");
  {
    for (int l = 0; l < GUI_LANG_COUNT; l++) {
      const char* hint = GUI_tr_entry(ALL[l], GUI_STR_NET_SETUP_HINT2);
      const char* closes = GUI_tr_entry(ALL[l], GUI_STR_NET_CLOSES_IN);
      CHECK(hint != NULL && closes != NULL);
      if (hint == NULL || closes == NULL) continue;
      const char* p = strchr(hint, '%');
      CHECK(p != NULL && p[1] == 's' && strchr(p + 1, '%') == NULL);
      p = strchr(closes, '%');
      CHECK(p != NULL && p[1] == 'd' && strchr(p + 1, '%') == NULL);
      // No other text of the screen is a format
      for (int id = GUI_STR_NETWORK; id < GUI_STR_COUNT; id++) {
        if (id == GUI_STR_NET_SETUP_HINT2 || id == GUI_STR_NET_CLOSES_IN) continue;
        CHECK(strchr(GUI_tr_lang(ALL[l], (GUI_StringId)id), '%') == NULL);
      }
      char buf[GUI_SETUP_HINT_MAX];
      const char* longest = "12345678901234567890123456789012";   // 32 bytes, the longest SSID
      int n = GUI_format_setup_hint_lang(ALL[l], buf, sizeof buf, longest);
      CHECK(n > 0 && n < (int)sizeof buf);
      char cbuf[GUI_CLOSES_IN_MAX];
      n = GUI_format_closes_in_lang(ALL[l], cbuf, sizeof cbuf, 999);
      CHECK(n > 0 && n < (int)sizeof cbuf);
    }
    char buf[GUI_SETUP_HINT_MAX];
    GUI_format_setup_hint_lang(GUI_LANG_EN, buf, sizeof buf, "ComfoSense-A1B2");
    CHECK_STR(buf, "START opens the Wi-Fi ComfoSense-A1B2 for 10 minutes.");
    GUI_format_setup_hint_lang(GUI_LANG_DE, buf, sizeof buf, "ComfoSense-A1B2");
    CHECK_STR(buf, "STARTEN öffnet das WLAN ComfoSense-A1B2 für 10 Minuten.");
    GUI_format_setup_hint_lang(GUI_LANG_ES, buf, sizeof buf, NULL);
    CHECK_STR(buf, "INICIAR abre la Wi-Fi  durante 10 minutos.");
    GUI_format_closes_in_lang(GUI_LANG_EN, buf, sizeof buf, 9);  CHECK_STR(buf, "Closes in 9 min");
    GUI_format_closes_in_lang(GUI_LANG_DE, buf, sizeof buf, 9);  CHECK_STR(buf, "Endet in 9 Min.");
    GUI_format_closes_in_lang(GUI_LANG_FR, buf, sizeof buf, 10); CHECK_STR(buf, "Fermeture dans 10 min");
    // The start button's word opens the hint (texts.json, approved together)
    for (int l = 0; l < GUI_LANG_COUNT; l++) {
      const char* start = GUI_tr_lang(ALL[l], GUI_STR_NET_START);
      CHECK(strncmp(GUI_tr_lang(ALL[l], GUI_STR_NET_SETUP_HINT2), start, strlen(start)) == 0);
    }
    CHECK_STR(GUI_tr_lang(GUI_LANG_EN, GUI_STR_NETWORK), "NETWORK");
    CHECK_STR(GUI_tr_lang(GUI_LANG_FR, GUI_STR_NET_STOP), "ARRÊTER");
    CHECK_STR(GUI_tr_lang(GUI_LANG_ES, GUI_STR_NET_OFF_TITLE), "¿Desactivar la Wi-Fi?");
    CHECK_STR(GUI_tr_lang(GUI_LANG_IT, GUI_STR_NET_TIME_UNIT), "unità di ventilazione");
    CHECK_STR(GUI_tr_lang(GUI_LANG_EN, GUI_STR_DIMMING_OFF_NOTE), "Dimming is switched off in the setup portal");
    CHECK(strstr(GUI_tr_lang(GUI_LANG_DE, GUI_STR_DIMMING_OFF_NOTE), "secrets.h") == NULL);
  }

  TEST("language codes and names");
  {
    for (int l = 0; l < GUI_LANG_COUNT; l++) {
      CHECK(GUI_lang_from_code(GUI_lang_code(ALL[l])) == ALL[l]);
    }
    CHECK_STR(GUI_lang_code(GUI_LANG_EN), "en");
    CHECK_STR(GUI_lang_code(GUI_LANG_DE), "de");
    CHECK_STR(GUI_lang_code(GUI_LANG_FR), "fr");
    CHECK_STR(GUI_lang_code(GUI_LANG_IT), "it");
    CHECK_STR(GUI_lang_code(GUI_LANG_NL), "nl");
    CHECK_STR(GUI_lang_code(GUI_LANG_ES), "es");
    CHECK(GUI_lang_from_code("pt") == GUI_LANG_EN);
    CHECK(GUI_lang_from_code("") == GUI_LANG_EN);
    CHECK(GUI_lang_from_code("DE") == GUI_LANG_EN);   // codes are lower case
    CHECK(GUI_lang_from_code(NULL) == GUI_LANG_EN);
    CHECK_STR(GUI_lang_name(GUI_LANG_EN), "ENGLISH");
    CHECK_STR(GUI_lang_name(GUI_LANG_FR), "FRANÇAIS");
    CHECK_STR(GUI_lang_name(GUI_LANG_NL), "NEDERLANDS");
    CHECK_STR(GUI_lang_name(GUI_LANG_ES), "ESPAÑOL");
  }

  TEST("next language: EN DE FR IT NL ES, then back to EN");
  {
    GUI_Lang l = GUI_LANG_EN;
    static const GUI_Lang order[] = { GUI_LANG_DE, GUI_LANG_FR, GUI_LANG_IT, GUI_LANG_NL, GUI_LANG_ES, GUI_LANG_EN };
    for (unsigned i = 0; i < sizeof order / sizeof order[0]; i++) {
      l = GUI_lang_next(l);
      CHECK(l == order[i]);
    }
    CHECK(GUI_lang_next(GUI_LANG_ES) == GUI_LANG_EN);
  }

  TEST("current language");
  {
    CHECK(GUI_get_lang() == GUI_LANG_EN);
    GUI_set_lang(GUI_LANG_DE);
    CHECK(GUI_get_lang() == GUI_LANG_DE);
    CHECK_STR(GUI_tr(GUI_STR_PROFILE_COOL), "KÜHL");
    CHECK_STR(GUI_tr(GUI_STR_BOOST), "BOOST");
    char buf[GUI_DATE_MAX];
    GUI_format_date(buf, sizeof buf, 1, 5, 2026);
    CHECK_STR(buf, "01. Mai 2026");
    GUI_set_lang((GUI_Lang)42);   // not a language: English
    CHECK(GUI_get_lang() == GUI_LANG_EN);
    CHECK_STR(GUI_tr(GUI_STR_PROFILE_COOL), "COOL");
    CHECK_STR(GUI_tr((GUI_StringId)GUI_STR_COUNT), "");
    CHECK(GUI_tr_entry(GUI_LANG_EN, (GUI_StringId)GUI_STR_COUNT) == NULL);
  }

  TEST("English follows Zehnder's naming");
  {
    CHECK_STR(GUI_tr_lang(GUI_LANG_EN, GUI_STR_PROFILE_COOL), "COOL");
    CHECK_STR(GUI_tr_lang(GUI_LANG_EN, GUI_STR_PROFILE_WARM), "WARM");
    CHECK_STR(GUI_tr_lang(GUI_LANG_EN, GUI_STR_FAN_EXTRACT), "EXTRACT");
    CHECK_STR(GUI_tr_lang(GUI_LANG_EN, GUI_STR_AVOIDED_HEATING), "AVOIDED HEAT.");
  }

  printf("\n%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
