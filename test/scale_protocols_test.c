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
    assert(scale_proto_tare(SCALE_PROTO_BOOKOO_MINI,cmd,sizeof cmd)==0);
    puts("scale_protocols: Felicita fixture and boundary tests passed");
    return 0;
}
