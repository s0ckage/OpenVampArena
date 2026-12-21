/* Device-only output selection. Keep all AL objects, SDL input and CGAME.
 * ALC_SOFT_reopen_device guarantees that failure retains the previous output.
 * https://openal-soft.org/openal-extensions/SOFT_reopen_device.txt */
#ifndef ALC_CONNECTED
#define ALC_CONNECTED 0x313
#endif

#define ALC_OVA_OUTPUT_MODE 0x7A00
#define ALC_OVA_REQUEST_PERIOD 0x7A01
#define ALC_OVA_ACTIVE_PERIOD 0x7A02
#define ALC_OVA_ACTIVE_BUFFER 0x7A03
#define ALC_OVA_PLAYBACK_BACKEND 0x7A04
#define ALC_DEVICE_LATENCY_SOFT 0x1601

static qboolean ovaOutputCanDisconnect;
static qboolean ovaOutputRecoveryAttempted;
static qboolean ovaOutputUsingFallbackAttributes;
static qboolean ovaOutputUsingFallbackDevice;
static unsigned ovaNextOutputCheck;
static unsigned ovaNextOutputRecovery;
static int ovaAppliedOutputMode, ovaAppliedOutputRate, ovaAppliedOutputPeriod;

static int OVA_AL_OutputAttributes(ALCint *attributes, qboolean custom, qboolean requestedRate, int mode,
                                  qboolean hrtfEnabled) {
    int n = 0;
    const int rate = Cvar_VariableIntegerValue("s_alOutputRate");
    const int frames = Cvar_VariableIntegerValue("s_alOutputPeriod");
    if (requestedRate && (!custom || rate == 44100 || rate == 48000 || rate == 96000)) {
        attributes[n++] = ALC_FREQUENCY;
        attributes[n++] = custom ? rate : 48000;
    }
    if (qalcIsExtensionPresent(alDevice, "ALC_SOFT_HRTF")) {
        attributes[n++] = 0x1992;
        attributes[n++] = hrtfEnabled ? ALC_TRUE : ALC_FALSE;
    }
    if (custom) {
        attributes[n++] = ALC_OVA_OUTPUT_MODE;
        attributes[n++] = requestedRate ? (int)Com_Clamp(-1, 1, mode) : 0;
        attributes[n++] = ALC_OVA_REQUEST_PERIOD;
        attributes[n++] = requestedRate && (frames == 32 || frames == 64 || frames == 128 ||
            frames == 256 || frames == 512 || frames == 1024) ? frames : 0;
    }
    attributes[n] = 0;
    return n;
}

