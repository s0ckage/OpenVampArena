/* Software scissor for existing 2D UI quads. The same clipped geometry and UVs
 * reach GL1/GL2; no renderer ABI, network protocol or persistent GL state. */
static int OVA_ClipQuad(float *x,float *y,float *w,float *h,
                        float *s1,float *t1,float *s2,float *t2,const float clip[4]) {
    float left=*x,top=*y,right=*x+*w,bottom=*y+*h;
    float u0=*s1,v0=*t1,u1=*s2,v1=*t2,tmp,a,b,c,d;
    if(*w<0){tmp=left;left=right;right=tmp;tmp=u0;u0=u1;u1=tmp;}
    if(*h<0){tmp=top;top=bottom;bottom=tmp;tmp=v0;v0=v1;v1=tmp;}
    if(!(right>left && bottom>top && clip[2]>clip[0] && clip[3]>clip[1]))return 0;
    a=left>clip[0]?left:clip[0];b=top>clip[1]?top:clip[1];
    c=right<clip[2]?right:clip[2];d=bottom<clip[3]?bottom:clip[3];
    if(!(c>a && d>b))return 0;
    *s1=u0+(u1-u0)*(a-left)/(right-left);*s2=u0+(u1-u0)*(c-left)/(right-left);
    *t1=v0+(v1-v0)*(b-top)/(bottom-top);*t2=v0+(v1-v0)*(d-top)/(bottom-top);
    *x=a;*y=b;*w=c-a;*h=d-b;return 1;
}
