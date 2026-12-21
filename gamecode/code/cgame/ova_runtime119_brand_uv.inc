/* Local advertisement UVs are computed once at map load. The vertices
 * define the plane and the supplied normal identifies the front. */
static qboolean OVA_AdvertisementUV( ovaAdvertisement_t *ad, float *ratio ) {
    vec3_t up, right, delta, diagonal, plane;
    float u[4], v[4], minU, maxU, minV, maxV, width, height, alignment;
    int i, j;
    for ( j = 0; j < 3; j++ ) {
        if ( !(ad->normal[j] >= -65536.0f && ad->normal[j] <= 65536.0f) ) return qfalse;
        for ( i = 0; i < 4; i++ )
            if ( !(ad->rect[i][j] >= -10000000.0f && ad->rect[i][j] <= 10000000.0f) ) return qfalse;
    }
    if ( VectorNormalize( ad->normal ) < 0.001f ) return qfalse;
    VectorSubtract( ad->rect[2], ad->rect[0], delta );
    VectorSubtract( ad->rect[3], ad->rect[1], diagonal );
    CrossProduct( delta, diagonal, plane );
    if ( VectorNormalize( plane ) < 1.0f ) return qfalse;
    alignment = DotProduct( ad->normal, plane );
    if ( fabs( alignment ) < 0.98f ) return qfalse;
    VectorScale( plane, alignment < 0.0f ? -1.0f : 1.0f, ad->normal );
    VectorSet( up, 0, 0, 1 );
    /* Horizontal surfaces have no projected world-up: use world north. */
    if ( fabs( ad->normal[2] ) > 0.999f ) VectorSet( up, 0, 1, 0 );
    VectorMA( up, -DotProduct( up, ad->normal ), ad->normal, up );
    VectorNormalize( up );
    CrossProduct( up, ad->normal, right );
    for ( i = 0; i < 4; i++ ) {
        VectorSubtract( ad->rect[i], ad->rect[0], delta );
        if ( fabs( DotProduct( delta, ad->normal ) ) > 0.25f ) return qfalse;
        u[i] = DotProduct( delta, right );
        v[i] = DotProduct( delta, up );
    }
    minU = maxU = u[0]; minV = maxV = v[0];
    for ( i = 1; i < 4; i++ ) {
        if ( u[i] < minU ) minU = u[i];
        if ( u[i] > maxU ) maxU = u[i];
        if ( v[i] < minV ) minV = v[i];
        if ( v[i] > maxV ) maxV = v[i];
    }
    width = maxU - minU; height = maxV - minV;
    if ( width < 1.0f || height < 1.0f ) return qfalse;
    for ( i = 0; i < 4; i++ ) {
        ad->st[i][0] = (u[i] - minU) / width;
        ad->st[i][1] = 1.0f - (v[i] - minV) / height;
    }
    *ratio = width / height;
    return qtrue;
}
