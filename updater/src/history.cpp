#include "history.h"
#include "util.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

static const char *PATH = "/hist.txt";
static const char *PATH_TMP = "/hist.tmp";
#define HIST_LINE 200
#define TIME_VALID 1700000000u   // 2023-11: anything earlier is the clock since the start

namespace
{
  // stat() instead of LittleFS.exists()/open(): no error line in the log for a missing file
  bool has_file()
  {
    struct stat st;
    return stat("/littlefs/hist.txt", &st) == 0;
  }

  // JSON-safe copy of a message or a file name (both come from this firmware or clean_name)
  void safe(char *dst, size_t cap, const char *src)
  {
    size_t n = 0;
    for (; src && *src && n + 1 < cap; src++)
      if (*src != '"' && *src != '\\' && (unsigned char) *src >= 0x20) dst[n++] = *src;
    dst[n] = 0;
  }

  int count_lines()
  {
    if (!has_file()) return 0;
    File f = LittleFS.open(PATH, "r");
    if (!f) return 0;
    int n = 0;
    while (f.available()) if (f.read() == '\n') n++;
    f.close();
    return n;
  }

  // keeps the newest `keep` lines
  void trim(int keep)
  {
    int const n = count_lines();
    if (n <= keep) return;
    File in = LittleFS.open(PATH, "r");
    File out = LittleFS.open(PATH_TMP, "w");
    if (!in || !out) { if (in) in.close(); if (out) out.close(); return; }
    int line = 0;
    while (in.available())
    {
      int const c = in.read();
      if (line >= n - keep) out.write((uint8_t) c);
      if (c == '\n') line++;
    }
    in.close();
    out.close();
    LittleFS.remove(PATH);
    LittleFS.rename(PATH_TMP, PATH);
  }
}

void history::set_time(uint32_t unix_s)
{
  if (unix_s < TIME_VALID) return;
  struct timeval tv = { (time_t) unix_s, 0 };
  settimeofday(&tv, nullptr);
}

uint32_t history::now()
{
  time_t const t = time(nullptr);
  return t >= (time_t) TIME_VALID ? (uint32_t) t : 0;
}

void history::add(const Entry &e)
{
  char name[80], msg[90];
  safe(name, sizeof(name), e.name);
  safe(msg, sizeof(msg), e.msg);
  char line[HIST_LINE + 60];
  snprintf(line, sizeof(line),
           "\"t\":%lu,\"id\":\"%08lX\",\"board\":%u,\"name\":\"%s\",\"type\":\"%s\",\"size\":%lu,\"ok\":%s,"
           "\"msg\":\"%s\",\"secs\":%lu,\"rssi\":%d,\"rrssi\":%d",
           (unsigned long) now(), (unsigned long) e.id, (unsigned) e.board, name, e.bootloader ? "bl" : "app",
           (unsigned long) e.size, e.ok ? "true" : "false", msg, (unsigned long) e.secs, e.rssi, e.rrssi);
  File f = LittleFS.open(PATH, "a");
  if (!f) return;
  f.print(line);
  f.print('\n');
  f.close();
  trim(HIST_MAX);
  emit("{\"ev\":\"hist_add\",%s}", line);
}

void history::list()
{
  // newest first: read all lines (at most HIST_MAX short ones), emit backwards
  static char lines[HIST_MAX][HIST_LINE + 60];
  int n = 0;
  File f = has_file() ? LittleFS.open(PATH, "r") : File();
  if (f)
  {
    while (f.available() && n < HIST_MAX)
    {
      size_t const len = f.readBytesUntil('\n', lines[n], sizeof(lines[n]) - 1);
      lines[n][len] = 0;
      if (len) n++;
    }
    f.close();
  }
  for (int i = n - 1; i >= 0; i--) emit("{\"ev\":\"hist\",%s}", lines[i]);
  emit("{\"ev\":\"hist_end\",\"count\":%d,\"time\":%lu}", n, (unsigned long) now());
}

void history::clear()
{
  if (has_file()) LittleFS.remove(PATH);
  list();
}
