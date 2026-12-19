// FCP CORISTA - finestra del plugin (WKWebView), dal codice di FCP PRECISION. Compilato con ARC.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
// I nomi delle classi Objective-C finiscono con CORISTA_UI_SUFFIX (AU / VST3): due formati dello stesso
// plugin caricati nella stessa DAW non devono avere classi con lo stesso nome.
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <objc/runtime.h>
#include <dlfcn.h>

#include <memory>
#include <string>

#include "WebEditor.h"
#include "../core/Account.h"
#include "../core/CoristaCore.h"
#include "corista/Json.h"

#ifndef CORISTA_UI_SUFFIX
#define CORISTA_UI_SUFFIX _Dev
#endif
#define AIT_CAT2(a, b) a##b
#define AIT_CAT(a, b) AIT_CAT2(a, b)
#define AIT_CLASS(n) AIT_CAT(n, CORISTA_UI_SUFFIX)

#define SchemeHandler AIT_CLASS(FCPCoristaScheme)
#define Bridge AIT_CLASS(FCPCoristaBridge)
#define EditorView AIT_CLASS(FCPCoristaEditorView)
#define WebView AIT_CLASS(FCPCoristaWebView)

using corista::CoristaCore;

// Server delle licenze dell'ecosistema FCP (Google Apps Script, sola lettura con action "status").
static NSString* const kLicenseUrl =
    @"https://script.google.com/macros/s/AKfycbzcNs9qtD67_cmCjNOPdhsZIZLbBZHByu_RTJFM9QLEScBsRMWdf1kpXIr1FefgTRA/exec";
// La finestra di sostegno compare una volta per sessione della DAW (per processo), alla prima apertura del plugin.
static bool gNagShown = false;
// Messaggi di Feliciano agli utenti (stesso file di VIXER e FCP Factory, sola lettura, nessun dato inviato).
static NSString* const kMessagesUrl = @"https://felicianochiriaco.it/factory/messages.json";

// File condivisi dalle istanze del plugin: ~/Library/Application Support/FCP CORISTA/<nome>.json
static NSString* storePath(NSString* name) {
    if (![name isEqualToString:@"lang"] && ![name isEqualToString:@"license"] && ![name isEqualToString:@"presets"] &&
        ![name isEqualToString:@"msgseen"] && ![name isEqualToString:@"guide"]) return nil;
    // stessa cartella di account.json (FCP_CORISTA_DIR nelle prove)
    NSString* dir = [NSString stringWithUTF8String:corista::account::dir().c_str()];
    if (!dir.length) return nil;
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    return [dir stringByAppendingPathComponent:[name stringByAppendingString:@".json"]];
}
using Link = std::shared_ptr<CoristaCore::UiLink>;

// Ponte JavaScript: window.corista (vedi ui/app.js e ui/about.js)
static NSString* const kBridgeJs =
    @"(() => {\n"
     "  const h = window.webkit.messageHandlers.corista;\n"
     "  const ls = [];\n"
     "  window.__pe = ev => { for (const f of ls) { try { f(ev); } catch (e) { console.error(e); } } };\n"
     "  const call = (kind, data) => h.postMessage({ kind, data: data == null ? '' : data });\n"
     "  window.corista = {\n"
     "    plugin: true,\n"
     "    send: cmd => call('send', JSON.stringify(cmd)),\n"
     "    info: () => call('version').then(v => ({ plugin: true, version: v })),\n"
     "    messagesText: () => call('messages'),\n"
     "    onEvent: fn => { ls.push(fn); call('ready'); },\n"
     "    store: name => call('storeGet', name),\n"
     "    storeSet: (name, text) => call('storeSet', JSON.stringify({ name, text })),\n"
     "    licensePost: body => call('licensePost', JSON.stringify(body)),\n"
     "    keys: m => call('keys', String(m)),\n"
     "    openUrl: u => call('openUrl', u),\n"
     "    pickFolder: title => call('pickFolder', title || ''),\n"
     "    nagState: () => call('nagState').then(v => v === '1'),\n"
     "    nagDone: () => call('nagDone'),\n"
     "    account: () => call('accountGet').then(t => { try { return JSON.parse(t); } catch (e) { return { email: '', valid: false }; } }),\n"
     "    setAccount: (email, lang) => call('accountSet', JSON.stringify({ email, lang })).then(t => { try { return JSON.parse(t); } catch (e) { return { ok: false, error: 'failed' }; } })\n"
     "  };\n"
     "})();\n";

