/*
 * Optional Vulkan latency backends. The Anti-Lag ABI below is defined by the
 * Khronos Vulkan registry (VK_AMD_anti_lag), extension number 477.
 */
#include "../qcommon/ova_low_latency.h"

#ifndef VK_AMD_anti_lag
#define VK_AMD_ANTI_LAG_EXTENSION_NAME "VK_AMD_anti_lag"
#define VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ANTI_LAG_FEATURES_AMD ((VkStructureType)1000476000)
#define VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD ((VkStructureType)1000476001)
#define VK_STRUCTURE_TYPE_ANTI_LAG_PRESENTATION_INFO_AMD ((VkStructureType)1000476002)

typedef enum {
	VK_ANTI_LAG_MODE_ON_AMD = 1,
	VK_ANTI_LAG_MODE_OFF_AMD = 2
} VkAntiLagModeAMD;

typedef enum {
	VK_ANTI_LAG_STAGE_INPUT_AMD,
	VK_ANTI_LAG_STAGE_PRESENT_AMD
} VkAntiLagStageAMD;

typedef struct {
	VkStructureType sType;
	void *pNext;
	VkBool32 antiLag;
} VkPhysicalDeviceAntiLagFeaturesAMD;

typedef struct {
	VkStructureType sType;
	void *pNext;
	VkAntiLagStageAMD stage;
	uint64_t frameIndex;
} VkAntiLagPresentationInfoAMD;

typedef struct {
	VkStructureType sType;
	const void *pNext;
	VkAntiLagModeAMD mode;
	uint32_t maxFPS;
	const VkAntiLagPresentationInfoAMD *pPresentationInfo;
} VkAntiLagDataAMD;

typedef void (VKAPI_PTR *PFN_vkAntiLagUpdateAMD)( VkDevice, const VkAntiLagDataAMD * );
#endif

#ifndef VK_NV_low_latency2
typedef struct VkLatencyTimingsFrameReportNV {
    VkStructureType    sType;
    void*              pNext;
    uint64_t           presentID;
    uint64_t           inputSampleTimeUs;
    uint64_t           simStartTimeUs;
    uint64_t           simEndTimeUs;
    uint64_t           renderSubmitStartTimeUs;
    uint64_t           renderSubmitEndTimeUs;
    uint64_t           presentStartTimeUs;
    uint64_t           presentEndTimeUs;
    uint64_t           driverStartTimeUs;
    uint64_t           driverEndTimeUs;
    uint64_t           osRenderQueueStartTimeUs;
    uint64_t           osRenderQueueEndTimeUs;
    uint64_t           gpuRenderStartTimeUs;
    uint64_t           gpuRenderEndTimeUs;
} VkLatencyTimingsFrameReportNV;

