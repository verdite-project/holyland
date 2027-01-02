/* coop_news.h: PC-only. The lines of what the others found, bought and sold for the party ("Guyra found Knight Sword"), one
   after the other when several come at once. The game's thread. */
#ifndef COOP_NEWS_H
#define COOP_NEWS_H

/* Each frame in play */
void CoopNews_Update(void);
void CoopNews_Forget(void);

#endif
