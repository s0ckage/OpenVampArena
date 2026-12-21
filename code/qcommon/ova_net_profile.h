#ifndef OVA_NET_PROFILE_H
#define OVA_NET_PROFILE_H

#ifndef OVA_NET_TICK_HZ
#define OVA_NET_TICK_HZ 100
#endif
#ifndef OVA_NET_SNAPSHOT_HZ
#define OVA_NET_SNAPSHOT_HZ 100
#endif

#if !((OVA_NET_TICK_HZ == 20 && OVA_NET_SNAPSHOT_HZ == 40) || \
      (OVA_NET_TICK_HZ == 40 && OVA_NET_SNAPSHOT_HZ == 40) || \
      (OVA_NET_TICK_HZ == 50 && (OVA_NET_SNAPSHOT_HZ == 40 || OVA_NET_SNAPSHOT_HZ == 50)) || \
      (OVA_NET_TICK_HZ == 60 && OVA_NET_SNAPSHOT_HZ == 60) || \
      (OVA_NET_TICK_HZ == 100 && (OVA_NET_SNAPSHOT_HZ == 50 || OVA_NET_SNAPSHOT_HZ == 100)) || \
      (OVA_NET_TICK_HZ == 125 && OVA_NET_SNAPSHOT_HZ == 125))
#error Unsupported OVA tick and snapshot profile
#endif

#define OVA_NET_PROFILE_VERSION 1

#ifndef OVA_NET_RATE
#define OVA_NET_RATE 100000
#endif
#ifndef OVA_NET_CLIENT_PACKETS
#define OVA_NET_CLIENT_PACKETS 125
#endif
#ifndef OVA_NET_PACKET_DUP
#define OVA_NET_PACKET_DUP 1
#endif

#if !(OVA_NET_RATE == 25000 || OVA_NET_RATE == 50000 || OVA_NET_RATE == 75000 || OVA_NET_RATE == 100000)
#error Unsupported OVA rate limit
#endif
#if !(OVA_NET_CLIENT_PACKETS == 100 || OVA_NET_CLIENT_PACKETS == 125 || OVA_NET_CLIENT_PACKETS == 150)
#error Unsupported OVA client packet limit
#endif
#if !(OVA_NET_PACKET_DUP == 1 || OVA_NET_PACKET_DUP == 2)
#error Unsupported OVA usercmd redundancy
#endif

#endif
