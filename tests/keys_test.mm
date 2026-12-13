// FCP CORISTA - prova dei tasti nella finestra del plugin: quali si tiene l'editor e quali passano alla DAW.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
#include "../plugin/ui/WebEditor.mm"
#include <cstdio>
static NSString* got;
static int bad = 0;
@interface ProbeView : WebView
@end
@implementation ProbeView
- (void)evaluateJavaScript:(NSString*)s completionHandler:(void (^)(id, NSError*))h { got = s; }
@end
// come REAPER: una sendEvent: sua, che si tiene i tasti
static int hostGot = 0;
static NSWindow* front;  // senza schermo nessuna finestra e' "key"
@interface GreedyApp : NSApplication
@end
@implementation GreedyApp
- (NSWindow*)keyWindow { return front; }
- (void)sendEvent:(NSEvent*)e { if (e.type == NSEventTypeKeyDown) { ++hostGot; return; } [super sendEvent:e]; }
@end
static NSEvent* key(NSString* c, NSEventModifierFlags m, NSWindow* w, BOOL rep = NO) {
    return [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint modifierFlags:m timestamp:0 windowNumber:w.windowNumber context:nil characters:c charactersIgnoringModifiers:c isARepeat:rep keyCode:0];
}
int main() {
    @autoreleasepool {
        [GreedyApp sharedApplication];
        NSWindow* w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 800, 500) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        front = w;
        ProbeView* v = [[ProbeView alloc] initWithFrame:NSMakeRect(0, 0, 800, 500) configuration:[[WKWebViewConfiguration alloc] init]];
        NSTextField* other = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 50, 20)];
        [w.contentView addSubview:v];
        [w.contentView addSubview:other];
        auto ok = [](bool c, const char* t) { std::printf("%s  %s\n", c ? "ok  " : "FAIL", t); if (!c) ++bad; };
        auto take = [&](NSString* c, NSEventModifierFlags m, NSString* want) {
            got = nil;
            const bool r = [v performKeyEquivalent:key(c, m, w)];
            return want ? r && [got containsString:want] : !r && !got;
        };
        const NSEventModifierFlags C = NSEventModifierFlagCommand, S = NSEventModifierFlagShift, A = NSEventModifierFlagOption;
        ok(v.monitor != nil, "in finestra i tasti si leggono prima della DAW");
        ok([w makeFirstResponder:v], "l'editor prende la tastiera");
        v.keysMode = 1;
        ok(take(@"a", C, @"key:'a',meta:1,shift:0") && take(@"c", C, @"key:'c',meta:1") && take(@"x", C, @"key:'x',meta:1") && take(@"v", C, @"key:'v',meta:1") && take(@"d", C, @"key:'d',meta:1"), "Cmd A C X V D all'editor");
        ok(take(@"z", C, @"key:'z',meta:1,shift:0") && take(@"Z", C | S, @"key:'z',meta:1,shift:1"), "Cmd Z e Shift Cmd Z all'editor");
        const unichar up = NSUpArrowFunctionKey, right = NSRightArrowFunctionKey, del = 0x7F, ent = 0x0D, esc = 0x1B;
        auto u = [](unichar c) { return [NSString stringWithCharacters:&c length:1]; };
        ok(take(u(up), S, @"key:'ArrowUp',meta:0,shift:1") && take(u(up), C, @"key:'ArrowUp',meta:1") && take(u(right), A, @"key:'ArrowRight',meta:0,shift:0,alt:1"), "frecce, con Shift, Cmd e Alt");
        ok(take(u(del), 0, @"key:'Delete'") && take(u(ent), 0, @"key:'Enter'") && take(u(esc), 0, @"key:'Escape'"), "Canc, Invio, Esc");
        ok(take(@"s", 0, @"key:'s'") && take(@"b", 0, @"key:'b'") && take(@"n", S, @"key:'n',meta:0,shift:1"), "lettere dell'editor");
        ok(take(@" ", 0, nil) && take(@"s", C, nil) && take(@"w", C, nil) && take(@"q", C, nil) && take(@"k", 0, nil) && take(@"r", NSEventModifierFlagControl, nil), "spazio, Cmd S, Cmd W, Cmd Q e il resto alla DAW");
        got = nil;
        ok([v takeKey:key(@"v", C, w, YES)] && !got, "tasto tenuto premuto: incolla una volta sola");
        ok([v takeKey:key(u(up), 0, w, YES)] && got, "frecce tenute premute: si ripetono");
        auto send = [&](NSString* c, NSEventModifierFlags m, bool ours) { got = nil; hostGot = 0; [NSApp sendEvent:key(c, m, w)]; return ours ? got && !hostGot : !got && hostGot == 1; };
        ok(send(@"c", C, true) && send(@"v", C, true) && send(@"a", C, true) && send(u(del), 0, true) && send(u(right), 0, true), "DAW che prende i tasti prima di tutti (REAPER): arrivano lo stesso");
        ok(send(@" ", 0, false) && send(@"s", C, false), "e spazio e Cmd S restano suoi");
        [w makeFirstResponder:other];
        ok(send(@"c", C, false) && send(@"a", 0, false), "e fuori da CORISTA ha tutti i suoi tasti");
        [w makeFirstResponder:v];
        v.keysMode = 3;
        hostGot = 0;
        [NSApp sendEvent:key(@"m", 0, w)];
        ok(hostGot == 0, "mentre si scrive l'email le lettere vanno al campo");
        v.keysMode = 2;
        ok(send(@"c", C, false), "senza riprese: tutto suo");
        ok(take(@"c", C, nil) && take(@"s", 0, nil), "LIVE o nessuna ripresa: tutto alla DAW");
        v.keysMode = 1;
        [w makeFirstResponder:other];
        ok(take(@"c", C, nil), "tastiera altrove: tutto alla DAW");
        [v removeFromSuperview];
        ok(v.monitor == nil, "finestra chiusa: i tasti non si leggono piu'");
        std::printf(bad ? "\n%d PROVE FALLITE\n" : "\nTutte le prove superate\n", bad);
    }
    return bad ? 1 : 0;
}
