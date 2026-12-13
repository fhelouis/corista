// FCP CORISTA - finestra del plugin: l'interfaccia HTML (ui/) in una WKWebView collegata al nucleo (CoristaCore).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once

namespace corista { class CoristaCore; }

// Crea la vista (NSView*, +1: chi la riceve la rilascia con coristaReleaseEditor o CFRelease).
void* coristaCreateEditor(corista::CoristaCore* core, const char* uiDir, double width, double height);
void coristaReleaseEditor(void* view);
void coristaAttachEditor(void* view, void* parent);
void coristaResizeEditor(void* view, double width, double height);
// Cartella Resources/ui del bundle che contiene questo codice (vuota se non trovata).
const char* coristaUiDir();

// Dimensioni predefinite della finestra (l'interfaccia si riadatta a ogni misura da 760 x 460)
constexpr double kCoristaEditorWidth = 1180, kCoristaEditorHeight = 720;
