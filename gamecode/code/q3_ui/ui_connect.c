/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
#include "ui_local.h"

/*
===============================================================================

CONNECTION SCREEN

===============================================================================
*/

#include "ova_beta090_final_map_loading.inc"

static void UI_FormatDownloadSize(char *text, int size, float bytes) {
    if (bytes >= 1024.0f * 1024.0f)
        Com_sprintf(text, size, "%.1f MiB", bytes / (1024.0f * 1024.0f));
    else if (bytes >= 1024.0f)
        Com_sprintf(text, size, "%.1f KiB", bytes / 1024.0f);
    else
        Com_sprintf(text, size, "%i B", (int)bytes);
}

static void UI_DisplayDownloadInfo(const char *downloadName) {
    static int transferStart, sampleTime, sampleCount;
    static float rate;
    static char activeName[MAX_INFO_VALUE];
    int total = (int)trap_Cvar_VariableValue("cl_downloadSize");
    int count = (int)trap_Cvar_VariableValue("cl_downloadCount");
    int start = (int)trap_Cvar_VariableValue("cl_downloadTime");
    float progress = total > 0 ? Com_Clamp(0, 1, (float)count / total) : -1;
    char status[48], detail[112], received[24], expected[24], speed[24];
    const char *label = Q_stristr(downloadName, "zz_ova_fun") ?
        "Downloading sounds..." : "Downloading map...";

    if (progress >= 0)
        Com_sprintf(status, sizeof(status), "%s %i%%", label, (int)(100 * progress));
    else
        Q_strncpyz(status, label, sizeof(status));

    if (start != transferStart || strcmp(activeName, downloadName) ||
        count < sampleCount || uis.realtime < sampleTime) {
        Q_strncpyz(activeName, downloadName, sizeof(activeName));
        transferStart = start;
        sampleTime = uis.realtime;
        sampleCount = count;
        rate = 0;
    } else if (uis.realtime - sampleTime >= 1000) {
        rate = (count - sampleCount) * 1000.0f / (uis.realtime - sampleTime);
        sampleTime = uis.realtime;
        sampleCount = count;
    }

    UI_FormatDownloadSize(received, sizeof(received), count > 0 ? count : 0);
    if (total > 0)
        UI_FormatDownloadSize(expected, sizeof(expected), total);
    else
        Q_strncpyz(expected, "unknown size", sizeof(expected));
    if (rate > 0) {
        UI_FormatDownloadSize(speed, sizeof(speed), rate);
        if (total > count && (total - count) / rate < 360000.0f) {
            int seconds = (int)((total - count) / rate + .5f);
            Com_sprintf(detail, sizeof(detail), "%s / %s   %s/s   About %i:%02i left",
                        received, expected, speed, seconds / 60, seconds % 60);
        } else {
            Com_sprintf(detail, sizeof(detail), "%s / %s   %s/s", received, expected, speed);
        }
    } else {
        Com_sprintf(detail, sizeof(detail), "%s / %s   Estimating rate...", received, expected);
    }
    OVA_DrawLoadStatus(NULL, 0);
    OVA_DrawDownloadText(status, detail);
}

void UI_DrawConnectScreen(qboolean overlay) {
    uiClientState_t state;
    char info[MAX_INFO_VALUE], systemInfo[MAX_INFO_STRING], downloadName[MAX_INFO_VALUE];

    Menu_Cache();
    trap_GetClientState(&state);
    if (overlay && state.connState >= CA_LOADING) return;
    if (!overlay) {
        info[0] = systemInfo[0] = '\0';
        trap_GetConfigString(CS_SERVERINFO, info, sizeof(info));
        trap_GetConfigString(CS_SYSTEMINFO, systemInfo, sizeof(systemInfo));
        OVA_DrawFinalMapLoading(info, systemInfo);
    }
    UI_VoteNextMapMenu_Close();

    switch (state.connState) {
    case CA_CONNECTING:
    case CA_CHALLENGING:
        OVA_DrawLoadStatus("Connecting...", 0);
        break;
    case CA_CONNECTED:
        trap_Cvar_VariableStringBuffer("cl_downloadName", downloadName, sizeof(downloadName));
        if (downloadName[0])
            UI_DisplayDownloadInfo(downloadName);
        else
            OVA_DrawLoadStatus("Waiting for map data...", 0);
        break;
    case CA_LOADING:
        OVA_DrawLoadStatus("Loading map...", 0);
        break;
    case CA_PRIMED:
        OVA_DrawLoadStatus("Waiting for game state...", 1);
        break;
    default:
        break;
    }
}


/*
===================
UI_KeyConnect
===================
*/
void UI_KeyConnect( int key ) {
	if ( key == K_ESCAPE ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, "disconnect\n" );
		return;
	}
}
