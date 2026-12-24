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
// cl.input.c  -- builds an intended movement command to send to the server

#include "client.h"
#include "../qcommon/ova_net_profile.h"
#include "../../gamecode/code/qcommon/ova_taunt_timing.h"

static unsigned frame_msec;
static int old_com_frameTime;

/*
===============================================================================

KEY BUTTONS

Continuous button event tracking is complicated by the fact that two different
input sources (say, mouse button 1 and the control key) can both press the
same button, but the button should only be released when both of the
pressing key have been released.

When a key event issues a button command (+forward, +attack, etc), it appends
its key number as argv(1) so it can be matched up with the release.

argv(2) will be set to the time the event happened, which allows exact
control even at low framerates when the down and up events may both get queued
at the same time.

===============================================================================
*/

typedef struct {
	int			down[2];		// key nums holding it down
	unsigned	downtime;		// msec timestamp
	unsigned	msec;			// msec down this frame if both a down and up happened
	qboolean	active;			// current state
	qboolean	wasPressed;		// set when down, not cleared when up
} kbutton_t;

static kbutton_t in_left, in_right, in_forward, in_back;
static kbutton_t in_lookup, in_lookdown, in_moveleft, in_moveright;
static kbutton_t in_strafe, in_speed;
static kbutton_t in_up, in_down;
static kbutton_t in_buttons[16];
static unsigned jumpResetTime;

static cvar_t *cl_nodelta;

static cvar_t *cl_showSend;

static cvar_t *cl_sensitivity;
#include <float.h>
#include "ql_mouse_curve.h"
static qboolean inputSameTick;
static cvar_t *m_cpi;
static cvar_t *cl_mouseAccel;
static cvar_t *cl_mouseAccelOffset;
static cvar_t *cl_mouseAccelStyle;
static cvar_t *cl_mouseAccelPower;
static cvar_t *cl_mouseSensCap;
static cvar_t *cl_showMouseRate;

static cvar_t *cl_run;
static cvar_t *cl_freelook;

static cvar_t *cl_yawspeed;
static cvar_t *cl_pitchspeed;
static cvar_t *cl_anglespeedkey;

static cvar_t *cl_lanForcePackets;
static cvar_t *cl_packetdup;

static cvar_t *m_pitch;
static cvar_t *m_yaw;
static cvar_t *m_forward;
static cvar_t *m_side;
static cvar_t *m_filter;

static qboolean in_mlooking;

static void IN_CenterView( void ) {
	cl.viewangles[PITCH] = -SHORT2ANGLE(cl.snap.ps.delta_angles[PITCH]);
}

static void IN_MLookDown( void ) {
	in_mlooking = qtrue;
}


static void IN_MLookUp( void ) {
	in_mlooking = qfalse;
	if ( !cl_freelook->integer ) {
		IN_CenterView ();
	}
}


static void IN_KeyDown( kbutton_t *b ) {
	const char *c;
	int	k;

	c = Cmd_Argv(1);
	if ( c[0] ) {
		k = atoi(c);
	} else {
		k = -1;		// typed manually at the console for continuous down
	}

	if ( k == b->down[0] || k == b->down[1] ) {
		return;		// repeating key
	}

	if ( !b->down[0] ) {
		b->down[0] = k;
	} else if ( !b->down[1] ) {
		b->down[1] = k;
	} else {
		Com_Printf ("Three keys down for a button!\n");
		return;
	}

	if ( b->active ) {
		return;		// still down
	}

	// save timestamp for partial frame summing
	c = Cmd_Argv(2);
	b->downtime = atoi(c);

	b->active = qtrue;
	b->wasPressed = qtrue;
}


static void IN_KeyUp( kbutton_t *b ) {
	unsigned uptime;
	const char *c;
	int		k;

	c = Cmd_Argv(1);
	if ( c[0] ) {
		k = atoi(c);
	} else {
		// typed manually at the console, assume for unsticking, so clear all
		b->down[0] = b->down[1] = 0;
		b->active = qfalse;
		return;
	}

	if ( b->down[0] == k ) {
		b->down[0] = 0;
	} else if ( b->down[1] == k ) {
		b->down[1] = 0;
	} else {
		return;		// key up without corresponding down (menu pass through)
	}
	if ( b->down[0] || b->down[1] ) {
		return;		// some other key is still holding it down
	}

	b->active = qfalse;

	// save timestamp for partial frame summing
	c = Cmd_Argv(2);
	uptime = atoi(c);
	if ( uptime ) {
		const int elapsed = uptime - b->downtime;
		if ( elapsed > 0 ) {
			b->msec += elapsed;
		}
	} else {
		b->msec += frame_msec / 2;
	}

	b->active = qfalse;
}


/*
===============
CL_KeyState

Returns the fraction of the frame that the key was down
===============
*/
static float CL_KeyState( kbutton_t *key ) {
	float		val;
	int			msec;

	msec = key->msec;
	key->msec = 0;

	if ( key->active ) {
		// still down
		if ( !key->downtime ) {
			msec = com_frameTime;
			key->downtime = com_frameTime;
		} else {
			const int elapsed = com_frameTime - key->downtime;
			// At high FPS a second command can have the same millisecond.
            // Preserve held movement, including crouch while strafing. Future
            // events, releases, turn keys and the jump edge stay on their own path.
            if (inputSameTick && elapsed == 0 && (key == &in_down ||
                key == &in_forward || key == &in_back ||
                key == &in_moveleft || key == &in_moveright)) return 1.0f;
            // The post-server event pump can deliver a key after com_frameTime.
			if ( elapsed >= 0 ) {
				msec += elapsed;
				key->downtime = com_frameTime;
			}
		}
	}

#if 0
	if (msec) {
		Com_Printf ("%i ", msec);
	}
#endif

	val = (float)msec / frame_msec;
	if ( val < 0 ) {
		val = 0;
	}
	if ( val > 1 ) {
		val = 1;
	}

	return val;
}


