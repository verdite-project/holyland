// port/include/port/coop.h in a build without co-op's submodules (cmake/verdite_online.cmake): there is no room.
#include "port/coop.h"

int port_coop_available(void) { return 0; }
PortCoopState port_coop_state(void) { return PORT_COOP_OFF; }
int port_coop_hosting(void) { return 0; }
void port_coop_ask_host(void) {}
void port_coop_ask_join(const char *) {}
void port_coop_ask_leave(void) {}
int port_coop_code_valid(const char *) { return 0; }
int port_coop_code_own(const char *) { return 0; }
void port_coop_cannot_open_yet(PortCoopWait) {}
void port_coop_rules(PortCoopRules *rules) { *rules = {}; }
int port_coop_public(void) { return 0; }
int port_coop_party(PortCoopParty *) { return 0; }
PortCoopRooms port_coop_want_rooms(void) { return PORT_COOP_ROOMS_FAILED; }
void port_coop_retry_rooms(void) {}
int port_coop_public_room(int, PortCoopPublicRoom *) { return 0; }
void port_coop_ask_visit(int) {}
int port_coop_friend(int, PortCoopFriend *) { return 0; }
PortCoopFall port_coop_fall(char *, size_t, unsigned int *) { return PORT_COOP_STANDING; }
void port_coop_tell_view(const PortCoopView *) {}
int port_coop_take_visit(uint64_t *) { return 0; }
const char *port_coop_code(void) { return ""; }
const char *port_coop_status(void) { return ""; }
int port_coop_player_name(int, char *, size_t) { return 0; }
void port_coop_ask_send_away(int) {}
PortCoopRequest port_coop_request(void) { return PORT_COOP_NO_REQUEST; }
void port_coop_open(void) {}
void port_coop_close(const char *) {}
PortCoopStage port_coop_stage(void) { return PORT_COOP_STAGE_NONE; }
int port_coop_holds_game(void) { return 0; }
int port_coop_poll(int) { return 0; }
void port_coop_share(const PortCoopRegion *, int) {}
int port_coop_shared(void) { return 0; }
void port_coop_stand(const PortCoopPlace *) {}
uint32_t port_coop_arrival(PortCoopPlace *place) { *place = {}; return 0; }
int port_coop_arrival_stays(void) { return 0; }
void port_coop_arrived(void) {}
void port_coop_tell_pose(const PortCoopPose *) {}
void port_coop_tell_creatures(uint8_t, const PortCoopCreature *, int) {}
void port_coop_tell_hit(uint8_t, uint8_t, uint8_t, int) {}
void port_coop_tell_shot(const PortCoopShot *) {}
void port_coop_tell_cast(const PortCoopCast *) {}
void port_coop_tell_world(void) {}
void port_coop_ask_save(void) {}
void port_coop_tell_saved(void) {}
void port_coop_wipe(void) {}
void port_coop_welcome_all(void) {}
int port_coop_take_save(void) { return 0; }
int port_coop_take_saved(void) { return 0; }
int port_coop_take_wipe(void) { return 0; }
int port_coop_next_hit(uint8_t *, uint8_t *, uint8_t *, int *) { return 0; }
int port_coop_next_shot(PortCoopShot *) { return 0; }
int port_coop_next_cast(PortCoopCast *, uint64_t *) { return 0; }
void port_coop_tell_news(const PortCoopNews *) {}
int port_coop_next_news(PortCoopNews *) { return 0; }
void port_coop_wear(const uint16_t[PORT_COOP_GEAR_SLOTS]) {}
int port_coop_worn_by_another(int, char *, size_t) { return 0; }
int port_coop_wearer_colour(int, PortCoopColour *) { return 0; }
PortCoopColour port_coop_player_colour(int) { return {255, 255, 255}; }
int port_coop_player(int, PortCoopPose *, uint64_t *) { return 0; }
int port_coop_player_count(void) { return 0; }
int port_coop_creature(uint8_t, uint8_t, uint16_t, PortCoopCreature *) { return 0; }
int port_coop_kept_read(uint32_t, void *, size_t) { return 0; }
void port_coop_kept_write(uint32_t, const void *, size_t) {}