typedef struct VkGetLatencyMarkerInfoNV {
    VkStructureType                   sType;
    const void*                       pNext;
    uint32_t                          timingCount;
    VkLatencyTimingsFrameReportNV*    pTimings;
} VkGetLatencyMarkerInfoNV;
#define VK_STRUCTURE_TYPE_GET_LATENCY_MARKER_INFO_NV ((VkStructureType)1000505003)
#define VK_STRUCTURE_TYPE_LATENCY_TIMINGS_FRAME_REPORT_NV ((VkStructureType)1000505004)
#define VK_STRUCTURE_TYPE_LATENCY_SUBMISSION_PRESENT_ID_NV ((VkStructureType)1000505005)
typedef struct {
    VkStructureType sType;
    const void *pNext;
    uint64_t presentID;
} VkLatencySubmissionPresentIdNV;
typedef void (VKAPI_PTR *PFN_vkGetLatencyTimingsNV)(VkDevice, VkSwapchainKHR, VkGetLatencyMarkerInfoNV*);
#define VK_NV_LOW_LATENCY_2_EXTENSION_NAME "VK_NV_low_latency2"
#define VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV ((VkStructureType)1000505000)
#define VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV ((VkStructureType)1000505001)
#define VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV ((VkStructureType)1000505002)
#define VK_STRUCTURE_TYPE_SWAPCHAIN_LATENCY_CREATE_INFO_NV ((VkStructureType)1000505007)
typedef enum {
	VK_LATENCY_MARKER_SIMULATION_START_NV = 0,
	VK_LATENCY_MARKER_SIMULATION_END_NV = 1,
	VK_LATENCY_MARKER_RENDERSUBMIT_START_NV = 2,
	VK_LATENCY_MARKER_RENDERSUBMIT_END_NV = 3,
	VK_LATENCY_MARKER_PRESENT_START_NV = 4,
	VK_LATENCY_MARKER_PRESENT_END_NV = 5,
	VK_LATENCY_MARKER_INPUT_SAMPLE_NV = 6
} VkLatencyMarkerNV;
typedef struct {
	VkStructureType sType;
	const void *pNext;
	VkBool32 lowLatencyMode;
	VkBool32 lowLatencyBoost;
	uint32_t minimumIntervalUs;
} VkLatencySleepModeInfoNV;
typedef struct {
	VkStructureType sType;
	const void *pNext;
	VkSemaphore signalSemaphore;
	uint64_t value;
} VkLatencySleepInfoNV;
typedef struct {
	VkStructureType sType;
	const void *pNext;
	uint64_t presentID;
	VkLatencyMarkerNV marker;
} VkSetLatencyMarkerInfoNV;
typedef struct {
	VkStructureType sType;
	const void *pNext;
	VkBool32 latencyModeEnable;
} VkSwapchainLatencyCreateInfoNV;
typedef VkResult (VKAPI_PTR *PFN_vkSetLatencySleepModeNV)( VkDevice, VkSwapchainKHR, const VkLatencySleepModeInfoNV * );
typedef VkResult (VKAPI_PTR *PFN_vkLatencySleepNV)( VkDevice, VkSwapchainKHR, const VkLatencySleepInfoNV * );
typedef void (VKAPI_PTR *PFN_vkSetLatencyMarkerNV)( VkDevice, VkSwapchainKHR, const VkSetLatencyMarkerInfoNV * );
#endif

static struct {
	const cvar_t *stats;
	PFN_vkGetLatencyTimingsNV getTimings;
	int64_t nextReport;
	const cvar_t *mode;
	const cvar_t *active;
	const cvar_t *adaptive, *maxFps, *swapInterval;
	PFN_vkGetFenceStatus fenceStatus;
	int64_t lastPresent;
	int delayUs;
	qboolean pacing, driverHeld;
	qboolean slotBusy;
	PFN_vkSetLatencySleepModeNV setSleepMode;
	PFN_vkLatencySleepNV sleep;
	PFN_vkSetLatencyMarkerNV marker;
	PFN_vkWaitSemaphoresKHR waitSemaphores;
	VkSemaphore sleepSemaphore;
	uint64_t sleepValue;
	qboolean reflexEnabled;
	qboolean reflexSupported;
	qboolean reflexSwapchain;
	qboolean reflexSlept;
	unsigned int sleepTimeouts;
	qboolean reflexMarked;
	qboolean simulationEnded;
	PFN_vkAntiLagUpdateAMD antiLagUpdate;
	qboolean antiLagEnabled;
	qboolean inputMarked;
	int capabilities;
	int failed;
	uint64_t frame;
} vkLatency;

static void vk_latency_publish_capabilities( void ) {
	vkLatency.capabilities = (vkLatency.reflexSupported ? (1 << OVA_LATENCY_REFLEX) : 0) |
		(vkLatency.antiLagUpdate ? (1 << OVA_LATENCY_ANTI_LAG) : 0);
	ri.Cvar_Set( "r_lowLatencyCapabilities", va( "%d", vkLatency.capabilities ) );
	ri.Cvar_Set( "r_lowLatencyFailed", va( "%d", vkLatency.failed ) );
}

static ovaLowLatencyMode_t vk_latency_selection( void ) {
	const int requested = vkLatency.mode->integer;
	int eligible = vkLatency.capabilities;
	if ( requested == OVA_LATENCY_OFF ) return OVA_LATENCY_OFF;
	if ( requested == OVA_LATENCY_AUTO )
		eligible &= OVA_LATENCY_VENDOR_MASK;
	else if ( requested == OVA_LATENCY_REFLEX || requested == OVA_LATENCY_ANTI_LAG )
		eligible &= 1 << requested;
	else
		eligible = 0;
	if ( eligible & (1 << OVA_LATENCY_REFLEX) ) return OVA_LATENCY_REFLEX;
	if ( eligible & (1 << OVA_LATENCY_ANTI_LAG) ) return OVA_LATENCY_ANTI_LAG;
	return OVA_LATENCY_NATIVE;
}

