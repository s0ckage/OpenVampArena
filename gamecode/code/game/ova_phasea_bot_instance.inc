/* The server generation and the connection serial together identify a slot. */
static unsigned int ovaClientConnectionSerial;
static void OVA_AssignClientInstance(gclient_t *client) {
    client->pers.ovaClientInstanceSerial = 0;
    if (ovaClientConnectionSerial != ~0u) {
        client->pers.ovaClientInstanceSerial = ++ovaClientConnectionSerial;
    }
}
static void OVA_AppendClientIdentity(gentity_t *ent,char *info) {
    char suffix[40];
    if(!ent->client || !ent->client->pers.ovaClientInstanceSerial)return;
    /* Existing player strings begin with n, not a leading backslash.
     * Info_SetValueForKey prepends and would join the new value to that n.
     * Append this strictly numeric field without changing any existing byte. */
    /* Generation is already replicated in CS_SYSTEMINFO. Repeating it in each
     * bot would force all player configstrings into the map_restart reliable
     * queue even when their contents have otherwise not changed. */
    Com_sprintf(suffix, sizeof(suffix), "\\%s\\%u",
        (ent->r.svFlags & SVF_BOT) ? "bi" : "ci", ent->client->pers.ovaClientInstanceSerial);
    if(strlen(info)+strlen(suffix)>=MAX_INFO_STRING)return; /* Identity absent => fail closed. */
    Q_strcat(info,MAX_INFO_STRING,suffix);
}
