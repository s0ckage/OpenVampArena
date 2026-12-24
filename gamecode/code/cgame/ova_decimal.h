/* Strict decimal wire values. Never accept a prefix or wrap an int. */
#ifndef OVA_DECIMAL_H
#define OVA_DECIMAL_H
qboolean OVA_WireInteger(const char *text,int *out) {
    unsigned int n=0;
    if(!text || !*text)return qfalse;
    while(*text){unsigned int d;if(*text<'0' || *text>'9')return qfalse;d=*text++-'0';
        if(n>(2147483647u-d)/10u)return qfalse;n=n*10u+d;}
    *out=(int)n;return qtrue;
}
#endif