static void vk_latency_load( qboolean antiLagEnabled, qboolean reflexEnabled, int failed ) {
	vkLatency.failed = failed;
	// Opt in only. GPU-heavy frames can amplify the tail of Reflex waits.
	vkLatency.adaptive = ri.Cvar_Get( "r_vkAdaptivePacing", "0", CVAR_ARCHIVE );
	vkLatency.maxFps = ri.Cvar_Get( "com_maxfps", "250", 0 );
	vkLatency.swapInterval = ri.Cvar_Get( "r_swapInterval", "0", 0 );
	vkLatency.fenceStatus = (PFN_vkGetFenceStatus)qvkGetDeviceProcAddr( vk.device, "vkGetFenceStatus" );
	vkLatency.stats = ri.Cvar_Get( "r_latencyStats", "0", CVAR_ARCHIVE );
	ri.Cvar_Get( "r_latencyReport", "", CVAR_ROM );
	ri.Cvar_Set( "r_latencyReport", "" );
	vkLatency.mode = ri.Cvar_Get( "r_lowLatency", "1", CVAR_ARCHIVE );
	vkLatency.active = ri.Cvar_Get( "r_lowLatencyActive", "0", CVAR_ROM );
	vkLatency.antiLagUpdate = antiLagEnabled ?
		(PFN_vkAntiLagUpdateAMD)qvkGetDeviceProcAddr( vk.device, "vkAntiLagUpdateAMD" ) : NULL;
	if ( reflexEnabled ) {
		vkLatency.setSleepMode = (PFN_vkSetLatencySleepModeNV)qvkGetDeviceProcAddr( vk.device, "vkSetLatencySleepModeNV" );
		vkLatency.sleep = (PFN_vkLatencySleepNV)qvkGetDeviceProcAddr( vk.device, "vkLatencySleepNV" );
		vkLatency.getTimings = (PFN_vkGetLatencyTimingsNV)qvkGetDeviceProcAddr( vk.device, "vkGetLatencyTimingsNV" );
		vkLatency.marker = (PFN_vkSetLatencyMarkerNV)qvkGetDeviceProcAddr( vk.device, "vkSetLatencyMarkerNV" );
		vkLatency.waitSemaphores = (PFN_vkWaitSemaphoresKHR)qvkGetDeviceProcAddr( vk.device, "vkWaitSemaphoresKHR" );
		if ( !vkLatency.waitSemaphores )
			vkLatency.waitSemaphores = (PFN_vkWaitSemaphoresKHR)qvkGetDeviceProcAddr( vk.device, "vkWaitSemaphores" );
		vkLatency.reflexSupported = vkLatency.setSleepMode && vkLatency.sleep && vkLatency.marker && vkLatency.waitSemaphores;
	}
	if ( antiLagEnabled && !vkLatency.antiLagUpdate )
		vkLatency.failed |= 1 << OVA_LATENCY_ANTI_LAG;
	if ( reflexEnabled && !vkLatency.reflexSupported )
		vkLatency.failed |= 1 << OVA_LATENCY_REFLEX;
	vk_latency_publish_capabilities();
}

static qboolean vk_latency_reflex_mode( qboolean enable ) {
	const VkLatencySleepModeInfoNV settings = {
		VK_STRUCTURE_TYPE_LATENCY_SLEEP_MODE_INFO_NV, NULL, enable ? VK_TRUE : VK_FALSE, VK_FALSE, 0
	};
	return vkLatency.setSleepMode( vk.device, vk.swapchain, &settings ) == VK_SUCCESS;
}