static void OVA_AL_ReportOutput(void) {
    ALCint hrtf = 0, frequency = 0, period = 0, buffer = 0, mode = 0;
    const qboolean custom = qalcIsExtensionPresent(alDevice, "ALC_OVA_audio_output");
    const char *active = qalcGetString(alDevice, qalcIsExtensionPresent(NULL,"ALC_ENUMERATE_ALL_EXT") ?
        ALC_ALL_DEVICES_SPECIFIER : ALC_DEVICE_SPECIFIER);
    const char *backend = custom ? qalcGetString(alDevice, ALC_OVA_PLAYBACK_BACKEND) : NULL;
    const qboolean wasapi = backend && !Q_stricmp(backend, "wasapi");
    qboolean fallback;
    Cvar_Set("s_ovaAudioDevice", active && *active ? active : "System default (OpenAL)");
    if(qalcIsExtensionPresent(alDevice,"ALC_SOFT_HRTF"))
        qalcGetIntegerv(alDevice,0x1992,1,&hrtf);
    Cvar_Set("s_alHrtfActive", hrtf ? "1" : "0");
    qalcGetIntegerv(alDevice, ALC_FREQUENCY, 1, &frequency);
    if (custom) {
        qalcGetIntegerv(alDevice, ALC_OVA_ACTIVE_PERIOD, 1, &period);
        qalcGetIntegerv(alDevice, ALC_OVA_ACTIVE_BUFFER, 1, &buffer);
        qalcGetIntegerv(alDevice, ALC_OVA_OUTPUT_MODE, 1, &mode);
    }
    Cvar_Set("s_ovaAudioBackend", backend && *backend ? backend : "OpenAL");
    Cvar_SetIntegerValue("s_ovaAudioCustom", custom);
    Cvar_SetIntegerValue("s_ovaAudioModeSelectable", wasapi &&
        qalcIsExtensionPresent(alDevice, "ALC_SOFT_reopen_device"));
    Cvar_SetIntegerValue("s_ovaAudioMode", mode);
    Cvar_SetIntegerValue("s_ovaAudioRate", frequency);
    Cvar_SetIntegerValue("s_ovaAudioPeriod", period);
    Cvar_SetIntegerValue("s_ovaAudioBuffer", buffer);
    /* The WASAPI backend can retry Shared inside a successful open/reopen. */
    fallback = ovaOutputUsingFallbackAttributes || ovaOutputUsingFallbackDevice ||
        (wasapi && Cvar_VariableIntegerValue("s_alOutputMode") == 1 && mode == 0);
    Cvar_SetIntegerValue("s_ovaAudioFallback", fallback);
    Cvar_Set("s_ovaAudioLatency", "-1");
    if (qalcIsExtensionPresent(alDevice, "ALC_SOFT_device_clock")) {
        typedef void (ALC_APIENTRY *latency_t)(ALCdevice *, ALCenum, ALCsizei, int64_t *);
        latency_t latency = (latency_t)qalcGetProcAddress(alDevice, "alcGetInteger64vSOFT");
        int64_t ns = -1;
        if (latency) latency(alDevice, ALC_DEVICE_LATENCY_SOFT, 1, &ns);
        Cvar_Set("s_ovaAudioLatency", va("%.2f", ns < 0 ? -1.0 : ns / 1000000.0));
    }
    Com_Printf("OVA audio output: %s, %d Hz, period %d, buffer %d, exclusive %d\n",
        Cvar_VariableString("s_ovaAudioBackend"), frequency, period, buffer, mode);
}

static qboolean OVA_AL_ReopenOutput(const char *device, const ALCint *attributes) {
    typedef ALCboolean (ALC_APIENTRY *reopen_t)(ALCdevice *,const ALCchar *,const ALCint *);
    reopen_t reopenDevice = qalcIsExtensionPresent(alDevice,"ALC_SOFT_reopen_device") ?
        (reopen_t)qalcGetProcAddress(alDevice,"alcReopenDeviceSOFT") : NULL;
    return reopenDevice && reopenDevice(alDevice, device, attributes);
}