// ---------- file dell'interfaccia serviti come corista://ui/...
@interface SchemeHandler : NSObject <WKURLSchemeHandler>
@property(nonatomic, copy) NSString* root;
@end

@implementation SchemeHandler
- (void)webView:(WKWebView*)webView startURLSchemeTask:(id<WKURLSchemeTask>)task {
    NSString* rel = task.request.URL.path;
    if (rel.length == 0 || [rel isEqualToString:@"/"]) rel = @"/index.html";
    NSData* data = nil;
    if (![rel containsString:@".."]) data = [NSData dataWithContentsOfFile:[self.root stringByAppendingString:rel]];
    if (!data) {
        [task didFailWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorFileDoesNotExist userInfo:nil]];
        return;
    }
    NSString* ext = rel.pathExtension.lowercaseString;
    NSString* mime = @"application/octet-stream";
    if ([ext isEqualToString:@"html"]) mime = @"text/html";
    else if ([ext isEqualToString:@"js"]) mime = @"text/javascript";
    else if ([ext isEqualToString:@"css"]) mime = @"text/css";
    else if ([ext isEqualToString:@"svg"]) mime = @"image/svg+xml";
    else if ([ext isEqualToString:@"png"]) mime = @"image/png";
    NSURLResponse* r = [[NSURLResponse alloc] initWithURL:task.request.URL MIMEType:mime
                                    expectedContentLength:(NSInteger)data.length textEncodingName:@"utf-8"];
    [task didReceiveResponse:r];
    [task didReceiveData:data];
    [task didFinish];
}
- (void)webView:(WKWebView*)webView stopURLSchemeTask:(id<WKURLSchemeTask>)task {}
@end