static void vk_latency_reflex_failed( void ) {
	if ( vkLatency.reflexEnabled ) vk_latency_reflex_mode( qfalse );
	vkLatency.sleepTimeouts=0;
	vkLatency.reflexEnabled = qfalse;
	vkLatency.reflexSupported = qfalse;
	vkLatency.reflexMarked = qfalse;
	vkLatency.failed |= 1 << OVA_LATENCY_REFLEX;
	vk_latency_publish_capabilities();
	ri.Printf( PRINT_WARNING, "Vulkan: NVIDIA Reflex unavailable for this device session, using native pacing\n" );
}

static void vk_latency_reflex_marker( VkLatencyMarkerNV marker ) {
	if ( vkLatency.reflexMarked ) {
		const VkSetLatencyMarkerInfoNV data = { VK_STRUCTURE_TYPE_SET_LATENCY_MARKER_INFO_NV, NULL, vkLatency.frame, marker };
		vkLatency.marker( vk.device, vk.swapchain, &data );
	}
}

// Feedback from the previous submission, sampled without taking fence ownership.
// One update per submitted frame, even when OVA skips several engine iterations.
static void vk_pacing_submit( void ) {
	const vk_tess_t *previous;
	VkResult status = VK_SUCCESS;
	if ( !vkLatency.pacing ) return;
	previous = &vk.tess[ ( vk.cmd_index + NUM_COMMAND_BUFFERS - 1 ) % NUM_COMMAND_BUFFERS ];
	if ( previous->waitForFence ) {
		status = vkLatency.fenceStatus( vk.device, previous->rendering_finished_fence );
		if ( status != VK_SUCCESS && status != VK_NOT_READY )
			vk_check_result( "vkGetFenceStatus (pacing)", status );
	}
	if ( status == VK_NOT_READY || vkLatency.driverHeld )
		vkLatency.delayUs = MIN( vkLatency.delayUs + 30, 1200 );
	else
		vkLatency.delayUs = MAX( vkLatency.delayUs - 15, 0 );
	vkLatency.driverHeld = qfalse;
}

static void vk_pacing_input( qboolean foreground, ovaLowLatencyMode_t mode ) {
	const int64_t last = vkLatency.lastPresent;
	vkLatency.lastPresent = 0;
	vkLatency.pacing = foreground && mode == OVA_LATENCY_REFLEX &&
		vkLatency.adaptive->integer > 0 && vkLatency.fenceStatus &&
		!vkLatency.maxFps->integer && !vkLatency.swapInterval->integer &&
		!r_finish->integer && !backEnd.screenshotMask && !ri.CL_IsMinimized();
	if ( !vkLatency.pacing || mode != vkLatency.active->integer ) {
		vkLatency.delayUs = 0;
		vkLatency.driverHeld = qfalse;
		return;
	}
	// Account for CPU work since Present. Never wait
	// for a Vulkan fence here and never repeat the delay on a skipped frame.
	if ( last && vkLatency.delayUs >= 50 ) {
		const int64_t end = last + vkLatency.delayUs;
		while ( ri.Microseconds() < end ) {}
	}
}

static qboolean vk_latency_reflex_start( void ) {
	VkLatencySleepInfoNV sleep = { VK_STRUCTURE_TYPE_LATENCY_SLEEP_INFO_NV };
	VkSemaphoreWaitInfoKHR wait = { VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO_KHR };

	if ( !vkLatency.reflexEnabled ) {
		if ( !vk_latency_reflex_mode( qtrue ) ) { ri.Printf(PRINT_DEVELOPER,"Reflex mode rejected\n"); return qfalse; }
		vkLatency.reflexEnabled = qtrue;
	}
	if ( !vkLatency.reflexSlept ) {
		const int64_t begin = vkLatency.pacing ? ri.Microseconds() : 0;
		sleep.signalSemaphore = vkLatency.sleepSemaphore;
		/* After a timeout poll the outstanding value before issuing a new
		 * sleep. Loading a map can temporarily stall driver signalling. */
		if ( !vkLatency.sleepTimeouts ) {
			sleep.value = ++vkLatency.sleepValue;
			if ( vkLatency.sleep( vk.device, vk.swapchain, &sleep ) != VK_SUCCESS ) { ri.Printf(PRINT_DEVELOPER,"Reflex sleep rejected\n"); return qfalse; }
		} else sleep.value = vkLatency.sleepValue;

		wait.semaphoreCount = 1;
		wait.pSemaphores = &sleep.signalSemaphore;
		wait.pValues = &sleep.value;
		// Keep a stalled optional driver signal from blocking the game thread.
		{
			VkResult result=vkLatency.waitSemaphores( vk.device, &wait, vkLatency.sleepTimeouts ? 0 : 8000000ULL );
			if ( result == VK_TIMEOUT && ++vkLatency.sleepTimeouts < 16 ) return qtrue;
			if ( result != VK_SUCCESS ) { ri.Printf(PRINT_DEVELOPER,"Reflex wait failed %d\n",result); return qfalse; }
			vkLatency.sleepTimeouts=0;
		}
		if ( vkLatency.pacing && ri.Microseconds() - begin > 100 )
			vkLatency.driverHeld = qtrue;
		vkLatency.reflexSlept = qtrue;
	}
	vkLatency.reflexMarked = qtrue;
	vkLatency.simulationEnded = qfalse;
	vk_latency_reflex_marker( VK_LATENCY_MARKER_SIMULATION_START_NV );
	vk_latency_reflex_marker( VK_LATENCY_MARKER_INPUT_SAMPLE_NV );
	return qtrue;
}

