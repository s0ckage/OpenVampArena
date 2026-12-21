/* Keep the display label bounded while checking the original public name
 * before associating its statistics with the current occupant of a slot. */
static int OVA_ArenaNameKey(const char *name) {
    unsigned int hash = 2166136261u;
    while (*name) {
        hash ^= (unsigned char)*name++;
        hash *= 16777619u;
    }
    return (hash & 0x3fffffffu) + 1;
}