// ---------- WKWebView che accetta il primo clic (nella finestra FX della DAW, non attiva, il primo clic altrimenti serve
// solo ad attivarla) e che si tiene le scorciatoie dell'editor. Le DAW prendono per se' Cmd+C, Cmd+V, frecce e lettere prima
// che arrivino alla pagina: qui si intercettano solo quelle di CORISTA, e solo quando la sua finestra ha la tastiera.
// Tutto il resto (barra spaziatrice, Cmd+S, registrazione...) passa alla DAW.
// keysMode: 0 c'e' una finestra aperta (fa la pagina), 1 editor, 2 niente per noi (LIVE, nessuna ripresa), 3 si sta scrivendo
@interface WebView : WKWebView
@property(nonatomic) int keysMode;
@property(nonatomic, strong) id monitor;
- (BOOL)takeKey:(NSEvent*)e;
- (void)dropMonitor;
- (BOOL)hasFocus;
@end
static void frontOfHost();
@implementation WebView
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (BOOL)hasFocus {
    NSResponder* r = self.window.firstResponder;
    return r == self || ([r isKindOfClass:[NSView class]] && [(NSView*)r isDescendantOf:self]);
}
- (void)mouseDown:(NSEvent*)e {
    if (self.window.canBecomeKeyWindow && !self.window.isKeyWindow) [self.window makeKeyWindow];
    if (![self hasFocus]) [self.window makeFirstResponder:self];
    [super mouseDown:e];
}
- (BOOL)takeKey:(NSEvent*)e {
    if (self.keysMode != 1 || e.type != NSEventTypeKeyDown) return NO;
    const NSEventModifierFlags m = e.modifierFlags;
    const bool cmd = m & NSEventModifierFlagCommand, alt = m & NSEventModifierFlagOption, shift = m & NSEventModifierFlagShift;
    if (m & NSEventModifierFlagControl) return NO;
    NSString* c = e.charactersIgnoringModifiers.lowercaseString;
    if (c.length != 1) return NO;
    const unichar u = [c characterAtIndex:0];
    NSString* k = nil;
    switch (u) {
        case NSUpArrowFunctionKey: k = @"ArrowUp"; break;
        case NSDownArrowFunctionKey: k = @"ArrowDown"; break;
        case NSLeftArrowFunctionKey: if (!cmd) k = @"ArrowLeft"; break;
        case NSRightArrowFunctionKey: if (!cmd) k = @"ArrowRight"; break;
        case NSHomeFunctionKey: if (!cmd) k = @"Home"; break;
        case NSEndFunctionKey: if (!cmd) k = @"End"; break;
        case 0x7F: case 0x08: case NSDeleteFunctionKey: if (!cmd) k = @"Delete"; break;
        case 0x0D: case 0x03: if (!cmd) k = @"Enter"; break;
        case 0x1B: if (!cmd) k = @"Escape"; break;
        default:
            if (cmd ? !alt && [@"acxvdzy+-=0" containsString:c] : !alt && [@"sjmqrnfbz" containsString:c]) k = c;
    }
    if (!k) return NO;
    if (e.isARepeat && ![k hasPrefix:@"Arrow"] && !(cmd && u == 'z')) return YES;  // tenuto premuto: un'azione sola
    NSString* js = [NSString stringWithFormat:@"window.__key && window.__key({key:'%@',meta:%d,shift:%d,alt:%d})", k, cmd, shift, alt];
    [self evaluateJavaScript:js completionHandler:nil];
    return YES;
}
- (void)keyDown:(NSEvent*)e {
    if ([self takeKey:e]) return;
    if (self.keysMode == 0 || self.keysMode == 3) [super keyDown:e];
    else [self.nextResponder keyDown:e];  // alla DAW, senza passare dalla pagina
}
- (BOOL)performKeyEquivalent:(NSEvent*)e {
    if (![self hasFocus]) return NO;
    if (self.keysMode == 1 || self.keysMode == 2) return [self takeKey:e];
    // campo dell'email: copia e incolla anche dove la DAW non ha il menu Composizione
    if ((e.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask & ~NSEventModifierFlagCapsLock) == NSEventModifierFlagCommand) {
        NSString* c = e.charactersIgnoringModifiers.lowercaseString;
        SEL a = [c isEqualToString:@"v"] ? @selector(paste:) : [c isEqualToString:@"c"] ? @selector(copy:) : [c isEqualToString:@"x"] ? @selector(cut:) : [c isEqualToString:@"a"] ? @selector(selectAll:) : nil;
        if (a && [NSApp sendAction:a to:self from:self]) return YES;
    }
    return [super performKeyEquivalent:e];
}
- (void)dropMonitor { if (self.monitor) { [NSEvent removeMonitor:self.monitor]; self.monitor = nil; } }
- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    [self dropMonitor];
    if (!self.window) return;
    frontOfHost();
    __weak WebView* w = self;  // alcune DAW leggono i tasti prima della finestra: qui si arriva prima di loro
    self.monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* e) {
        WebView* v = w;
        return v && v.window && e.window == v.window && [v hasFocus] && [v takeKey:e] ? nil : e;
    }];
}
@end

// REAPER (e chi fa come lui) ha una sua sendEvent: che consuma i tasti prima dei monitor: Cmd+C li' copiava il plugin e non la
// nota. Solo per le app che la ridefiniscono si passa davanti, e solo se la tastiera e' nella nostra finestra; il resto prosegue
// com'era. Il codice resta in memoria quanto l'app: un'immagine con classi Objective-C non viene mai scaricata.
static void (*gHostSend)(id, SEL, NSEvent*) = nullptr;
static void editorSend(id app, SEL cmd, NSEvent* e) {
    if (e.type == NSEventTypeKeyDown) {
        NSWindow* w = e.window ?: NSApp.keyWindow;
        NSResponder* r = w.firstResponder;
        for (NSView* v = [r isKindOfClass:[NSView class]] ? (NSView*)r : nil; v; v = v.superview) {
            if (![v isKindOfClass:[WebView class]]) continue;
            WebView* web = (WebView*)v;
            if ([web takeKey:e]) return;
            if (web.keysMode == 3) {  // si scrive in un campo: i tasti sono del campo
                if (!(e.modifierFlags & NSEventModifierFlagCommand)) { [w sendEvent:e]; return; }
                if ([web performKeyEquivalent:e]) return;
            }
            break;
        }
    }
    gHostSend(app, cmd, e);
}
static void frontOfHost() {
    if (gHostSend || !NSApp) return;
    const SEL s = @selector(sendEvent:);
    Method m = class_getInstanceMethod([NSApp class], s);
    if (!m || m == class_getInstanceMethod([NSApplication class], s)) return;  // app normale: basta il monitor
    gHostSend = (void (*)(id, SEL, NSEvent*))method_getImplementation(m);
    method_setImplementation(m, (IMP)editorSend);
}

