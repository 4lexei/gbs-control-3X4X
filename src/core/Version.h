#ifndef X3X4X_VERSION_H
#define X3X4X_VERSION_H

// (after v155i) THE FIRMWARE'S OWN VERSION, in ONE place. (The name is not FIRMWARE_VERSION: that one already exists, Rama's, a
// variable that the OLED menu and the OTA update read)
//  The status line carries it (the "fw" word at the end of the "mem" line) and the
// web puts it in the diagnostics next to its own label, so a dump says which firmware really sent it even when the browser kept an old
// copy of the page in its cache. The total dump header takes it from here too.
// A new version changes this line together with the rest of the relabel (sed of the previous label over src and webui/src).
// The log prefixes "[3x4x-vNNN]" are still literal text in many places: they could take this macro one day, so that the relabel
// touches only this file
#define X3X4X_VERSION "3x4x-v155l"

#endif
