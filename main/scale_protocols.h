#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Pure packet/command layer: no ESP-IDF, NVS, BLE or hardware dependencies.
// Transport and device discovery remain in scale.c.
typedef enum {
    SCALE_PROTO_FELICITA,
    SCALE_PROTO_BOOKOO_MINI,
    SCALE_PROTO_BOOKOO_ULTRA,
    SCALE_PROTO_TIMEMORE,        // classic 181D/2A9D generation only; see docs/timemore-protocol-experimental.md
    SCALE_PROTO_TIMEMORE_FRAMED, // A5 5A framed FFF0/FFF1/FFF2 generation (DOT, reportedly Basic 3); same doc
} scale_proto_kind_t;

typedef struct {
    int32_t centigrams;          // grams * 100; signed
    int battery_pct;             // -1 if unsupported
    char unit[3];                // null-terminated device unit; legacy Felicita includes oz
    uint32_t elapsed_ms;         // scale's optional timer
    float flow_gps;              // device-calculated flow when available
    bool has_flow;
} scale_sample_t;

// No output mutation when the packet is invalid. No heap allocations.
bool scale_proto_decode(scale_proto_kind_t kind, const uint8_t *data, size_t len, scale_sample_t *out);
// Returns wire length, 0 if unsupported/capacity insufficient.
size_t scale_proto_tare(scale_proto_kind_t kind, uint8_t *out, size_t capacity);