static void IN_UpDown(void) {IN_KeyDown(&in_up);}
static void IN_UpUp(void) {IN_KeyUp(&in_up);}
void CL_ClearJumpPressAt(unsigned time) {
	jumpResetTime = time ? time : (unsigned)Sys_Milliseconds();
	in_up.wasPressed = qfalse;
}
static void IN_DownDown(void) {IN_KeyDown(&in_down);}
static void IN_DownUp(void) {IN_KeyUp(&in_down);}
static void IN_LeftDown(void) {IN_KeyDown(&in_left);}
static void IN_LeftUp(void) {IN_KeyUp(&in_left);}
static void IN_RightDown(void) {IN_KeyDown(&in_right);}
static void IN_RightUp(void) {IN_KeyUp(&in_right);}
static void IN_ForwardDown(void) {IN_KeyDown(&in_forward);}
static void IN_ForwardUp(void) {IN_KeyUp(&in_forward);}
static void IN_BackDown(void) {IN_KeyDown(&in_back);}
static void IN_BackUp(void) {IN_KeyUp(&in_back);}
static void IN_LookupDown(void) {IN_KeyDown(&in_lookup);}
static void IN_LookupUp(void) {IN_KeyUp(&in_lookup);}
static void IN_LookdownDown(void) {IN_KeyDown(&in_lookdown);}
static void IN_LookdownUp(void) {IN_KeyUp(&in_lookdown);}
static void IN_MoveleftDown(void) {IN_KeyDown(&in_moveleft);}
static void IN_MoveleftUp(void) {IN_KeyUp(&in_moveleft);}
static void IN_MoverightDown(void) {IN_KeyDown(&in_moveright);}
static void IN_MoverightUp(void) {IN_KeyUp(&in_moveright);}

static void IN_SpeedDown(void) {IN_KeyDown(&in_speed);}
static void IN_SpeedUp(void) {IN_KeyUp(&in_speed);}
static void IN_StrafeDown(void) {IN_KeyDown(&in_strafe);}
static void IN_StrafeUp(void) {IN_KeyUp(&in_strafe);}

static void IN_Button0Down(void) {IN_KeyDown(&in_buttons[0]);}
static void IN_Button0Up(void) {IN_KeyUp(&in_buttons[0]);}
static void IN_Button1Down(void) {IN_KeyDown(&in_buttons[1]);}
static void IN_Button1Up(void) {IN_KeyUp(&in_buttons[1]);}
static void IN_Button2Down(void) {IN_KeyDown(&in_buttons[2]);}
static void IN_Button2Up(void) {IN_KeyUp(&in_buttons[2]);}
static void IN_Button3Down(void) {IN_KeyDown(&in_buttons[3]);}
static void IN_Button3Up(void) {IN_KeyUp(&in_buttons[3]);}
static void IN_Button4Down(void) {IN_KeyDown(&in_buttons[4]);}
static void IN_Button4Up(void) {IN_KeyUp(&in_buttons[4]);}
static void IN_Button5Down(void) {IN_KeyDown(&in_buttons[5]);}
static void IN_Button5Up(void) {IN_KeyUp(&in_buttons[5]);}
static void IN_Button6Down(void) {IN_KeyDown(&in_buttons[6]);}
static void IN_Button6Up(void) {IN_KeyUp(&in_buttons[6]);}
static void IN_Button7Down(void) {IN_KeyDown(&in_buttons[7]);}
static void IN_Button7Up(void) {IN_KeyUp(&in_buttons[7]);}
static void IN_Button8Down(void) {IN_KeyDown(&in_buttons[8]);}
static void IN_Button8Up(void) {IN_KeyUp(&in_buttons[8]);}
static void IN_Button9Down(void) {IN_KeyDown(&in_buttons[9]);}
static void IN_Button9Up(void) {IN_KeyUp(&in_buttons[9]);}
static void IN_Button10Down(void) {IN_KeyDown(&in_buttons[10]);}
static void IN_Button10Up(void) {IN_KeyUp(&in_buttons[10]);}
static void IN_Button11Down(void) {IN_KeyDown(&in_buttons[11]);}
static void IN_Button11Up(void) {IN_KeyUp(&in_buttons[11]);}
static void IN_Button12Down(void) {IN_KeyDown(&in_buttons[12]);}
static void IN_Button12Up(void) {IN_KeyUp(&in_buttons[12]);}
static void IN_Button13Down(void) {IN_KeyDown(&in_buttons[13]);}
static void IN_Button13Up(void) {IN_KeyUp(&in_buttons[13]);}
static void IN_Button14Down(void) {IN_KeyDown(&in_buttons[14]);}
static void IN_Button14Up(void) {IN_KeyUp(&in_buttons[14]);}
static void IN_Button15Down(void) {IN_KeyDown(&in_buttons[15]);}
static void IN_Button15Up(void) {IN_KeyUp(&in_buttons[15]);}


//==========================================================================


/*
================
CL_AdjustAngles

Moves the local angle positions
================
*/
static void CL_AdjustAngles( void ) {
	float	speed;

	if ( in_speed.active ) {
		speed = 0.001 * cls.frametime * cl_anglespeedkey->value;
	} else {
		speed = 0.001 * cls.frametime;
	}

	if ( !in_strafe.active ) {
		cl.viewangles[YAW] -= speed*cl_yawspeed->value*CL_KeyState (&in_right);
		cl.viewangles[YAW] += speed*cl_yawspeed->value*CL_KeyState (&in_left);
	}

	cl.viewangles[PITCH] -= speed*cl_pitchspeed->value * CL_KeyState (&in_lookup);
	cl.viewangles[PITCH] += speed*cl_pitchspeed->value * CL_KeyState (&in_lookdown);
}


/*
================
CL_KeyMove

Sets the usercmd_t based on key states
================
*/
static void CL_KeyMove( usercmd_t *cmd ) {
	int		movespeed;
	int		forward, side, up;
	const unsigned jumpTime = in_up.downtime;
	const qboolean futureJump = in_up.wasPressed && jumpTime &&
		(int)((unsigned)com_frameTime - jumpTime) < 0;

	//
	// adjust for speed key / running
	// the walking flag is to keep animations consistent
	// even during acceleration and deceleration
	//
	if ( in_speed.active ^ cl_run->integer ) {
		movespeed = 127;
		cmd->buttons &= ~BUTTON_WALKING;
	} else {
		cmd->buttons |= BUTTON_WALKING;
		movespeed = 64;
	}

	forward = 0;
	side = 0;
	up = 0;
	if ( in_strafe.active ) {
		side += movespeed * CL_KeyState (&in_right);
		side -= movespeed * CL_KeyState (&in_left);
	}

	side += movespeed * CL_KeyState (&in_moveright);
	side -= movespeed * CL_KeyState (&in_moveleft);


	if (!futureJump) {
		up += movespeed * CL_KeyState (&in_up);
	}
	up -= movespeed * CL_KeyState (&in_down);
	/* A brief keyboard press can average below PM_CheckJump's threshold.
	 * Preserve its edge once, using the command at or after the input time. */
	if (in_up.wasPressed && !futureJump) {
		in_up.wasPressed = qfalse;
		if (jumpTime && (!jumpResetTime || (int)(jumpTime - jumpResetTime) > 0) &&
			gw_active && !gw_minimized && !Key_GetCatcher() &&
			!in_down.active && !in_down.wasPressed && up >= 0 && up < 10) {
			up = 10;
		}
	}
	in_down.wasPressed = qfalse;

	forward += movespeed * CL_KeyState (&in_forward);
	forward -= movespeed * CL_KeyState (&in_back);

	cmd->forwardmove = ClampCharMove( forward );
	cmd->rightmove = ClampCharMove( side );
	cmd->upmove = ClampCharMove( up );
}


