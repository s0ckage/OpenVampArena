/*
===========================================================================
Copyright (C) 2009 Poul Sander

This file is part of the Open Arena source code.

Open Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Open Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Open Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
//
#include "ui_local.h"
#include "ova_phasea_ui_text_cells.h"

/*********************************************************************************
	SPECIFY PASSWORD
*********************************************************************************/

#define SPECIFYPASSWORD_FRAMEL	"menu/art_blueish/frame2_l"
#define SPECIFYPASSWORD_FRAMER	"menu/art_blueish/frame1_r"
#define SPECIFYPASSWORD_BACK0		"menu/art_blueish/back_0"
#define SPECIFYPASSWORD_BACK1		"menu/art_blueish/back_1"
#define SPECIFYPASSWORD_FIGHT0	"menu/art_blueish/fight_0"
#define SPECIFYPASSWORD_FIGHT1	"menu/art_blueish/fight_1"

#define ID_SPECIFYPASSWORDBACK	102
#define ID_SPECIFYPASSWORDGO		103

static char* specifypassword_artlist[] =
{
	SPECIFYPASSWORD_FRAMEL,
	SPECIFYPASSWORD_FRAMER,
	SPECIFYPASSWORD_BACK0,	
	SPECIFYPASSWORD_BACK1,	
	SPECIFYPASSWORD_FIGHT0,
	SPECIFYPASSWORD_FIGHT1,
	NULL
};

typedef struct
{
	menuframework_s	menu;
	menutext_s	banner;
	menubitmap_s	framel;
	menubitmap_s	framer;
	menutext_s	info;
	menufield_s	password;
	menutext_s	go;
	menubitmap_s	back;

	char connectstring[MAX_STRING_CHARS];
        char            servername[256];
} specifypassword_t;

static specifypassword_t	s_specifypassword;

/*
=================
SpecifyPassword_Event
=================
*/
static void SpecifyPassword_Event( void* ptr, int event ) 
{
	switch (((menucommon_s*)ptr)->id)
	{
		case ID_SPECIFYPASSWORDGO:
			if (event != QM_ACTIVATED)
				break;

			if (s_specifypassword.password.field.buffer[0])
			{
				trap_Cvar_Set("password",s_specifypassword.password.field.buffer);
				trap_Cmd_ExecuteText( EXEC_APPEND, s_specifypassword.connectstring );
			}
			break;

		case ID_SPECIFYPASSWORDBACK:
			if (event != QM_ACTIVATED)
				break;

			UI_PopMenu();
			break;
	}
}

/*
=================
SpecifyPassword_MenuInit
=================
*/

static void SpecifyPassword_FieldDraw(void *ptr) {
    menufield_s *field=ptr;char saved[MAX_EDIT_LINE];const char *label=field->generic.name;int n;
    vec4_t plate={.078f,.078f,.086f,1};
    memcpy(saved,field->field.buffer,sizeof(saved));
    for(n=0;n<sizeof(saved)-1 && saved[n];n++)field->field.buffer[n]='*';
    UI_FillRect(53,235,534,36,plate);UI_OVADrawSizedLabel(61,245,"PASSWORD",145,12,color_white);
    field->generic.name=NULL;MenuField_Draw(field);field->generic.name=label;
    memcpy(field->field.buffer,saved,sizeof(saved));memset(saved,0,sizeof(saved));
}
static void SpecifyPassword_InfoDraw(void *ptr) {
    const unsigned char *p=(const unsigned char*)s_specifypassword.servername,*begin;
    char line[260],active[3]={0};int length=0,row=0,n;
    while(*p){
        begin=p;if(Q_IsColorString((const char*)p)){active[0]=p[0];active[1]=p[1];p+=2;}else OVA_UINextTextCode(&p);
        n=(int)(p-begin);if(length+n>=sizeof(line))return;memcpy(line+length,begin,n);line[length+n]=0;
        if(length && UI_OVASizedLabelWidth(line,11)>534){
            line[length]=0;UI_OVADrawSizedLabel(53,112+row++*13,line,534,11,color_white);length=0;
            if(active[0]){line[length++]=active[0];line[length++]=active[1];}
            memcpy(line+length,begin,n);line[length+n]=0;
        }
        length+=n;
    }
    if(length)UI_OVADrawSizedLabel(53,112+row*13,line,534,11,color_white);
}

