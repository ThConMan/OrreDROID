/* The launcher link: one local connection between the game and the launcher that started it, for what the launcher asks
 * of the running game and what the game tells it (host/launcherlink.c). Both games have it.
 *
 * The launcher listens on 127.0.0.1 and sets COLO_LINK=port:token; the game connects as it starts and says
 * "hello link=1 token=... game=colosseum|xd caps=...". Unset, or nobody there, there is no link and the game plays as it
 * always did. With COLO_LINK_FILE too (a file holding the port:token the launcher listens on now), a game whose launcher
 * has gone links again to the next one opened, by the file. A message is a line of text, a verb and then key=value words, ended by \n; with bytes=N in it, N bytes of
 * data follow the line. A verb nobody handles is let go, so either side can be newer than the other.
 *
 * Everything runs on the game's own thread: colo_launcher_frame (host/vi.c, each retrace) sends what is waiting and reads
 * what has come, and calls each message's handler there. A handler only notes what it was asked: the work is done where
 * the game is safe to change (Shadowtrade's at the field's frame, host/shadowtrade.c), and its answer sent from there. */
#ifndef LAUNCHERLINK_H
#define LAUNCHERLINK_H
#include "colo.h"

#define COLO_LINK_VERSION 1

/* a message from the launcher: its whole line (verb first, no \n) and its data (size 0 without bytes=) */
typedef void (*ColoLinkHandler)(const char* line, const u8* data, u32 size);

/* connected to the launcher (COLO_LINK set, connected, not closed since) */
int colo_launcher_linked(void);
/* which link this is (1 the first, 2 linked again after the launcher went: COLO_LINK_FILE), 0 when not linked; what one
 * launcher sent isn't for the next */
u32 colo_launcher_link_number(void);
/* COLO_LINK is set: the launcher wants a link (whether or not it is up) */
int colo_launcher_wanted(void);
/* handler for a verb (a few at most; set once, before or after the link is up) */
void colo_launcher_handle(const char* verb, ColoLinkHandler handler);
/* a message: line is the verb and its words without bytes= or \n; data (size bytes) follows it when size > 0.
 * Queued and sent as the connection takes it; 0 when there is no link (or the queue is past its limit: link closed). */
int colo_launcher_send(const char* line, const void* data, u32 size);
/* bytes queued and not sent yet: a part of the game with a lot to send (a whole save) waits while this is high */
u32 colo_launcher_queued(void);
/* the value of key=value in a line, into out (0 when it isn't there) */
int colo_launcher_word(const char* line, const char* key, char* out, size_t n);
/* each retrace (host/vi.c) */
void colo_launcher_frame(void);
#endif