/*
=================
CL_MouseEvent
=================
*/
void CL_MouseEvent( int dx, int dy ) {
	const int catcher = Key_GetCatcher();
	if ( !catcher && CL_ReplayMouse( dx, dy ) ) return;
	if ( catcher & KEYCATCH_UI ) {
		VM_Call( uivm, 2, UI_MOUSE_EVENT, dx, dy );
	} else if ( catcher & KEYCATCH_CGAME ) {
		VM_Call( cgvm, 2, CG_MOUSE_EVENT, dx, dy );
	} else {
		cl.mouseDx[cl.mouseIndex] += dx;
		cl.mouseDy[cl.mouseIndex] += dy;
	}
}


// Carry only arithmetic rounding error. The current input is applied now.
// Discard the carry if prediction, keys or a pitch clamp replaced the angle.
static void CL_AddMouseAngle(int axis, double delta) {
    const float angle = cl.viewangles[axis];
    double next;
    if (delta == 0.0)
        return;
    next = (double)angle + delta;
    if (angle == cl.mouseAngle[axis].last)
        next += cl.mouseAngle[axis].remainder;
    cl.viewangles[axis] = (float)next;
    cl.mouseAngle[axis].last = cl.viewangles[axis];
    cl.mouseAngle[axis].remainder = next - (double)cl.viewangles[axis];
}

void CL_ResetMouseDeltas( void ) {
	Com_Memset( cl.mouseAngle, 0, sizeof( cl.mouseAngle ) );
	Com_Memset( cl.mouseDx, 0, sizeof( cl.mouseDx ) );
	Com_Memset( cl.mouseDy, 0, sizeof( cl.mouseDy ) );
}


/*
=================
CL_JoystickEvent

Joystick values stay set until changed
=================
*/
void CL_JoystickEvent( int axis, int value, int time ) {
	if ( axis < 0 || axis >= MAX_JOYSTICK_AXIS ) {
		Com_Error( ERR_DROP, "CL_JoystickEvent: bad axis %i", axis );
	} else {
		cl.joystickAxis[axis] = value;
	}
}


/*
=================
CL_JoystickMove
=================
*/
static void CL_JoystickMove( usercmd_t *cmd ) {
	//int		movespeed;
	float	anglespeed;

	if ( in_speed.active ^ cl_run->integer ) {
		//movespeed = 2;
	} else {
		//movespeed = 1;
		cmd->buttons |= BUTTON_WALKING;
	}

	if ( in_speed.active ) {
		anglespeed = 0.001 * cls.frametime * cl_anglespeedkey->value;
	} else {
		anglespeed = 0.001 * cls.frametime;
	}

	if ( !in_strafe.active ) {
		cl.viewangles[YAW] += anglespeed * cl_yawspeed->value * cl.joystickAxis[AXIS_SIDE];
	} else {
		cmd->rightmove = ClampCharMove( cmd->rightmove + cl.joystickAxis[AXIS_SIDE] );
	}

	if ( in_mlooking ) {
		cl.viewangles[PITCH] += anglespeed * cl_pitchspeed->value * cl.joystickAxis[AXIS_FORWARD];
	} else {
		cmd->forwardmove = ClampCharMove( cmd->forwardmove + cl.joystickAxis[AXIS_FORWARD] );
	}

	cmd->upmove = ClampCharMove( cmd->upmove + cl.joystickAxis[AXIS_UP] );
}


/*
=================
CL_MouseMove
=================
*/
static void CL_MouseMove( usercmd_t *cmd )
{
	float mx, my;

    const float cpi = cl_mouseAccelStyle->integer == 0 ? m_cpi->value : 0.0f;
    const float angular = cpi > 0 ? 1.0f / .022f : 1.0f;
    /* Keep counts queued until a real time interval exists for acceleration.
     * Never defer unaccelerated input, even above 1000 fps. */
    if (inputSameTick && cl_mouseAccelStyle->integer == 0 && cl_mouseAccel->value != 0) return;

	// allow mouse smoothing
	if (m_filter->integer)
	{
		mx = (cl.mouseDx[0] + cl.mouseDx[1]) * 0.5f;
		my = (cl.mouseDy[0] + cl.mouseDy[1]) * 0.5f;
	}
	else
	{
		mx = cl.mouseDx[cl.mouseIndex];
		my = cl.mouseDy[cl.mouseIndex];
	}

	cl.mouseIndex ^= 1;
	cl.mouseDx[cl.mouseIndex] = 0;
	cl.mouseDy[cl.mouseIndex] = 0;

	if (mx == 0.0f && my == 0.0f)
		return;

    if (cpi > 0) {
        mx /= cpi / 2.54f;
        my /= cpi / 2.54f;
    }

	if ( cl_mouseAccel->value != 0.0f )
	{
		if ( cl_mouseAccelStyle->integer == 0 )
		{
			float accelSensitivity;
			float rate;

			rate = sqrt(mx * mx + my * my) / (float) frame_msec;

			if (cpi > 0) rate *= 1000.0f;
            accelSensitivity = OVA_AccelSensitivity(cl_sensitivity->value, rate,
                cl_mouseAccel->value, cl_mouseAccelOffset->value,
                cl_mouseAccelPower->value, cl_mouseSensCap->value);
            mx *= accelSensitivity;
			my *= accelSensitivity;

			if ( cl_showMouseRate->integer )
				Com_Printf( "rate: %f, accelSensitivity: %f\n", rate, accelSensitivity );
		}
		else
		{
			float rate[2];
			float power[2];
			float offset = cl_mouseAccelOffset->value == 0 ? 5.0f : cl_mouseAccelOffset->value;

			// clip at a small positive number to avoid division
			// by zero (or indeed going backwards!)
			if ( offset < 0.001f ) {
				offset = 0.001f;
			}

			// sensitivity remains pretty much unchanged at low speeds
			// cl_mouseAccel is a power value to how the acceleration is shaped
			// cl_mouseAccelOffset is the rate for which the acceleration will have doubled the non accelerated amplification
			// NOTE: decouple the config cvars for independent acceleration setup along X and Y?

			rate[0] = fabsf( mx ) / (float) frame_msec;
			rate[1] = fabsf( my ) / (float) frame_msec;
			power[0] = powf( rate[0] / offset, cl_mouseAccel->value );
			power[1] = powf( rate[1] / offset, cl_mouseAccel->value );

			mx = cl_sensitivity->value * (mx + ((mx < 0) ? -power[0] : power[0]) * offset);
			my = cl_sensitivity->value * (my + ((my < 0) ? -power[1] : power[1]) * offset);

			if(cl_showMouseRate->integer)
				Com_Printf("ratex: %f, ratey: %f, powx: %f, powy: %f\n", rate[0], rate[1], power[0], power[1]);
		}
	}
	else
	{
		mx *= cl_sensitivity->value;
		my *= cl_sensitivity->value;
	}

	// ingame FOV
	mx *= cl.cgameSensitivity;
	my *= cl.cgameSensitivity;

	// add mouse X/Y movement to cmd
	if ( in_strafe.active )
		cmd->rightmove = ClampCharMove( cmd->rightmove + m_side->value * mx );
	else
		CL_AddMouseAngle( YAW, -(double)(m_yaw->value * angular) * mx );

	if ( (in_mlooking || cl_freelook->integer) && !in_strafe.active )
		CL_AddMouseAngle( PITCH, (double)(m_pitch->value * angular) * my );
	else
		cmd->forwardmove = ClampCharMove( cmd->forwardmove - m_forward->value * my );
}