static qboolean OVA_AL_OutputConnected(void) {
    const unsigned now = (unsigned)Sys_Milliseconds();
    ALCint attributes[9], connected = ALC_TRUE;
    qboolean hrtfEnabled;
    qboolean custom, recovered, fallback = qfalse;
    if (!ovaOutputCanDisconnect || now - ovaNextOutputCheck < 1000)
        return !ovaOutputRecoveryAttempted;
    ovaNextOutputCheck = now;
    qalcGetIntegerv(alDevice, ALC_CONNECTED, 1, &connected);
    if (connected != ALC_FALSE) {
        if (ovaOutputRecoveryAttempted) {
            ovaOutputRecoveryAttempted = qfalse;
            OVA_AL_ReportOutput();
            Cvar_Set("s_ovaEFXActive", ovaEFX ? "1" : "0");
            Cvar_Set("s_ovaAudioActive","1");
            Cvar_Set("s_ovaOutputStatus","2");
            Com_Printf("The audio device is available again. Audio output has resumed.\n");
        }
        return qtrue;
    }
    /* Retry when a default device returns after USB removal or standby. */
    if (ovaOutputRecoveryAttempted && now - ovaNextOutputRecovery < 5000)
        return qfalse;
    ovaNextOutputRecovery = now;
    custom = qalcIsExtensionPresent(alDevice, "ALC_OVA_audio_output");
    hrtfEnabled = Cvar_VariableIntegerValue("s_alHrtf") != 0;
    OVA_AL_OutputAttributes(attributes, custom, qtrue, Cvar_VariableIntegerValue("s_alOutputMode"), hrtfEnabled);
    recovered = OVA_AL_ReopenOutput(NULL, attributes);
    if (!recovered) {
        OVA_AL_OutputAttributes(attributes, custom, qfalse, 0, hrtfEnabled);
        recovered = OVA_AL_ReopenOutput(NULL, attributes);
        fallback = qtrue;
    }
    if (recovered) {
        qalcGetIntegerv(alDevice, ALC_CONNECTED, 1, &connected);
        if (connected) {
            ovaOutputRecoveryAttempted = qfalse;
            const char *requested = Cvar_VariableString("s_alDevice");
            const char *active = qalcGetString(alDevice, qalcIsExtensionPresent(NULL, "ALC_ENUMERATE_ALL_EXT") ?
                ALC_ALL_DEVICES_SPECIFIER : ALC_DEVICE_SPECIFIER);
            ovaOutputUsingFallbackAttributes = fallback;
            ovaOutputUsingFallbackDevice = requested[0] && (!active || strcmp(requested, active));
            OVA_AL_ReportOutput();
            Cvar_Set("s_ovaEFXActive", ovaEFX ? "1" : "0");
            Cvar_Set("s_ovaAudioActive", "1");
            Cvar_Set("s_ovaOutputStatus", "2");
            Com_Printf("The audio device was disconnected. OpenVampArena is using your default device.\n");
            return qtrue;
        }
    }
    if (ovaOutputRecoveryAttempted) return qfalse;
    ovaOutputRecoveryAttempted = qtrue;
    S_ClearOutputReport();
    Cvar_Set("s_ovaEFXActive", "0");
    Cvar_Set("s_ovaOutputStatus", "-1");
    Cvar_Set("s_alHrtfActive", "0");
    Com_Printf("The audio device was disconnected. OpenVampArena will retry the default device.\n");
    return qfalse;
}

static int OVA_AL_TakeOutputToggle(const char *name) {
    const char *value = Cvar_VariableString(name);
    const int requested = (value[0] == '0' || value[0] == '1') && !value[1] ? value[0] - '0' : -1;
    Cvar_Set(name, "");
    return requested;
}

