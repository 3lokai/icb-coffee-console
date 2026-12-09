// cc -std=c11 -Wall -Wextra -Werror -Imain test/scale_protocols_test.c main/scale_protocols.c -o /tmp/scale_protocols_test && /tmp/scale_protocols_test
#include "scale_protocols.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t negative[] = {0x01,0x02,'-', '0','0','0','0','2','3',' ','g',0x43,0x86,0x36,0x55,0x97,0x0d,0x0a};
static const uint8_t zero[] = {0x01,0x02,'+', '0','0','0','0','0','0',' ','g',0x43,0xe3,0x4f,0x55,0x97,0x0d,0x0a};

int main(void)
{
    scale_sample_t s = {.centigrams=987654};
    assert(scale_proto_decode(SCALE_PROTO_FELICITA,negative,sizeof negative,&s));
    assert(s.centigrams == -23 && s.battery_pct == 75 && strcmp(s.unit,"g") == 0 && !s.has_flow);
    assert(scale_proto_decode(SCALE_PROTO_FELICITA,zero,sizeof zero,&s) && s.centigrams == 0);
    s.centigrams = 12345;
    assert(!scale_proto_decode(SCALE_PROTO_FELICITA,zero,sizeof zero-1,&s));
    assert(s.centigrams == 12345);
    uint8_t bad[18];
    memcpy(bad,zero,sizeof bad);bad[4]='x';
    assert(!scale_proto_decode(SCALE_PROTO_FELICITA,bad,sizeof bad,&s));
    assert(s.centigrams == 12345);
    assert(!scale_proto_decode(SCALE_PROTO_FELICITA,NULL,18,&s));
    assert(!scale_proto_decode(SCALE_PROTO_FELICITA,zero,sizeof zero,NULL));
    assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_MINI,zero,sizeof zero,&s));
    assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_ULTRA,zero,sizeof zero,&s));
    uint8_t cmd[8]={0};
    assert(scale_proto_tare(SCALE_PROTO_FELICITA,cmd,0)==0);
    assert(scale_proto_tare(SCALE_PROTO_FELICITA,cmd,sizeof cmd)==1 && cmd[0]==0x54);
    assert(scale_proto_tare(SCALE_PROTO_BOOKOO_MINI,cmd,sizeof cmd)==6);
    const uint8_t bookoo_tare[] = {0x03,0x0a,0x01,0x00,0x00,0x08};
    assert(memcmp(cmd,bookoo_tare,sizeof bookoo_tare)==0);
    assert(scale_proto_tare(SCALE_PROTO_BOOKOO_ULTRA,cmd,5)==0);
    assert(scale_proto_tare(SCALE_PROTO_BOOKOO_ULTRA,cmd,sizeof cmd)==6);
    // SYNTHETIC packets assembled from the manufacturer's published field layout.
    // These are not captures from a physical BOOKOO; no hardware compatibility claim.
    uint8_t frame[20] = {0x03,0x0B,0x00,0x01,0x02,0x01,0x00,0x00,0x12,0x34,0x00,0x00,0x98,95,0,0,0,0,0,0};
    uint8_t crc=0;
    for(int i=0;i<19;i++)crc^=frame[i];
    frame[19]=crc;
    assert(scale_proto_decode(SCALE_PROTO_BOOKOO_MINI,frame,20,&s));
    assert(s.centigrams==4660 && s.elapsed_ms==258 && s.battery_pct==95 && s.has_flow && s.flow_gps>1.51f && s.flow_gps<1.53f);
    assert(strcmp(s.unit,"g")==0);
    assert(scale_proto_decode(SCALE_PROTO_BOOKOO_ULTRA,frame,20,&s));
    frame[6]=1; frame[10]=1; crc=0;for(int i=0;i<19;i++)crc^=frame[i];frame[19]=crc;
    assert(scale_proto_decode(SCALE_PROTO_BOOKOO_ULTRA,frame,20,&s));
    assert(s.centigrams==-4660 && s.flow_gps < -1.51f);
    frame[10]=0xFE;crc=0;for(int i=0;i<19;i++)crc^=frame[i];frame[19]=crc;
    assert(scale_proto_decode(SCALE_PROTO_BOOKOO_MINI,frame,20,&s) && !s.has_flow);
    frame[13]=255;crc=0;for(int i=0;i<19;i++)crc^=frame[i];frame[19]=crc;
    assert(scale_proto_decode(SCALE_PROTO_BOOKOO_ULTRA,frame,20,&s) && s.battery_pct==-1);
    s.centigrams=975;
    frame[19]^=1;assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_MINI,frame,20,&s) && s.centigrams==975);
    frame[19]^=1;assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_MINI,frame,19,&s));
    frame[1]=0x0D;crc=0;for(int i=0;i<19;i++)crc^=frame[i];frame[19]=crc;
    assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_ULTRA,frame,20,&s));
    frame[1]=0x0B;frame[6]=0xFA;crc=0;for(int i=0;i<19;i++)crc^=frame[i];frame[19]=crc;
    assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_MINI,frame,20,&s));
    frame[6]=0;frame[5]=0x55;crc=0;for(int i=0;i<19;i++)crc^=frame[i];frame[19]=crc;
    assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_ULTRA,frame,20,&s));
    // Timemore classic. Example quoted in a source comment (provenance as capture unstated):
    // centurius222/DeLongezzi lib/esp-arduino-ble-scales/src/scales/timemore.cpp, "10 78 08 00 00 78 08 00 00" = 216.8 g.
    static const uint8_t tm_quoted[] = {0x10,0x78,0x08,0x00,0x00,0x78,0x08,0x00,0x00};
    s.centigrams = 5;
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE,tm_quoted,sizeof tm_quoted,&s));
    assert(s.centigrams==21680 && s.battery_pct==-1 && strcmp(s.unit,"g")==0 && !s.has_flow && s.elapsed_ms==0);
    // SYNTHETIC packets built from the documented layout (int32 LE, 0.1 g units).
    uint8_t tm[9] = {0x10,0,0,0,0,0,0,0,0};
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE,tm,9,&s) && s.centigrams==0);
    tm[1]=0xCE;tm[2]=0xFF;tm[3]=0xFF;tm[4]=0xFF; // -50 -> -5.0 g
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE,tm,9,&s) && s.centigrams==-500);
    s.centigrams=975;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE,tm,8,&s) && s.centigrams==975);
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE,tm,5,&s));
    tm[0]=0x11;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE,tm,9,&s) && s.centigrams==975);
    tm[0]=0x10;tm[1]=0xFF;tm[2]=0xFF;tm[3]=0xFF;tm[4]=0x7F; // INT32_MAX
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE,tm,9,&s) && s.centigrams==975);
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE,zero,sizeof zero,&s));
    assert(!scale_proto_decode(SCALE_PROTO_FELICITA,tm_quoted,sizeof tm_quoted,&s));
    assert(!scale_proto_decode(SCALE_PROTO_BOOKOO_MINI,tm_quoted,sizeof tm_quoted,&s));
    assert(scale_proto_tare(SCALE_PROTO_TIMEMORE,cmd,0)==0);
    cmd[0]=0xAA;
    assert(scale_proto_tare(SCALE_PROTO_TIMEMORE,cmd,sizeof cmd)==1 && cmd[0]==0x00);
    puts("scale_protocols: Felicita recorded, BOOKOO and Timemore synthetic fixture tests passed");
    return 0;
}
