#ifndef PORT_CHEATS_H
#define PORT_CHEATS_H

// The cheat menu (F9, platform/gx): the game supplies its rows, and the menu
// shows and changes them. A row is a choice (OFF, 2x, ...) or a button.
// The menu calls these on its own thread; the game reads its cheats on its own.

typedef struct PortCheatRow {
	const char* section;       // the heading above the row when it starts a section, or NULL
	const char* label;
	const char* const* names;  // a choice's values, the first one being off; a button's single word
	int count;                 // a choice's number of values; 0 for a button
} PortCheatRow;

#ifdef __cplusplus
extern "C" {
#endif

int port_cheat_rows(void);
const PortCheatRow* port_cheat_row(int index);
int port_cheat_get(int index);              // a choice's value, from 0
void port_cheat_set(int index, int value);
void port_cheat_press(int index);           // a button
int port_cheat_usable(int index);           // 0: shown dim, and can't be changed now
const char* port_cheat_note(void);          // a line under the rows, or NULL
int port_cheat_note_serial(void);           // changes when the note does

#ifdef __cplusplus
}
#endif

#endif