static void OVA_AL_OutputDevice_f(void) {
    char requested[256];
    const char *active,*target;
    ALCint attributes[9],hrtf=0;
    const char *modeRequest = Cvar_VariableString("s_ovaOutputModeRequest");
    const qboolean changeMode = modeRequest[0] != '\0';
    const int mode = changeMode ? (int)Com_Clamp(-1, 1, atoi(modeRequest)) :
        Cvar_VariableIntegerValue("s_alOutputMode");
    const int rate = Cvar_VariableIntegerValue("s_alOutputRate");
    const int period = Cvar_VariableIntegerValue("s_alOutputPeriod");
    const int requestedHrtf = OVA_AL_TakeOutputToggle("s_ovaOutputHrtfRequest");
    const int requestedEfx = OVA_AL_TakeOutputToggle("s_ovaOutputEfxRequest");
    const qboolean hrtfEnabled = requestedHrtf < 0 ? Cvar_VariableIntegerValue("s_alHrtf") != 0 : requestedHrtf != 0;
    qboolean same=qfalse;
    Q_strncpyz(requested,Cvar_VariableString("s_ovaOutputRequest"),sizeof(requested));
    Cvar_Set("s_ovaOutputModeRequest", "");
    if(!alDevice || (changeMode && !Cvar_VariableIntegerValue("s_ovaAudioModeSelectable"))) {
        Cvar_Set("s_ovaOutputStatus", "-1");
        return;
    }
    active=qalcGetString(alDevice,qalcIsExtensionPresent(NULL,"ALC_ENUMERATE_ALL_EXT")?
        ALC_ALL_DEVICES_SPECIFIER:ALC_DEVICE_SPECIFIER);
    target=requested[0]?requested:qalcGetString(NULL,
        qalcIsExtensionPresent(NULL,"ALC_ENUMERATE_ALL_EXT")?
        ALC_DEFAULT_ALL_DEVICES_SPECIFIER:ALC_DEFAULT_DEVICE_SPECIFIER);
    if(active && target && !strcmp(active,target)) {
        ALCint connected = ALC_TRUE;
        if(qalcIsExtensionPresent(alDevice,"ALC_EXT_disconnect"))
            qalcGetIntegerv(alDevice,ALC_CONNECTED,1,&connected);
        same = connected != ALC_FALSE;
    }
    /* A mode request retries earlier WASAPI fallback, even on the same endpoint. */
    if (changeMode) same = qfalse;
    /* Reopen only when HRTF actually changes, even on the same output. */
    if(qalcIsExtensionPresent(alDevice,"ALC_SOFT_HRTF")) {
        qalcGetIntegerv(alDevice,0x1992,1,&hrtf);
        if((hrtf!=0)!=hrtfEnabled)same=qfalse;
    }
    if (ovaOutputUsingFallbackAttributes || mode != ovaAppliedOutputMode ||
        rate != ovaAppliedOutputRate || period != ovaAppliedOutputPeriod)
        same = qfalse;
    if(!same) {
        ALCint connected = ALC_TRUE;
        OVA_AL_OutputAttributes(attributes, qalcIsExtensionPresent(alDevice, "ALC_OVA_audio_output"),
                               qtrue, mode, hrtfEnabled);
        if(!OVA_AL_ReopenOutput(requested[0]?requested:NULL,attributes)) {
            Com_Printf("OVA_AUDIO_OUTPUT failed; previous device and game preserved\n");
            Cvar_Set("s_ovaOutputStatus","-1");return;
        }
        if (ovaOutputCanDisconnect) qalcGetIntegerv(alDevice, ALC_CONNECTED, 1, &connected);
        if (!connected) {
            Cvar_Set("s_ovaOutputStatus","-1");
            return;
        }
    }
    if (changeMode) Cvar_SetIntegerValue("s_alOutputMode", mode);
    if (requestedHrtf >= 0) Cvar_SetIntegerValue("s_alHrtf", requestedHrtf);
    if (requestedEfx >= 0) Cvar_SetIntegerValue("s_alEFX", requestedEfx);
    ovaAppliedOutputMode = mode;
    ovaAppliedOutputRate = rate;
    ovaAppliedOutputPeriod = period;
    ovaOutputRecoveryAttempted = qfalse;
    ovaOutputUsingFallbackAttributes = qfalse;
    ovaOutputUsingFallbackDevice = qfalse;
    OVA_AL_ReportOutput();
    Cvar_Set("s_ovaAudioActive","1");
    Cvar_Set("s_alDevice",requested);
    /* Existing acoustic shutdown detaches and deletes only EFX objects.
     * Device/context, sound buffers, sources, renderer and VMs stay alive. */
    if(!Cvar_VariableIntegerValue("s_alEFX")) {
        if(ovaEFX)OVA_AcousticShutdown();
    } else if(!ovaEFX && Cvar_VariableIntegerValue("s_ovaEFXSupported")) {
        OVA_AcousticInit(alDevice);
    }
    Cvar_Set("s_ovaEFXActive", ovaEFX ? "1" : "0");
    Com_Printf("OVA_AUDIO_OUTPUT %s; context and game preserved\n",same?"unchanged":"switched");
    Cvar_Set("s_ovaOutputStatus","1");
}
