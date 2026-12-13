// FCP CORISTA - spostamento (semitoni) di una nota nel tempo: arrivo, deriva e vibrato. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once
#include "corista/Corista.h"
namespace corista { std::vector<double> bendCurve(const std::vector<double>& midi, double hopSeconds, const Note& n); }