/*
==============
CL_CmdButtons
==============
*/
static void CL_CmdButtons( usercmd_t *cmd ) {
	int		i;

	//
	// figure button bits
	// send a button bit even if the key was pressed and released in
	// less than a frame
	//
	for ( i = 0 ; i < ARRAY_LEN( in_buttons ); i++ ) {
		if ( in_buttons[i].active || in_buttons[i].wasPressed ) {
			cmd->buttons |= 1 << i;
		}
		in_buttons[i].wasPressed = qfalse;
	}

	if ( Key_GetCatcher() ) {
		cmd->buttons |= BUTTON_TALK;
	}

	// allow the game to know if any key at all is
	// currently pressed, even if it isn't bound to anything
	if ( anykeydown && Key_GetCatcher() == 0 ) {
		cmd->buttons |= BUTTON_ANY;
	}
}


static qboolean cl_offensiveTauntPending;
static qboolean cl_standardTauntPending;

static void CL_StandardTaunt_f( void ) {
	if ( cls.state == CA_ACTIVE && !clc.demoplaying ) cl_standardTauntPending = qtrue;
}

static void CL_OffensiveTaunt_f( void ) {
	if ( cls.state == CA_ACTIVE && !clc.demoplaying  ) {
		cl_offensiveTauntPending = qtrue;
	}
}

static qboolean CL_SupportsOffensiveTaunt( void ) {
	const char *version = cl.gameState.stringData + cl.gameState.stringOffsets[CS_GAME_VERSION];
	if ( cls.state == CA_ACTIVE && !clc.demoplaying &&
		 ( !strcmp(version, OVA_TAUNT_GAME_VERSION) || !strcmp(version, OVA_TAUNT_GAME_VERSION_LEGACY) ) ) {
		return qtrue;
	}
	return qfalse;
}

static void CL_LegacyTaunt_f( void ) {
	Com_Printf( "Bind taunt2 to play the offensive taunt.\n" );
}

/*
==============
CL_FinishMove
==============
*/
static void CL_FinishMove( usercmd_t *cmd, qboolean tauntPressed ) {
	int i;
	const qboolean offensive = cl_offensiveTauntPending;
	const qboolean standard = cl_standardTauntPending;

	cl_offensiveTauntPending = qfalse;
	cl_standardTauntPending = qfalse;
	cmd->weapon = cl.cgameUserCmdValue;
	if ( offensive && CL_SupportsOffensiveTaunt() &&
		 cmd->weapon <= OVA_TAUNT_WEAPON_MASK ) {
		cmd->weapon |= 1 << OVA_TAUNT_WEAPON_BITS;
		cmd->buttons &= ~BUTTON_GESTURE;
	} else if ( standard ) {
		cmd->buttons |= BUTTON_GESTURE;
	} else if ( !tauntPressed || Key_GetCatcher() ) {
		cmd->buttons &= ~BUTTON_GESTURE;
	}

	// send the current server time so the amount of movement
	// can be determined without allowing cheating
	cmd->serverTime = cl.serverTime;

	for (i=0 ; i<3 ; i++) {
		cmd->angles[i] = ANGLE2SHORT(cl.viewangles[i]);
	}
}


/*
=================
CL_CreateCmd
=================
*/
static usercmd_t CL_CreateCmd( void ) {
	usercmd_t	cmd;
	vec3_t		oldAngles;
	const qboolean tauntPressed = in_buttons[3].wasPressed;
	const qboolean selectingClip = CL_HighlightDialog();

	VectorCopy( cl.viewangles, oldAngles );

	// keyboard angle adjustment
	CL_AdjustAngles ();

	Com_Memset( &cmd, 0, sizeof( cmd ) );

	CL_CmdButtons( &cmd );

	// get basic movement from keyboard
	CL_KeyMove( &cmd );

	// get basic movement from mouse
	CL_MouseMove( &cmd );

	// get basic movement from joystick
	CL_JoystickMove( &cmd );

	// check to make sure the angles haven't wrapped
	if ( cl.viewangles[PITCH] - oldAngles[PITCH] > 90 ) {
		cl.viewangles[PITCH] = oldAngles[PITCH] + 90;
	} else if ( oldAngles[PITCH] - cl.viewangles[PITCH] > 90 ) {
		cl.viewangles[PITCH] = oldAngles[PITCH] - 90;
	}

	if ( Key_GetCatcher() & KEYCATCH_ADMIN ) {
		VectorCopy( oldAngles, cl.viewangles );
		cmd.forwardmove = cmd.rightmove = cmd.upmove = 0;
		cmd.buttons = BUTTON_TALK;
	}

	// Keep long-running yaw accumulation within one revolution of zero.
	// ANGLE2SHORT performs the single quantization shared by prediction and GAME.
	if ( fabsf( cl.viewangles[YAW] ) >= 360.0f )
		cl.viewangles[YAW] = fmodf( cl.viewangles[YAW], 360.0f );

	if ( selectingClip ) {
		VectorCopy( oldAngles, cl.viewangles );
		cmd.forwardmove = cmd.rightmove = cmd.upmove = 0;
		cmd.buttons &= BUTTON_TALK;
	}
	CL_FinishMove( &cmd, tauntPressed && !selectingClip );

	// draw debug graphs of turning for mouse testing
	if ( cl_debugMove->integer ) {
		if ( cl_debugMove->integer == 1 ) {
			SCR_DebugGraph( fabsf( AngleSubtract( cl.viewangles[YAW], oldAngles[YAW] ) ) );
		} else if ( cl_debugMove->integer == 2 ) {
			SCR_DebugGraph( fabsf( cl.viewangles[PITCH] - oldAngles[PITCH] ) );
		}
	}

	return cmd;
}


