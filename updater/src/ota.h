// LDFU updater: updates its own firmware without USB. The application image
// (ldfu-updater-<board>-<version>-app.bin, the one esptool writes at 0x10000)
// is uploaded over any link like a stored firmware: put ota <size> [name],
// w <offset> <base64>..., end <crc32>. It goes straight into the other
// application partition (both partition tables have two); after the CRC32,
// the ESP-IDF image check and the board mark (a build for another board or a
// merged.bin is refused) the updater starts from it. A failed or abandoned
// upload leaves the running firmware as it is.
#pragma once
#include <stdint.h>

namespace ota
{
  bool active();                                   // an upload is running (w and end go here)
  void put(uint32_t size, const char *name);       // emits "put" or an error
  void write(uint32_t offset, const char *b64);    // emits "w" or an error
  void end(uint32_t crc);                          // emits "end" + "ota" and restarts, or an error
  void cancel();                                   // drops an upload (a new put)
  const char *mark();                              // "LDFU-UPDATER-BOARD:<board>;" (kept in the image)
}
