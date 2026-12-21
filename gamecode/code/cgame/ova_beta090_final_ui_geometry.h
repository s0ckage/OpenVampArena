/* Presentation only: physical-pixel16:9 fit, never crop or stretch. */
static void OVA_FinalUIFit(float width,float height,float rect[4]) {
    float scale=width/2560.0f;
    if(height/1440.0f<scale)scale=height/1440.0f;
    rect[2]=2560*scale;rect[3]=1440*scale;
    rect[0]=(width-rect[2])*.5f;rect[1]=(height-rect[3])*.5f;
}

/* Measured original final-A contour; Prepare-HeaderBar validates these values. */
#define OVA_HEADER_EDGE_SLOPE 0.154299478851f
#define OVA_HEADER_EDGE_INTERCEPT 2045.961489516421f

/* Visible alpha>=128 bounds of the reviewed2098x318 original crop. */
#define OVA_HEADER_INK_TOP 3.0f
#define OVA_HEADER_INK_BOTTOM 315.0f
#define OVA_HEADER_WINE_R .298f
#define OVA_HEADER_WINE_G .0275f
#define OVA_HEADER_WINE_B .0824f
