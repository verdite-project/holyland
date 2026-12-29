// port/include/port/coop.h in a build without co-op's submodules (cmake/verdite_online.cmake): there is no room.
#include "port/coop.h"

int port_coop_available(void) { return 0; }
PortCoopState port_coop_state(void) { return PORT_COOP_OFF; }
int port_coop_hosting(void) { return 0; }
void port_coop_ask_host(void) {}
void port_coop_ask_join(const char *) {}
void port_coop_ask_leave(void) {}
int port_coop_code_valid(const char *) { return 0; }
const char *port_coop_code(void) { return ""; }
const char *port_coop_status(void) { return ""; }
int port_coop_player_name(int, char *, size_t) { return 0; }
void port_coop_ask_send_away(int) {}
PortCoopRequest port_coop_request(void) { return PORT_COOP_NO_REQUEST; }
void port_coop_open(void) {}
void port_coop_close(const char *) {}
PortCoopStage port_coop_stage(void) { return PORT_COOP_STAGE_NONE; }
int port_coop_poll(int) { return 0; }
void port_coop_share(const PortCoopRegion *, int) {}
int port_coop_shared(void) { return 0; }
void port_coop_stand(const PortCoopPlace *) {}
uint32_t port_coop_arrival(PortCoopPlace *place) { *place = {}; return 0; }
void port_coop_arrived(void) {}
void port_coop_tell_pose(const PortCoopPose *) {}
void port_coop_tell_creatures(uint8_t, const PortCoopCreature *, int) {}
void port_coop_tell_hit(uint8_t, uint8_t, uint8_t, int) {}
void port_coop_tell_world(void) {}
void port_coop_ask_save(void) {}
void port_coop_wipe(void) {}
void port_coop_welcome_all(void) {}
int port_coop_take_save(void) { return 0; }
int port_coop_take_wipe(void) { return 0; }
int port_coop_next_hit(uint8_t *, uint8_t *, uint8_t *, int *) { return 0; }
int port_coop_player(int, PortCoopPose *, uint64_t *) { return 0; }
int port_coop_player_count(void) { return 0; }
int port_coop_creature(uint8_t, uint8_t, uint16_t, PortCoopCreature *) { return 0; }
int port_coop_character_read(uint32_t, void *, size_t) { return 0; }
void port_coop_character_write(uint32_t, const void *, size_t) {}
