#include "scale_protocols.h"

// Felicita Parallel: 18-byte notification, confirmed on hardware in
// docs/felicita-protocol.md. BOOKOO formats are added in a separate PR.
static bool felicita_parse(const uint8_t *d, size_t n, scale_sample_t *out)
{
    if (n != 18) return false;
    int32_t cg = 0;
    for (size_t i = 3; i <= 8; ++i) {
        if (d[i] < '0' || d[i] > '9') return false;
        cg = cg * 10 + (d[i] - '0');
    }
    if (d[2] == '-') cg = -cg; // Retain legacy behavior for other sign bytes.
    scale_sample_t sample = {0};
    sample.centigrams = cg;
    sample.battery_pct = ((int)d[15] - 129) * 100 / (158 - 129);
    sample.unit[0] = (char)(d[9] == ' ' ? d[10] : d[9]);
    sample.unit[1] = (char)(d[9] == ' ' ? 0 : d[10]);
    sample.unit[2] = 0;
    *out = sample;
    return true;
}

// BOOKOO Mini / Ultra: public manufacturer packet layout, both use 0FFE/FF11/FF12.
// Source: BooKooCode/OpenSource, bookoo_mini_scale/protocols.md and
// bookoo_ultra_scale/protocols.md (MIT), protocol dated 2025-07-25.
// Sign byte values aren't specified in the document; accept only conservative
// common encodings. Hardware qualification is REQUIRED before enabling BLE.
static int sign_decode(uint8_t b)
{
    if (b == 0x00 || b == '+' || b == ' ') return 1;
    if (b == 0x01 || b == '-') return -1;
    return 0;
}

static uint32_t unsigned24(const uint8_t *p)
{
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static bool bookoo_parse(scale_proto_kind_t kind, const uint8_t *d, size_t n, scale_sample_t *out)
{
    if (n != 20 || d[0] != 0x03 || d[1] != 0x0B) return false;
    uint8_t checksum = 0;
    for (size_t i = 0; i < n - 1; ++i) checksum ^= d[i];
    if (checksum != d[n - 1]) return false;
    // Mini reports grams. Ultra may display ounces but wire weights remain grams.
    if (kind == SCALE_PROTO_BOOKOO_ULTRA && d[5] != 1 && d[5] != 2) return false;
    const int weight_sign = sign_decode(d[6]);
    if (!weight_sign) return false;
    const uint32_t weight = unsigned24(d + 7);
    if (weight > 1000000) return false; // reject implausible weights > 10 kg
    scale_sample_t sample = {0};
    sample.centigrams = (int32_t)weight * weight_sign;
    sample.elapsed_ms = unsigned24(d + 2);
    sample.battery_pct = d[13] <= 100 ? d[13] : -1;
    sample.unit[0] = 'g';
    sample.unit[1] = 0;
    // Unknown flow sign must not invalidate an otherwise good weight packet.
    const int flow_sign = sign_decode(d[10]);
    if (flow_sign) {
        const uint16_t flow = ((uint16_t)d[11] << 8) | d[12];
        sample.flow_gps = flow_sign * (float)flow / 100.0f;
        sample.has_flow = true;
    }
    *out = sample;
    return true;
}

// Timemore "classic" generation (advertises as "Timemore Scale"): standard Weight Scale
// service 0x181D, notify 0x2A9D, command 553F4E49-BF21-4468-9C6C-0E4FB5B17697.
// 9-byte notification: 10 <int32 LE ch1> <int32 LE ch2>, units of 0.1 g. Written from the
// format facts in docs/timemore-protocol-experimental.md; no third-party code copied.
// The 0x10 type byte and the 9-byte length come from one source only; no hardware validation.
static bool timemore_parse(const uint8_t *d, size_t n, scale_sample_t *out)
{
    if (n != 9 || d[0] != 0x10) return false;
    const int32_t raw = (int32_t)((uint32_t)d[1] | ((uint32_t)d[2] << 8) |
                                  ((uint32_t)d[3] << 16) | ((uint32_t)d[4] << 24));
    if (raw > 100000 || raw < -100000) return false; // implausible beyond 10 kg
    scale_sample_t sample = {0};
    sample.centigrams = raw * 10;
    sample.battery_pct = -1; // not in this notification
    sample.unit[0] = 'g';
    *out = sample;
    return true;
}

// Timemore "framed" generation (Black Mirror DOT TES017; Basic 3 TES016 reportedly the same):
// service 0xFFF0, notify 0xFFF1, write-without-response 0xFFF2. Frame, all big-endian:
// A5 5A <opcode> <cmd> <len16> <payload> <crc16>. Weight notification = opcode 01, cmd 01, len 9:
// int32 weight (0.1 g), int16 flow (0.1 g/s), uint16 timer (s), uint8 overload; 17 bytes in all.
// Facts from Timemore's published protocol v1.0.3; no third-party code copied. Not hardware-tested.
static uint16_t crc16_modbus(const uint8_t *d, size_t n)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < n; ++i) {
        crc ^= d[i];
        for (int b = 0; b < 8; ++b) crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0xA001) : (uint16_t)(crc >> 1);
    }
    return crc;
}