static void SpecifyPassword_MenuDraw(void) {
    s_specifypassword.go.generic.flags&=~(QMF_GRAYED|QMF_INACTIVE);
    if(!s_specifypassword.password.field.buffer[0])s_specifypassword.go.generic.flags|=QMF_GRAYED|QMF_INACTIVE;
    Menu_Draw(&s_specifypassword.menu);
}
void SpecifyPassword_MenuInit( void )
{
	// zero set all our globals
	memset( &s_specifypassword, 0 ,sizeof(specifypassword_t) );

	SpecifyPassword_Cache();

	s_specifypassword.menu.wrapAround = qtrue;
	s_specifypassword.menu.fullscreen = qtrue;
    s_specifypassword.menu.draw=SpecifyPassword_MenuDraw;

	s_specifypassword.banner.generic.type	 = MTYPE_BTEXT;
	s_specifypassword.banner.generic.x     = 320;
	s_specifypassword.banner.generic.y     = 16;
	s_specifypassword.banner.string		 = "SERVER PASSWORD";
	s_specifypassword.banner.color  		 = color_white;
	s_specifypassword.banner.style  		 = UI_CENTER;

	s_specifypassword.framel.generic.type  = MTYPE_BITMAP;
	s_specifypassword.framel.generic.name  = SPECIFYPASSWORD_FRAMEL;
	s_specifypassword.framel.generic.flags = QMF_INACTIVE;
	s_specifypassword.framel.generic.x	 = 0;  
	s_specifypassword.framel.generic.y	 = 78;
	s_specifypassword.framel.width  	     = 256;
	s_specifypassword.framel.height  	     = 329;

	s_specifypassword.framer.generic.type  = MTYPE_BITMAP;
	s_specifypassword.framer.generic.name  = SPECIFYPASSWORD_FRAMER;
	s_specifypassword.framer.generic.flags = QMF_INACTIVE;
	s_specifypassword.framer.generic.x	 = 376;
	s_specifypassword.framer.generic.y	 = 76;
	s_specifypassword.framer.width  	     = 256;
	s_specifypassword.framer.height  	     = 334;

	s_specifypassword.info.generic.type	 = MTYPE_TEXT;
	s_specifypassword.info.generic.x     = 320;
	s_specifypassword.info.generic.y     = 160;
	s_specifypassword.info.color  		 = color_white;
	s_specifypassword.info.style  		 = UI_CENTER;
        s_specifypassword.info.string           = s_specifypassword.servername;

	s_specifypassword.password.generic.type       = MTYPE_FIELD;
	s_specifypassword.password.generic.name       = "Password:";
	s_specifypassword.password.generic.flags      = QMF_PULSEIFFOCUS|QMF_SMALLFONT;
	s_specifypassword.password.generic.x	      = 206;
	s_specifypassword.password.generic.y	      = 220;
	s_specifypassword.password.field.widthInChars = 38;
	s_specifypassword.password.field.maxchars     = 80;
	trap_Cvar_VariableStringBuffer("password",s_specifypassword.password.field.buffer,80);

    s_specifypassword.go.generic.type=MTYPE_PTEXT;
    s_specifypassword.go.generic.flags=QMF_PULSEIFFOCUS;
    s_specifypassword.go.generic.callback=SpecifyPassword_Event;
    s_specifypassword.go.generic.id=ID_SPECIFYPASSWORDGO;
    s_specifypassword.go.generic.x=540;s_specifypassword.go.generic.y=435;
    s_specifypassword.go.string="CONNECT";s_specifypassword.go.color=color_white;
    s_specifypassword.go.style=UI_CENTER|UI_SMALLFONT;

	s_specifypassword.back.generic.type	  = MTYPE_BITMAP;
	s_specifypassword.back.generic.name     = SPECIFYPASSWORD_BACK0;
	s_specifypassword.back.generic.flags    = QMF_LEFT_JUSTIFY|QMF_PULSEIFFOCUS;
	s_specifypassword.back.generic.callback = SpecifyPassword_Event;
	s_specifypassword.back.generic.id	      = ID_SPECIFYPASSWORDBACK;
	s_specifypassword.back.generic.x		  = 0;
	s_specifypassword.back.generic.y		  = 480-64;
	s_specifypassword.back.width  		  = 128;
	s_specifypassword.back.height  		  = 64;
	s_specifypassword.back.focuspic         = SPECIFYPASSWORD_BACK1;

	Menu_AddItem( &s_specifypassword.menu, &s_specifypassword.banner );
	Menu_AddItem( &s_specifypassword.menu, &s_specifypassword.info );
	Menu_AddItem( &s_specifypassword.menu, &s_specifypassword.framel );
	Menu_AddItem( &s_specifypassword.menu, &s_specifypassword.framer );
	Menu_AddItem( &s_specifypassword.menu, &s_specifypassword.password );
	Menu_AddItem( &s_specifypassword.menu, &s_specifypassword.go );
	Menu_AddItem( &s_specifypassword.menu, &s_specifypassword.back );
    s_specifypassword.framel.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    s_specifypassword.framer.generic.flags|=QMF_HIDDEN|QMF_INACTIVE;
    s_specifypassword.info.generic.flags|=QMF_INACTIVE;
    s_specifypassword.info.generic.ownerdraw=SpecifyPassword_InfoDraw;
    s_specifypassword.password.generic.x=230;s_specifypassword.password.generic.y=245;
    s_specifypassword.password.generic.left=53;s_specifypassword.password.generic.right=587;
    s_specifypassword.password.generic.top=235;s_specifypassword.password.generic.bottom=271;
    s_specifypassword.password.generic.ownerdraw=SpecifyPassword_FieldDraw;
}

/*
=================
SpecifyPassword_Cache
=================
*/
void SpecifyPassword_Cache( void )
{
	int	i;

	// touch all our pics
	for (i=0; ;i++)
	{
		if (!specifypassword_artlist[i])
			break;
		trap_R_RegisterShaderNoMip(specifypassword_artlist[i]);
	}
}

/*
=================
UI_SpecifyPasswordMenu
=================
*/
void UI_SpecifyPasswordMenu(char *string,char *name) {
    char command[MAX_STRING_CHARS],hostname[256];
    if(!string || !name)return;
    /* Cache before initialization/rendering can reuse the caller va buffers. */
    Q_strncpyz(command,string,sizeof(command));Q_strncpyz(hostname,name,sizeof(hostname));
    SpecifyPassword_MenuInit();
    Q_strncpyz(s_specifypassword.connectstring,command,sizeof(s_specifypassword.connectstring));
    Q_strncpyz(s_specifypassword.servername,hostname,sizeof(s_specifypassword.servername));
    UI_PushMenu(&s_specifypassword.menu);
}


