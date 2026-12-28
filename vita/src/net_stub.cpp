// Replaces runtime/src/net/air.cpp and online.cpp: no local wireless and no online play yet. The
// games then see nobody nearby and no internet connection.
#include "net/air.h"
#include "net/online.h"

namespace net {
bool air_start() { return false; }
void air_send(const void *, size_t) {}
bool air_recv(std::vector<uint8_t> &) { return false; }
bool air_wanted() { return false; }
} // namespace net

namespace online {
bool enabled() { return false; }
const Account &account() {
    static const Account none;
    return none;
}
GameAuth login(uint32_t, uint64_t, uint32_t, uint32_t) { return {}; }
uint64_t friend_code_of(uint32_t) { return 0; }
} // namespace online
