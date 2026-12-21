#ifndef OVA_ADMIN_SANCTIONS_H
#define OVA_ADMIN_SANCTIONS_H

#define OVA_ADMIN_MUTE_DURATIONS(X) \
    X("5 minutes", 300) X("15 minutes", 900) X("30 minutes", 1800) \
    X("1 hour", 3600) X("6 hours", 21600) X("12 hours", 43200) \
    X("1 day", 86400) X("1 week", 604800) X("1 month", 2592000) \
    X("1 year", 31536000) X("Permanent", 0)

#define OVA_ADMIN_BAN_DURATIONS(X) \
    X("1 hour", 3600) X("6 hours", 21600) X("12 hours", 43200) \
    X("1 day", 86400) X("1 week", 604800) X("1 month", 2592000) \
    X("1 year", 31536000) X("Permanent", 0)

enum {
    OVA_ADMIN_ACCESS_DENIED,
    OVA_ADMIN_ACCESS_STANDARD,
    OVA_ADMIN_ACCESS_PERMANENT
};

#define OVA_ADMIN_BAN_PAGE_SIZE 8
#define OVA_ADMIN_BAN_NAME_BYTES 40
#define OVA_ADMIN_BAN_LIMIT 1024

#endif
