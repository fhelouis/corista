// FCP CORISTA - candidate del riconoscimento degli accordi e rete che le valuta (usato anche dall'addestramento in tools/).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include "corista/Corista.h"
namespace corista {
constexpr int kPolyBase = 21, kPolyFeat = kPolyBase + 24, kPolyHid = 24;
struct PolyCand { double s = 0, e = 0, midi = 0; int grp = 0, part = 0; float f[kPolyFeat] = {}; bool sharp = false; };  // sharp: comincia su un attacco netto
std::vector<PolyCand> polyCandidates(const Audio& a, double fs, const std::function<bool(double)>& progress = {});
std::vector<Note> polySelect(const std::vector<PolyCand>& c, const std::vector<double>& score, double threshold);
double polyScore(const PolyCand& c);  // probabilita' che la nota ci sia davvero
}  // namespace corista
