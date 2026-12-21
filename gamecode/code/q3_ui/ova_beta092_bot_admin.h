#ifndef OVA_BETA092_BOT_ADMIN_H
#define OVA_BETA092_BOT_ADMIN_H
/* Single implementation in ui_addbots; no duplicate QVM header functions. */
qboolean UI_OVABotsAllowed(void);
qboolean UI_OVASafeBotName(const char *name);
void UI_OVABotCommand(const char *command);
#endif