static void vk_latency_amd_stage( VkAntiLagStageAMD stage ) {
	const VkAntiLagPresentationInfoAMD present = {
		VK_STRUCTURE_TYPE_ANTI_LAG_PRESENTATION_INFO_AMD, NULL, stage, vkLatency.frame
	};
	const VkAntiLagDataAMD data = {
		VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD, NULL, VK_ANTI_LAG_MODE_ON_AMD, 0, &present
	};

	vkLatency.antiLagUpdate( vk.device, &data );
}

// A rejected draw still ran the entire front end. On the next unlimited
// frame, give just that slot a short chance to finish before sampling input.
// Only vk_begin_frame retires the trace and resets the fence.
static void vk_retry_slot( void ) {
	const vk_tess_t *slot;
	VkResult result;
	if ( !vkLatency.slotBusy ) return;
	vkLatency.slotBusy = qfalse;
	if ( vkLatency.maxFps->integer || vkLatency.swapInterval->integer || vk.frame_count ||
		r_finish->integer || backEnd.screenshotMask || ri.CL_IsMinimized() ) return;
	slot = &vk.tess[vk.cmd_index];
	if ( !slot->waitForFence ) return;
	result = qvkWaitForFences( vk.device, 1, &slot->rendering_finished_fence, VK_FALSE, 150000ULL );
	if ( result != VK_SUCCESS && result != VK_TIMEOUT )
		vk_check_result( "vkWaitForFences (retry)", result );
}

void vk_prepare_input( qboolean foreground ) {
	ovaLowLatencyMode_t mode;
	if ( !vkLatency.mode || !vk.swapchain ) return;
	vkLatency.inputMarked = qfalse;
	vkLatency.reflexMarked = qfalse;
	++vkLatency.frame;
	mode = vk_latency_selection();
	if ( !foreground && mode != OVA_LATENCY_OFF )
		mode = OVA_LATENCY_NATIVE;
	if ( mode == OVA_LATENCY_REFLEX && !vkLatency.reflexSwapchain )
		mode = OVA_LATENCY_NATIVE;
	vk_pacing_input( foreground, mode );
	vk_retry_slot();
	if ( mode == OVA_LATENCY_REFLEX && !vk_latency_reflex_start() ) {
		vkLatency.pacing = qfalse;
		vk_latency_reflex_failed();
		mode = OVA_LATENCY_NATIVE;
	}
	if ( mode != OVA_LATENCY_REFLEX && vkLatency.reflexEnabled ) {
		if ( !vk_latency_reflex_mode( qfalse ) ) vk_latency_reflex_failed();
		vkLatency.reflexEnabled = qfalse;
	}

	if ( mode == OVA_LATENCY_ANTI_LAG ) {
		vkLatency.antiLagEnabled = qtrue;
		vk_latency_amd_stage( VK_ANTI_LAG_STAGE_INPUT_AMD );
		vkLatency.inputMarked = qtrue;
	} else if ( vkLatency.antiLagEnabled ) {
		const VkAntiLagDataAMD off = {
			VK_STRUCTURE_TYPE_ANTI_LAG_DATA_AMD, NULL, VK_ANTI_LAG_MODE_OFF_AMD, 0, NULL
		};
		vkLatency.antiLagUpdate( vk.device, &off );
		vkLatency.antiLagEnabled = qfalse;
	}
	if ( vkLatency.active->integer != (int)mode )
		ri.Cvar_Set( "r_lowLatencyActive", va( "%d", mode ) );
}

