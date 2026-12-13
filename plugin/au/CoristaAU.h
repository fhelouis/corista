// FCP CORISTA - codici dell'Audio Unit (devono coincidere con Info.plist del bundle .component).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#pragma once

#define kCoristaAUType 'aufx'
#define kCoristaAUSubtype 'Cori'
#define kCoristaAUManufacturer 'Fcpl'
#define CORISTA_AU_BUNDLE_ID "it.felicianochiriaco.corista.au"
#define CORISTA_AU_VIEW_CLASS "FCPCoristaAUViewFactory"
// Proprieta' privata: puntatore al nucleo, per la finestra (stesso processo)
#define kCoristaAUPropertyCore 64000
