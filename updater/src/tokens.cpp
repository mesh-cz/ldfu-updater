#include "tokens.h"
#include "config.h"
#include "history.h"
#include "util.h"

#include <Preferences.h>
#include <string.h>

namespace
{
  struct Rec
  {
    uint32_t id;    // 0: any repeater
    uint32_t at;    // Unix time it was set, 0 when unknown
    uint8_t  tok[LDFU_TOKEN_LEN];
  };

  Rec         s_rec[TOKENS_MAX];
  size_t      s_n;
  Preferences s_prefs;

  void save()
  {
    if (s_n) s_prefs.putBytes("t", s_rec, s_n * sizeof(Rec));
    else s_prefs.remove("t");
  }

  int find(uint32_t id)
  {
    for (size_t i = 0; i < s_n; i++)
      if (s_rec[i].id == id) return (int) i;
    return -1;
  }

  bool expired(const Rec &r)
  {
    uint32_t const now = history::now();
    return r.id == 0 && r.at && now && now - r.at > TOKEN_ANY_SECS;
  }
}

void tokens::begin()
{
  s_prefs.begin("ldfutok", false);
  size_t const len = s_prefs.getBytesLength("t");
  if (len && len % sizeof(Rec) == 0 && len <= sizeof(s_rec))
  {
    s_prefs.getBytes("t", s_rec, len);
    s_n = len / sizeof(Rec);
  }
}

bool tokens::get(uint32_t id, uint8_t *out)
{
  int i = id ? find(id) : -1;
  if (i < 0)
  {
    i = find(0);
    if (i >= 0 && expired(s_rec[i])) { remove(0); i = -1; }
  }
  if (i < 0) return false;
  memcpy(out, s_rec[i].tok, LDFU_TOKEN_LEN);
  return true;
}

bool tokens::set(uint32_t id, const uint8_t *tok)
{
  int i = find(id);
  if (i < 0)
  {
    if (s_n >= TOKENS_MAX) return false;
    i = (int) s_n++;
  }
  s_rec[i].id = id;
  s_rec[i].at = history::now();
  memcpy(s_rec[i].tok, tok, LDFU_TOKEN_LEN);
  save();
  return true;
}

bool tokens::remove(uint32_t id)
{
  int const i = find(id);
  if (i < 0) return false;
  s_rec[i] = s_rec[--s_n];
  save();
  return true;
}

void tokens::clear()
{
  s_n = 0;
  save();
}

void tokens::list()
{
  int const any = find(0);
  if (any >= 0 && expired(s_rec[any])) remove(0);
  for (size_t i = 0; i < s_n; i++)
  {
    if (s_rec[i].id) emit("{\"ev\":\"token\",\"id\":\"%08lX\",\"at\":%lu}", (unsigned long) s_rec[i].id, (unsigned long) s_rec[i].at);
    else emit("{\"ev\":\"token\",\"id\":\"any\",\"at\":%lu}", (unsigned long) s_rec[i].at);
  }
  emit("{\"ev\":\"token_end\",\"count\":%u,\"max\":%d}", (unsigned) s_n, TOKENS_MAX);
}
