// FCP CORISTA - finestra dell'Audio Unit: l'host chiede la vista a questa classe (kAudioUnitProperty_CocoaUI).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <Cocoa/Cocoa.h>

#include "../ui/WebEditor.h"
#include "CoristaAU.h"

@interface FCPCoristaAUViewFactory : NSObject <AUCocoaUIBase>
@end

@implementation FCPCoristaAUViewFactory
- (unsigned)interfaceVersion { return 0; }
- (NSString*)description { return @"FCP CORISTA"; }
- (NSView*)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size {
    void* core = nullptr;
    UInt32 sz = sizeof core;
    if (AudioUnitGetProperty(au, kCoristaAUPropertyCore, kAudioUnitScope_Global, 0, &core, &sz) || !core) return nil;
    // il rack si scala da solo; sotto la misura predefinita le scritte diventano troppo piccole
    double w = size.width >= kCoristaEditorWidth ? size.width : kCoristaEditorWidth;
    double h = size.height >= kCoristaEditorHeight ? size.height : kCoristaEditorHeight;
    void* v = coristaCreateEditor((corista::CoristaCore*)core, coristaUiDir(), w, h);
    return (__bridge_transfer NSView*)v;
}
@end
