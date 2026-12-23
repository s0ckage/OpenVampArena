// Prefer authored channels. Derive a fallback for older packs at registration.
static int OVA_Luma( const byte *p ) {
	return (54 * p[0] + 183 * p[1] + 19 * p[2]) >> 8;
}


/* Use the installed diffuse texture as a relief guide, never as an exported
 * asset. Reject border jumps, broad painted shading and alpha-cutout rims.
 * The material atlas already encodes the geometric lips and recesses. */
static float OVA_FinishSample(const byte *base, int w, int h, float x, float y) {
	int u, v, u1, v1;
	float a, b;
	x = Com_Clamp(0, w-1, x);
	y = Com_Clamp(0, h-1, y);
	u = (int)x; v = (int)y;
	u1 = MIN(w-1, u+1); v1 = MIN(h-1, v+1);
	a = x-u; b = y-v;
	return (1-b)*((1-a)*OVA_Luma(base+4*(w*v+u)) + a*OVA_Luma(base+4*(w*v+u1))) +
	        b*((1-a)*OVA_Luma(base+4*(w*v1+u)) + a*OVA_Luma(base+4*(w*v1+u1)));
}

static void OVA_QLSurfaceDetail(const char *name, byte *pic, int width, int height) {
	static const char root[] = "ova/ql/materials/wmat/";
	char path[MAX_QPATH], stem[MAX_QPATH], *suffix;
	byte *src = NULL;
	int w, h, x, y;
	qboolean normal, shotgun;
	if (!pic || Q_stricmpn(name,root,sizeof(root)-1) || strlen(name) >= MAX_QPATH ||
	    width <= 0 || height <= 0 || width > 512 || height > 512) return;
	Q_strncpyz(stem,name+sizeof(root)-1,sizeof(stem));
	suffix = strrchr(stem,'_');
	if (!suffix) return;
	normal = !Q_stricmp(suffix,"_n.tga");
	if (!normal && Q_stricmp(suffix,"_p.tga") && Q_stricmp(suffix,"_s.tga")) return;
	*suffix = 0;
	shotgun = !Q_stricmpn(stem,"shotgun/",8);
	if (strlen(stem)+sizeof("ova/ql/materials/models/weapons2/.png") > sizeof(path)) return;
	Com_sprintf(path,sizeof(path),"ova/ql/materials/models/weapons2/%s.jpg",stem);
	R_LoadJPG(path,&src,&w,&h);
	if (!src) {
		strcpy(path+strlen(path)-3,"png");
		R_LoadPNG(path,&src,&w,&h);
	}
	if (!src) {
		strcpy(path+strlen(path)-3,"tga");
		R_LoadTGA(path,&src,&w,&h);
	}
	if (!src) return;
	if (w > 0 && h > 0 && w <= 8192 && h <= 8192) {
		for (y=0; y<height; y++) for (x=0; x<width; x++) {
			byte *d = pic+4*(y*width+x);
			float u = (x+.5f)*w/width-.5f, v = (y+.5f)*h/height-.5f;
			const byte *s = src+4*((int)(v+.5f)*w+(int)(u+.5f));
			float l, r, t, b, mid, atten, relief;
			if (s[3] < 64) continue;
			l = OVA_FinishSample(src,w,h,u-1,v); r = OVA_FinishSample(src,w,h,u+1,v);
			t = OVA_FinishSample(src,w,h,u,v-1); b = OVA_FinishSample(src,w,h,u,v+1);
			mid = OVA_FinishSample(src,w,h,u,v);
			atten = 1.0f - Com_Clamp(0,1,(MAX(fabsf(l-r),fabsf(t-b))-55.0f)/68.0f);
			relief = Com_Clamp(-1,1,(mid-(l+r+t+b)*.25f)*.035f)*atten;
			if (normal) {
				/* Preserve the atlas bevel. Limit diffuse noise on the twin barrels. */
				float detail = (shotgun ? .0018f : .0034f) * atten;
				float nx = (d[0]-127.5f)/127.5f + (l-r)*detail;
				float ny = (d[1]-127.5f)/127.5f + (t-b)*detail;
				float scale = 127.5f/sqrtf(nx*nx+ny*ny+1.0f);
				d[0] = (byte)(127.5f+nx*scale+.5f);
				d[1] = (byte)(127.5f+ny*scale+.5f);
				d[2] = (byte)(127.5f+scale+.5f);
			} else {
				float polish = (shotgun ? 9.f : 17.f)*relief + Com_Clamp(-12,10,(mid-90)*.11f);
				if (suffix[1]=='p') d[0] = (byte)Com_Clamp(28,shotgun ? 115 : 143,d[0]+polish);
				else {
					d[3] = (byte)Com_Clamp(28,shotgun ? 115 : 143,d[3]+polish);
					d[0] = d[1] = d[2] = (byte)Com_Clamp(6,34,d[0]+.19f*polish);
				}
			}
		}
		ri.Printf(PRINT_DEVELOPER,"QL texture relief %s (%dx%d)\n",name,w,h);
	}
	ri.Free(src);
}

