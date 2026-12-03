#pragma once
typedef enum { LAN8742_100_FULL_STUB = 2 } lan8742_link_t;
static inline lan8742_link_t ethernetif_phy_state(void) { return LAN8742_100_FULL_STUB; }
