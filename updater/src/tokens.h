// LDFU updater: repeater tokens kept in the updater (NVS "ldfutok"), so an
// update needs no token typed in, from any page or device. One token per repeater id, plus one for any repeater (id 0:
// the token of the page's "command for the repeater", which the admin sends to
// several repeaters); that one expires 24 hours after it was set when the
// updater knows the time. Tokens never leave the updater: the list shows only
// the ids. A repeater that asks for no token gets none.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define TOKENS_MAX     16
#define TOKEN_ANY_SECS (24u * 60u * 60u)

namespace tokens
{
  void begin();
  bool get(uint32_t id, uint8_t *out);          // the repeater's own, else the one for any; false: none
  bool set(uint32_t id, const uint8_t *tok);    // id 0: any repeater; false: full
  bool remove(uint32_t id);
  void clear();
  void list();                                  // "token" per entry (id, or "any"; time set), then "token_end"
}
