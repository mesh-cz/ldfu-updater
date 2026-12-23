// LDFU updater: the language of the display and of the updater's own web page.
// One setting for both, kept in NVS ("ldfuui"). A new updater starts in English
// and asks on its display (and on its page) which language to use; an updater
// updated from 1.1.x or older keeps Czech. The protocol (commands, JSON events,
// the messages in them) stays English: the pages translate it.
//
// The display texts are in texts.h, one line per text with a column per
// language; the build checks every column (length, ASCII, the same % formats).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "texts.h"

namespace lang
{
  // the order of the columns in texts.h; kept in NVS as a number: a new language goes at the end
  enum Id : uint8_t { EN, CS, SK, DE, PL, COUNT };

  void        begin();                   // after store::begin(): reads the setting (see above) and the site (below)
  Id          get();
  bool        chosen();                  // false: never chosen yet (the display and the page ask)
  void        set(Id id);                // kept; counts as chosen
  const char *code(Id id);               // "en", "cs", "sk", "de", "pl"
  const char *name(Id id);               // in its own language, ASCII for the display: "English", "Cestina", ...
  bool        parse(const char *code, Id *out);
  const char *codes();                   // "en,cs,sk,de,pl" (the "info" event)
}

// The web the updater's own page downloads firmware from and names in its
// texts: www.ldfu.eu (MeshCore + LDFU) or tools.meshcore.cz (MeshCore Czech). Kept
// in NVS ("ldfuui", next to the language). A new updater starts with ldfu; one
// updated from an older version keeps cz (it came from tools.meshcore.cz). The
// web that flashes the updater sets it ("site cz|ldfu").
namespace site
{
  enum Id : uint8_t { LDFU, CZ, COUNT };   // kept in NVS as a number

  Id          get();
  void        set(Id id);
  const char *code(Id id);                 // "ldfu", "cz"
  bool        parse(const char *code, Id *out);
}

// Display texts (texts.h): T_<name>
enum Txt : uint16_t
{
#define LDFU_TEXT_ID(id, max, ...) T_##id,
  LDFU_TEXTS(LDFU_TEXT_ID)
#undef LDFU_TEXT_ID
  T_COUNT
};

const char *tr(Txt t);   // in the current language
