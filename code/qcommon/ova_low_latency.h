#ifndef OVA_LOW_LATENCY_H
#define OVA_LOW_LATENCY_H

/* These values are stored in r_lowLatency and interpreted by the UI. */
typedef enum {
	OVA_LATENCY_OFF,
	OVA_LATENCY_AUTO,
	OVA_LATENCY_NATIVE,
	OVA_LATENCY_REFLEX,
	OVA_LATENCY_ANTI_LAG,
	OVA_LATENCY_COUNT
} ovaLowLatencyMode_t;

#define OVA_LATENCY_VENDOR_MASK ((1 << OVA_LATENCY_REFLEX) | (1 << OVA_LATENCY_ANTI_LAG))
#endif
