/* host_bdaddr.h - one shared host BD_ADDR for every USB stick.
 *
 * Link keys are bound to the host controller address. Each dongle ships with
 * its own BD_ADDR, so a headset paired on stick A will not reconnect on stick
 * B (or the console chip) until it is paired again. We keep one canonical
 * address in /data/hearbridge/host_bdaddr and write it onto every USB adapter
 * at bring-up (CSR BCCMD PSKEY_BDADDR + warm reset; Realtek vendor config
 * offset 0x0030 via the firmware download). The console chip is never
 * rewritten, and its address is never shared: the PS5 keeps using it for the
 * DualSense, so a stick carrying it too left two radios answering to one
 * address and the pad could not reconnect. It is kept in console_bdaddr only,
 * so a stick that still carries it can be moved off it.
 *
 * host_bdaddr is "AA:BB:CC:DD:EE:FF\nusb\n". A file without the "usb" line
 * (1.4.4 and older) may hold the console's address: it is retired and its
 * address treated as the console's (headsets are paired again once).
 */
#ifndef HEARBRIDGE_HOST_BDADDR_H
#define HEARBRIDGE_HOST_BDADDR_H

#include "hci.h"

#define HB_HOST_BDADDR_PATH "/data/hearbridge/host_bdaddr"
#define HB_CONSOLE_BDADDR_PATH "/data/hearbridge/console_bdaddr"

/* 1 when a USB stick's shared address is saved (little-endian wire order).
 * Never the console's address. */
int hb_host_bdaddr_load(unsigned char out[6]);

/* Persist a USB stick's address as the shared one (wire order). 1 on success. */
int hb_host_bdaddr_save(const unsigned char addr[6]);

/* 1 when the console chip's own address is known (wire order). */
int hb_host_bdaddr_console_load(unsigned char out[6]);

/* Console chip: remember its address so no USB stick is given it. */
void hb_host_bdaddr_learn_console(hci_t hci);

/* Pure: the address a USB stick whose address is cur should carry. shared /
 * console are NULL when not saved / not known. 1 = out must be saved as the
 * shared address. */
int hb_bdaddr_usb_pick(const unsigned char *shared, const unsigned char *console,
                       const unsigned char cur[6], unsigned char out[6]);

/* Host tests only: keep both files in dir. Empty/NULL clears. */
void hb_host_bdaddr_dir_override(const char *dir);

/* USB stick bring-up: clone the saved (or first-seen) address onto this
 * adapter. is_csr / is_realtek select the write path. Returns 1 always
 * (a failed write is logged; bring-up continues with the stick's own addr). */
int hb_host_bdaddr_sync_usb(hci_t hci, int is_csr, int is_realtek);

#endif
