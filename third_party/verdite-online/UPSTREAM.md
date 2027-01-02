verdite-online: a room of peers through the Verdite online service, over WebRTC data channels relayed by TURN.

From Verdite1 (`online/client` and `online/protocol/PROTOCOL.md` at ddc8348b), without its records and floor meshes.
Changed here:

- `vo_config.root_certificates`: Mbed TLS knows none by itself, so the game names them.
- A service that names no relay is refused unless it is on this computer: a direct connection would show each player
  the other's address.
- What a peer sends between two `vo_poll`s is bounded; one that sends more is dropped.
- `vo_remove`, `VO_ERROR_REMOVED`, and the note of a listed room (`vo_describe`, `vo_listed_room.note`): the service's `remove` frame
  and `note` field, which an older service answers with an error and ignores.
- `vo_drop`: ends the connection to one peer.
- The tests run without doctest (`tests/doctest/doctest.h` has the macros they use).
- `src/session.cpp`: no WebSocket ping of the library's own; built with Mbed TLS, libdatachannel ends an idle connection at it.
- `src/session.cpp`: a first connection not open after 5 s is made again, up to 6 times (`connect_again`): the relay sometimes
  leaves one side's request unanswered.
- Built with a copy of libdatachannel's `websocket.cpp` that checks the service's certificate on Windows too, where the library
  turns the check off (`cmake/verdite_online.cmake`, `tests/coop_certificates_test.cpp`).