/*
=================
CL_CreateNewCommands

Create a new usercmd_t structure for this frame
=================
*/
static void CL_CreateNewCommands( void ) {
	int			cmdNum;

	// no need to create usercmds until we have a gamestate
	if ( cls.state < CA_PRIMED ) {
		return;
	}

	frame_msec = com_frameTime - old_com_frameTime;
	inputSameTick = frame_msec == 0;

	// if running over 1000fps, act as if each frame is 1ms
	// prevents divisions by zero
	if ( frame_msec < 1 ) {
		frame_msec = 1;
	}

	// if running less than 5fps, truncate the extra time to prevent
	// unexpected moves after a hitch
	if ( frame_msec > 200 ) {
		frame_msec = 200;
	}
	old_com_frameTime = com_frameTime;


	// generate a command for this frame
	cl.cmdNumber++;
	cmdNum = cl.cmdNumber & CMD_MASK;
	cl.cmds[cmdNum] = CL_CreateCmd();
	Com_FrameTraceUsercmd( &cl.cmds[cmdNum] );
}


/*
=================
CL_ReadyToSendPacket

Returns qfalse if we are over the maxpackets limit
and should choke back the bandwidth a bit by not sending
a packet this frame.  All the commands will still get
delivered in the next packet, but saving a header and
getting more delta compression will reduce total bandwidth.
=================
*/
// Align the start of a new schedule, never nudge an established clock.
// Add at most 999 us to the *second* interval. The first packet is sent
// immediately as before. All subsequent deadlines remain 8 ms apart.
int64_t CL_FirstSendSlot( int64_t nowUs ) {
#ifdef _WIN32
	if ( Com_UseInputDeadline() ) {
		const int rate = Com_ClientFpsLimit();
		const int phase = Sys_ClockPhaseUs( nowUs );
		if ( phase >= 0 && CL_ServiceRate( rate ) != rate && rate % OVA_NET_CLIENT_PACKETS == 0 ) {
			return nowUs + (1750 - phase) % 1000;
		}
	}
#endif
	return nowUs;
}

static qboolean CL_PacketSlotDue( int64_t frameTimeUs ) {
	return (frameTimeUs + 250) * OVA_NET_CLIENT_PACKETS >= cl.nextCommandPacket;
}

static qboolean CL_ReadyToSendPacket( int64_t frameTimeUs ) {
	int		oldPacketNum;
	int		delta;

	// don't send anything if playing back a demo
	if ( clc.demoplaying || cls.state == CA_CINEMATIC ) {
		return qfalse;
	}

	// If we are downloading, we send no less than 50ms between packets
	if ( *clc.downloadTempName && cls.realtime - clc.lastPacketSentTime < 50 ) {
		return qfalse;
	}

	// if we don't have a valid gamestate yet, only send one packet a second
	if ( cls.state != CA_ACTIVE && cls.state != CA_PRIMED &&
		!*clc.downloadTempName &&
		cls.realtime - clc.lastPacketSentTime < RETRANSMIT_TIMEOUT ) {
		return qfalse;
	}

	// send every frame for loopbacks
	if ( clc.netchan.remoteAddress.type == NA_LOOPBACK ) {
		return qtrue;
	}

	if ( cls.state == CA_ACTIVE && !*clc.downloadTempName ) {
		// Accumulate fractional periods across client frames. Discard time debt
		// after a stall and send at most one command packet per frame.
		const int64_t period = 1000000;
		const int64_t now = frameTimeUs * OVA_NET_CLIENT_PACKETS;
		if ( cl_lanForcePackets->integer && clc.netchan.isLANAddress ) {
			cl.nextCommandPacket = 0;
			return qtrue;
		}
		// A slightly early poll on a frame-aligned send slot would otherwise
		// add a full render frame. Keep the original phase and rate budget.
		if ( !CL_PacketSlotDue( frameTimeUs ) ) {
			return qfalse;
		}
		if ( !cl.nextCommandPacket || now - cl.nextCommandPacket >= period ) {
			cl.nextCommandPacket = CL_FirstSendSlot( frameTimeUs ) * OVA_NET_CLIENT_PACKETS;
		}
		cl.nextCommandPacket += period;
		return qtrue;
	}

	oldPacketNum = (clc.netchan.outgoingSequence - 1) & PACKET_MASK;
	delta = cls.realtime - cl.outPackets[ oldPacketNum ].p_realtime;
	if ( delta < 1000 / OVA_NET_CLIENT_PACKETS ) {
		// the accumulated commands will go out in the next packet
		return qfalse;
	}

	return qtrue;
}


static cvar_t *cl_attackBackup;

// Move messages must carry a contiguous, chronological suffix. Extend it
// only to a recent press, without sending a packet or synthesizing input.
static int CL_AttackHistory( int count ) {
	int oldest, num;
	const int depth = cl_attackBackup ? cl_attackBackup->integer : 0;
	if ( depth <= cl_packetdup->integer || depth > 3 || cl_packetdup->integer < 1 ||
	     count <= 0 || count >= MAX_PACKET_USERCMDS || cls.state != CA_ACTIVE ||
	     clc.demoplaying || clc.netchan.remoteAddress.type == NA_LOOPBACK )
		return count;

	oldest = cl.outPackets[(clc.netchan.outgoingSequence - 1 - depth) & PACKET_MASK].p_cmdNumber;
	if ( oldest < cl.cmdNumber - MAX_PACKET_USERCMDS )
		oldest = cl.cmdNumber - MAX_PACKET_USERCMDS;
	if ( oldest < cl.cmdPacketFloor )
		oldest = cl.cmdPacketFloor;
	for ( num = cl.cmdNumber - count; num > oldest; --num ) {
		if ( (cl.cmds[num & CMD_MASK].buttons & BUTTON_ATTACK) &&
		     !(cl.cmds[(num - 1) & CMD_MASK].buttons & BUTTON_ATTACK) )
			count = cl.cmdNumber - num + 1;
	}
	return count;
}