void vk_latency_end_simulation( void ) {
	if ( vkLatency.reflexMarked && !vkLatency.simulationEnded ) {
		vk_latency_reflex_marker( VK_LATENCY_MARKER_SIMULATION_END_NV );
		vkLatency.simulationEnded = qtrue;
	}
}

static void vk_latency_present( void ) {
	vk_latency_reflex_marker( VK_LATENCY_MARKER_PRESENT_START_NV );
	if ( vkLatency.inputMarked ) {
		vk_latency_amd_stage( VK_ANTI_LAG_STAGE_PRESENT_AMD );
		vkLatency.inputMarked = qfalse;
	}
}

/* Poll completed driver records only. Never wait for the GPU or infer PC
 * latency from the frame rate. The driver can omit individual timestamps. */
static void vk_latency_report( void ) {
	static VkLatencyTimingsFrameReportNV reports[64];
	VkGetLatencyMarkerInfoNV info;
	int64_t now;
	double pc=0, gpu=0, queue=0;
	unsigned int i, n=0;
	if ( !vkLatency.stats || !vkLatency.stats->integer ) return;
	now=ri.Microseconds();
	if ( now<vkLatency.nextReport ) return;
	vkLatency.nextReport=now+250000;
	if ( !vkLatency.reflexMarked || !vkLatency.getTimings ) {
		ri.Cvar_Set("r_latencyReport",vkLatency.antiLagEnabled ? "Anti-Lag 2: On | Timings: N/A" :
			vkLatency.reflexSupported ? "Reflex: Off" : "Timings: N/A");
		return;
	}
	memset(reports,0,sizeof(reports));
	for ( i=0; i<ARRAY_LEN(reports); ++i ) reports[i].sType=VK_STRUCTURE_TYPE_LATENCY_TIMINGS_FRAME_REPORT_NV;
	info.sType=VK_STRUCTURE_TYPE_GET_LATENCY_MARKER_INFO_NV;
	info.pNext=NULL;
	info.timingCount=ARRAY_LEN(reports);
	info.pTimings=reports;
	vkLatency.getTimings(vk.device,vk.swapchain,&info);
	for ( i=0; i<info.timingCount && i<ARRAY_LEN(reports); ++i ) {
		const VkLatencyTimingsFrameReportNV *r=&reports[i];
		if ( !r->inputSampleTimeUs || !r->renderSubmitEndTimeUs || !r->gpuRenderStartTimeUs ||
			r->gpuRenderEndTimeUs<r->gpuRenderStartTimeUs || r->gpuRenderEndTimeUs<r->inputSampleTimeUs ||
			r->gpuRenderEndTimeUs-r->inputSampleTimeUs>1000000 ) continue;
		pc+=(double)(r->gpuRenderEndTimeUs-r->inputSampleTimeUs);
		gpu+=(double)(r->gpuRenderEndTimeUs-r->gpuRenderStartTimeUs);
		if ( r->gpuRenderStartTimeUs>r->renderSubmitEndTimeUs )
			queue+=(double)(r->gpuRenderStartTimeUs-r->renderSubmitEndTimeUs);
		++n;
	}
	ri.Cvar_Set("r_latencyReport",n ? va("PC Latency: %.1fms | GPU: %.1fms | Queue: %.1fms | Reflex: On",
		pc/(1000*n),gpu/(1000*n),queue/(1000*n)) : "Reflex: On | Timings: N/A");
}

static void vk_latency_post_present( void ) {
	if ( vkLatency.pacing ) vkLatency.lastPresent = ri.Microseconds();
	vk_latency_reflex_marker( VK_LATENCY_MARKER_PRESENT_END_NV );
	vk_latency_report();
	vkLatency.reflexSlept = qfalse;
	vkLatency.reflexMarked = qfalse;
}
