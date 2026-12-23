#include "lang.h"
#include "store.h"

#include <Preferences.h>
#include <string.h>

// ---- checks of texts.h, at build time ----
namespace
{
  constexpr bool   ascii(const char *s) { return !*s || ((unsigned char) *s >= 0x20 && (unsigned char) *s < 0x7F && ascii(s + 1)); }

  // % formats: the same conversions in the same order ("%lu", "%02u", "%%", ...)
  constexpr bool        conv(char c) { return (c >= 'a' && c <= 'z' && c != 'l' && c != 'h') || (c >= 'A' && c <= 'Z') || c == '%'; }
  constexpr const char *next_pct(const char *s) { return !*s || *s == '%' ? s : next_pct(s + 1); }
  constexpr const char *spec_end(const char *s) { return !*s || conv(*s) ? s : spec_end(s + 1); }   // s: after the '%'
  constexpr const char *after(const char *s) { return *s ? s + 1 : s; }
  constexpr bool        spec_eq(const char *a, const char *b) { return *a != *b ? false : (!*a || conv(*a)) ? true : spec_eq(a + 1, b + 1); }
  constexpr bool        fmt_at(const char *a, const char *b)   // a, b: at a '%' or at the end
  {
    return (!*a || !*b) ? (!*a && !*b)
                        : spec_eq(a + 1, b + 1) && fmt_at(next_pct(after(spec_end(a + 1))), next_pct(after(spec_end(b + 1))));
  }
  constexpr bool same_fmt(const char *a, const char *b) { return fmt_at(next_pct(a), next_pct(b)); }

  // Characters on the screen; a % format counts as one (texts.h leaves room for longer values)
  constexpr size_t clen(const char *s) { return !*s ? 0 : *s == '%' ? 1 + clen(after(spec_end(s + 1))) : 1 + clen(s + 1); }

  // every language column against English: length, ASCII, the same % formats
  constexpr bool fits(size_t max, const char *s) { return clen(s) <= max; }
#define LDFU_TEXT_CHECK(id, max, en, cs, sk, de, pl)                                                       \
  static_assert(fits(max, en), "texts.h " #id ": English longer than " #max);                              \
  static_assert(fits(max, cs), "texts.h " #id ": Czech longer than " #max);                                \
  static_assert(fits(max, sk), "texts.h " #id ": Slovak longer than " #max);                               \
  static_assert(fits(max, de), "texts.h " #id ": German longer than " #max);                               \
  static_assert(fits(max, pl), "texts.h " #id ": Polish longer than " #max);                               \
  static_assert(ascii(en) && ascii(cs) && ascii(sk) && ascii(de) && ascii(pl),                             \
                "texts.h " #id ": only ASCII (no diacritics)");                                            \
  static_assert(same_fmt(en, cs) && same_fmt(en, sk) && same_fmt(en, de) && same_fmt(en, pl),             \
                "texts.h " #id ": the % formats differ");
  LDFU_TEXTS(LDFU_TEXT_CHECK)
#undef LDFU_TEXT_CHECK

  struct Text { const char *t[lang::COUNT]; };
  const Text TEXTS[] = {
#define LDFU_TEXT_ROW(id, max, ...) { { __VA_ARGS__ } },
    LDFU_TEXTS(LDFU_TEXT_ROW)
#undef LDFU_TEXT_ROW
  };
  static_assert(sizeof(TEXTS) / sizeof(TEXTS[0]) == T_COUNT, "texts.h: one row per text");

  const char *const CODES[lang::COUNT] = { "en", "cs", "sk", "de", "pl" };
  const char *const NAMES[lang::COUNT] = { "English", "Cestina", "Slovencina", "Deutsch", "Polski" };

  const char *const SITES[site::COUNT] = { "ldfu", "cz" };

  lang::Id s_lang = lang::EN;
  bool     s_chosen;
  site::Id s_site = site::LDFU;
  Preferences s_prefs;

  // An updater that ran an older version already: settings or firmware kept.
  bool used_before()
  {
    Preferences p;
    bool used = false;
    if (p.begin("ldfuwifi", true))
    {
      used = p.isKey("pass") || p.isKey("mode") || p.isKey("n0s");
      p.end();
    }
    if (!used && p.begin("ldfu", true))
    {
      used = p.isKey("freq") || p.isKey("power") || p.isKey("extra") || p.isKey("lna") || p.isKey("blepin");
      p.end();
    }
    return used || store::count() > 0;
  }
}

void lang::begin()
{
  s_prefs.begin("ldfuui", false);
  // The site first (it looks at the language key): the first start of 1.2.0rc.3
  // or newer keeps cz on an updater in use (1.2.0rc.1/2 kept a language, older
  // ones settings or firmware); a new one starts with ldfu.
  if (s_prefs.isKey("site"))
  {
    uint8_t const s = s_prefs.getUChar("site", site::LDFU);
    s_site = s < site::COUNT ? (site::Id) s : site::LDFU;
  }
  else
  {
    s_site = s_prefs.isKey("lang") || used_before() ? site::CZ : site::LDFU;
    s_prefs.putUChar("site", s_site);
  }
  if (s_prefs.isKey("lang"))
  {
    uint8_t const l = s_prefs.getUChar("lang", EN);
    s_lang = l < COUNT ? (Id) l : EN;
    s_chosen = s_prefs.getBool("chosen", false);
    return;
  }
  // The first start of 1.2.0 or newer: an updater in use keeps Czech (all of
  // them spoke only Czech before); a new one starts in English and asks.
  if (used_before()) { s_lang = CS; s_chosen = true; }
  else { s_lang = EN; s_chosen = false; }
  s_prefs.putUChar("lang", s_lang);
  s_prefs.putBool("chosen", s_chosen);
}

lang::Id lang::get() { return s_lang; }
bool     lang::chosen() { return s_chosen; }

void lang::set(Id id)
{
  if (id >= COUNT) return;
  s_lang = id;
  s_chosen = true;
  s_prefs.putUChar("lang", s_lang);
  s_prefs.putBool("chosen", true);
}

const char *lang::code(Id id) { return id < COUNT ? CODES[id] : CODES[EN]; }
const char *lang::name(Id id) { return id < COUNT ? NAMES[id] : NAMES[EN]; }

bool lang::parse(const char *code, Id *out)
{
  if (!code) return false;
  for (uint8_t i = 0; i < COUNT; i++)
    if (!strcmp(code, CODES[i]) || (i == CS && !strcmp(code, "cz"))) { *out = (Id) i; return true; }
  return false;
}

const char *lang::codes() { return "en,cs,sk,de,pl"; }

site::Id site::get() { return s_site; }

void site::set(Id id)
{
  if (id >= COUNT) return;
  s_site = id;
  s_prefs.putUChar("site", s_site);
}

const char *site::code(Id id) { return id < COUNT ? SITES[id] : SITES[LDFU]; }

bool site::parse(const char *code, Id *out)
{
  if (!code) return false;
  for (uint8_t i = 0; i < COUNT; i++)
    if (!strcmp(code, SITES[i])) { *out = (Id) i; return true; }
  return false;
}

const char *tr(Txt t)
{
  if (t >= T_COUNT) return "";
  const char *s = TEXTS[t].t[s_lang];
  return s && *s ? s : TEXTS[t].t[lang::EN];
}