/*
===================
CL_WritePacket

Create and send the command packet to the server
Including both the reliable commands and the usercmds

During normal gameplay, a client packet will contain something like:

4	sequence number
2	qport
4	serverid
4	acknowledged sequence number
4	clc.serverCommandSequence
<optional reliable commands>
1	clc_move or clc_moveNoDelta
1	command count
<count * usercmds>

===================
*/
void CL_WritePacket( int repeat ) {
	msg_t		buf;
	byte		data[ MAX_MSGLEN_BUF ];
	int			i, j, n;
	usercmd_t	*cmd, *oldcmd;
	usercmd_t	nullcmd;
	int			packetNum;
	int			oldPacketNum;
	int			count, key;

	// don't send anything if playing back a demo
	if ( clc.demoplaying || cls.state == CA_CINEMATIC ) {
		return;
	}

	Com_Memset( &nullcmd, 0, sizeof(nullcmd) );
	oldcmd = &nullcmd;

	MSG_Init( &buf, data, MAX_MSGLEN );

	MSG_Bitstream( &buf );
	// write the current serverId so the server
	// can tell if this is from the current gameState
	MSG_WriteLong( &buf, cl.serverId );

	// write the last message we received, which can
	// be used for delta compression, and is also used
	// to tell if we dropped a gamestate
	MSG_WriteLong( &buf, clc.serverMessageSequence );

	// write the last reliable message we received
	MSG_WriteLong( &buf, clc.serverCommandSequence );

	// write any unacknowledged clientCommands
	n = clc.reliableSequence - clc.reliableAcknowledge;
	for ( i = 0; i < n; i++ ) {
		const int index = clc.reliableAcknowledge + 1 + i;
		MSG_WriteByte( &buf, clc_clientCommand );
		MSG_WriteLong( &buf, index );
		MSG_WriteString( &buf, clc.reliableCommands[ index & ( MAX_RELIABLE_COMMANDS - 1 ) ] );
	}

	// we want to send all the usercmds that were generated in the last
	// few packet, so even if a couple packets are dropped in a row,
	// all the cmds will make it to the server

	oldPacketNum = (clc.netchan.outgoingSequence - 1 - cl_packetdup->integer) & PACKET_MASK;
	// A fast restart keeps packet sequence numbers but invalidates old commands.
	count = cl.cmdNumber - MAX( cl.outPackets[ oldPacketNum ].p_cmdNumber, cl.cmdPacketFloor );
	count = CL_AttackHistory( count );
	if ( count > MAX_PACKET_USERCMDS ) {
		count = MAX_PACKET_USERCMDS;
		// A high frame cap may generate more history than one move message carries.
		// Keep the latest commands. Report only loss of newly generated input.
		const int previous = (clc.netchan.outgoingSequence - 1) & PACKET_MASK;
		if ( cl.cmdNumber - MAX( cl.outPackets[ previous ].p_cmdNumber, cl.cmdPacketFloor ) > count )
			Com_DPrintf( "Usercmd backlog exceeds %d commands\n", count );
	}
	if ( count >= 1 ) {
		if ( cl_showSend->integer ) {
			Com_Printf( "(%i)", count );
		}

		// begin a client move command
		if ( cl_nodelta->integer || !cl.snap.valid || clc.demowaiting || clc.serverMessageSequence != cl.snap.messageNum ) {
			MSG_WriteByte( &buf, clc_moveNoDelta );
		} else {
			MSG_WriteByte( &buf, clc_move );
		}

		// write the command count
		MSG_WriteByte( &buf, count );

		// use the checksum feed in the key
		key = clc.checksumFeed;
		// also use the message acknowledge
		key ^= clc.serverMessageSequence;
		// also use the last acknowledged server command in the key
		key ^= MSG_HashKey(clc.serverCommands[ clc.serverCommandSequence & (MAX_RELIABLE_COMMANDS-1) ], 32);

		// write all the commands, including the predicted command
		for ( i = 0 ; i < count ; i++ ) {
			j = (cl.cmdNumber - count + i + 1) & CMD_MASK;
			cmd = &cl.cmds[j];
			MSG_WriteDeltaUsercmdKey (&buf, key, oldcmd, cmd);
			oldcmd = cmd;
		}
	}

	//
	// deliver the message
	//
	packetNum = clc.netchan.outgoingSequence & PACKET_MASK;
	cl.outPackets[ packetNum ].p_realtime = cls.realtime;
	cl.outPackets[ packetNum ].p_serverTime = oldcmd->serverTime;
	cl.outPackets[ packetNum ].p_cmdNumber = cl.cmdNumber;
	clc.lastPacketSentTime = cls.realtime;

	if ( cl_showSend->integer ) {
		Com_Printf( "%i ", buf.cursize );
	}

	MSG_WriteByte( &buf, clc_EOF );

	if ( buf.overflowed ) {
		if ( cls.state >= CA_CONNECTED && cls.state != CA_CINEMATIC ) {
			cls.state = CA_CONNECTING; // to avoid recursive error
		}
		Com_Error( ERR_DROP, "%s: message overflowed", __func__ );
	}

	Com_FrameTraceCommandPacket( clc.netchan.outgoingSequence, oldcmd->serverTime, count, buf.cursize );

	if ( repeat == 0 || clc.netchan.remoteAddress.type == NA_LOOPBACK ) {
		CL_Netchan_Transmit( &clc.netchan, &buf );
	} else {
		CL_Netchan_Enqueue( &clc.netchan, &buf, repeat + 1 );
		NET_FlushPacketQueue( 0 );
	}
}


/*
=================
CL_SendCmd

Called every frame to builds and sends a command packet to the server.
=================
*/
qboolean CL_AttackPending( void ) {
	const qboolean pressed = in_buttons[0].active || in_buttons[0].wasPressed;
	const qboolean attacking = (cl.cmds[cl.cmdNumber & CMD_MASK].buttons & BUTTON_ATTACK) != 0;
	return pressed != attacking;
}

void CL_SendCmd( int64_t frameTimeUs, qboolean draw ) {
	// don't send any message if not connected
	if ( cls.state < CA_CONNECTED ) {
		return;
	}

	// don't send commands if paused
	if ( com_sv_running->integer && sv_paused->integer && cl_paused->integer ) {
		return;
	}

	// Multiple uncapped renders can share one engine and server millisecond.
	// Keep queued input for the next command instead of filling the command
	// ring with duplicate timestamps or flooding the loopback channel.
	if ( cls.state == CA_ACTIVE && cl.cmdNumber > 0 && old_com_frameTime == com_frameTime &&
		 cl.cmds[cl.cmdNumber & CMD_MASK].serverTime == cl.serverTime && !*clc.downloadTempName ) {
		// A valid attack can already be queued in this same millisecond.
		// Dispatch it at its normal slot, without manufacturing another cmd.
		const int prev = (clc.netchan.outgoingSequence - 1) & PACKET_MASK;
		if ( !draw && cl.cmdNumber > cl.cmdPacketFloor && cl.cmdNumber > cl.outPackets[prev].p_cmdNumber &&
		     CL_ReadyToSendPacket( frameTimeUs ) )
			CL_WritePacket( 0 );
		return;
	}

	// Service only. Sample attack edges on the faster clock, without
	// serializing thousands of idle commands or starving the next send.
	if ( !draw && cls.state == CA_ACTIVE && cl.cmdNumber > cl.cmdPacketFloor &&
	     !*clc.downloadTempName && clc.netchan.remoteAddress.type != NA_LOOPBACK &&
	     !CL_PacketSlotDue( frameTimeUs ) ) {
		if ( !CL_AttackPending() )
			return;
	}

	CL_CreateNewCommands();

	// don't send a packet if the last packet was sent too recently
	if ( !CL_ReadyToSendPacket( frameTimeUs ) ) {
		if ( cl_showSend->integer ) {
			Com_Printf( ". " );
		}
		return;
	}

	CL_WritePacket( 0 );
}


