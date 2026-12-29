# rcheevos 12.5.0

From https://github.com/RetroAchievements/rcheevos at b40040b43effce01d8f5f17cf42d7ee869b711f4, unchanged: `include/` and
`src/{api,client,runtime,util}` and `src/hash/rc_hash_internal.h`, which the loader includes (not the disc hashing itself, the libretro glue or the Windows project files). MIT
(`LICENSE`).

RetroAchievements' own client: it reads a set's conditions, decides when an achievement is earned and says what to send
to the site. `port/achievements/` gives it the game's memory and the network.