// ---------- messaggi dalla pagina
@interface Bridge : NSObject <WKScriptMessageHandlerWithReply> {
  @public
    Link link;
}
@property(nonatomic, weak) WKWebView* web;
@end

@implementation Bridge
- (void)userContentController:(WKUserContentController*)ucc
      didReceiveScriptMessage:(WKScriptMessage*)message
                 replyHandler:(void (^)(id _Nullable, NSString* _Nullable))reply {
    NSDictionary* body = [message.body isKindOfClass:[NSDictionary class]] ? message.body : @{};
    NSString* kind = [body[@"kind"] isKindOfClass:[NSString class]] ? body[@"kind"] : @"";
    NSString* data = [body[@"data"] isKindOfClass:[NSString class]] ? body[@"data"] : @"";
    std::string d = data.UTF8String ? data.UTF8String : "";

    if ([kind isEqualToString:@"storeGet"]) {
        NSString* f = storePath(data);
        reply(f ? [NSString stringWithContentsOfFile:f encoding:NSUTF8StringEncoding error:nil] : nil, nil);
        return;
    }
    if ([kind isEqualToString:@"storeSet"]) {
        NSDictionary* o = [NSJSONSerialization JSONObjectWithData:[data dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
        NSString* f = [o isKindOfClass:[NSDictionary class]] && [o[@"name"] isKindOfClass:[NSString class]] ? storePath(o[@"name"]) : nil;
        if (f && [o[@"text"] isKindOfClass:[NSString class]])
            [(NSString*)o[@"text"] writeToFile:f atomically:YES encoding:NSUTF8StringEncoding error:nil];
        reply(nil, nil);
        return;
    }
    if ([kind isEqualToString:@"licensePost"]) {  // solo verso il server delle licenze, risposta come testo
        NSMutableURLRequest* rq = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:kLicenseUrl]
                                                          cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:10];
        rq.HTTPMethod = @"POST";
        [rq setValue:@"text/plain;charset=utf-8" forHTTPHeaderField:@"Content-Type"];
        rq.HTTPBody = [data dataUsingEncoding:NSUTF8StringEncoding];
        [[[NSURLSession sharedSession] dataTaskWithRequest:rq completionHandler:^(NSData* body, NSURLResponse* r, NSError* e) {
            NSString* t = (!e && body) ? [[NSString alloc] initWithData:body encoding:NSUTF8StringEncoding] : nil;
            dispatch_async(dispatch_get_main_queue(), ^{ reply(t, nil); });
        }] resume];
        return;
    }
    if ([kind isEqualToString:@"pickFolder"]) {  // cartella (o file) del progetto, o dove cercare le riprese
        NSOpenPanel* op = [NSOpenPanel openPanel];
        op.canChooseDirectories = YES;
        op.canChooseFiles = YES;
        op.allowsMultipleSelection = NO;
        op.canCreateDirectories = NO;
        if (data.length) op.message = data;
        void (^done)(NSModalResponse) = ^(NSModalResponse r) {
            NSString* path = r == NSModalResponseOK && op.URL ? op.URL.path : nil;
            reply(path, nil);
        };
        NSWindow* w = self.web.window;
        if (w) [op beginSheetModalForWindow:w completionHandler:done];
        else done([op runModal]);
        return;
    }
    if ([kind isEqualToString:@"openUrl"]) {  // solo indirizzi web (sito, PayPal per la donazione)
        NSURL* u = [NSURL URLWithString:data];
        if (u && [u.scheme isEqualToString:@"https"]) [[NSWorkspace sharedWorkspace] openURL:u];
        reply(nil, nil);
        return;
    }
    if ([kind isEqualToString:@"accountGet"]) {  // email obbligatoria: rilegge account.json (anche se inserita nell'app)
        corista::account::refresh();
        corista::account::Data a = corista::account::load();
        bool ok = corista::account::validEmail(a.email);
        std::string j = std::string("{\"email\":") + corista::JsonWriter::quote(ok ? a.email : std::string()) +
                        ",\"valid\":" + (ok ? "true" : "false") + "}";
        reply([NSString stringWithUTF8String:j.c_str()], nil);
        return;
    }
    if ([kind isEqualToString:@"accountSet"]) {  // controllo, invio al server (fuori dal thread principale), salvataggio
        NSDictionary* o = [NSJSONSerialization JSONObjectWithData:[data dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
        NSString* em = [o isKindOfClass:[NSDictionary class]] && [o[@"email"] isKindOfClass:[NSString class]] ? o[@"email"] : @"";
        NSString* lg = [o isKindOfClass:[NSDictionary class]] && [o[@"lang"] isKindOfClass:[NSString class]] ? o[@"lang"] : @"en";
        std::string email = em.UTF8String ? em.UTF8String : "", lang = [lg isEqualToString:@"it"] ? "it" : "en";
        std::string tag;
        {
            std::lock_guard<std::mutex> g(link->m);
            tag = link->core ? link->core->versionTag() : std::string("plugin");
        }
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            corista::account::Reply r = corista::account::submit(email, tag, lang);
            NSString* t = r == corista::account::Reply::Ok ? @"{\"ok\":true}"
                        : r == corista::account::Reply::InvalidEmail ? @"{\"ok\":false,\"error\":\"invalid_email\"}"
                        : @"{\"ok\":true,\"offline\":true}";
            dispatch_async(dispatch_get_main_queue(), ^{ reply(t, nil); });
        });
        return;
    }
    if ([kind isEqualToString:@"messages"]) {  // solo il file dei messaggi sul sito, risposta come testo
        if (getenv("FCP_NOMSG")) { reply(nil, nil); return; }
        NSURLRequest* rq = [NSURLRequest requestWithURL:[NSURL URLWithString:kMessagesUrl]
                                            cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:6];
        [[[NSURLSession sharedSession] dataTaskWithRequest:rq completionHandler:^(NSData* body, NSURLResponse* r, NSError* e) {
            NSInteger code = [r isKindOfClass:[NSHTTPURLResponse class]] ? ((NSHTTPURLResponse*)r).statusCode : 0;
            NSString* t = (!e && body && code == 200) ? [[NSString alloc] initWithData:body encoding:NSUTF8StringEncoding] : nil;
            dispatch_async(dispatch_get_main_queue(), ^{ reply(t, nil); });
        }] resume];
        return;
    }
    if ([kind isEqualToString:@"version"]) {
        std::string v;
        {
            std::lock_guard<std::mutex> g(link->m);
            v = link->core ? link->core->versionTag() : std::string();
        }
        reply([NSString stringWithUTF8String:v.c_str()], nil);
        return;
    }
    if ([kind isEqualToString:@"keys"]) { ((WebView*)self.web).keysMode = data.intValue; reply(nil, nil); return; }
    if ([kind isEqualToString:@"nagState"]) { reply(gNagShown ? @"1" : @"0", nil); return; }
    if ([kind isEqualToString:@"nagDone"]) { gNagShown = true; reply(nil, nil); return; }

    std::lock_guard<std::mutex> g(link->m);
    CoristaCore* core = link->core;
    if (!core) { reply(nil, nil); return; }
    if ([kind isEqualToString:@"ready"]) {
        __weak WKWebView* weakWeb = self.web;
        core->attachUi([weakWeb](const std::string& json) {
            // UTF-8 esplicito: stringWithFormat con %s userebbe la codifica di sistema (MacRoman) e rovinerebbe "·" e accenti
            NSString* body = [[NSString alloc] initWithBytes:json.data() length:json.size() encoding:NSUTF8StringEncoding];
            if (!body) return;
            NSString* js = [NSString stringWithFormat:@"window.__pe(%@)", body];
            dispatch_async(dispatch_get_main_queue(), ^{
                WKWebView* w = weakWeb;
                if (w) [w evaluateJavaScript:js completionHandler:nil];
            });
        });
        reply(nil, nil);
    } else if ([kind isEqualToString:@"send"]) {
        core->handle(d);
        reply(nil, nil);
    } else {
        reply(nil, nil);
    }
}
@end