static bool timemore_framed_parse(const uint8_t *d, size_t n, scale_sample_t *out)
{
    if (n != 17 || d[0] != 0xA5 || d[1] != 0x5A || d[2] != 0x01 || d[3] != 0x01 || d[4] != 0x00 || d[5] != 0x09) return false;
    // A real DOT reportedly sends CRC 00 00 on notifications; accept that or a correct CRC.
    const uint16_t crc = ((uint16_t)d[15] << 8) | d[16];
    if (crc != 0 && crc != crc16_modbus(d, 15)) return false;
    const uint16_t timer = ((uint16_t)d[12] << 8) | d[13];
    if (d[14] != 0 || timer > 3599) return false; // overload/undefined flag, or timer outside 0-3599 s
    const int32_t raw = (int32_t)(((uint32_t)d[6] << 24) | ((uint32_t)d[7] << 16) | ((uint32_t)d[8] << 8) | d[9]);
    if (raw > 100000 || raw < -100000) return false; // implausible beyond 10 kg
    const int16_t flow = (int16_t)(((uint16_t)d[10] << 8) | d[11]);
    scale_sample_t sample = {0};
    sample.centigrams = raw * 10;
    sample.battery_pct = -1; // separate cmd 0x05 notification, not decoded here
    sample.unit[0] = 'g';    // frame carries no unit; assumes the scale is in grams
    sample.elapsed_ms = (uint32_t)timer * 1000u;
    // Out-of-range flow (e.g. a bump) must not invalidate an otherwise good weight frame.
    if (flow <= 999 && flow >= -999) {
        sample.flow_gps = (float)flow / 10.0f;
        sample.has_flow = true;
    }
    *out = sample;
    return true;
}

bool scale_proto_decode(scale_proto_kind_t kind, const uint8_t *data, size_t len, scale_sample_t *out)
{
    if (!data || !out) return false;
    switch (kind) {
    case SCALE_PROTO_FELICITA: return felicita_parse(data, len, out);
    case SCALE_PROTO_BOOKOO_MINI:
    case SCALE_PROTO_BOOKOO_ULTRA: return bookoo_parse(kind, data, len, out);
    case SCALE_PROTO_TIMEMORE: return timemore_parse(data, len, out);
    case SCALE_PROTO_TIMEMORE_FRAMED: return timemore_framed_parse(data, len, out);
    default: return false; // No vendor support until a separate reviewed driver lands.
    }
}

size_t scale_proto_tare(scale_proto_kind_t kind, uint8_t *out, size_t capacity)
{
    if (!out || capacity == 0) return 0;
    if (kind == SCALE_PROTO_FELICITA) {
        out[0] = 0x54; // Tare, Felicita FFE1.
        return 1;
    }
    if ((kind == SCALE_PROTO_BOOKOO_MINI || kind == SCALE_PROTO_BOOKOO_ULTRA) && capacity >= 6) {
        const uint8_t cmd[6] = {0x03,0x0A,0x01,0x00,0x00,0x08};
        for (size_t i = 0; i < 6; ++i) out[i] = cmd[i];
        return 6;
    }
    if (kind == SCALE_PROTO_TIMEMORE) {
        out[0] = 0x00; // Tare; written (with response) to the 553F4E49... command characteristic.
        return 1;
    }
    if (kind == SCALE_PROTO_TIMEMORE_FRAMED && capacity >= 8) {
        // Write cmd 0x0D, empty payload, to 0xFFF2 (write without response); CRC big-endian.
        const uint8_t cmd[6] = {0xA5,0x5A,0x03,0x0D,0x00,0x00};
        for (size_t i = 0; i < 6; ++i) out[i] = cmd[i];
        const uint16_t crc = crc16_modbus(cmd, 6);
        out[6] = (uint8_t)(crc >> 8);
        out[7] = (uint8_t)crc;
        return 8;
    }
    return 0;
}