static qboolean OVA_LocalFinish( const char *name, byte **pic, int *width, int *height ) {
	char base[MAX_QPATH], *suffix;
	int x, y, mode, w = 0, h = 0;
	byte *src = NULL, *dst;
	const qboolean oa = !Q_stricmpn( name, "models/ova/oa/", 14 );
	if ( !oa && Q_stricmpn( name, "models/ova/weapons/", 19 ) ) return qfalse;
	if ( strlen(name) >= sizeof(base) ) return qfalse;
	Q_strncpyz( base, name, sizeof(base) );
	suffix = strrchr( base, '_' );
	if ( oa && !suffix ) suffix = strrchr( base, '/' );
	if ( !suffix ) return qfalse;
	if ( !Q_stricmp( suffix+1, "normal.png" ) ) mode = 0;
	else if ( !Q_stricmp( suffix+1, "specular.png" ) ) mode = 1;
	else if ( !Q_stricmp( suffix+1, "pbr.png" ) ) mode = 2;
	else if ( oa && !Q_stricmp( suffix, "/emission.png" ) ) mode = 3;
	else return qfalse;
    // The offline contact bake needs the final bevel geometry. Never
    // overwrite its packed AO with the flat albedo-only approximation.
    if (mode != 3 && (oa || !strstr(base,"gauntlet_stain_"))) {
        R_LoadPNG(name,pic,width,height);
        if (*pic) return qtrue;
    }
	if ( strlen(base)+3 >= sizeof(base) ) return qfalse;
	suffix[1] = 0;
	if ( oa ) {
		Q_strcat( base, sizeof(base), "albedo.png" );
		R_LoadPNG( base, &src, &w, &h );
	} else if ( strstr( base, "gauntlet_stain_" ) ) {
		*suffix = 0;
		Q_strcat( base, sizeof(base), ".png" );
		R_LoadPNG( base, &src, &w, &h );
	} else {
		Q_strcat( base, sizeof(base), "baked.tga" );
		R_LoadTGA( base, &src, &w, &h );
	}
	if ( !src ) return qfalse;
	if ( w <= 0 || h <= 0 || w > 8192 || h > 8192 ) {
		ri.Free( src );
		return qfalse;
	}
	dst = mode ? src : ri.Malloc( w * h * 4 );
	for ( y = 0; y < h; ++y ) {
		for ( x = 0; x < w; ++x ) {
			int i = 4 * (y * w + x);
			byte *d = dst + i, *s = src + i;
			int grain = (int)(((unsigned)x * 37u ^ (unsigned)y * 7759u) & 15u) - 8;
            if (oa) {
                /* Painted OA metal varies with the base colour, with no
                 * periodic screen-door grain or light from alpha seams. */
                grain = Com_Clamp(-8,8,(OVA_Luma(s)-127)*.06f);
            }
			if ( !mode ) {
				// Suppress large changes at atlas borders. Never wrap UV islands.
				int dx = OVA_Luma(s - (x ? 4 : 0)) - OVA_Luma(s + (x+1 < w ? 4 : 0));
				int dy = OVA_Luma(s - (y ? 4*w : 0)) - OVA_Luma(s + (y+1 < h ? 4*w : 0));
				if (oa) {
                    int dx2 = OVA_Luma(s - (x>=2 ? 8 : 0)) - OVA_Luma(s + (x+2<w ? 8 : 0));
                    int dy2 = OVA_Luma(s - (y>=2 ? 8*w : 0)) - OVA_Luma(s + (y+2<h ? 8*w : 0));
                    float nx = dx*.0045f + dx2*.0013f, ny = dy*.0045f + dy2*.0013f;
                    float weight = s[3]<64 ? 0 : 1-Com_Clamp(0,1,(MAX(abs(dx),abs(dy))-48)*.0125f);
                    float len;
                    nx *= weight; ny *= weight;
                    len=127.5f/sqrtf(1+nx*nx+ny*ny);
                    d[0]=128+nx*len;d[1]=128+ny*len;d[2]=127+len;d[3]=255;
                    continue;
                }
                dx = abs(dx) > 80 ? 0 : dx / 3;
				dy = abs(dy) > 80 ? 0 : dy / 3;
				d[0] = 128 + dx;
				d[1] = 128 + dy + grain / 3;
				d[2] = 255 - ((dx*dx + dy*dy) >> 8);
				d[3] = 255;
			} else {
				int l = OVA_Luma(s);
				int tint = MAX(s[0],MAX(s[1],s[2])) - MIN(s[0],MIN(s[1],s[2]));
				int metal = tint > 44 || l < 38 ? 30 : 122;
				int smooth = 70 + metal / 4 + l / 12 + grain;
                if (oa) {
                    metal=Com_Clamp(24,166,52+.68f*l-.54f*tint);
                    smooth=Com_Clamp(78,182,65+metal*.47f+l*.16f+grain);
                }
				if ( mode == 3 ) {
					int amount = MAX(0, tint-38) * MAX(0, MAX(s[0],MAX(s[1],s[2]))-114) / 160;
					d[0] = s[0]*amount/255;
					d[1] = s[1]*amount/255;
					d[2] = s[2]*amount/255;
					d[3] = 255;
				} else if ( mode == 1 ) {
					d[0] = d[1] = d[2] = 8 + metal / 14;
					d[3] = smooth;
				} else {
					d[0] = smooth;
					d[1] = metal;
					d[2] = 0;
					d[3] = 255;
				}
			}
		}
	}
	if ( dst != src ) ri.Free( src );
	*width = w;
	*height = h;
	*pic = dst;
	return qtrue;
}
