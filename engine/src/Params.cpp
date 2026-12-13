// FCP CORISTA - parametri automatizzabili dalla DAW. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include "corista/Corista.h"
namespace corista {
static const ParamInfo kP[kNumParams] = {
    {"active", "Active", 0, 1, 1, "", 2, false},
    {"output", "Output", -24, 12, 0, "dB", 0, false},
    {"live", "Live", 0, 1, 0, "", 2, false},
    {"speed", "Live Speed", 0, 200, 25, "ms", 0, false},
    {"amount", "Live Amount", 0, 100, 100, "%", 0, false},
};
const ParamInfo& paramInfo(int i) { return kP[i < 0 || i >= kNumParams ? 0 : i]; }
int paramIndex(const std::string& id) {
    for (int i = 0; i < kNumParams; ++i) if (id == kP[i].id) return i;
    return -1;
}
const char* switchLabel(int, int v) { return v ? "On" : "Off"; }
}  // namespace corista
