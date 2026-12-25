/* verdot_game.h: PC-only. What happens in the game, told to mods' scripts (game/verdot_game.c, port/verdot.h). Called
   by the game's code (in patches/) on the game's thread; nothing happens when no scripts run. */
#ifndef KF_VERDOT_GAME_H
#define KF_VERDOT_GAME_H

#include "entity/entity.h"
#include "model/model.h"
#include "port/verdot.h"

void Verdot_Poll(void);                          /* each game frame (Quick_PollGame) */

/* Told after it has happened */
void Verdot_ItemUsed(int item);                  /* Player_UseItem: a carried item used */
void Verdot_ItemPickedUp(int item);              /* MapItem_PickupTake: an item lying about or in a chest */
/* Attack_HitEntity: an enemy lost HP; by_weapon: to the player's weapon; magic: the row of param/magic.prm of the
   player's magic that hit it, -1: not the player's magic */
void Verdot_EnemyHurt(Entity *enemy, int damage, int by_weapon, int magic);
void Verdot_MagicCast(int magic);                /* Player_CastMagic: the player cast magic (paid for it): its row */
void Verdot_ObjectSignalled(MapObject *object, int signal); /* MapObject_Signal */
void Verdot_ObjectStruck(MapObject *object, int magic);     /* Attack_HitMapObject: by the player; magic: the row of
                                                               param/magic.prm that struck, -1: the weapon */
void Verdot_PlayerHit(int damage);               /* Player_TakeDamage */

/* Asked before the game does it: what a script says instead, or what was given */
int Verdot_UsePressed(void);                     /* Player_Update: the use button was pressed (GameStatus.bit1); 0: the
                                                    game does nothing with it */
int Verdot_EnemyHurting(Entity *enemy, int damage, int by_weapon, int magic); /* Attack_HitEntity: the damage */
int Verdot_PlayerHurting(int damage, const void *attacker); /* Attack_HitPlayer: the damage; attacker: the request's owner */
int Verdot_MagicCasting(int magic, int cost);    /* Player_CastMagic: the MP it takes, -1: it is not cast */
PortVerdotUse Verdot_ItemUsing(int item, int used_up); /* Player_UseItem */

/* An enemy's handle for the scripts (port/verdot.h), -1: not one of entity_pool's; and its place there, -1 likewise */
int64_t Verdot_EnemyHandle(Entity *entity);
int Verdot_EnemyPlace(const Entity *entity);

#endif
