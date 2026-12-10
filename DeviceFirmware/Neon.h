#pragma once
#include <stdint.h>
namespace neon {
// Two horizontal samples per row smooth isolated pixel noise before edge coloring.
inline uint16_t wire(int r,int g,int b) {
  return __builtin_bswap16(uint16_t((r>>3)<<11 | (g>>2)<<5 | (b>>3)));
}
inline void row(const uint8_t* src,const uint8_t* above,int stride,int n,uint16_t* dst){
  int prev=*src, prevTop=*above;
  for(int i=0;i<n;++i,src+=stride,above+=stride){
    const int y=*src, top=*above;
    const int next=i+1<n?src[stride]:y;
    const int gx=next-prev, gy=(prev+y)-(prevTop+top);
    const int edge=(gx<0?-gx:gx)+((gy<0?-gy:gy)>>1);
    const int l=(prev+2*y+next)>>2;
    if(edge>=73) dst[i]=wire(244,255,161);
    else if(edge>=46) dst[i]=wire(116,247,242);
    else if(edge>=22) dst[i]=wire(26,86+(edge-22)*5,209);
    else dst[i]=wire(4+(l>>4),12+(l>>2),34+(l>>1));
    prev=y;prevTop=top;
  }
}
}
