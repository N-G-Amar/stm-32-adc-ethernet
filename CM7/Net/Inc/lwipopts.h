/**
 * @file    lwipopts.h
 * @brief   lwIP 2.1.x options — bare-metal (NO_SYS=1), raw API, STM32H747 CM7.
 */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H

#include "amr_config.h"
#include <stdlib.h>   /* let libc define LITTLE_ENDIAN before lwIP does (avoids redefinition warnings) */

/* ---------- Platform ---------- */
#define NO_SYS                          1
#define SYS_LIGHTWEIGHT_PROT            0   /* single context: everything runs from main loop */
#define LWIP_NETCONN                    0
#define LWIP_SOCKET                     0
#define LWIP_PROVIDE_ERRNO              1

/* ---------- Heap: lives in D2 SRAM2 (DMA-reachable, MPU non-cacheable) ---------- */
#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        (64 * 1024)
#define LWIP_RAM_HEAP_POINTER           NET_LWIP_HEAP_ADDR

/* ---------- memp pools ---------- */
#define MEMP_NUM_PBUF                   16
#define MEMP_NUM_UDP_PCB                4
#define MEMP_NUM_TCP_PCB                4
#define MEMP_NUM_TCP_PCB_LISTEN         2
#define MEMP_NUM_TCP_SEG                32
#define MEMP_NUM_SYS_TIMEOUT            10
/* RX uses our own zero-copy pool (ethernetif.c), the generic pool is barely used */
#define PBUF_POOL_SIZE                  4
#define PBUF_POOL_BUFSIZE               1536
#define LWIP_SUPPORT_CUSTOM_PBUF        1   /* required for the zero-copy RX pbufs */

/* ---------- Protocols ---------- */
#define LWIP_ARP                        1
#define LWIP_ETHERNET                   1
#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_ICMP                       1   /* ping works */
#define LWIP_UDP                        1
#define LWIP_TCP                        1
#define LWIP_DHCP                       NET_USE_DHCP
#define LWIP_DNS                        0
#define LWIP_IGMP                       0
#define IP_REASSEMBLY                   0
#define IP_FRAG                         0
#define ETH_PAD_SIZE                    0

/* ---------- TCP tuning: small, low-latency control link ---------- */
#define TCP_TTL                         255
#define TCP_QUEUE_OOSEQ                 0
#define TCP_MSS                         (1500 - 40)
#define TCP_SND_BUF                     (4 * TCP_MSS)
#define TCP_SND_QUEUELEN                (2 * TCP_SND_BUF / TCP_MSS)
#define TCP_WND                         (4 * TCP_MSS)
#define LWIP_TCP_KEEPALIVE              1
#define TCP_LISTEN_BACKLOG              0

/* ---------- netif ---------- */
#define LWIP_NETIF_LINK_CALLBACK        1
#define LWIP_NETIF_STATUS_CALLBACK      1
#define LWIP_NETIF_HOSTNAME             1

/* ---------- Checksums: done by the H7 MAC in hardware ---------- */
#define CHECKSUM_GEN_IP                 0
#define CHECKSUM_GEN_UDP                0
#define CHECKSUM_GEN_TCP                0
#define CHECKSUM_GEN_ICMP               0
#define CHECKSUM_CHECK_IP               0
#define CHECKSUM_CHECK_UDP              0
#define CHECKSUM_CHECK_TCP              0
#define CHECKSUM_CHECK_ICMP             0

/* ---------- Debug / stats ---------- */
#define LWIP_STATS                      0
#define LWIP_DEBUG                      0

#endif /* LWIPOPTS_H */
