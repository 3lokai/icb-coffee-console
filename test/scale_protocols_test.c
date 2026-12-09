// cc -std=c11 -Wall -Wextra -Werror -Imain test/scale_protocols_test.c main/scale_protocols.c -o /tmp/scale_protocols_test && /tmp/scale_protocols_test
#include "scale_protocols.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t negative[] = {0x01,0x02,'-', '0','0','0','0','2','3',' ','g',0x43,0x86,0x36,0x55,0x97,0x0d,0x0a};
static const uint8_t zero[] = {0x01,0x02,'+', '0','0','0','0','0','0',' ','g',0x43,0xe3,0x4f,0x55,0x97,0x0d,0x0a};

static uint16_t crc16_test(const uint8_t *d, size_t n)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < n; ++i) { crc ^= d[i]; for (int b = 0; b < 8; ++b) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1; }
    return crc;
}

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
    // Timemore framed (DOT). Published command frames with CRC (Timemore protocol v1.0.3 framing; frames as
    // quoted by the esp32_timemore_dot and decaid-timemore-dot READMEs) check the test-local CRC.
    static const uint8_t tmf_tare[] = {0xA5,0x5A,0x03,0x0D,0x00,0x00,0x64,0xD1};
    static const uint8_t tmf_unit[] = {0xA5,0x5A,0x03,0x06,0x00,0x01,0x00,0xE8,0xA7};
    static const uint8_t tmf_batt[] = {0xA5,0x5A,0x02,0x05,0x00,0x00,0x5A,0x51};
    assert(crc16_test(tmf_tare,6)==0x64D1 && crc16_test(tmf_unit,7)==0xE8A7 && crc16_test(tmf_batt,6)==0x5A51);
    assert(scale_proto_tare(SCALE_PROTO_TIMEMORE_FRAMED,cmd,7)==0);
    assert(scale_proto_tare(SCALE_PROTO_TIMEMORE_FRAMED,cmd,sizeof cmd)==8 && memcmp(cmd,tmf_tare,8)==0);
    // Weight frames: SYNTHETIC (no real capture of a non-zero weight found). 123.4 g, 2.5 g/s, 15 s, CRC 00 00.
    uint8_t tf[17] = {0xA5,0x5A,0x01,0x01,0x00,0x09, 0x00,0x00,0x04,0xD2, 0x00,0x19, 0x00,0x0F, 0x00, 0x00,0x00};
    s.centigrams = 975;
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tf,17,&s));
    assert(s.centigrams==12340 && s.elapsed_ms==15000 && s.has_flow && s.flow_gps>2.49f && s.flow_gps<2.51f);
    assert(s.battery_pct==-1 && strcmp(s.unit,"g")==0);
    // Same frame with a correct big-endian CRC is accepted too.
    uint16_t c = crc16_test(tf,15); tf[15]=c>>8; tf[16]=c&0xFF;
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tf,17,&s) && s.centigrams==12340);
    s.centigrams = 975;
    tf[16]^=1; assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tf,17,&s) && s.centigrams==975); // bad CRC
    tf[16]^=1;
    // Zero weight with the all-zero CRC; the open-scales author reports this shape from a real DOT (payload bytes not quoted).
    const uint8_t tf_zero[17] = {0xA5,0x5A,0x01,0x01,0x00,0x09,0,0,0,0,0,0,0,0,0,0,0};
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tf_zero,17,&s) && s.centigrams==0 && s.flow_gps==0.0f);
    // Negative: int32 0xFFFFFFF6 = -1.0 g.
    uint8_t tn[17]; memcpy(tn,tf_zero,17);
    tn[6]=tn[7]=tn[8]=0xFF; tn[9]=0xF6;
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tn,17,&s) && s.centigrams==-100);
    s.centigrams = 975;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tf,16,&s) && !scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tf,18,&s));
    uint8_t tb[17]; memcpy(tb,tf_zero,17); tb[0]=0xA4;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tb,17,&s));          // wrong header
    memcpy(tb,tf_zero,17); tb[3]=0x05; tb[5]=0x02;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tb,17,&s));          // battery frame, not weight
    memcpy(tb,tf_zero,17); tb[2]=0x02;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tb,17,&s));          // read response opcode
    memcpy(tb,tf_zero,17); tb[5]=0x08;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tb,17,&s));          // wrong length field
    memcpy(tb,tf_zero,17); tb[14]=1;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tb,17,&s));          // overload flag
    memcpy(tb,tf_zero,17); tb[10]=0x03; tb[11]=0xE8; // flow 100.0 g/s: weight kept, flow dropped
    assert(scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tb,17,&s) && s.centigrams==0 && !s.has_flow);
    s.centigrams = 975;
    memcpy(tb,tf_zero,17); tb[6]=0x7F;
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tb,17,&s) && s.centigrams==975); // > 10 kg
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE,tf,17,&s) && !scale_proto_decode(SCALE_PROTO_FELICITA,tf,17,&s));
    assert(!scale_proto_decode(SCALE_PROTO_TIMEMORE_FRAMED,tm_quoted,sizeof tm_quoted,&s));
    puts("scale_protocols: Felicita recorded, BOOKOO and Timemore (classic and framed) synthetic fixture tests passed");
    return 0;
}