// ---------- vista contenitore
@interface EditorView : NSView {
  @public
    Link link;
}
@property(nonatomic, strong) WKWebView* web;
@property(nonatomic, strong) Bridge* bridge;
- (void)detach;
@end

@implementation EditorView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (void)detach {
    if (link) {
        std::lock_guard<std::mutex> g(link->m);
        if (link->core) link->core->detachUi();
    }
    if (self.web) {
        [(WebView*)self.web dropMonitor];
        [self.web.configuration.userContentController removeScriptMessageHandlerForName:@"corista"];
        [self.web stopLoading];
    }
}
- (void)dealloc { [self detach]; }
@end

void* coristaCreateEditor(CoristaCore* core, const char* uiDir, double width, double height) {
    @autoreleasepool {
        NSRect frame = NSMakeRect(0, 0, width, height);
        EditorView* view = [[EditorView alloc] initWithFrame:frame];
        view->link = core->uiLink();
        view.autoresizesSubviews = YES;

        WKWebViewConfiguration* cfg = [[WKWebViewConfiguration alloc] init];
        SchemeHandler* sh = [[SchemeHandler alloc] init];
        sh.root = [NSString stringWithUTF8String:uiDir ? uiDir : ""];
        [cfg setURLSchemeHandler:sh forURLScheme:@"corista"];
        Bridge* bridge = [[Bridge alloc] init];
        bridge->link = core->uiLink();
        WKUserContentController* ucc = cfg.userContentController;
        [ucc addUserScript:[[WKUserScript alloc] initWithSource:kBridgeJs
                                                  injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                               forMainFrameOnly:YES]];
        [ucc addScriptMessageHandlerWithReply:bridge contentWorld:WKContentWorld.pageWorld name:@"corista"];

        WKWebView* web = [[WebView alloc] initWithFrame:view.bounds configuration:cfg];
        web.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        [web setValue:@NO forKey:@"drawsBackground"];
        bridge.web = web;
        view.web = web;
        view.bridge = bridge;
        [view addSubview:web];
        [web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"corista://ui/index.html"]]];
        return (__bridge_retained void*)view;
    }
}

void coristaReleaseEditor(void* v) {
    if (!v) return;
    EditorView* view = (__bridge_transfer EditorView*)v;
    [view detach];
    [view removeFromSuperview];
    view = nil;
}

void coristaAttachEditor(void* v, void* parent) {
    if (!v || !parent) return;
    NSView* view = (__bridge NSView*)v;
    NSView* p = (__bridge NSView*)parent;
    [p addSubview:view];
}

void coristaResizeEditor(void* v, double width, double height) {
    if (!v) return;
    NSView* view = (__bridge NSView*)v;
    [view setFrame:NSMakeRect(0, 0, width, height)];
}

static void uiAnchor() {}
const char* coristaUiDir() {
    static std::string dir = [] {
        Dl_info info;
        if (!dladdr((const void*)&uiAnchor, &info) || !info.dli_fname) return std::string();
        std::string exe = info.dli_fname;            // .../Contents/MacOS/binario
        size_t s = exe.rfind('/');
        if (s == std::string::npos) return std::string();
        return exe.substr(0, s) + "/../Resources/ui";
    }();
    return dir.c_str();
}