/*
============
CL_InitInput
============
*/
void CL_InitInput( void ) {
	cl_attackBackup = Cvar_Get( "cl_attackBackup", "0", CVAR_TEMP );
	Cvar_SetDescription( cl_attackBackup, "Extra attack press protection in the last 2 or 3 packets. 0 keeps cl_packetdup alone." );
	Cmd_AddCommand ("centerview",IN_CenterView);

	Cmd_AddCommand ("+moveup",IN_UpDown);
	Cmd_AddCommand ("-moveup",IN_UpUp);
	Cmd_AddCommand ("+movedown",IN_DownDown);
	Cmd_AddCommand ("-movedown",IN_DownUp);
	Cmd_AddCommand ("+left",IN_LeftDown);
	Cmd_AddCommand ("-left",IN_LeftUp);
	Cmd_AddCommand ("+right",IN_RightDown);
	Cmd_AddCommand ("-right",IN_RightUp);
	Cmd_AddCommand ("+forward",IN_ForwardDown);
	Cmd_AddCommand ("-forward",IN_ForwardUp);
	Cmd_AddCommand ("+back",IN_BackDown);
	Cmd_AddCommand ("-back",IN_BackUp);
	Cmd_AddCommand ("+lookup", IN_LookupDown);
	Cmd_AddCommand ("-lookup", IN_LookupUp);
	Cmd_AddCommand ("+lookdown", IN_LookdownDown);
	Cmd_AddCommand ("-lookdown", IN_LookdownUp);
	Cmd_AddCommand ("+strafe", IN_StrafeDown);
	Cmd_AddCommand ("-strafe", IN_StrafeUp);
	Cmd_AddCommand ("+moveleft", IN_MoveleftDown);
	Cmd_AddCommand ("-moveleft", IN_MoveleftUp);
	Cmd_AddCommand ("+moveright", IN_MoverightDown);
	Cmd_AddCommand ("-moveright", IN_MoverightUp);
	Cmd_AddCommand ("+speed", IN_SpeedDown);
	Cmd_AddCommand ("-speed", IN_SpeedUp);
	Cmd_AddCommand ("+attack", IN_Button0Down);
	Cmd_AddCommand ("-attack", IN_Button0Up);
	Cmd_AddCommand ("+button0", IN_Button0Down);
	Cmd_AddCommand ("-button0", IN_Button0Up);
	Cmd_AddCommand ("+button1", IN_Button1Down);
	Cmd_AddCommand ("-button1", IN_Button1Up);
	Cmd_AddCommand ("+button2", IN_Button2Down);
	Cmd_AddCommand ("-button2", IN_Button2Up);
	Cmd_AddCommand ("+button3", IN_Button3Down);
	Cmd_AddCommand ("-button3", IN_Button3Up);
	Cmd_AddCommand ("+button4", IN_Button4Down);
	Cmd_AddCommand ("-button4", IN_Button4Up);
	Cmd_AddCommand ("+button5", IN_Button5Down);
	Cmd_AddCommand ("-button5", IN_Button5Up);
	Cmd_AddCommand ("+button6", IN_Button6Down);
	Cmd_AddCommand ("-button6", IN_Button6Up);
	Cmd_AddCommand ("+button7", IN_Button7Down);
	Cmd_AddCommand ("-button7", IN_Button7Up);
	Cmd_AddCommand ("+button8", IN_Button8Down);
	Cmd_AddCommand ("-button8", IN_Button8Up);
	Cmd_AddCommand ("+button9", IN_Button9Down);
	Cmd_AddCommand ("-button9", IN_Button9Up);
	Cmd_AddCommand ("+button10", IN_Button10Down);
	Cmd_AddCommand ("-button10", IN_Button10Up);
	Cmd_AddCommand ("+button11", IN_Button11Down);
	Cmd_AddCommand ("-button11", IN_Button11Up);
	Cmd_AddCommand ("+button12", IN_Button12Down);
	Cmd_AddCommand ("-button12", IN_Button12Up);
	Cmd_AddCommand ("+button13", IN_Button13Down);
	Cmd_AddCommand ("-button13", IN_Button13Up);
	Cmd_AddCommand ("+button14", IN_Button14Down);
	Cmd_AddCommand ("-button14", IN_Button14Up);
	Cmd_AddCommand ("ova_gesture", CL_LegacyTaunt_f);
	Cmd_AddCommand ("taunt2", CL_OffensiveTaunt_f);
	Cmd_AddCommand ("ova_standardtaunt", CL_StandardTaunt_f);
	Cmd_AddCommand ("+button15", IN_Button15Down);
	Cmd_AddCommand ("-button15", IN_Button15Up);
	Cmd_AddCommand ("+mlook", IN_MLookDown);
	Cmd_AddCommand ("-mlook", IN_MLookUp);

	cl_nodelta = Cvar_FindVar( "cl_nodelta" );
	Cvar_SetDescription( cl_nodelta, "Disable snapshot delta compression. Fixed off in the OVA network profile." );
	cl_debugMove = Cvar_Get( "cl_debugMove", "0", 0 );
	Cvar_CheckRange( cl_debugMove, "0", "2", CV_INTEGER );
	Cvar_SetDescription( cl_debugMove, "Prints a graph of view angle deltas.\n 0: Disabled\n 1: Yaw\n 2: Pitch" );

	cl_showSend = Cvar_Get( "cl_showSend", "0", CVAR_TEMP );
	Cvar_SetDescription( cl_showSend, "Prints client to server packet information." );

	cl_yawspeed = Cvar_Get( "cl_yawspeed", "140", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( cl_yawspeed, "Side-to-side turning speed using keys (+left and +right)." );
	cl_pitchspeed = Cvar_Get( "cl_pitchspeed", "140", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( cl_pitchspeed, "Up and down pitching speed using keys (+lookup and +lookdown)." );
	cl_anglespeedkey = Cvar_Get( "cl_anglespeedkey", "1.5", 0 );
	Cvar_SetDescription( cl_anglespeedkey, "Set the speed that the direction keys (not mouse) change the view angle." );

	cl_lanForcePackets = Cvar_FindVar( "cl_lanForcePackets" );
	Cvar_SetDescription( Cvar_FindVar( "cl_maxpackets" ), "OVA UDP packet limit, capped by \\com_maxFPS." );
	cl_packetdup = Cvar_FindVar( "cl_packetdup" );
	Cvar_SetDescription( cl_packetdup, "Previous packets to repeat in each command packet (0-5). At high FPS the protocol keeps the newest 32 commands." );

	cl_run = Cvar_Get( "cl_run", "1", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( cl_run, "Persistent player running movement." );
	cl_sensitivity = Cvar_Get( "sensitivity", "5", CVAR_ARCHIVE );
	Cvar_SetDescription( cl_sensitivity, "Sets base mouse sensitivity (mouse speed)." );
	cl_mouseAccel = Cvar_Get( "cl_mouseAccel", "0", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( cl_mouseAccel, "Toggle the use of mouse acceleration the mouse speeds up or becomes more sensitive as it continues in one direction." );
	cl_freelook = Cvar_Get( "cl_freelook", "1", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( cl_freelook, "Allow pitching or up/down look with mouse." );

	m_cpi = Cvar_Get("m_cpi", "0", CVAR_ARCHIVE_ND);
    Cvar_CheckRange(m_cpi, "0", "100000", CV_FLOAT);
    Cvar_SetDescription(m_cpi, "Style 0 mouse counts per inch. Zero uses native counts. Positive CPI uses degrees/cm.");
	cl_mouseAccelPower = Cvar_Get("cl_mouseAccelPower", "2", CVAR_ARCHIVE_ND);
	Cvar_CheckRange(cl_mouseAccelPower, "1", "10", CV_FLOAT);
	cl_mouseSensCap = Cvar_Get("cl_mouseSensCap", "0", CVAR_ARCHIVE_ND);
	Cvar_CheckRange(cl_mouseSensCap, "0", "50000", CV_FLOAT);
	cl_mouseAccelStyle = Cvar_Get( "cl_mouseAccelStyle", "0", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( cl_mouseAccelStyle, "Choose between two different mouse acceleration styles." );
	cl_mouseAccelOffset = Cvar_Get("cl_mouseAccelOffset", "0", CVAR_ARCHIVE_ND);
    Cvar_CheckRange(cl_mouseAccelOffset, "-50000", "50000", CV_FLOAT);
    Cvar_SetDescription(cl_mouseAccelOffset, "Speed threshold for style 0 or axis divisor for style 1.");
    cl_showMouseRate = Cvar_Get( "cl_showMouseRate", "0", 0 );
	Cvar_SetDescription( cl_showMouseRate, "Prints mouse acceleration info when 'cl_mouseAccel' has a value set (rate of mouse samples per frame)." );

	m_pitch = Cvar_Get( "m_pitch", "0.022", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( m_pitch, "Set the up and down movement distance of the player in relation to how much the mouse moves." );
	m_yaw = Cvar_Get( "m_yaw", "0.022", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( m_yaw, "Set the speed at which the player's screen moves left and right while using the mouse." );
	m_forward = Cvar_Get( "m_forward", "0.25", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( m_forward, "Set the back and forth movement distance of the player in relation to how much the mouse moves." );
	m_side = Cvar_Get( "m_side", "0.25", CVAR_ARCHIVE_ND );
	Cvar_SetDescription( m_side, "Set the strafe movement distance of the player in relation to how much the mouse moves." );
#ifdef MACOS_X
	// Input is jittery on OS X w/o this
	m_filter = Cvar_Get( "m_filter", "1", CVAR_ARCHIVE_ND );
#else
	m_filter = Cvar_Get( "m_filter", "0", CVAR_ARCHIVE_ND );
#endif
	Cvar_SetDescription( m_filter, "Toggle use of mouse 'smoothing'." );
}


/*
============
CL_ClearInput
============
*/
void CL_ClearInput( void ) {
	Cmd_RemoveCommand ("centerview");

	Cmd_RemoveCommand ("+moveup");
	Cmd_RemoveCommand ("-moveup");
	Cmd_RemoveCommand ("+movedown");
	Cmd_RemoveCommand ("-movedown");
	Cmd_RemoveCommand ("+left");
	Cmd_RemoveCommand ("-left");
	Cmd_RemoveCommand ("+right");
	Cmd_RemoveCommand ("-right");
	Cmd_RemoveCommand ("+forward");
	Cmd_RemoveCommand ("-forward");
	Cmd_RemoveCommand ("+back");
	Cmd_RemoveCommand ("-back");
	Cmd_RemoveCommand ("+lookup");
	Cmd_RemoveCommand ("-lookup");
	Cmd_RemoveCommand ("+lookdown");
	Cmd_RemoveCommand ("-lookdown");
	Cmd_RemoveCommand ("+strafe");
	Cmd_RemoveCommand ("-strafe");
	Cmd_RemoveCommand ("+moveleft");
	Cmd_RemoveCommand ("-moveleft");
	Cmd_RemoveCommand ("+moveright");
	Cmd_RemoveCommand ("-moveright");
	Cmd_RemoveCommand ("+speed");
	Cmd_RemoveCommand ("-speed");
	Cmd_RemoveCommand ("+attack");
	Cmd_RemoveCommand ("-attack");
	Cmd_RemoveCommand ("+button0");
	Cmd_RemoveCommand ("-button0");
	Cmd_RemoveCommand ("+button1");
	Cmd_RemoveCommand ("-button1");
	Cmd_RemoveCommand ("+button2");
	Cmd_RemoveCommand ("-button2");
	Cmd_RemoveCommand ("+button3");
	Cmd_RemoveCommand ("-button3");
	Cmd_RemoveCommand ("+button4");
	Cmd_RemoveCommand ("-button4");
	Cmd_RemoveCommand ("+button5");
	Cmd_RemoveCommand ("-button5");
	Cmd_RemoveCommand ("+button6");
	Cmd_RemoveCommand ("-button6");
	Cmd_RemoveCommand ("+button7");
	Cmd_RemoveCommand ("-button7");
	Cmd_RemoveCommand ("+button8");
	Cmd_RemoveCommand ("-button8");
	Cmd_RemoveCommand ("+button9");
	Cmd_RemoveCommand ("-button9");
	Cmd_RemoveCommand ("+button10");
	Cmd_RemoveCommand ("-button10");
	Cmd_RemoveCommand ("+button11");
	Cmd_RemoveCommand ("-button11");
	Cmd_RemoveCommand ("+button12");
	Cmd_RemoveCommand ("-button12");
	Cmd_RemoveCommand ("+button13");
	Cmd_RemoveCommand ("-button13");
	Cmd_RemoveCommand ("+button14");
	Cmd_RemoveCommand ("-button14");
	Cmd_RemoveCommand ("ova_gesture");
	Cmd_RemoveCommand ("taunt2");
	Cmd_RemoveCommand ("ova_standardtaunt");
	cl_offensiveTauntPending = qfalse;
	cl_standardTauntPending = qfalse;
	Cmd_RemoveCommand ("+button15");
	Cmd_RemoveCommand ("-button15");
	Cmd_RemoveCommand ("+mlook");
	Cmd_RemoveCommand ("-mlook");
}
