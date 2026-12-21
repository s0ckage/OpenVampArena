#ifndef OVA_NAME_LIMITS_H
#define OVA_NAME_LIMITS_H
/* MAX_NAME_LENGTH remains the historical32-byte persistence ABI. Never enlarge
 * it as a shortcut for wire/display capacities. These independent budgets are
 * used explicitly at the userinfo/configstring and prepared-display boundaries. */
#define OVA_NAME_VISIBLE_LIMIT 40
/* Rank, award and race files retain their existing label field. */
#define OVA_NAME_PERSIST_CAPACITY 65
#define OVA_NAME_PUBLIC_CAPACITY 65
#define OVA_NAME_RAW_CAPACITY 256
#define OVA_NAME_PLAIN_CAPACITY (4*OVA_NAME_VISIBLE_LIMIT+1)
#endif
