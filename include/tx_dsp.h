#ifndef QO_TX_DSP_H
#define QO_TX_DSP_H
#include <math.h>
#include <string.h>
/* Audio-rate analytic signal, followed by a windowed-sinc resampler. */
#define QH 255
#define QR 32
#define QP 128
typedef struct {
 double ht[QH], sinc[QP][QR], audio[QH], ih[QR], qh[QR];
 int ap, ip;
 double envelope, gain;
} QDsp;
static void qinit(QDsp *s) {
 memset(s,0,sizeof(*s));
 for(int k=0;k<QH;k++){
  int m=k-(QH-1)/2;
  s->ht[k]=(m && abs(m)%2)?2.0/(M_PI*m)*(0.54+0.46*cos(M_PI*m/((QH+1)/2))):0;
 }
 for(int p=0;p<QP;p++){
  double sum=0,frac=(double)p/QP;
  for(int k=0;k<QR;k++){
   double x=k-(QR/2-1)-frac;
   double v=(fabs(x)<1e-10?1:sin(M_PI*x)/(M_PI*x))*(0.5+0.5*cos(M_PI*x/(QR/2)));
   if(fabs(x)>=QR/2)v=0;
   s->sinc[p][k]=v;sum+=v;
  }
  for(int k=0;k<QR;k++)s->sinc[p][k]/=sum;
 }
}
static void qaudio(QDsp*s,const float *in,int n,double *iv,double *qv) {
 double peak=0;
 for(int j=0;j<n;j++)if(fabs(in[j])>peak)peak=fabs(in[j]);
 s->envelope=fmax(peak,s->envelope*0.984);
 double target=s->envelope<1e-6?0:fmin(10000.0,0.90/s->envelope);
 for(int j=0;j<n;j++){
  s->gain+=(target-s->gain)*0.02;
  s->audio[s->ap]=in[j];double q=0;
  for(int k=0;k<QH;k++)q+=s->ht[k]*s->audio[(s->ap-k+QH)%QH];
  iv[j]=s->audio[(s->ap-(QH-1)/2+QH)%QH]*s->gain;
  qv[j]=q*s->gain;
  s->ap=(s->ap+1)%QH;
 }
}
/* Push each input sample once. Interpolation is delayed by 16 audio samples. */
static void qpush(QDsp*s,double i,double q){
 s->ih[s->ip]=i;s->qh[s->ip]=q;s->ip=(s->ip+1)%QR;
}
static void qinterp(QDsp*s,double frac,double *i,double *q){
 int p=(int)(frac*QP+0.5);if(p>=QP)p=QP-1;
 *i=0;*q=0;
 for(int k=0;k<QR;k++){
  int ix=(s->ip-1-k+QR)%QR;
  *i+=s->sinc[p][QR-1-k]*s->ih[ix];
  *q+=s->sinc[p][QR-1-k]*s->qh[ix];
 }
}
#endif
