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

bool scale_proto_decode(scale_proto_kind_t kind, const uint8_t *data, size_t len, scale_sample_t *out)
{
    if (!data || !out) return false;
    switch (kind) {
    case SCALE_PROTO_FELICITA: return felicita_parse(data, len, out);
    default: return false; // No vendor support until a separate reviewed driver lands.
    }
}

size_t scale_proto_tare(scale_proto_kind_t kind, uint8_t *out, size_t capacity)
{
    if (!out || capacity == 0) return 0;
    if (kind != SCALE_PROTO_FELICITA) return 0;
    out[0] = 0x54; // Tare, Felicita FFE1 characteristic.
    return 1;
}
